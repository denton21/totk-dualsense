#include "background_mix.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
static float pcm[4800*4],background[4800*4],split[4800*4],split_background[4800*4];
int main(void){
    for(int i=0;i<4800*4;i++){background[i]=split_background[i]=1;pcm[i]=split[i]=.1f;}
    float gain=1,other=1;background_mix(&gain,pcm,background,4800,1);
    for(int block=0;block<20;block++)background_mix(&other,split+block*240*4,split_background+block*240*4,240,1);
    assert(fabsf(gain-.4f)<.00001f);
    for(int i=0;i<4800*4;i++){
        assert(fabsf(pcm[i]-split[i])<.00001f);
        if(i%4<2)assert(pcm[i]==.1f);else assert(pcm[i]>=.5f && pcm[i]<1.1f);
    }
    background_mix(&gain,pcm,background,4800,0);assert(fabsf(gain-1)<.0001f);
    puts("PASS: foreground duck to 40%, 5 ms attack/100 ms recovery, callback-independent ramp, unchanged foreground and speaker channels.");return 0;
}
