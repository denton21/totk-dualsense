#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "host.h"
#include "cfg.h"
#include "guest_layout.h"
#include "game_actor.h"
#include "native_dualsense.h"
#include "bow_state.h"
#include "game_health.h"
#include "hp_light.h"
#include "audio_probe.h"
#include "bow_feedback.h"
#include "event_haptics.h"
#include "game_map.h"
#include "game_combat.h"
#include "game_contacts.h"
#include "game_results.h"
#include "glide_feedback.h"
#include "heal_feedback.h"
#include "heartbeat.h"
#include "sound_owner.h"
#include "vehicle_feedback.h"
#include "haptic_mix.h"
#include "map_gestures.h"
#include "input_map.h"
#include "effect_report.h"
#include "dualsense_link.h"
#include "bt_audio.h"
#include "limiter.h"

static SRWLOCK output_lock = SRWLOCK_INIT, source_lock = SRWLOCK_INIT;
static HdSynth synth;
static BowFeedback bow_feedback;
static HdValue source[2];
static uint64_t source_at[2], source_count[2], nonzero_count[2];
static float min_hz[2] = {1250,1250}, max_hz[2];
static int allowed = 1, shutdown_started;
static SDL_Gamepad *owner;
static SDL_AudioStream *audio;
static SDL_hid_device *bt_hid;
static DsBtStream bt_stream;
static int attached_mode = -1, bt_warned;
static int audio_ref, previous_active, previous_bow = -99, registered_exit;
static uint64_t next_open, next_stats, audio_frames;
static uint64_t bt_next_open, bt_render_at, bt_skipped_blocks, bt_write_errors, bt_open_warn_at, bt_write_warn_at, bt_reports_sent;
enum { BT_MAX_BLOCKS_PER_TICK = 6, BT_LAG_RESET_NS = 150000000 };
enum { BT_BLOCK_NS = (uint64_t)DS_BT_BLOCK_FRAMES * 1000000000ull / 48000ull };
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
static uint8_t light_rgb[3], light_base[3], light_static[3] = {0, 0, 255};
static uint64_t light_at;
static int light_valid, light_set, light_mode = HP_LIGHT_HP, light_pulse = 1;
static SRWLOCK sound_lock=SRWLOCK_INIT;
typedef struct { float speaker,left,right; } FeedbackFrame;
static FeedbackFrame sound_ring[8192];
static unsigned sound_read,sound_count;
static volatile LONG64 discarded_frames;
static DsLimiter speaker_limiter={1};
static HapticMix haptic_mix;
enum { HAPTIC_BLOCK = 512 };
static float haptic_source[HAPTIC_SOURCE_COUNT][HAPTIC_BLOCK * 4];
static float haptic_group[HAPTIC_GROUP_COUNT] = {1, 1, 1, 1};
static int haptics_set;
static const int haptic_group_of[HAPTIC_SOURCE_COUNT] = {
    HAPTIC_GROUP_HD, HAPTIC_GROUP_COMBAT, HAPTIC_GROUP_COMBAT, HAPTIC_GROUP_COMBAT, HAPTIC_GROUP_COMBAT,
    HAPTIC_GROUP_COMBAT, HAPTIC_GROUP_COMBAT, HAPTIC_GROUP_BACKGROUND, HAPTIC_GROUP_BACKGROUND, HAPTIC_GROUP_COMBAT,
    HAPTIC_GROUP_COMBAT, HAPTIC_GROUP_EVENT};
static double haptic_rms_sum[HAPTIC_SOURCE_COUNT];
static uint64_t haptic_rms_count;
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
static uint64_t effect_packets,effect_at;
static float speaker_peak,haptic_peak[2];
static DamageTracker damage_tracker;
static CombatFeedback combat_feedback;
static uint64_t next_combat;
static ContactFeedback contact_feedback;
static GuardContactFeedback guard_contact_feedback;
static ResultFeedback result_feedback;
static HealFeedback heal_feedback;
static Heartbeat heartbeat;
static int heartbeat_enabled=1;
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
static const char *sound_names[DS_SOUND_COUNT]={"none","UI","bow draw","bow release","Ultrahand","pickup","step","landing","climb","swim","glide","Recall","Fuse","Ascend","horse","jump","shield surf","roll","ice break","own wheels","own fan","own rocket","owned fire","owned electricity","owned ice","voice","burn","freeze","shock"};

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
    if(InterlockedCompareExchange(&world_live,0,0) && player.actor && actor_pause_flags(player.actor,read_guest,&pause) && !(pause&ACTOR_PAUSED) &&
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
    // Speech and dialogue never reach the haptic or speaker paths.
    if(kind==DS_SOUND_VOICE)return;
    int device=kind>=DS_SOUND_WHEEL && kind<=DS_SOUND_ROCKET;
    int status=kind==DS_SOUND_BURN || kind==DS_SOUND_FREEZE || kind==DS_SOUND_SHOCK;
    int requires_owner=status || kind==DS_SOUND_BOW_DRAW || kind==DS_SOUND_BOW_RELEASE || kind==DS_SOUND_STEP || kind==DS_SOUND_LAND ||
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
        if(device){if(ownership!=SOUND_OWNER_VEHICLE)ownership=0;}
        else if(status){if(ownership!=SOUND_OWNER_PLAYER)ownership=0;}
        else if(ownership!=SOUND_OWNER_PLAYER && ownership!=SOUND_OWNER_EQUIPMENT)ownership=0;
        if(status && (sound&DS_SOUND_FRESH) && InterlockedCompareExchange(&trace_audio,0,0))
            rt_log("dualsense status: %s voice %u owner %d node %08x",sound_names[kind],voice,ownership,node);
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
    float speaker_gain=limiter_gain(&speaker_limiter,peak,frames,48000.f,.72f,.1f);
    AcquireSRWLockExclusive(&sound_lock);
    if(sound_count+(unsigned)frames>1920){
        unsigned drop=sound_count>960?sound_count-960:0;
        sound_read=(sound_read+drop)%8192;sound_count-=drop;InterlockedAdd64(&discarded_frames,drop);
    }
    for(int i=0;i<frames;i++)sound_ring[(sound_read+sound_count+(unsigned)i)%8192]=
        (FeedbackFrame){sound_frame[i]*speaker_gain,event_frame[2*i],event_frame[2*i+1]};
    sound_count+=(unsigned)frames;
    ReleaseSRWLockExclusive(&sound_lock);
}

static void sound_render(float *pcm,float *haptics,int frames,float haptics_gain){
    AcquireSRWLockExclusive(&sound_lock);
    for(int i=0;i<frames;i++){
        FeedbackFrame sample={0};
        if(sound_count){sample=sound_ring[sound_read];sound_read=(sound_read+1)%8192;sound_count--;}
        pcm[4*i]=pcm[4*i+1]=sample.speaker;
        haptics[4*i+2]+=sample.left*haptics_gain;haptics[4*i+3]+=sample.right*haptics_gain;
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

static int link_mode(SDL_Gamepad *p) {
    if (!p || !SDL_GamepadConnected(p)) return DS_LINK_NONE;
    return ds_link_mode((int)SDL_GetGamepadVendor(p), SDL_GetGamepadProduct(p),
                        (int)SDL_GetGamepadConnectionState(p));
}
static int is_dualsense(SDL_Gamepad *p) { return link_mode(p) != DS_LINK_NONE; }

// HP lightbar through SDL's own LED path, independent of the controller's audio stream. Re-sent once a second:
// SDL rebuilds the pad's effects on enhanced-mode changes, and the neutral packet on focus loss clears the LEDs.
static void lightbar_update(SDL_Gamepad *p,uint64_t now){
    uint8_t rgb[3], base[3];
    if(!hp_light_frame(light_mode,0,life,maximum_life,light_static,now,base))return;
    if(!hp_light_frame(light_mode,light_pulse,life,maximum_life,light_static,now,rgb))return;
    int changed=!light_valid || memcmp(rgb,light_rgb,sizeof rgb);
    if(!changed && now<light_at+1000000000ull)return;
    // The low-health pulse changes every tick; HID writes are not free.
    if(changed && light_at && now<light_at+40000000ull)return;
    if(SDL_SetGamepadLED(p,rgb[0],rgb[1],rgb[2])){
        if(!light_valid || memcmp(base,light_base,sizeof base)){
            rt_log("dualsense lightbar: HP %d/%d -> RGB %u,%u,%u",life,maximum_life,base[0],base[1],base[2]);
            memcpy(light_base,base,sizeof base);
        }
        memcpy(light_rgb,rgb,sizeof rgb);light_at=now;light_valid=1;
    }
}
static float haptic_average(int source){
    return haptic_rms_count?(float)(haptic_rms_sum[source]/(double)haptic_rms_count):0;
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

static int bt_hid_write(void *user, const uint8_t *data, size_t len) {
    SDL_hid_device *dev = (SDL_hid_device *)user;
    // Windows hidapi pads short reports to the largest output report length (547
    // for Bluetooth DualSense) and returns that padded write length on success.
    int written = SDL_hid_write(dev, data, len);
    return written >= (int)len ? 0 : -1;
}

static void close_bluetooth_output(int flush_silence) {
    if (bt_hid) {
        ds_bt_stream_stop(&bt_stream, flush_silence);
        SDL_hid_close(bt_hid);
        bt_hid = NULL;
    }
    memset(&bt_stream, 0, sizeof bt_stream);
    bt_render_at = 0;
}

// Opens a second shared handle to the pad's HID path; SDL's own handle keeps reading input.
static int open_bluetooth_output(SDL_Gamepad *p, uint64_t now) {
    const char *path = SDL_GetGamepadPath(p);
    if (!path || !*path) {
        bt_next_open = now + 500000000ull;
        if (now >= bt_open_warn_at) {
            bt_open_warn_at = now + 10000000000ull;
            rt_log("dualsense Bluetooth audio: SDL_GetGamepadPath returned no HID path (%s)", SDL_GetError());
        }
        return 0;
    }
    SDL_hid_device *dev = SDL_hid_open_path(path);
    if (!dev) {
        bt_next_open = now + 500000000ull;
        if (now >= bt_open_warn_at) {
            bt_open_warn_at = now + 10000000000ull;
            rt_log("dualsense Bluetooth audio: cannot open HID path %s (%s); retrying", path, SDL_GetError());
        }
        return 0;
    }
    if (ds_bt_stream_start(&bt_stream, bt_hid_write, dev, 1) != 0) {
        SDL_hid_close(dev);
        memset(&bt_stream, 0, sizeof bt_stream);
        bt_next_open = now + 500000000ull;
        if (now >= bt_open_warn_at) {
            bt_open_warn_at = now + 10000000000ull;
            rt_log("dualsense Bluetooth audio: HID report write failed while priming; retrying");
        }
        return 0;
    }
    bt_hid = dev;
    bt_render_at = now;
    if (bt_stream.audio_mode) {
        rt_log("dualsense native: Bluetooth audio stream ready (0x36: 3 kHz stereo haptics + 200-byte Opus speaker at 160 kbps, 512 frames/block); full parity with USB");
    } else {
        rt_log("dualsense native: Opus encoder unavailable (error %d); Bluetooth falls back to 0x32 haptics-only reports: HD/event haptics and rumble work, speaker audio off",
               bt_stream.opus_error);
    }
    return 1;
}

static void release_output(void) {
    InterlockedExchange(&sound_live,0);
    InterlockedExchange(&world_live,0);
    if (owner && SDL_GamepadConnected(owner)) {
        // Triggers back to neutral; the lightbar is SDL's own and is left alone.
        Uint8 e[47] = {0}; e[0] = 0xac; e[7]=0x30;e[10] = e[21] = 5;
        SDL_SendGamepadEffect(owner,e,sizeof e);
        SDL_RumbleGamepad(owner,0,0,0);
    }
    close_bluetooth_output(1);
    if (audio) SDL_ClearAudioStream(audio);
    AcquireSRWLockExclusive(&sound_lock);sound_count=0;sound_read=0;ReleaseSRWLockExclusive(&sound_lock);
    hd_quiet(&synth); effect_valid = 0; previous_active = 0;
    memset(&bow_feedback,0,sizeof bow_feedback);InterlockedExchange64(&shot_event,0);
    damage_at=0;damage_tracker.live=0;haptic_mix_reset(&haptic_mix);
    for(int i=0;i<HAPTIC_SOURCE_COUNT;i++)haptic_rms_sum[i]=0;
    haptic_rms_count=0;
    memset(&combat_feedback,0,sizeof combat_feedback);next_combat=0;
    memset(&contact_feedback,0,sizeof contact_feedback);next_contact=0;
    memset(&guard_contact_feedback,0,sizeof guard_contact_feedback);
    memset(&result_feedback,0,sizeof result_feedback);
    memset(&heal_feedback,0,sizeof heal_feedback);
    memset(&heartbeat,0,sizeof heartbeat);
    memset(&glide_feedback,0,sizeof glide_feedback);next_glide_note=0;
    glide_age_max=glide_samples=glide_stale=glide_pcm_frames=0;
    memset(glide_raw_energy,0,sizeof glide_raw_energy);memset(glide_output_energy,0,sizeof glide_output_energy);
    glide_limiter_min=background_gain=1;
    memset(&vehicle_feedback,0,sizeof vehicle_feedback);next_vehicle=next_vehicle_note=0;
    touch_clear();native_active=0;light_valid=0;
}

// Renders one shared 4-channel block (speaker on ch 0/1, haptic actuators on ch 2/3) for
// both transports: USB pushes it to the SDL audio stream, Bluetooth packs reports 0x36/0x32.
static void render_output_block(float *pcm, int frames, uint64_t now, uint64_t render_at, int world,
                                float strength, float curve, int rumble_on, int bow, int charge_valid,
                                float charge, int game_has_input) {
    memset(pcm, 0, sizeof(float) * 4 * (size_t)frames);
    for (int s = 0; s < HAPTIC_SOURCE_COUNT; s++) memset(haptic_source[s], 0, sizeof(float) * 4 * (size_t)frames);
    hd_render(&synth, haptic_source[HAPTIC_SOURCE_HD], frames, render_at, rumble_on ? strength : 0, curve);
    bow_feedback_render(&bow_feedback, haptic_source[HAPTIC_SOURCE_BOW], frames, render_at,
                        rumble_on && bow_resists(bow, game_has_input, 1) && charge_valid, charge,
                        rumble_on ? (uint64_t)InterlockedCompareExchange64(&shot_event, 0, 0) : 0);
    if (rumble_on && world) damage_render(haptic_source[HAPTIC_SOURCE_DAMAGE], frames, render_at, damage_at, damage_severity);
    if (rumble_on && world) combat_feedback_render(&combat_feedback, haptic_source[HAPTIC_SOURCE_COMBAT], frames, render_at);
    if (rumble_on && world) contact_feedback_render(&contact_feedback, haptic_source[HAPTIC_SOURCE_CONTACT], frames, render_at);
    if (rumble_on && world) guard_contact_render(&guard_contact_feedback, haptic_source[HAPTIC_SOURCE_GUARD], frames, render_at);
    if (rumble_on && world) result_feedback_render(&result_feedback, haptic_source[HAPTIC_SOURCE_RESULT], frames, render_at);
    if (rumble_on && world) glide_feedback_render(&glide_feedback, haptic_source[HAPTIC_SOURCE_GLIDE], frames, render_at);
    if (rumble_on && world) vehicle_feedback_render(&vehicle_feedback, haptic_source[HAPTIC_SOURCE_VEHICLE], frames, render_at);
    if (rumble_on) heal_feedback_render(&heal_feedback, haptic_source[HAPTIC_SOURCE_HEAL], frames, render_at);
    if (rumble_on) heartbeat_render(&heartbeat, haptic_source[HAPTIC_SOURCE_HEART], frames, render_at);
    sound_render(pcm, haptic_source[HAPTIC_SOURCE_EVENT], frames, rumble_on ? strength / 2.6f : 0);
    int foreground_event = (damage_at && now >= damage_at && now - damage_at < 260000000ull) ||
        (guard_contact_feedback.result == 2 && guard_contact_feedback.impact_at && now >= guard_contact_feedback.impact_at &&
         now - guard_contact_feedback.impact_at < 160000000ull);
    for (int i = 0; i < frames; i++) {
        float target = foreground_event ? .4f : 1, step = .6f / (48000.f * (foreground_event ? .005f : .1f));
        background_gain = background_gain > target ? fmaxf(target, background_gain - step) : fminf(target, background_gain + step);
        for (int side = 0; side < 2; side++) {
            float value = 0;
            for (int s = 0; s < HAPTIC_SOURCE_COUNT; s++) {
                float duck = (s == HAPTIC_SOURCE_GLIDE || s == HAPTIC_SOURCE_VEHICLE) ? background_gain : 1;
                value += haptic_source[s][4 * i + 2 + side] * haptic_group[haptic_group_of[s]] * duck;
            }
            pcm[4 * i + 2 + side] += value;
        }
    }
    haptic_mix_process(&haptic_mix, pcm, frames);
    for (int s = 0; s < HAPTIC_SOURCE_COUNT; s++) {
        double energy = 0;
        for (int i = 0; i < frames; i++) for (int side = 0; side < 2; side++) {
            float value = haptic_source[s][4 * i + 2 + side] * haptic_group[haptic_group_of[s]];
            energy += value * value;
        }
        haptic_rms_sum[s] += sqrt(energy / ((double)frames * 2));
        haptic_rms_count++;
    }
    for (int i = 0; i < frames; i++) for (int side = 0; side < 2; side++)
        haptic_peak[side] = fmaxf(haptic_peak[side], fabsf(pcm[4 * i + 2 + side]));
    if (glide_feedback.active) {
        float band_min = fminf(fminf(haptic_mix.limiter[0][0].gain, haptic_mix.limiter[0][1].gain),
                               fminf(haptic_mix.limiter[1][0].gain, haptic_mix.limiter[1][1].gain));
        for (int i = 0; i < frames; i++) for (int side = 0; side < 2; side++) {
            double value = haptic_source[HAPTIC_SOURCE_GLIDE][4 * i + 2 + side] * haptic_group[HAPTIC_GROUP_BACKGROUND] * background_gain;
            glide_raw_energy[side] += value * value;
            glide_output_energy[side] += value * value;
        }
        glide_pcm_frames += (uint64_t)frames;
        glide_limiter_min = fminf(glide_limiter_min, band_min);
    }
}

void ds_native_tick(SDL_Gamepad *p, int game_has_input) {
    const char *choice = cfg_get("TOTK_DUALSENSE_NATIVE");
    if (choice && !strcmp(choice,"0")) {ds_native_detach(p);return;}
    AcquireSRWLockExclusive(&output_lock);
    int mode = link_mode(p);
    if (shutdown_started || mode == DS_LINK_NONE) { ReleaseSRWLockExclusive(&output_lock); return; }
    if (!registered_exit) {
        atexit(ds_native_shutdown); registered_exit = 1;
        rt_log("dualsense native 3.3: doubled continuous glider, measured motion texture, foreground priority; steps 0.50, wind minimal");
        rt_log("dualsense touch: %d pad(s), %d simultaneous fingers",SDL_GetNumGamepadTouchpads(p),SDL_GetNumGamepadTouchpadFingers(p,0));
    }
    uint64_t now = kern_now_ns();
    if (owner != p || attached_mode != mode) {
        if (audio) {
            release_output();
            SDL_DestroyAudioStream(audio);
            audio = NULL;
        } else if (owner) {
            release_output();
        }
        owner = p;
        attached_mode = mode;
        bt_warned = 0;
        next_open = 0;
        bt_next_open = 0;
        effect_valid = 0;
        light_valid = 0;
        if (mode == DS_LINK_BLUETOOTH) {
            rt_log("dualsense native: Bluetooth link; HID audio sync (3 kHz haptics + Opus speaker), adaptive triggers, HP lightbar, touchpad map gestures");
            if (!SDL_GetHintBoolean(SDL_HINT_JOYSTICK_ENHANCED_REPORTS, true))
                rt_log("dualsense native: SDL_JOYSTICK_ENHANCED_REPORTS is off; SDL cannot provide Bluetooth rumble/effects/lightbar/touchpad");
        }
    }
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
    if(!light_set){
        const char *mode=cfg_get("TOTK_DUALSENSE_LIGHTBAR");
        light_mode=mode && !strcmp(mode,"off")?HP_LIGHT_OFF:mode && !strcmp(mode,"static")?HP_LIGHT_STATIC:HP_LIGHT_HP;
        const char *color=cfg_get("TOTK_DUALSENSE_LIGHTBAR_COLOR");int channels[3]={0,0,255};
        if(color)sscanf(color,"%d,%d,%d",&channels[0],&channels[1],&channels[2]);
        for(int i=0;i<3;i++)light_static[i]=(uint8_t)(channels[i]<0?0:channels[i]>255?255:channels[i]);
        const char *pulse=cfg_get("TOTK_DUALSENSE_LOW_HP_PULSE");
        light_pulse=!pulse || atoi(pulse);
        light_set=1;
    }
    if(!haptics_set){
        const char *keys[HAPTIC_GROUP_COUNT]={"TOTK_DUALSENSE_HAPTIC_HD","TOTK_DUALSENSE_HAPTIC_EVENTS",
                                             "TOTK_DUALSENSE_HAPTIC_COMBAT","TOTK_DUALSENSE_HAPTIC_BACKGROUND"};
        for(int i=0;i<HAPTIC_GROUP_COUNT;i++){
            const char *value=cfg_get(keys[i]);float v=value?atof(value):1;
            haptic_group[i]=v<0?0:v>2?2:v;
        }
        const char *beat=cfg_get("TOTK_DUALSENSE_HEARTBEAT");
        heartbeat_enabled=!beat || atoi(beat);
        haptics_set=1;
    }
    if (ds_link_uses_sdl_stream(mode) && !audio && now >= next_open) { open_audio(p); next_open = now + 3000000000ull; }
    DWORD foreground = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
    int bow = bow_state_totk143(MOD_MAIN_BASE,0x3add238,ACTOR_NAME,read_guest,&player);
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
        // Active only: a meal eaten in the paused menu plays its recovery when the menu closes.
        if(valid && active && heal_feedback_update(&heal_feedback,current,maximum,now))
            rt_log("dualsense native: confirmed Player heal %d -> %d%s",life,current,heal_feedback.container?" (heart container)":"");
        if(valid && world && heartbeat_enabled)heartbeat_update(&heartbeat,current,maximum,now);
        else heartbeat_update(&heartbeat,-1,0,now);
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
    // The health lightbar stays readable in menus and cutscenes; haptics and triggers stop below.
    lightbar_update(p,now);
    if (!active) {
        if (previous_active) release_output();
        ReleaseSRWLockExclusive(&output_lock); return;
    }
    previous_active = 1;
    if (mode == DS_LINK_BLUETOOTH && !bt_hid && now >= bt_next_open) open_bluetooth_output(p, now);
    InterlockedExchange(&sound_live, audio != NULL || bt_hid != NULL);
    if(bow==BOW_PAUSED)InterlockedExchange64(&shot_event,0);
    AcquireSRWLockShared(&source_lock);
    int game_permitted=allowed;
    for (int side=0; side<2; ++side) {
        if (allowed && source_at[side]) hd_set(&synth,side,&source[side],source_at[side]);
        else { HdValue silent={0,160,0,320}; hd_set(&synth,side,&silent,now); }
    }
    if (now >= next_stats) {
        rt_log("dualsense native: original HD values L=%llu (%llu nonzero, %.1f..%.1f Hz), R=%llu (%llu nonzero, %.1f..%.1f Hz); stream frames=%llu; Bluetooth skipped %llu blocks, %llu write errors, %llu blocks sent",
               (unsigned long long)source_count[0],(unsigned long long)nonzero_count[0],min_hz[0],max_hz[0],
               (unsigned long long)source_count[1],(unsigned long long)nonzero_count[1],min_hz[1],max_hz[1],(unsigned long long)audio_frames,
               (unsigned long long)bt_skipped_blocks,(unsigned long long)bt_write_errors,(unsigned long long)bt_reports_sent);
        rt_log("dualsense audio levels: speaker peak %.4f, haptics L %.4f R %.4f; %llu nonzero speaker frames",speaker_peak,haptic_peak[0],haptic_peak[1],(unsigned long long)speaker_frames);
        rt_log("dualsense events: steps %ld land %ld climb %ld swim %ld glide %ld; abilities %ld/%ld/%ld/%ld; UI %ld pickup %ld; trimmed late audio %llu frames",
               audio_events[DS_SOUND_STEP],audio_events[DS_SOUND_LAND],audio_events[DS_SOUND_CLIMB],audio_events[DS_SOUND_SWIM],audio_events[DS_SOUND_GLIDE],
               audio_events[DS_SOUND_ULTRAHAND],audio_events[DS_SOUND_RECALL],audio_events[DS_SOUND_FUSE],audio_events[DS_SOUND_ASCEND],
               audio_events[DS_SOUND_UI],audio_events[DS_SOUND_PICKUP],(unsigned long long)InterlockedCompareExchange64(&discarded_frames,0,0));
        rt_log("dualsense haptics: hd %.3f bow %.3f damage %.3f combat %.3f contact %.3f guard %.3f result %.3f glide %.3f vehicle %.3f heal %.3f heart %.3f event %.3f; bands min %.3f mean %.3f",
               haptic_average(HAPTIC_SOURCE_HD),haptic_average(HAPTIC_SOURCE_BOW),haptic_average(HAPTIC_SOURCE_DAMAGE),
               haptic_average(HAPTIC_SOURCE_COMBAT),haptic_average(HAPTIC_SOURCE_CONTACT),haptic_average(HAPTIC_SOURCE_GUARD),
               haptic_average(HAPTIC_SOURCE_RESULT),haptic_average(HAPTIC_SOURCE_GLIDE),haptic_average(HAPTIC_SOURCE_VEHICLE),
               haptic_average(HAPTIC_SOURCE_HEAL),haptic_average(HAPTIC_SOURCE_HEART),haptic_average(HAPTIC_SOURCE_EVENT),haptic_mix.min_gain,
               haptic_mix.gain_count?(float)(haptic_mix.gain_sum/(double)haptic_mix.gain_count):1);
        for(int i=0;i<HAPTIC_SOURCE_COUNT;i++)haptic_rms_sum[i]=0;
        haptic_rms_count=0;haptic_mix.min_gain=1;haptic_mix.gain_sum=0;haptic_mix.gain_count=0;
        next_stats = now + 10000000000ull;
    }
    ReleaseSRWLockShared(&source_lock);
    // Adaptive triggers and speaker routing go to the pad even when its audio stream is closed.
    // Hardware speaker volume accepts roughly 61..100. User volume is applied to PCM instead.
    {
        int guard=world && combat_feedback.live && combat_feedback.guard;
        DsEffectInput input={
            .bow_active=bow_resists(bow,game_has_input,1) && charge_valid,
            .bow_charge=charge,
            .guard=guard,
            .parry=combat_feedback.parry,
            .guard_contact=guard?guard_contact_trigger(&guard_contact_feedback,now):0,
            .shield_release=result_shield_release(&result_feedback,now),
        };
        DsEffect effect;ds_effect_build(&effect,&input);
        // Re-sent once a second as well: SDL rebuilds the pad's effects on enhanced-mode changes.
        if (!effect_valid || memcmp(effect.data,last_effect,sizeof effect.data) || now>=effect_at+1000000000ull) {
            if (SDL_SendGamepadEffect(p,effect.data,sizeof effect.data)) {
                memcpy(last_effect,effect.data,sizeof effect.data);effect_valid=1;effect_packets++;effect_at=now;
            } else if (mode == DS_LINK_BLUETOOTH && !bt_warned) {
                bt_warned=1;
                rt_log("dualsense native: SDL rejected the Bluetooth effect report: %s",SDL_GetError());
            }
        }
    }
    float strength=(float)cfg_double("TOTK_RUMBLE_STRENGTH")/100;
    float curve=(float)cfg_double("TOTK_RUMBLE_CURVE");
    const char *rumble=cfg_get("TOTK_RUMBLE");
    int rumble_on=game_permitted && strength>0 && (!rumble || strcmp(rumble,"0"));
    if (audio) {
        int queued=SDL_GetAudioStreamQueued(audio);
        if (queued<0 || queued>48000*16/5) {
            release_output(); SDL_DestroyAudioStream(audio); audio=NULL;
        } else {
            int frames=480-queued/16;
            if (frames>0) {
                float pcm[480*4];
                uint64_t render_at=now+(uint64_t)queued*1000000000ull/(48000*16);
                render_output_block(pcm,frames,now,render_at,world,strength,curve,rumble_on,bow,charge_valid,charge,game_has_input);
                if (SDL_PutAudioStreamData(audio,pcm,frames*16)) audio_frames+=(uint64_t)frames;
            }
        }
    } else if (bt_hid) {
        // Bluetooth has no SDL audio endpoint: pace 512-frame (10.667 ms) blocks off the game tick.
        if (now > bt_render_at + BT_LAG_RESET_NS) {
            bt_skipped_blocks += (now - bt_render_at) / BT_BLOCK_NS;
            bt_render_at = now;
        }
        int blocks = 0;
        while (now >= bt_render_at && blocks < BT_MAX_BLOCKS_PER_TICK) {
            float pcm[DS_BT_BLOCK_FRAMES * 4];
            render_output_block(pcm, DS_BT_BLOCK_FRAMES, now, bt_render_at, world, strength, curve, rumble_on,
                                bow, charge_valid, charge, game_has_input);
            if (ds_bt_stream_send(&bt_stream, pcm, DS_BT_BLOCK_FRAMES) != 0) {
                bt_write_errors++;
                if (now >= bt_write_warn_at) {
                    bt_write_warn_at = now + 5000000000ull;
                    rt_log("dualsense Bluetooth audio: HID report write failed; closing and reopening the HID path");
                }
                close_bluetooth_output(0);
                bt_next_open = now + 500000000ull;
                break;
            }
            audio_frames += DS_BT_BLOCK_FRAMES;
            bt_reports_sent++;
            bt_render_at += BT_BLOCK_NS;
            blocks++;
        }
    }
    ReleaseSRWLockExclusive(&output_lock);
}

int ds_native_owns(SDL_Gamepad *p) {
    AcquireSRWLockShared(&output_lock);
    int owns = (audio || bt_hid) && owner == p && !shutdown_started;
    ReleaseSRWLockShared(&output_lock);
    return owns;
}

void ds_native_detach(SDL_Gamepad *p) {
    AcquireSRWLockExclusive(&output_lock);
    if (p == owner) {
        release_output();
        if (audio) SDL_DestroyAudioStream(audio);
        audio=NULL; owner=NULL; attached_mode=-1; bt_warned=0; next_open=0;
        if (audio_ref) SDL_QuitSubSystem(SDL_INIT_AUDIO);
        audio_ref=0;
    }
    ReleaseSRWLockExclusive(&output_lock);
}

void ds_native_shutdown(void) {
    AcquireSRWLockExclusive(&output_lock);
    if(shutdown_started){ReleaseSRWLockExclusive(&output_lock);return;}
    shutdown_started=1;
    if(owner)rt_log("dualsense native: exit: %llu accepted effect reports, %llu audio stream frames, %llu nonzero original speaker frames; Bluetooth %llu blocks, %llu write errors, %llu skipped",
                   (unsigned long long)effect_packets,(unsigned long long)audio_frames,(unsigned long long)speaker_frames,
                   (unsigned long long)bt_reports_sent,(unsigned long long)bt_write_errors,(unsigned long long)bt_skipped_blocks);
    release_output();
    if (audio) SDL_DestroyAudioStream(audio);
    audio=NULL; owner=NULL; attached_mode=-1;
    if (audio_ref) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    audio_ref=0;
    ReleaseSRWLockExclusive(&output_lock);
}
