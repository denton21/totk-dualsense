#include "event_haptics.h"
#include "audio_probe.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
static float input[4800],output[9600],pcm[4800*4];
static float reference[9600];
static double rms(int channel){double sum=0;for(int i=2400;i<4800;i++)sum+=output[2*i+channel]*output[2*i+channel];return sqrt(sum/2400);}
static double energy(int hz){double r=0,j=0;for(int i=2400;i<4800;i++){double p=6.283185307179586*hz*i/48000;r+=output[2*i]*cos(p);j+=output[2*i]*sin(p);}return 2*hypot(r,j)/2400;}
int main(void){
    EventVoice v={0};int left=DS_SOUND_STEP|(DS_MAT_STONE<<DS_MATERIAL_SHIFT)|(1<<DS_SIDE_SHIFT);
    event_voice_render(&v,left,input,4800,1,4800,1,output);
    for(int i=0;i<9600;i++)assert(output[i]==0);
    for(int i=0;i<4800;i++)input[i]=.3f*(float)sin(6.283185307179586*1000*i/48000);
    event_voice_reset(&v);event_voice_render(&v,left,input,4800,1,4800,1,output);
    assert(rms(0)>.025 && fabs(rms(1)/rms(0)-.35)<.001);
    fprintf(stderr,"Stone spectrum: 90 %.4f, 205 %.4f, 300 %.4f\n",energy(90),energy(205),energy(300));
    assert(energy(205)>.025 && energy(205)>energy(90));
    memset(output,0,sizeof output);event_voice_reset(&v);
    event_voice_render(&v,DS_SOUND_STEP|(DS_MAT_SOFT<<DS_MATERIAL_SHIFT)|(1<<DS_SIDE_SHIFT),input,4800,1,4800,1,output);
    fprintf(stderr,"Earth spectrum: 75 %.4f, 140 %.4f, 235 %.4f\n",energy(75),energy(140),energy(235));
    assert(energy(75)>.04 && energy(75)>energy(235));
    memset(output,0,sizeof output);event_voice_reset(&v);
    event_voice_render(&v,DS_SOUND_ULTRAHAND|DS_SOUND_LOOP,input,4800,1,4800,1,output);assert(rms(0)<.12);
    memset(output,0,sizeof output);event_voice_reset(&v);
    event_voice_render(&v,DS_SOUND_NONE,input,4800,1,4800,1,output);for(int i=0;i<9600;i++)assert(output[i]==0);
    // Material distinction includes the decay of the original transient, not only a changed carrier pitch.
    memset(output,0,sizeof output);event_voice_reset(&v);
    event_voice_render(&v,DS_SOUND_STEP|(DS_MAT_SNOW<<DS_MATERIAL_SHIFT),input,4800,1,4800,1,output);
    memset(input,0,sizeof input);memset(output,0,sizeof output);
    event_voice_render(&v,DS_SOUND_STEP|(DS_MAT_SNOW<<DS_MATERIAL_SHIFT),input,4800,1,4800,1,output);double snow_tail=rms(0);
    for(int i=0;i<4800;i++)input[i]=.3f*(float)sin(6.283185307179586*1000*i/48000);
    memset(output,0,sizeof output);event_voice_reset(&v);
    event_voice_render(&v,DS_SOUND_STEP|(DS_MAT_SAND<<DS_MATERIAL_SHIFT),input,4800,1,4800,1,output);
    memset(input,0,sizeof input);memset(output,0,sizeof output);
    event_voice_render(&v,DS_SOUND_STEP|(DS_MAT_SAND<<DS_MATERIAL_SHIFT),input,4800,1,4800,1,output);assert(snow_tail>3*rms(0));
    for(int i=0;i<4800;i++)input[i]=.3f*(float)sin(6.283185307179586*1000*i/48000);
    memset(output,0,sizeof output);event_voice_reset(&v);
    event_voice_render(&v,DS_SOUND_ULTRAHAND|(DS_PHASE_SEARCH<<DS_PHASE_SHIFT),input,4800,1,4800,1,output);double search=rms(0);
    memset(output,0,sizeof output);event_voice_reset(&v);
    event_voice_render(&v,DS_SOUND_ULTRAHAND|(DS_PHASE_IMPACT<<DS_PHASE_SHIFT),input,4800,1,4800,1,output);assert(rms(0)>4*search);
    // Audio callback block size must not change the waveform or restart its oscillators.
    memcpy(reference,output,sizeof output);memset(output,0,sizeof output);event_voice_reset(&v);
    for(int block=0;block<20;block++)event_voice_render(&v,DS_SOUND_ULTRAHAND|(DS_PHASE_IMPACT<<DS_PHASE_SHIFT),input+block*240,4800,1,240,1,output+block*480);
    for(int i=0;i<9600;i++)assert(fabsf(reference[i]-output[i])<.0002f);
    // New player-only categories retain material spectra instead of using one generic pulse.
    memset(output,0,sizeof output);event_voice_reset(&v);
    event_voice_render(&v,DS_SOUND_HORSE|(DS_MAT_STONE<<DS_MATERIAL_SHIFT),input,4800,1,4800,1,output);
    assert(energy(205)>energy(75) && rms(0)>.01);
    memset(output,0,sizeof output);event_voice_reset(&v);
    event_voice_render(&v,DS_SOUND_HORSE|(DS_MAT_SOFT<<DS_MATERIAL_SHIFT),input,4800,1,4800,1,output);
    assert(energy(75)>energy(205));
    memset(output,0,sizeof output);event_voice_reset(&v);
    event_voice_render(&v,DS_SOUND_SURF|DS_SOUND_LOOP|(DS_MAT_SAND<<DS_MATERIAL_SHIFT),input,4800,1,4800,1,output);
    assert(rms(0)>.001 && rms(0)<.04);
    for(int kind=DS_SOUND_ROLL;kind<=DS_SOUND_ICE_BREAK;kind++){
        memset(output,0,sizeof output);event_voice_reset(&v);
        event_voice_render(&v,kind,input,4800,1,4800,1,output);assert(rms(0)>.01);
        memset(output,0,sizeof output);event_voice_reset(&v);memset(pcm,0,sizeof pcm);
        event_voice_render(&v,kind,pcm,4800,1,4800,1,output);
        for(int i=0;i<9600;i++)assert(output[i]==0);
    }
    double level[6];
    for(int kind=DS_SOUND_WHEEL;kind<=DS_SOUND_ICE;kind++){
        memset(output,0,sizeof output);event_voice_reset(&v);
        event_voice_render(&v,kind|DS_SOUND_LOOP,input,4800,1,4800,1,output);level[kind-DS_SOUND_WHEEL]=rms(0);
        assert(rms(0)>.002 && rms(0)<.15);
        for(int i=0;i<9600;i++)assert(isfinite(output[i]) && fabsf(output[i])<.22f);
        if(kind==DS_SOUND_ELECTRIC)assert(energy(330)>energy(105));
        if(kind==DS_SOUND_WHEEL)assert(energy(65)>energy(275));
        memcpy(reference,output,sizeof output);memset(output,0,sizeof output);event_voice_reset(&v);
        for(int block=0;block<20;block++)event_voice_render(&v,kind|DS_SOUND_LOOP,input+block*240,4800,1,240,1,output+block*480);
        for(int i=0;i<9600;i++)assert(fabsf(reference[i]-output[i])<.0002f);
        memset(output,0,sizeof output);event_voice_reset(&v);
        event_voice_render(&v,kind|DS_SOUND_LOOP,pcm,4800,1,4800,1,output);for(int i=0;i<9600;i++)assert(output[i]==0);
    }
    assert(level[DS_SOUND_WHEEL-DS_SOUND_WHEEL]>level[DS_SOUND_FAN-DS_SOUND_WHEEL]);
    DamageTracker t={0};
    assert(damage_update(&t,1,1000000000ull,1,12,12)==0);
    assert(damage_update(&t,1,1050000000ull,1,8,12)>.3);
    assert(damage_update(&t,1,1100000000ull,0,4,12)==0);
    assert(damage_update(&t,1,1150000000ull,1,0,12)==0);
    assert(damage_update(&t,2,1200000000ull,1,8,12)==0);
    assert(damage_update(&t,2,1500000000ull,1,4,12)==0);
    assert(damage_update(&t,2,1550000000ull,1,8,12)==0);
    assert(damage_update(&t,2,1600000000ull,1,8,16)==0);
    damage_render(pcm,4800,2000000000ull,2000000000ull,.4f);
    double sum=0;for(int i=0;i<4800;i++){assert(pcm[4*i]==0 && pcm[4*i+1]==0);sum+=fabs(pcm[4*i+2]);}assert(sum>10);
    memset(pcm,0,sizeof pcm);damage_render(pcm,4800,3000000000ull,2000000000ull,.4f);for(int i=0;i<4800*4;i++)assert(pcm[i]==0);
    EventVoice benchmark[16]={0};clock_t start=clock();
    for(int block=0;block<200;block++){memset(output,0,480*sizeof(float));for(int voice=0;voice<16;voice++)event_voice_render(&benchmark[voice],DS_SOUND_STEP|((voice%12+1)<<DS_MATERIAL_SHIFT),input,4800,1,240,1,output);}
    printf("Event DSP: %.3f ms per 5 ms block at 16 simultaneous voices.\n",1000.0*(clock()-start)/CLOCKS_PER_SEC/200);
    puts("PASS: three-band material spectra and different decay, actual L/R labels, quiet loops, game-phase contrast, callback continuity, silence rejection, damage vs load/pause/heal, expiry.");return 0;
}
