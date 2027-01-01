#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include "compatibility.h"
#include "host_profile.h"
int wmain(int argc,wchar_t **argv){
    if(argc!=2)return 2;
    char reason[256];LARGE_INTEGER start,end,frequency;QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&start);
    int ok=ds_compat_resolve(argv[1],0,reason,sizeof reason);QueryPerformanceCounter(&end);
    printf("%s: %s (%.2f ms)\n",ok?"PASS":"REJECTED",reason,1000.0*(end.QuadPart-start.QuadPart)/frequency.QuadPart);
    if(ok)printf("Resolved poll_merged=%x, pad=%x, audio_mixer_render=%x, layout=%u\n",RVA_poll_merged,RVA_pad,RVA_audio_mixer_render,ds_active_runtime_layout);
    return ok?0:1;
}
