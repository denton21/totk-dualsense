#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "host.h"
#include "cfg.h"
#include "guest_layout.h"
#include "native_dualsense.h"
#include "bow_state.h"
#include "game_health.h"
#include "audio_probe.h"
#include "bow_feedback.h"
#include "event_haptics.h"
#include "game_map.h"
#include "game_combat.h"
#include "game_contacts.h"
#include "game_results.h"
#include "glide_feedback.h"
#include "sound_owner.h"
#include "vehicle_feedback.h"
#include "background_mix.h"
#include "map_gestures.h"
#include "input_map.h"

static SRWLOCK output_lock = SRWLOCK_INIT, source_lock = SRWLOCK_INIT;
static HdSynth synth;
static BowFeedback bow_feedback;
static HdValue source[2];
static uint64_t source_at[2], source_count[2], nonzero_count[2];
static float min_hz[2] = {1250,1250}, max_hz[2];
static int allowed = 1, shutdown_started;
static SDL_Gamepad *owner;
static SDL_AudioStream *audio;
static int audio_ref, previous_active, previous_bow = -99, registered_exit;
static uint64_t next_open, next_stats, audio_frames;
static BowTotkCache player;
static Uint8 last_effect[47];
static int effect_valid;
typedef struct { uint64_t component, actor; float value; } Charge;
static Charge charges[64];
static unsigned charge_count;
static float last_charge_logged = -1;
static int32_t life,maximum_life;
static int health_valid;
static uint64_t next_health;
static SRWLOCK sound_lock=SRWLOCK_INIT;
typedef struct { float speaker,left,right; } FeedbackFrame;
static FeedbackFrame sound_ring[8192];
static unsigned sound_read,sound_count;
static volatile LONG64 discarded_frames;
static float speaker_limiter=1;
static float haptic_limiter=1;
static _Thread_local float sound_frame[1024];
static _Thread_local float event_frame[1024*2];
static _Thread_local int sound_frame_valid;
static int voice_associated[1024];
static uint32_t owned_node[1024];
static int owned_voice[1024];
static uint64_t owned_player[1024];
static _Thread_local SoundOwners sound_owners;
static _Thread_local int sound_owners_valid;
static EventVoice event_voices[1024];
static volatile LONG sound_live;
static volatile LONG world_live;
static volatile LONG audio_events[DS_SOUND_COUNT];
static volatile LONG64 live_player,shot_event;
static int speaker_volume=100,speaker_set;
static volatile LONG trace_audio;
static uint64_t speaker_frames;
static uint64_t effect_packets;
static float speaker_peak,haptic_peak[2];
static DamageTracker damage_tracker;
static CombatFeedback combat_feedback;
static uint64_t next_combat;
static ContactFeedback contact_feedback;
static GuardContactFeedback guard_contact_feedback;
static ResultFeedback result_feedback;
static GameGlide glide_source;
static GlideFeedback glide_feedback;
static uint64_t next_glide_note;
static uint64_t glide_age_max,glide_samples,glide_stale,glide_pcm_frames;
static double glide_raw_energy[2],glide_output_energy[2];
static float glide_limiter_min=1,background_gain=1;
static VehicleFeedback vehicle_feedback;
static uint64_t next_vehicle,next_vehicle_note;
static uint64_t next_contact;
static int previous_guard=-1,previous_parry=-1;
static uint64_t damage_at;
static float damage_severity;
static volatile LONG64 map_screen,map_seen;
static uint64_t next_map_note;
static int map_was_active=-1;
static int last_map_zoom=-999;
static float last_map_position[2];
static MapGestures gestures;
static float map_pan[2];
static int map_zoom_pending,map_zoom_direction,map_center_pending,native_active;
static uint64_t map_zoom_until,map_zoom_next,map_center_until;
static const char *sound_names[DS_SOUND_COUNT]={"none","UI","bow draw","bow release","Ultrahand","pickup","step","landing","climb","swim","glide","Recall","Fuse","Ascend","horse","jump","shield surf","roll","ice break","own wheels","own fan","own rocket","owned fire","owned electricity","owned ice"};

static int read_guest(uint64_t address, void *out, size_t size) {
    SIZE_T got = 0;
    return address >= 0x10000 && address < (1ull << 39) &&
        ReadProcessMemory(GetCurrentProcess(), (void *)(uintptr_t)address, out, size, &got) && got == size;
}
void ds_native_glide_observed(uint64_t action,int phase){
    GameGlide sample;
    if(!game_glide_read(MOD_MAIN_BASE,action,read_guest,&sample))return;
    AcquireSRWLockExclusive(&source_lock);
    game_glide_observe(&glide_source,&sample,phase,kern_now_ns());
    ReleaseSRWLockExclusive(&source_lock);
}
void ds_native_notice_observed(uint64_t manager,int kind,int index,int accepted){
    int result=game_break_notice(MOD_MAIN_BASE,manager,kind,index,accepted,read_guest);
    if(!result)return;
    AcquireSRWLockExclusive(&output_lock);
    uint32_t pause=0;uint64_t now=kern_now_ns();
    if(InterlockedCompareExchange(&world_live,0,0) && player.actor && read_guest(player.actor+0x5ac,&pause,4) && !(pause&0x40) &&
       result_feedback_break(&result_feedback,player.actor,now,result))
        rt_log("dualsense break: accepted game notice %d (%s)",kind,result==2?"shield":result==3?"bow":"weapon");
    ReleaseSRWLockExclusive(&output_lock);
}

void ds_native_charge_updated(uint64_t component) {
    uint64_t actor = 0;
    float value;
    if (!read_guest(component+0x18,&actor,8) || !read_guest(component+0x3f00,&value,4) || !isfinite(value)) return;
    AcquireSRWLockExclusive(&source_lock);
    unsigned slot=0;
    while(slot<charge_count && charges[slot].component!=component)slot++;
    // Loading many actors must never keep the live Player's component out of the cache.
    if(slot==64 && actor && actor==(uint64_t)InterlockedCompareExchange64(&live_player,0,0))slot=0;
    if(slot==charge_count && charge_count<64)charge_count++;
    if(slot<64)charges[slot]=(Charge){component,actor,value};
    ReleaseSRWLockExclusive(&source_lock);
}

void ds_native_audio_begin(int frames,int sample_rate){
    sound_owners_valid=0;
    sound_frame_valid=frames>0 && frames<=1024 && sample_rate==48000;
    if(sound_frame_valid){memset(sound_frame,0,(size_t)frames*sizeof(float));memset(event_frame,0,(size_t)frames*2*sizeof(float));}
}
void ds_native_audio_voice(unsigned voice,uint32_t node,uint64_t address,uint64_t size,int sound,const float *planes,int stride,int channels,int frames,float volume,float master_volume){
    if(!sound_frame_valid || voice>=1024 || !InterlockedCompareExchange(&sound_live,0,0))return;
    int kind=sound&255;
    int device=kind>=DS_SOUND_WHEEL && kind<=DS_SOUND_ROCKET;
    int requires_owner=kind==DS_SOUND_BOW_DRAW || kind==DS_SOUND_BOW_RELEASE || kind==DS_SOUND_STEP || kind==DS_SOUND_LAND ||
                       kind==DS_SOUND_CLIMB || kind==DS_SOUND_SWIM || kind==DS_SOUND_JUMP || kind==DS_SOUND_SURF || kind==DS_SOUND_ROLL ||
                       (kind>=DS_SOUND_WHEEL && kind<=DS_SOUND_ICE);
    int ownership=0;
    if(requires_owner){
        uint64_t actor=(uint64_t)InterlockedCompareExchange64(&live_player,0,0);
        if((sound&DS_SOUND_FRESH) || owned_node[voice]!=node || owned_player[voice]!=actor){owned_voice[voice]=0;owned_node[voice]=node;owned_player[voice]=actor;}
        if(!owned_voice[voice] || device){
            if(!sound_owners_valid){sound_owners_read(actor,read_guest,&sound_owners);sound_owners_valid=1;}
            owned_voice[voice]=sound_owner_match(&sound_owners,node,address,size);
        }
        ownership=owned_voice[voice];
        if(device?ownership!=SOUND_OWNER_VEHICLE:(ownership!=SOUND_OWNER_PLAYER && ownership!=SOUND_OWNER_EQUIPMENT))ownership=0;
    }
    // A late SDK assignment can establish proof after the first DSP block; keep the verified renderer generation for its full tail.
    if((sound&DS_SOUND_FRESH) || (requires_owner && ownership && !voice_associated[voice])){
        int accept=kind==DS_SOUND_UI || kind==DS_SOUND_PICKUP ||
                   (kind>=DS_SOUND_ULTRAHAND && kind<DS_SOUND_COUNT && InterlockedCompareExchange(&world_live,0,0));
        uint64_t now=kern_now_ns();
        if(requires_owner)accept=ownership && InterlockedCompareExchange(&world_live,0,0);
        if(accept && kind==DS_SOUND_BOW_RELEASE)InterlockedExchange64(&shot_event,(LONG64)now);
        voice_associated[voice]=accept;
        event_voice_reset(&event_voices[voice]);
        if(accept && kind)InterlockedIncrement(&audio_events[kind]);
        if(InterlockedCompareExchange(&trace_audio,0,0) && accept && kind)rt_log("dualsense feedback: voice %u %s, phase %d, material %d, routed gain %.4f, owner %d node %08x",voice,
                               kind<DS_SOUND_COUNT?sound_names[kind]:"unknown",(sound>>DS_PHASE_SHIFT)&15,(sound>>DS_MATERIAL_SHIFT)&15,volume,ownership,node);
    }
    if(!kind || !voice_associated[voice] || (requires_owner && !ownership))return;
    int in_world=InterlockedCompareExchange(&world_live,0,0);
    if(kind!=DS_SOUND_UI && kind!=DS_SOUND_PICKUP && !in_world)return;
    event_voice_render(&event_voices[voice],sound,planes,stride,channels,frames,volume,event_frame);
    int speaker=kind==DS_SOUND_UI || kind==DS_SOUND_BOW_DRAW || kind==DS_SOUND_BOW_RELEASE || kind==DS_SOUND_PICKUP ||
                kind==DS_SOUND_ULTRAHAND || kind==DS_SOUND_RECALL || kind==DS_SOUND_FUSE || kind==DS_SOUND_ASCEND;
    if(!speaker)return;
    float speaker_gain=(sound&DS_SOUND_LOOP)?.35f:1.5f;
    for(int i=0;i<frames;i++){
        float sample=0;
        for(int c=0;c<channels;c++)sample+=planes[c*stride+i];
        sound_frame[i]+=sample*volume*master_volume*speaker_gain*(speaker_volume/100.f)/channels;
    }
}
void ds_native_audio_end(int frames){
    if(!sound_frame_valid || !InterlockedCompareExchange(&sound_live,0,0))return;
    float peak=0;
    for(int i=0;i<frames;i++)peak=fmaxf(peak,fabsf(sound_frame[i]));
    float wanted=peak>.72f?.72f/peak:1;
    if(wanted<speaker_limiter)speaker_limiter=wanted;
    else speaker_limiter=fminf(wanted,speaker_limiter+(1-speaker_limiter)*(1-expf(-frames/(48000.f*.1f))));
    AcquireSRWLockExclusive(&sound_lock);
    if(sound_count+(unsigned)frames>1920){
        unsigned drop=sound_count>960?sound_count-960:0;
        sound_read=(sound_read+drop)%8192;sound_count-=drop;InterlockedAdd64(&discarded_frames,drop);
    }
    for(int i=0;i<frames;i++)sound_ring[(sound_read+sound_count+(unsigned)i)%8192]=
        (FeedbackFrame){sound_frame[i]*speaker_limiter,event_frame[2*i],event_frame[2*i+1]};
    sound_count+=(unsigned)frames;
    ReleaseSRWLockExclusive(&sound_lock);
}

static void sound_render(float *pcm,int frames,float haptics_gain){
    AcquireSRWLockExclusive(&sound_lock);
    for(int i=0;i<frames;i++){
        FeedbackFrame sample={0};
        if(sound_count){sample=sound_ring[sound_read];sound_read=(sound_read+1)%8192;sound_count--;}
        pcm[4*i]=pcm[4*i+1]=sample.speaker;
        pcm[4*i+2]+=sample.left*haptics_gain;pcm[4*i+3]+=sample.right*haptics_gain;
        speaker_peak=fmaxf(speaker_peak,fabsf(sample.speaker));
        if(fabsf(sample.speaker)>1e-6f)speaker_frames++;
    }
    ReleaseSRWLockExclusive(&sound_lock);
}

static int player_charge(float *value) {
    Charge selected={0};
    AcquireSRWLockShared(&source_lock);
    for(unsigned i=0;i<charge_count;i++)if(charges[i].actor==player.actor){selected=charges[i];break;}
    ReleaseSRWLockShared(&source_lock);
    if(!selected.component || !player.actor)return 0;
    uint64_t owner=0;
    if(!read_guest(selected.component+0x18,&owner,8) || owner!=player.actor ||
       !read_guest(selected.component+0x3f00,value,4) || !isfinite(*value) || *value<0 || *value>10)return 0;
    return 1;
}

void ds_native_vibration(int side, const HdValue *v, int permitted) {
    if (side < 0 || side > 1) return;
    AcquireSRWLockExclusive(&source_lock);
    source[side] = *v; source_at[side] = kern_now_ns(); allowed = permitted; source_count[side]++;
    if (v->amplitude_low > .001f || v->amplitude_high > .001f) {
        nonzero_count[side]++;
        if (v->amplitude_low > .001f) { min_hz[side] = fminf(min_hz[side], v->frequency_low); max_hz[side] = fmaxf(max_hz[side], v->frequency_low); }
        if (v->amplitude_high > .001f) { min_hz[side] = fminf(min_hz[side], v->frequency_high); max_hz[side] = fmaxf(max_hz[side], v->frequency_high); }
    }
    ReleaseSRWLockExclusive(&source_lock);
}

void ds_native_permit(int permitted) {
    AcquireSRWLockExclusive(&source_lock);
    allowed = permitted;
    if (!permitted) source_at[0] = source_at[1] = 0;
    ReleaseSRWLockExclusive(&source_lock);
}

static int is_dualsense(SDL_Gamepad *p) {
    if (!p || !SDL_GamepadConnected(p) || SDL_GetGamepadVendor(p) != 0x054c) return 0;
    Uint16 product = SDL_GetGamepadProduct(p);
    return (product == 0x0ce6 || product == 0x0df2) && SDL_GetGamepadConnectionState(p) == SDL_JOYSTICK_CONNECTION_WIRED;
}

static int current_map(uint64_t now,GameMapView *view){
    uint32_t actor_flags=0;
    if(!player.actor || !read_guest(player.actor+TOTK143_ACTOR_FLAGS,&actor_flags,4) || !(actor_flags&TOTK143_ACTOR_PAUSED))return 0;
    return game_map_read(MOD_MAIN_BASE,(uint64_t)InterlockedCompareExchange64(&map_screen,0,0),
                         (uint64_t)InterlockedCompareExchange64(&map_seen,0,0),now,read_guest,view);
}
void ds_native_map_observed(uint64_t screen){
    uint64_t vtable=0;
    if(!read_guest(screen,&vtable,8) || vtable!=MOD_MAIN_BASE+0x372b158)return;
    uint64_t now=kern_now_ns();
    InterlockedExchange64(&map_screen,(LONG64)screen);
    InterlockedExchange64(&map_seen,(LONG64)now);
    AcquireSRWLockExclusive(&output_lock);
    GameMapView view;
    if(native_active && (map_pan[0] || map_pan[1]) && current_map(now,&view)){
        float centers[6];game_map_drag(&view,map_pan[0],map_pan[1],centers);SIZE_T written=0;
        if(WriteProcessMemory(GetCurrentProcess(),(void *)(uintptr_t)(screen+0x2c8),centers,sizeof centers,&written) && written==sizeof centers &&
           InterlockedCompareExchange(&trace_audio,0,0))
            rt_log("dualsense touch: direct drag %.4f,%.4f; center %.3f,%.3f -> %.3f,%.3f at scale %.5f",map_pan[0],map_pan[1],view.x,view.y,centers[0],centers[1],view.scale);
    }
    map_pan[0]=map_pan[1]=0;
    ReleaseSRWLockExclusive(&output_lock);
}
static void touch_clear(void){
    map_gestures_reset(&gestures);map_pan[0]=map_pan[1]=0;map_zoom_pending=0;map_zoom_direction=0;
    map_center_pending=0;map_center_until=0;map_zoom_until=0;map_zoom_next=0;
}
static void touch_update(SDL_Gamepad *pad,uint64_t now,int enabled){
    MapFinger fingers[2]={{0}};
    for(int i=0;i<2;i++){
        bool down=false;float pressure=0;
        if(SDL_GetGamepadTouchpadFinger(pad,0,i,&down,&fingers[i].x,&fingers[i].y,&pressure))fingers[i].down=down;
    }
    int click=SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD);
    MapGestureOutput out=map_gestures_update(&gestures,now,enabled,click,fingers);
    if(!enabled || click){map_pan[0]=map_pan[1]=0;map_zoom_pending=0;map_zoom_until=0;map_zoom_next=0;map_center_until=0;map_center_pending=0;return;}
    map_pan[0]-=out.pan_x;map_pan[1]+=out.pan_y;
    if(out.zoom){
        map_zoom_pending=out.zoom;
        if(map_zoom_direction*out.zoom<0){map_zoom_until=0;map_zoom_next=0;}
        rt_log("dualsense touch: pinch %s (%d level steps)",out.zoom>0?"in":"out",out.zoom);
    }
    if(out.center){map_center_pending=1;rt_log("dualsense touch: double tap, center on Player");}
}
void ds_native_map_input(SDL_Gamepad *pad,uint64_t *buttons,int32_t right[2]){
    AcquireSRWLockExclusive(&output_lock);
    if(!native_active || !is_dualsense(pad)){ReleaseSRWLockExclusive(&output_lock);return;}
    if(SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD))*buttons|=1ull<<B_MINUS;
    uint64_t now=kern_now_ns();GameMapView view;
    if(!current_map(now,&view)){ReleaseSRWLockExclusive(&output_lock);return;}
    if((map_zoom_pending>0 && view.zoom==0) || (map_zoom_pending<0 && view.zoom>=3))map_zoom_pending=0;
    if(map_zoom_pending && now>=map_zoom_next){
        map_zoom_direction=map_zoom_pending;map_zoom_pending=0;
        map_zoom_until=now+140000000ull;map_zoom_next=now+280000000ull;
    }
    if(now<map_zoom_until)right[1]=map_zoom_direction*32767;
    if(map_center_pending){map_center_until=now+140000000ull;map_center_pending=0;}
    if(now<map_center_until)*buttons|=1ull<<B_STICK_R;
    ReleaseSRWLockExclusive(&output_lock);
}

static void open_audio(SDL_Gamepad *p) {
    if (!audio_ref) { if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return; audio_ref = 1; }
    int n = 0;
    SDL_AudioDeviceID *ids = SDL_GetAudioPlaybackDevices(&n);
    for (int i = 0; ids && i < n; ++i) {
        const char *name = SDL_GetAudioDeviceName(ids[i]);
        SDL_AudioSpec format;
        if (!name || (!strstr(name,"DualSense") && !strstr(name,"Wireless Controller"))) continue;
        if (!SDL_GetAudioDeviceFormat(ids[i], &format, NULL) || format.channels != 4) continue;
        SDL_AudioSpec spec = {SDL_AUDIO_F32,4,48000};
        audio = SDL_OpenAudioDeviceStream(ids[i], &spec, NULL, NULL);
        if (audio && !SDL_ResumeAudioStreamDevice(audio)) { SDL_DestroyAudioStream(audio); audio = NULL; }
        if (audio) {
            owner = p;
            SDL_RumbleGamepad(p,0,0,0);
            Uint8 neutral[47]={0};neutral[0]=0xac;neutral[7]=0x30;neutral[10]=neutral[21]=5;
            SDL_SendGamepadEffect(p,neutral,sizeof neutral);
            effect_valid = 0;
            rt_log("dualsense native: 4-channel USB stream ready; original HD frequencies and sides retained; identified decoded voices feed speaker");
            break;
        }
    }
    SDL_free(ids);
}

static void release_output(void) {
    InterlockedExchange(&sound_live,0);
    InterlockedExchange(&world_live,0);
    if (owner && SDL_GamepadConnected(owner)) {
        Uint8 e[47] = {0}; e[0] = 0xac; e[7]=0x30;e[1]=4;e[10] = e[21] = 5;
        SDL_SendGamepadEffect(owner,e,sizeof e);
        SDL_RumbleGamepad(owner,0,0,0);
    }
    if (audio) SDL_ClearAudioStream(audio);
    AcquireSRWLockExclusive(&sound_lock);sound_count=0;sound_read=0;ReleaseSRWLockExclusive(&sound_lock);
    hd_quiet(&synth); effect_valid = 0; previous_active = 0;
    memset(&bow_feedback,0,sizeof bow_feedback);InterlockedExchange64(&shot_event,0);
    damage_at=0;damage_tracker.live=0;haptic_limiter=1;
    memset(&combat_feedback,0,sizeof combat_feedback);next_combat=0;
    memset(&contact_feedback,0,sizeof contact_feedback);next_contact=0;
    memset(&guard_contact_feedback,0,sizeof guard_contact_feedback);
    memset(&result_feedback,0,sizeof result_feedback);
    memset(&glide_feedback,0,sizeof glide_feedback);next_glide_note=0;
    glide_age_max=glide_samples=glide_stale=glide_pcm_frames=0;
    memset(glide_raw_energy,0,sizeof glide_raw_energy);memset(glide_output_energy,0,sizeof glide_output_energy);
    glide_limiter_min=background_gain=1;
    memset(&vehicle_feedback,0,sizeof vehicle_feedback);next_vehicle=next_vehicle_note=0;
    touch_clear();native_active=0;
}

void ds_native_tick(SDL_Gamepad *p, int game_has_input) {
    const char *choice = cfg_get("TOTK_DUALSENSE_NATIVE");
    if (choice && !strcmp(choice,"0")) {ds_native_detach(p);return;}
    AcquireSRWLockExclusive(&output_lock);
    if (shutdown_started || !is_dualsense(p)) { ReleaseSRWLockExclusive(&output_lock); return; }
    if (!registered_exit) {
        atexit(ds_native_shutdown); registered_exit = 1;
        rt_log("dualsense native 3.3: doubled continuous glider, measured motion texture, foreground priority; steps 0.50, wind minimal");
        rt_log("dualsense touch: %d pad(s), %d simultaneous fingers",SDL_GetNumGamepadTouchpads(p),SDL_GetNumGamepadTouchpadFingers(p,0));
    }
    uint64_t now = kern_now_ns();
    if(InterlockedCompareExchange(&trace_audio,0,0) && now>=next_map_note){
        GameMapView view;
        int map_active=current_map(now,&view);
        uint64_t object=(uint64_t)InterlockedCompareExchange64(&map_screen,0,0);
        int zoom=-1;float position[2]={0};uint32_t flags=0;
        read_guest(object+0x198,&flags,4);read_guest(object+0x2b4,&zoom,4);read_guest(object+0x2c8,position,8);
        if(map_active!=map_was_active){
            rt_log("dualsense map: gesture input %s, screen=%llx flags=%08x",map_active?"enabled":"disabled",(unsigned long long)object,flags);
            map_was_active=map_active;
        }
        if(map_active && (zoom!=last_map_zoom || fabsf(position[0]-last_map_position[0])>.05f || fabsf(position[1]-last_map_position[1])>.05f)){
            rt_log("dualsense map view: zoom=%d position=%.3f,%.3f flags=%08x",zoom,position[0],position[1],flags);
            last_map_zoom=zoom;memcpy(last_map_position,position,sizeof position);
        }
        next_map_note=now+50000000ull;
    }
    if(!speaker_set){
        const char *volume=cfg_get("TOTK_DUALSENSE_SPEAKER");
        if(volume){int v=atoi(volume);speaker_volume=v<0?0:v>100?100:v;}
        const char *trace=cfg_get("TOTK_DUALSENSE_AUDIO_TRACE");InterlockedExchange(&trace_audio,trace && !strcmp(trace,"1"));
        speaker_set=1;
    }
    if (!audio && now >= next_open) { open_audio(p); next_open = now + 3000000000ull; }
    DWORD foreground = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
    int bow = bow_state_totk143(MOD_MAIN_BASE,0x3add238,0x218,read_guest,&player);
    int active = foreground == GetCurrentProcessId() && game_has_input;
    native_active=active;
    GameMapView map_view;
    touch_update(p,now,active && current_map(now,&map_view));
    int world=active && player.actor && bow!=BOW_UNKNOWN && bow!=BOW_PAUSED;
    InterlockedExchange(&world_live,world);
    InterlockedExchange64(&live_player,(LONG64)player.actor);
    GameGlide glide;
    AcquireSRWLockShared(&source_lock);glide=glide_source;ReleaseSRWLockShared(&source_lock);
    int glide_transition=glide_feedback_update(&glide_feedback,player.actor,now,world,&glide);
    if(glide_transition)rt_log("dualsense paraglider: confirmed %s, speed %.3f",glide_transition>0?"opening":"closing",glide_feedback.speed);
    if(world && glide.actor==player.actor && glide.active && now>=glide.seen){
        uint64_t age=now-glide.seen;glide_samples++;if(age>glide_age_max)glide_age_max=age;if(age>250000000ull)glide_stale++;
    }
    if(world && (glide_feedback.active || glide_stale) && now>=next_glide_note && InterlockedCompareExchange(&trace_audio,0,0)){
        rt_log("dualsense paraglider: speed %.3f horizontal %.3f descent %.3f acceleration %.3f turn %.3f; max age %.1f ms, stale %llu/%llu; RMS raw %.4f/%.4f output %.4f/%.4f, min limiter %.3f",
            glide_feedback.speed,glide_feedback.horizontal,glide_feedback.descent,glide_feedback.acceleration,glide_feedback.turn,glide_age_max/1e6,
            (unsigned long long)glide_stale,(unsigned long long)glide_samples,
            glide_pcm_frames?sqrt(glide_raw_energy[0]/glide_pcm_frames):0,glide_pcm_frames?sqrt(glide_raw_energy[1]/glide_pcm_frames):0,
            glide_pcm_frames?sqrt(glide_output_energy[0]/glide_pcm_frames):0,glide_pcm_frames?sqrt(glide_output_energy[1]/glide_pcm_frames):0,glide_limiter_min);
        glide_age_max=glide_samples=glide_stale=glide_pcm_frames=0;
        memset(glide_raw_energy,0,sizeof glide_raw_energy);memset(glide_output_energy,0,sizeof glide_output_energy);glide_limiter_min=1;
        next_glide_note=now+2000000000ull;
    }
    if(!world){
        GameVehicle empty={0};vehicle_feedback_update(&vehicle_feedback,player.actor,now,0,&empty);next_vehicle=0;
    }else if(now>=next_vehicle){
        GameVehicle vehicle;int valid=game_vehicle_read(player.actor,read_guest,&vehicle);
        if(!valid)memset(&vehicle,0,sizeof vehicle);
        vehicle_feedback_update(&vehicle_feedback,player.actor,now,1,&vehicle);next_vehicle=now+16000000ull;
        if(valid && now>=next_vehicle_note && InterlockedCompareExchange(&trace_audio,0,0)){
            rt_log("dualsense vehicle: owned assembly %llx, %u parts, %u wheels, engine %.3f rotation %.3f, active %d",
                (unsigned long long)vehicle.integrator,vehicle.count,vehicle.wheels,vehicle.engine,vehicle.rotation,vehicle_feedback.active);
            next_vehicle_note=now+1000000000ull;
        }
    }
    float charge=0;
    int charge_valid=player_charge(&charge);
    // The legacy reader's DRAWN bit is actually PlayerVirtualKeyHold, not an animation/equipment state.
    if(bow!=BOW_UNKNOWN && bow!=BOW_PAUSED)
        bow=bow_feedback_active(bow==BOW_DRAWN,charge_valid,charge)?BOW_DRAWN:BOW_NOT_DRAWN;
    if(!world){
        GameCombatView silent={0};combat_feedback_update(&combat_feedback,player.actor,now,0,&silent);next_combat=0;
    }else if(now>=next_combat){
        GameCombatView combat;int valid=game_combat_read(player.actor,read_guest,&combat);
        combat_feedback_update(&combat_feedback,player.actor,now,valid,&combat);next_combat=now+16000000ull;
    }
    if(combat_feedback.guard!=previous_guard || combat_feedback.parry!=previous_parry){
        rt_log("dualsense combat: Player AS guard %d, parry window %d, live %d",combat_feedback.guard,combat_feedback.parry,combat_feedback.live);
        previous_guard=combat_feedback.guard;previous_parry=combat_feedback.parry;
    }
    if(!world){
        GameContactView empty={0};contact_feedback_update(&contact_feedback,player.actor,now,0,&empty);next_contact=0;
        GameGuardContactView guard={0};guard_contact_update(&guard_contact_feedback,player.actor,now,0,&guard);
        GameEvasionView evasion={0};result_feedback_update(&result_feedback,player.actor,now,0,0,&evasion);
    }else if(now>=next_contact){
        GameEvasionView evasion;int result_valid=game_evasion_read(MOD_MAIN_BASE,player.actor,read_guest,&evasion);
        if(result_feedback_update(&result_feedback,player.actor,now,1,result_valid,&evasion))
            rt_log("dualsense evasion: confirmed consumed JustAvoid result, target %llx",(unsigned long long)evasion.target);
        GameContactView contact;int valid=game_contact_read(player.actor,read_guest,&contact);
        contact.flurry=result_feedback.success && result_feedback.target==contact.target;
        if(contact_feedback_update(&contact_feedback,player.actor,now,valid,&contact))
            rt_log("dualsense contact: owned melee kind %d -> %s, token %llx, material %d, perfect-dodge follow-up %d",contact.weapon_kind,contact.target_name,(unsigned long long)contact.token,contact.material,contact.flurry);
        GameGuardContactView guard;valid=game_guard_contact_read(player.actor,read_guest,&guard);
        if(guard_contact_update(&guard_contact_feedback,player.actor,now,valid,&guard))
            rt_log("dualsense guard contact: %s from %s, token %llx",guard.result==2?"JustGuard result":"blocked result",guard.source_name,(unsigned long long)guard.token);
        next_contact=now+8000000ull;
    }
    if(now>=next_health){
        int32_t current=0,maximum=0;
        int valid=game_health_read(MOD_MAIN_BASE,read_guest,&current,&maximum);
        float damage=damage_update(&damage_tracker,player.actor,now,world && valid,current,maximum);
        if(damage>0){damage_at=now;damage_severity=damage;rt_log("dualsense native: confirmed Player damage %d -> %d",life,current);}
        if(valid && (!health_valid || current!=life || maximum!=maximum_life))
            rt_log("dualsense native: PlayerStatus.Life %d / MaxLife %d (game S32 table)",current,maximum);
        life=current;maximum_life=maximum;health_valid=valid;next_health=now+50000000ull;
    }
    if (bow != previous_bow) {
        const char *names[] = {"unknown","not drawn","drawn","paused"};
        rt_log("dualsense native: Player bow %s, charge source %s (%.4f)",names[bow+1],charge_valid?"engine setter":"not identified",charge); previous_bow = bow;
    }
    if(charge_valid && (last_charge_logged<0 || fabsf(charge-last_charge_logged)>=.1f)){
        rt_log("dualsense native: Player BowChargeRate %.4f (original game setter and owned component)",charge);last_charge_logged=charge;
    }
    if (!active) {
        if (previous_active) release_output();
        ReleaseSRWLockExclusive(&output_lock); return;
    }
    previous_active = 1;
    InterlockedExchange(&sound_live,audio!=NULL);
    if(bow==BOW_PAUSED)InterlockedExchange64(&shot_event,0);
    AcquireSRWLockShared(&source_lock);
    int game_permitted=allowed;
    for (int side=0; side<2; ++side) {
        if (allowed && source_at[side]) hd_set(&synth,side,&source[side],source_at[side]);
        else { HdValue silent={0,160,0,320}; hd_set(&synth,side,&silent,now); }
    }
    if (now >= next_stats) {
        rt_log("dualsense native: original HD values L=%llu (%llu nonzero, %.1f..%.1f Hz), R=%llu (%llu nonzero, %.1f..%.1f Hz); USB frames=%llu",
               (unsigned long long)source_count[0],(unsigned long long)nonzero_count[0],min_hz[0],max_hz[0],
               (unsigned long long)source_count[1],(unsigned long long)nonzero_count[1],min_hz[1],max_hz[1],(unsigned long long)audio_frames);
        rt_log("dualsense USB levels: speaker peak %.4f, haptics L %.4f R %.4f; %llu nonzero speaker frames",speaker_peak,haptic_peak[0],haptic_peak[1],(unsigned long long)speaker_frames);
        rt_log("dualsense events: steps %ld land %ld climb %ld swim %ld glide %ld; abilities %ld/%ld/%ld/%ld; UI %ld pickup %ld; trimmed late audio %llu frames",
               audio_events[DS_SOUND_STEP],audio_events[DS_SOUND_LAND],audio_events[DS_SOUND_CLIMB],audio_events[DS_SOUND_SWIM],audio_events[DS_SOUND_GLIDE],
               audio_events[DS_SOUND_ULTRAHAND],audio_events[DS_SOUND_RECALL],audio_events[DS_SOUND_FUSE],audio_events[DS_SOUND_ASCEND],
               audio_events[DS_SOUND_UI],audio_events[DS_SOUND_PICKUP],(unsigned long long)InterlockedCompareExchange64(&discarded_frames,0,0));
        next_stats = now + 10000000000ull;
    }
    ReleaseSRWLockShared(&source_lock);
    if (audio) {
        // Hardware speaker volume accepts roughly 61..100. User volume is applied to PCM instead.
        Uint8 e[47]={0}; e[0]=0xac; e[1]=0x80; e[5]=100;e[7]=0x30; e[37]=2; e[10]=e[21]=5;
        if(health_valid){
            float ratio=fminf((float)life/maximum_life,1);
            e[1]|=4;
            e[44]=(Uint8)(15+150*(1-ratio));e[45]=(Uint8)(12+90*ratio);e[46]=18;
        }
        if (bow_resists(bow,game_has_input,1) && charge_valid) {
            e[10]=1; e[11]=30; e[12]=(Uint8)(22+68*fminf(charge,1));
        }
        if(world && combat_feedback.live && combat_feedback.guard && !result_shield_release(&result_feedback,now)){
            int result=guard_contact_trigger(&guard_contact_feedback,now);
            if(result!=2){e[21]=1;e[22]=30;e[23]=result==1?42:combat_feedback.parry?16:28;}
        }
        if (!effect_valid || memcmp(e,last_effect,sizeof e)) {
            if (SDL_SendGamepadEffect(p,e,sizeof e)) { memcpy(last_effect,e,sizeof e); effect_valid=1;effect_packets++; }
        }
        int queued=SDL_GetAudioStreamQueued(audio);
        if (queued<0 || queued>48000*16/5) {
            release_output(); SDL_DestroyAudioStream(audio); audio=NULL; owner=NULL;
        } else {
            int frames=480-queued/16;
            if (frames>0) {
                float pcm[480*4];
                float strength=(float)cfg_double("TOTK_RUMBLE_STRENGTH")/100;
                float curve=(float)cfg_double("TOTK_RUMBLE_CURVE");
                const char *rumble=cfg_get("TOTK_RUMBLE");
                int rumble_on=game_permitted && strength>0 && (!rumble || strcmp(rumble,"0"));
                hd_render(&synth,pcm,frames,now+(uint64_t)queued*1000000000ull/(48000*16),rumble_on?strength:0,curve);
                bow_feedback_render(&bow_feedback,pcm,frames,now+(uint64_t)queued*1000000000ull/(48000*16),
                                    rumble_on && bow_resists(bow,game_has_input,1) && charge_valid,charge,
                                    rumble_on?(uint64_t)InterlockedCompareExchange64(&shot_event,0,0):0);
                if(rumble_on && world)damage_render(pcm,frames,now+(uint64_t)queued*1000000000ull/(48000*16),damage_at,damage_severity);
                if(rumble_on && world)combat_feedback_render(&combat_feedback,pcm,frames,now+(uint64_t)queued*1000000000ull/(48000*16));
                if(rumble_on && world)contact_feedback_render(&contact_feedback,pcm,frames,now+(uint64_t)queued*1000000000ull/(48000*16));
                if(rumble_on && world)guard_contact_render(&guard_contact_feedback,pcm,frames,now+(uint64_t)queued*1000000000ull/(48000*16));
                if(rumble_on && world)result_feedback_render(&result_feedback,pcm,frames,now+(uint64_t)queued*1000000000ull/(48000*16));
                float background[480*4]={0};
                if(rumble_on && world)glide_feedback_render(&glide_feedback,background,frames,now+(uint64_t)queued*1000000000ull/(48000*16));
                if(rumble_on && world)vehicle_feedback_render(&vehicle_feedback,background,frames,now+(uint64_t)queued*1000000000ull/(48000*16));
                int foreground_event=(damage_at && now>=damage_at && now-damage_at<260000000ull) ||
                    (guard_contact_feedback.result==2 && guard_contact_feedback.impact_at && now>=guard_contact_feedback.impact_at && now-guard_contact_feedback.impact_at<160000000ull);
                background_mix(&background_gain,pcm,background,frames,foreground_event);
                sound_render(pcm,frames,rumble_on?strength/2.6f:0);
                float peak=0;for(int i=0;i<frames;i++)for(int side=0;side<2;side++)peak=fmaxf(peak,fabsf(pcm[4*i+2+side]));
                float wanted=peak>.82f?.82f/peak:1;
                if(wanted<haptic_limiter)haptic_limiter=wanted;
                else haptic_limiter=fminf(wanted,haptic_limiter+(1-haptic_limiter)*(1-expf(-frames/(48000.f*.05f))));
                for(int i=0;i<frames;i++)for(int side=0;side<2;side++){
                    pcm[4*i+2+side]*=haptic_limiter;
                    haptic_peak[side]=fmaxf(haptic_peak[side],fabsf(pcm[4*i+2+side]));
                    if(glide_feedback.active){
                        double value=background[4*i+2+side];glide_raw_energy[side]+=value*value;
                        glide_output_energy[side]+=value*value*haptic_limiter*haptic_limiter;
                    }
                }
                if(glide_feedback.active){glide_pcm_frames+=(uint64_t)frames;glide_limiter_min=fminf(glide_limiter_min,haptic_limiter);}
                if (SDL_PutAudioStreamData(audio,pcm,frames*16)) audio_frames+=(uint64_t)frames;
            }
        }
    }
    ReleaseSRWLockExclusive(&output_lock);
}

int ds_native_owns(SDL_Gamepad *p) {
    AcquireSRWLockShared(&output_lock);
    int owns = audio && owner == p && !shutdown_started;
    ReleaseSRWLockShared(&output_lock);
    return owns;
}

void ds_native_detach(SDL_Gamepad *p) {
    AcquireSRWLockExclusive(&output_lock);
    if (p == owner) {
        release_output();
        if (audio) SDL_DestroyAudioStream(audio);
        audio=NULL; owner=NULL; next_open=0;
        if (audio_ref) SDL_QuitSubSystem(SDL_INIT_AUDIO);
        audio_ref=0;
    }
    ReleaseSRWLockExclusive(&output_lock);
}

void ds_native_shutdown(void) {
    AcquireSRWLockExclusive(&output_lock);
    if(shutdown_started){ReleaseSRWLockExclusive(&output_lock);return;}
    shutdown_started=1;
    if(owner)rt_log("dualsense native: exit: %llu accepted effect reports, %llu USB frames, %llu nonzero original speaker frames",
                   (unsigned long long)effect_packets,(unsigned long long)audio_frames,(unsigned long long)speaker_frames);
    release_output();
    if (audio) SDL_DestroyAudioStream(audio);
    audio=NULL; owner=NULL;
    if (audio_ref) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    audio_ref=0;
    ReleaseSRWLockExclusive(&output_lock);
}
