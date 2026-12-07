#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <math.h>
#include "host.h"
#include "cfg.h"
#include "native_dualsense.h"
#include "host_profile.h"
#include "MinHook.h"

static uintptr_t base;
static volatile LONG initialized,active;
static SRWLOCK pad_lock=SRWLOCK_INIT;
static SDL_Gamepad **host_pad;
static volatile int32_t *host_block,*host_menu;
static int *host_permit;
static wchar_t ini[MAX_PATH],log_path[MAX_PATH];
static char strength[32],curve[32],speaker[32],trace[8],lightbar[16],lightbar_color[24],low_hp_pulse[8];
static char haptic_hd[8],haptic_events[8],haptic_combat[8],haptic_background[8],haptic_heartbeat[8];
static int audio_mixer_enabled=1;
unsigned rt_trace;
extern void ds_bind_host(uintptr_t base);

static void log_message(const char *text){
    FILE *f=_wfopen(log_path,L"a");if(f){fprintf(f,"%s\n",text);fclose(f);}
    OutputDebugStringA(text);
}

// The private configuration applies to DLL consumers only. The host's configuration stays unchanged.
const char *cfg_get(const char *name){
    const char *env=getenv(name);if(env)return env;
    if(!strcmp(name,"TOTK_DUALSENSE_NATIVE"))return "1";
    if(!strcmp(name,"TOTK_DUALSENSE_AUDIO_TRACE"))return trace;
    if(!strcmp(name,"TOTK_DUALSENSE_SPEAKER"))return speaker;
    if(!strcmp(name,"TOTK_DUALSENSE_LIGHTBAR"))return lightbar;
    if(!strcmp(name,"TOTK_DUALSENSE_LIGHTBAR_COLOR"))return lightbar_color;
    if(!strcmp(name,"TOTK_DUALSENSE_LOW_HP_PULSE"))return low_hp_pulse;
    if(!strcmp(name,"TOTK_DUALSENSE_HAPTIC_HD"))return haptic_hd;
    if(!strcmp(name,"TOTK_DUALSENSE_HAPTIC_EVENTS"))return haptic_events;
    if(!strcmp(name,"TOTK_DUALSENSE_HAPTIC_COMBAT"))return haptic_combat;
    if(!strcmp(name,"TOTK_DUALSENSE_HAPTIC_BACKGROUND"))return haptic_background;
    if(!strcmp(name,"TOTK_DUALSENSE_HEARTBEAT"))return haptic_heartbeat;
    typedef const char *(*Fn)(const char *);return ((Fn)(base+RVA_cfg_get))(name);
}
double cfg_double(const char *name){
    if(!strcmp(name,"TOTK_RUMBLE_STRENGTH"))return atof(strength);
    if(!strcmp(name,"TOTK_RUMBLE_CURVE"))return atof(curve);
    typedef double (*Fn)(const char *);return ((Fn)(base+RVA_cfg_double))(name);
}

typedef void (*Poll)(uint64_t *,int32_t *,int32_t *,int32_t *,int32_t *);
static Poll original_poll;
static int (*original_rumble)(uint16_t,uint16_t,uint32_t);
static void (*original_play)(int,const HdValue *);
static void (*original_permit)(Cpu *);
static void (*original_render)(void *,double);
static void (*original_exit)(int);
static void (*original_charge)(Cpu *),(*original_map)(Cpu *),(*original_notice)(Cpu *);
static void (*original_glide_enter)(Cpu *),(*original_glide_tick)(Cpu *),(*original_glide_exit)(Cpu *);
static void (*original_update)(void),(*original_close)(SDL_Gamepad *);

static void update(void){
    original_update();if(!active)return;
    AcquireSRWLockExclusive(&pad_lock);ds_native_tick(*host_pad,!*host_block && !*host_menu);ReleaseSRWLockExclusive(&pad_lock);
}
static void close_pad(SDL_Gamepad *pad){
    AcquireSRWLockExclusive(&pad_lock);if(active)ds_native_detach(pad);original_close(pad);ReleaseSRWLockExclusive(&pad_lock);
}
static void poll(uint64_t *buttons,int32_t *lx,int32_t *ly,int32_t *rx,int32_t *ry){
    original_poll(buttons,lx,ly,rx,ry);if(!active)return;
    AcquireSRWLockExclusive(&pad_lock);
    int32_t right[2]={*rx,*ry};ds_native_map_input(*host_pad,buttons,right);*rx=right[0];*ry=right[1];
    ReleaseSRWLockExclusive(&pad_lock);
}
static int rumble(uint16_t low,uint16_t high,uint32_t ms){
    int owns=0;
    if(active){AcquireSRWLockExclusive(&pad_lock);owns=ds_native_owns(*host_pad);ReleaseSRWLockExclusive(&pad_lock);}
    return owns?1:original_rumble(low,high,ms);
}
static void play(int side,const HdValue *value){
    if(active && value && side>=0){
        HdValue v=*value;
        if(!isfinite(v.amplitude_low)||!isfinite(v.frequency_low)||!isfinite(v.amplitude_high)||!isfinite(v.frequency_high))v=(HdValue){0,160,0,320};
        ds_native_vibration(side,&v,*host_permit);
    }
    original_play(side,value);
}
static void permit(Cpu *cpu){original_permit(cpu);if(active)ds_native_permit(*host_permit);}
extern void audio_mixer_render(void *,double);
static void render(void *renderer,double seconds){if(active&&audio_mixer_enabled)audio_mixer_render(renderer,seconds);else original_render(renderer,seconds);}
static void exit_game(int code){if(active)ds_native_shutdown();original_exit(code);}
static void charge(Cpu *cpu){uint64_t object=cpu->x[0];original_charge(cpu);if(active)ds_native_charge_updated(object);}
static void map(Cpu *cpu){if(active)ds_native_map_observed(cpu->x[0]);original_map(cpu);}
static void notice(Cpu *cpu){
    uint64_t object=cpu->x[0];int kind=(int)cpu->x[1],index=-1;SIZE_T got=0;
    if(active && object>=0x10000 && object<(1ull<<39))ReadProcessMemory(GetCurrentProcess(),(void *)(uintptr_t)(object+4),&index,4,&got);
    if(got!=4)index=-1;
    original_notice(cpu);if(active)ds_native_notice_observed(object,kind,index,cpu->x[0]==1);
}
static void glide_enter(Cpu *cpu){uint64_t object=cpu->x[0];original_glide_enter(cpu);if(active)ds_native_glide_observed(object,1);}
static void glide_tick(Cpu *cpu){uint64_t object=cpu->x[0];original_glide_tick(cpu);if(active)ds_native_glide_observed(object,2);}
static void glide_exit(Cpu *cpu){uint64_t object=cpu->x[0];original_glide_exit(cpu);if(active)ds_native_glide_observed(object,3);}

typedef struct {const char *name;void **slot;void *replacement,*original;} Import;
static Import imports[]={
    {"SDL_UpdateGamepads",NULL,(void *)update,NULL},
    {"SDL_CloseGamepad",NULL,(void *)close_pad,NULL}
};
static int find_imports(void){
    IMAGE_DOS_HEADER *dos=(void *)base;IMAGE_NT_HEADERS64 *nt=(void *)(base+dos->e_lfanew);
    DWORD rva=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if(!rva)return 0;
    IMAGE_IMPORT_DESCRIPTOR *desc=(void *)(base+rva);
    for(;desc->Name;desc++){
        if(_stricmp((char *)(base+desc->Name),"SDL3.dll"))continue;
        if(!desc->OriginalFirstThunk)return 0;
        IMAGE_THUNK_DATA64 *names=(void *)(base+desc->OriginalFirstThunk),*slots=(void *)(base+desc->FirstThunk);
        for(;names->u1.AddressOfData;names++,slots++){
            if(IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal))continue;
            IMAGE_IMPORT_BY_NAME *name=(void *)(base+names->u1.AddressOfData);
            for(unsigned i=0;i<sizeof imports/sizeof imports[0];i++)if(!strcmp((char *)name->Name,imports[i].name)){
                imports[i].slot=(void **)&slots->u1.Function;imports[i].original=*imports[i].slot;
            }
        }
    }
    for(unsigned i=0;i<sizeof imports/sizeof imports[0];i++)if(!imports[i].slot)return 0;
    original_update=(void *)imports[0].original;original_close=(void *)imports[1].original;return 1;
}
static int swap_import(Import *import,int enable){
    DWORD old;
    if(!VirtualProtect(import->slot,sizeof(void *),PAGE_READWRITE,&old))return 0;
    InterlockedExchangePointer(import->slot,enable?import->replacement:import->original);
    DWORD ignored;VirtualProtect(import->slot,sizeof(void *),old,&ignored);return 1;
}

__declspec(dllexport) void ZeldaDualSense_Initialize(void){
    if(InterlockedExchange(&initialized,1))return;
    HMODULE self=NULL;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)(uintptr_t)&ZeldaDualSense_Initialize,&self);
    DWORD n=GetModuleFileNameW(self,ini,MAX_PATH);if(!n||n>=MAX_PATH)return;
    wchar_t *slash=wcsrchr(ini,L'\\');if(!slash || slash-ini+24>=MAX_PATH)return;
    wcscpy(slash+1,L"ZeldaDualSense.log");wcscpy(log_path,ini);
    FILE *f=_wfopen(log_path,L"w");if(f){fputs("Zelda DualSense " MOD_VERSION " standalone loader\n",f);fclose(f);}
    wcscpy(slash+1,L"ZeldaDualSense.ini");
    if(!GetPrivateProfileIntW(L"Mod",L"Enabled",1,ini)){log_message("Disabled in ZeldaDualSense.ini. No hooks installed.");return;}
    wchar_t executable[MAX_PATH];DWORD length=GetModuleFileNameW(NULL,executable,MAX_PATH);
    if(!length || length>=MAX_PATH){log_message("Cannot read executable path. No hooks installed.");return;}
    char reason[256];
    if(!ds_compat_resolve(executable,(uintptr_t)GetModuleHandleW(NULL),reason,sizeof reason)){log_message(reason);return;}
    log_message(reason);
    base=(uintptr_t)GetModuleHandleW(NULL);ds_bind_host(base);
    // GetPrivateProfileStringW avoids depending on the user's ANSI code page for the mod path.
    wchar_t value[32];
#define READ(section,key,def,target) GetPrivateProfileStringW(L##section,L##key,L##def,value,32,ini);WideCharToMultiByte(CP_UTF8,0,value,-1,target,sizeof target,NULL,NULL)
    READ("Feedback","Strength","260",strength);READ("Feedback","Curve","0.45",curve);
    READ("Feedback","SpeakerVolume","100",speaker);READ("Mod","Trace","0",trace);
    READ("Lightbar","Mode","hp",lightbar);READ("Lightbar","Color","0,0,255",lightbar_color);
    READ("Lightbar","LowHealthPulse","1",low_hp_pulse);
    READ("Haptics","Hd","1",haptic_hd);READ("Haptics","Events","1",haptic_events);
    READ("Haptics","Combat","1",haptic_combat);READ("Haptics","Background","1",haptic_background);
    READ("Haptics","Heartbeat","1",haptic_heartbeat);
#undef READ
    // Diagnostic A/B switch: 0 leaves the runtime's own audio mixer in place. Triggers, HD rumble,
    // lightbar and map gestures keep working; only speaker/haptic voice capture stops.
    audio_mixer_enabled=GetPrivateProfileIntW(L"Mod",L"AudioMixer",1,ini);
    host_pad=(void *)(base+RVA_pad);host_block=(void *)(base+RVA_g_block);host_menu=(void *)(base+RVA_g_menu);host_permit=(void *)(base+RVA_vib_allowed);
    if(!find_imports()){log_message("SDL imports differ from the supported build. No hooks installed.");return;}
    if(MH_Initialize()!=MH_OK){log_message("MinHook initialization failed. No hooks installed.");return;}
    struct {uintptr_t rva;void *replacement;void **original;} hooks[]={
#define HOOK(name,replacement,original) {RVA_##name,(void *)replacement,(void **)&original}
        HOOK(poll_merged,poll,original_poll),HOOK(input_rumble,rumble,original_rumble),HOOK(play,play,original_play),
        HOOK(ov_vib_permit,permit,original_permit),
        HOOK(audio_mixer_render,render,original_render),
        HOOK(plat_exit,exit_game,original_exit),
        HOOK(f_7001b7b808,charge,original_charge),HOOK(f_7002154790,map,original_map),HOOK(f_70020c7e10,notice,original_notice),
        HOOK(f_70023f96e0,glide_enter,original_glide_enter),HOOK(f_70023f9984,glide_tick,original_glide_tick),HOOK(f_70023fa4e0,glide_exit,original_glide_exit)
#undef HOOK
    };
    int patched=0;
    for(unsigned i=0;i<sizeof hooks/sizeof hooks[0];i++){
        MH_STATUS result=MH_CreateHook((void *)(base+hooks[i].rva),hooks[i].replacement,hooks[i].original);
        if(result!=MH_OK){char message[160];snprintf(message,sizeof message,"Hook %u at RVA %llx failed: %s. Mod disabled.",i,(unsigned long long)hooks[i].rva,MH_StatusToString(result));log_message(message);goto rollback;}
    }
    for(;patched<(int)(sizeof imports/sizeof imports[0]);patched++)if(!swap_import(&imports[patched],1))goto rollback;
    if(MH_EnableHook(MH_ALL_HOOKS)!=MH_OK)goto rollback;
    InterlockedExchange(&active,1);
    log_message("ACTIVE: symbols and ABI verified; 12 game hooks + 2 SDL import hooks. No executable or SDL file replaced.");
    return;
rollback:
    while(patched>0)swap_import(&imports[--patched],0);
    MH_Uninitialize();log_message("Hook setup rolled back. Game continues without DualSense integration.");
}
