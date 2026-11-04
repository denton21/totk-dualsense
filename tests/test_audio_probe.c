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
    FILE *f=_wfopen(path,L"wb");assert(f);
    int bad=argc>1 && !strcmp(argv[1],"--bad-schema");
    fputs(bad?"# ZeldaDualSense catalog 3\n":argc>1?"# ZeldaDualSense catalog 5\r\n":"# ZeldaDualSense catalog 5\n",f);
    fputs("871f1bf1f8f82f25\t512\t48000\t1\tSys_Test.bwav\n",f);fclose(f);
    uint8_t known[512],unknown[512];for(int i=0;i<512;i++){known[i]=(uint8_t)(i*17+23);unknown[i]=(uint8_t)i;}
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
    ds_audio_probe_end();
    puts("PASS: original sample identity, streamed continuation, voice reuse isolation, fresh unknown rejection, rate and pointer checks.");return 0;
}
