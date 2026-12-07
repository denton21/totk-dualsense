#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"
#include "cfg.h"
#include "audio_probe.h"

typedef struct { uint64_t hash, size; unsigned rate,kind; char name[240]; } Identity;
typedef struct { uint64_t hash, played; int identity; } Seen;
static Identity *catalog;
static int catalog_count, enabled,tracing;
static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
static Seen seen[1024];
static unsigned char touched[1024];

static int order(const void *a,const void *b) {
    const Identity *x=a,*y=b;
    return x->hash<y->hash?-1:x->hash>y->hash;
}

// Character speech and dialogue-window sounds are catalogued only to be kept out of
// haptics and the speaker: no other layer may pick them up.
static int voice_identity(const char *name){
    return strstr(name,"Talk") || strstr(name,"Voice");
}
// The Player's own elemental state, from the game's burning, shock and frozen sounds.
static int element_identity(const char *name){
    if(strstr(name,"DAMAGE_FIRE") || strstr(name,"Fire_Vigorously"))return DS_SOUND_BURN;
    if(strstr(name,"Ice_Vigorously"))return DS_SOUND_FREEZE;
    if(strstr(name,"ElectricShock"))return DS_SOUND_SHOCK;
    return 0;
}

static BOOL CALLBACK initialize(PINIT_ONCE init,PVOID parameter,PVOID *context) {
    (void)init;(void)parameter;(void)context;
    const char *choice=cfg_get("TOTK_DUALSENSE_AUDIO_TRACE");
    tracing=choice && !strcmp(choice,"1");
    HMODULE module=NULL;
#ifdef DS_DROPIN
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                      (LPCWSTR)(uintptr_t)&initialize,&module);
#endif
    wchar_t path[MAX_PATH];GetModuleFileNameW(module,path,MAX_PATH);
    wchar_t *slash=wcsrchr(path,L'\\');if(!slash)return TRUE;
    wcscpy(slash+1,L"dualsense-sounds.tsv");
    FILE *f=_wfopen(path,L"rb");if(!f){rt_log("dualsense audio: identity catalog missing");return TRUE;}
    char header[80];
    if(!fgets(header,sizeof header,f)){
        fclose(f);return TRUE;
    }
    header[strcspn(header,"\r\n")]=0;
    if(strcmp(header,"# ZeldaDualSense catalog 5")){
        fclose(f);rt_log("dualsense audio: catalog schema does not match this native build; sample feedback disabled");return TRUE;
    }
    int capacity=256;
    catalog=malloc((size_t)capacity*sizeof *catalog);
    if (!catalog){fclose(f);return TRUE;}
    char line[512];
    while(fgets(line,sizeof line,f)){
        unsigned long long hash,size;unsigned rate,kind;char name[240];
        if(sscanf(line,"%llx\t%llu\t%u\t%u\t%239[^\r\n]",&hash,&size,&rate,&kind,name)!=5 || (kind&255)>=DS_SOUND_COUNT)continue;
        int element=kind?element_identity(name):0;
        if(element)kind=(kind&~255)|element;
        else if(kind && voice_identity(name))kind=(kind&~255)|DS_SOUND_VOICE;
        if(catalog_count==capacity){
            capacity*=2;Identity *next=realloc(catalog,(size_t)capacity*sizeof *catalog);
            if(!next)break;catalog=next;
        }
        catalog[catalog_count]=(Identity){hash,size,rate,kind,{0}};
        memcpy(catalog[catalog_count++].name,name,strlen(name)+1);
    }
    fclose(f);qsort(catalog,(size_t)catalog_count,sizeof *catalog,order);
    enabled=1;rt_log("dualsense audio: %d original BWAV identities loaded; selected original voices available before mixing",catalog_count);
    return TRUE;
}

void ds_audio_probe_reset(unsigned voice){if(voice<1024)memset(&seen[voice],0,sizeof seen[voice]);}
void ds_audio_probe_begin(void){memset(touched,0,sizeof touched);}
void ds_audio_probe_end(void){for(unsigned i=0;i<1024;i++)if(!touched[i])ds_audio_probe_reset(i);}

int ds_audio_probe(uint32_t voice,uint64_t address,uint64_t size,uint32_t sample_rate,uint64_t played,float volume,int is_new){
    InitOnceExecuteOnce(&once,initialize,NULL,NULL);
    if(voice<1024)touched[voice]=1;
    if(!enabled || voice>=1024 || !address || size<64)return 0;
    uint8_t bytes[512];SIZE_T got=0;
    size_t n=size<sizeof bytes?(size_t)size:sizeof bytes;
    if(!ReadProcessMemory(GetCurrentProcess(),(void *)(uintptr_t)address,bytes,n,&got)||got!=n)return 0;
    uint64_t hash=14695981039346656037ull;
    for(size_t i=0;i<n;i++)hash=(hash^bytes[i])*1099511628211ull;
    int new_sound=is_new || played<seen[voice].played;
    int changed=hash!=seen[voice].hash || new_sound;
    if(new_sound)seen[voice].identity=0;
    seen[voice].hash=hash;seen[voice].played=played;
    if(changed){
        int lo=0,hi=catalog_count;
        while(lo<hi){int mid=lo+(hi-lo)/2;if(catalog[mid].hash<hash)lo=mid+1;else hi=mid;}
        for(int i=lo;i<catalog_count && catalog[i].hash==hash;i++){
            if(catalog[i].rate!=sample_rate)continue;
            new_sound=new_sound || seen[voice].identity!=i+1;
            seen[voice].identity=i+1;
            if(tracing)rt_log("dualsense audio: voice %u source %s, wave bytes %llu/%llu, rate %u, volume %.4f",voice,catalog[i].name,
                             (unsigned long long)size,(unsigned long long)catalog[i].size,sample_rate,(double)volume);
            break;
        }
    }
    if(!seen[voice].identity)return 0;
    int kind=(int)catalog[seen[voice].identity-1].kind;
    return kind | (new_sound?DS_SOUND_FRESH:0);
}
