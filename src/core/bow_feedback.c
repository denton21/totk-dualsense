#include "bow_feedback.h"
#include <math.h>

int bow_feedback_active(int game_key_held,int charge_valid,float charge){
    return game_key_held && charge_valid && isfinite(charge) && charge>0 && charge<=10;
}

void bow_feedback_render(BowFeedback *s,float *pcm,int frames,uint64_t now,int drawn,float charge,uint64_t shot){
    const double tau=6.283185307179586;
    charge=isfinite(charge)?fmaxf(0,fminf(charge,1)):0;
    float target=drawn && charge>0?.04f+.10f*charge:0;
    for(int i=0;i<frames;i++){
        uint64_t at=now+(uint64_t)i*1000000000ull/48000;
        s->tension+=(target-s->tension)*.00208f; // 10 ms onset/release; no step when the bow state changes.
        s->phase+=tau*(145+40*charge)/48000;
        if(s->phase>=tau)s->phase-=tau;
        float draw=s->tension*(float)sin(s->phase),release=0;
        if(shot && at>=shot && at-shot<160000000ull){
            double age=(at-shot)/1e9;
            release=.40f*(float)(fmin(age/.002,1)*exp(-age/.032)*sin(tau*195*age));
        }
        pcm[4*i+2]=fmaxf(-.85f,fminf(.85f,pcm[4*i+2]+draw*.6f+release*.65f));
        pcm[4*i+3]=fmaxf(-.85f,fminf(.85f,pcm[4*i+3]+draw+release));
    }
}
