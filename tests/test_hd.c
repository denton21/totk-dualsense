#include "hd_rumble.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static float pcm[9600*4];
static double energy_at(int channel, int hz) {
    double re=0,im=0;
    for (int i=4800;i<9600;i++) {
        double phase=6.283185307179586*hz*i/48000;
        re+=pcm[4*i+channel]*cos(phase); im+=pcm[4*i+channel]*sin(phase);
    }
    return 2*hypot(re,im)/4800;
}
int main(void) {
    HdSynth s={0};
    HdValue left={.3f,100,.1f,200},right={.4f,300,.1f,400};
    hd_set(&s,0,&left,1000000000ull);hd_set(&s,1,&right,1000000000ull);
    hd_render(&s,pcm,9600,1000000000ull,1,1);
    assert(fabs(energy_at(2,100)-.096)<.001);
    assert(fabs(energy_at(2,200)-.032)<.001);
    assert(fabs(energy_at(3,300)-.128)<.001);
    assert(fabs(energy_at(3,400)-.032)<.001);
    assert(energy_at(2,300)<.001 && energy_at(3,100)<.001);
    for(int i=0;i<9600;i++) assert(pcm[4*i]==0 && pcm[4*i+1]==0);
    hd_render(&s,pcm,9600,2000000000ull,1,1);
    for(int i=4800;i<9600;i++) assert(fabsf(pcm[4*i+2])<1e-9f && fabsf(pcm[4*i+3])<1e-9f);
    HdValue bad={NAN,INFINITY,INFINITY,-50};
    hd_set(&s,0,&bad,3000000000ull); hd_render(&s,pcm,9600,3000000000ull,1,1);
    for(int i=0;i<9600*4;i++) assert(isfinite(pcm[i]) && fabsf(pcm[i])<=.85f);
    hd_quiet(&s);
    for(int i=0;i<2;i++) assert(s.received_ns[i]==0 && s.amplitude[i][0]==0 && s.amplitude[i][1]==0);
    // Measured game effects begin around 0.07; retain their spectra and stereo ratios while lifting them.
    memset(&s,0,sizeof s);left=(HdValue){.07f,200,.035f,400};right=(HdValue){.035f,300,0,600};
    hd_set(&s,0,&left,4000000000ull);hd_set(&s,1,&right,4000000000ull);
    hd_render(&s,pcm,9600,4000000000ull,2,.55f);
    assert(energy_at(2,200)>.14 && energy_at(2,200)<.16);
    assert(fabs(energy_at(2,200)/energy_at(2,400)-2)<.01);
    assert(fabs(energy_at(2,200)/energy_at(3,300)-2)<.01);
    puts("PASS: original per-side frequencies and amplitude ratios, no crossfeed, silent speaker, expiry, invalid values, quiet reset.");
    return 0;
}
