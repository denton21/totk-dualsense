#include "background_mix.h"
#include <math.h>
void background_mix(float *gain,float *pcm,float *background,int frames,int foreground_event){
    float target=foreground_event?.4f:1,step=.6f/(48000.f*(foreground_event?.005f:.1f));
    for(int i=0;i<frames;i++){
        *gain=*gain>target?fmaxf(target,*gain-step):fminf(target,*gain+step);
        for(int side=2;side<4;side++){background[4*i+side]*=*gain;pcm[4*i+side]+=background[4*i+side];}
    }
}
