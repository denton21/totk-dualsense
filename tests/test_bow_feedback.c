#include "bow_feedback.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static float pcm[4800*4];
static double rms(int channel){double sum=0;for(int i=2400;i<4800;i++)sum+=pcm[4*i+channel]*pcm[4*i+channel];return sqrt(sum/2400);}
int main(void){
    assert(!bow_feedback_active(1,1,0)); // Virtual ZR alone is not a drawn bow.
    assert(!bow_feedback_active(1,0,1));
    assert(!bow_feedback_active(0,1,1));
    assert(!bow_feedback_active(1,1,NAN));
    assert(!bow_feedback_active(1,1,-1));
    assert(!bow_feedback_active(1,1,11));
    assert(bow_feedback_active(1,1,.01f) && bow_feedback_active(1,1,1));
    BowFeedback bow={0};
    bow_feedback_render(&bow,pcm,4800,1000000000ull,0,1,0);
    for(int i=0;i<4800*4;i++)assert(pcm[i]==0);
    bow_feedback_render(&bow,pcm,4800,1500000000ull,1,0,0);
    for(int i=0;i<4800*4;i++)assert(pcm[i]==0);
    bow_feedback_render(&bow,pcm,4800,2000000000ull,1,.01f,0);double weak=rms(3);
    memset(pcm,0,sizeof pcm);bow_feedback_render(&bow,pcm,4800,3000000000ull,1,1,0);
    assert(rms(3)>3*weak && rms(3)>.09 && fabs(rms(2)/rms(3)-.6)<.001);
    for(int i=0;i<4800;i++)assert(pcm[4*i]==0 && pcm[4*i+1]==0);
    memset(&bow,0,sizeof bow);memset(pcm,0,sizeof pcm);
    bow_feedback_render(&bow,pcm,4800,4000000000ull,0,0,4000000000ull);assert(rms(3)>.02);
    memset(pcm,0,sizeof pcm);bow_feedback_render(&bow,pcm,4800,5000000000ull,0,0,4000000000ull);
    for(int i=0;i<4800*4;i++)assert(pcm[i]==0);
    puts("PASS: no bow state means no tension; real charge controls strength; shot event expires; speaker channels unchanged.");return 0;
}
