#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include "audio_probe.h"
const char *cfg_get(const char *name){(void)name;return NULL;}
void rt_log(const char *format,...){(void)format;}
int main(int argc,char **argv){
    wchar_t path[MAX_PATH];GetModuleFileNameW(NULL,path,MAX_PATH);
    wchar_t *slash=wcsrchr(path,L'\\');assert(slash);wcscpy(slash+1,L"dualsense-sounds.tsv");
    uint8_t known[512],unknown[512],talk[512],fire[512];
    for(int i=0;i<512;i++){known[i]=(uint8_t)(i*17+23);unknown[i]=(uint8_t)i;talk[i]=(uint8_t)(i*7+3);fire[i]=(uint8_t)(i*11+5);}
    unsigned long long talk_hash=14695981039346656037ull,fire_hash=talk_hash;
    for(int i=0;i<512;i++){talk_hash=(talk_hash^talk[i])*1099511628211ull;fire_hash=(fire_hash^fire[i])*1099511628211ull;}
    FILE *f=_wfopen(path,L"wb");assert(f);
    int bad=argc>1 && !strcmp(argv[1],"--bad-schema");
    fputs(bad?"# ZeldaDualSense catalog 3\n":argc>1?"# ZeldaDualSense catalog 5\r\n":"# ZeldaDualSense catalog 5\n",f);
    fputs("871f1bf1f8f82f25\t512\t48000\t1\tSys_Test.bwav\n",f);
    fprintf(f,"%llx\t512\t48000\t1\tSys_Talk_Next.bwav\n",talk_hash);
    fprintf(f,"%llx\t512\t48000\t22\tSE_L_DAMAGE_FIRE.bwav\n",fire_hash);fclose(f);
    if(bad){assert(ds_audio_probe(7,(uint64_t)(uintptr_t)known,512,48000,0,1,1)==0);puts("PASS: mismatched catalog schema rejected.");return 0;}
    ds_audio_probe_begin();
    assert(ds_audio_probe(7,(uint64_t)(uintptr_t)known,512,48000,0,1,1)==(DS_SOUND_UI|DS_SOUND_FRESH));
    ds_audio_probe_end();ds_audio_probe_begin();
    assert(ds_audio_probe(7,(uint64_t)(uintptr_t)unknown,512,48000,100,1,0)==DS_SOUND_UI); // next streaming chunk
    ds_audio_probe_end();ds_audio_probe_begin();ds_audio_probe_end(); // voice no longer active
    ds_audio_probe_begin();
    assert(ds_audio_probe(7,(uint64_t)(uintptr_t)unknown,512,48000,200,1,0)==0); // reused id must not inherit UI
    assert(ds_audio_probe(7,(uint64_t)(uintptr_t)known,512,44100,0,1,1)==0); // wrong source rate
    assert(ds_audio_probe(7,(uint64_t)(uintptr_t)known,512,48000,0,1,1)==(DS_SOUND_UI|DS_SOUND_FRESH));
    assert(ds_audio_probe(7,(uint64_t)(uintptr_t)unknown,512,48000,0,1,1)==0); // fresh, unknown source
    assert(ds_audio_probe(7,1,512,48000,0,1,1)==0);
    // Speech and dialogue are catalogued as voice: the native layer never renders them.
    assert(ds_audio_probe(8,(uint64_t)(uintptr_t)talk,512,48000,0,1,1)==(DS_SOUND_VOICE|DS_SOUND_FRESH));
    // Elemental status sounds are reclassified from their device categories.
    assert(ds_audio_probe(9,(uint64_t)(uintptr_t)fire,512,48000,0,1,1)==(DS_SOUND_BURN|DS_SOUND_FRESH));
    ds_audio_probe_end();
    puts("PASS: original sample identity, streamed continuation, voice reuse isolation, fresh unknown rejection, rate and pointer checks, speech and elemental classification.");return 0;
}
