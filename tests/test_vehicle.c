#include "vehicle_feedback.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static float pcm[4800*4],split[4800*4];
static double energy(void){double e=0;for(int i=0;i<4800;i++)e+=pcm[4*i+2]*pcm[4*i+2];return e;}
int main(void){
    VehicleFeedback s={0};GameVehicle v={.control=2,.integrator=3,.wheels=2,.engine=6,.rotation=7,.motion_valid=1};
    vehicle_feedback_update(&s,1,1000000000,1,&v);VehicleFeedback other=s;
    vehicle_feedback_render(&s,pcm,4800,1000000000);assert(energy()>.5);
    vehicle_feedback_render(&other,split,2400,1000000000);vehicle_feedback_render(&other,split+2400*4,2400,1050000000);
    for(int i=0;i<4800*4;i++){assert(isfinite(pcm[i]) && fabsf(pcm[i])<.12f && fabsf(pcm[i]-split[i])<.00001f);if(i%4<2)assert(pcm[i]==0);}
    float fast_gain=s.target_gain,fast_hz=s.target_hz;v.engine=1;v.rotation=2;
    vehicle_feedback_update(&s,1,1100000000,1,&v);assert(s.target_gain<fast_gain && s.target_hz<fast_hz);
    v.rotation=0;vehicle_feedback_update(&s,1,1120000000,1,&v);assert(!s.target_gain && !s.active);
    memset(&v,0,sizeof v);vehicle_feedback_update(&s,1,1140000000,1,&v);assert(!s.active && !s.target_gain);
    memset(pcm,0,sizeof pcm);vehicle_feedback_render(&s,pcm,4800,1150000000);double tail=energy();
    memset(pcm,0,sizeof pcm);vehicle_feedback_render(&s,pcm,4800,1250000000);assert(energy()<tail/5);
    v=(GameVehicle){.control=2,.integrator=3,.engine=6,.rotation=7,.motion_valid=1};vehicle_feedback_update(&s,1,1300000000,1,&v);assert(!s.active); // Fan-only platforms never become wheels.
    v.wheels=2;v.motion_valid=0;vehicle_feedback_update(&s,1,1320000000,1,&v);assert(!s.active);
    v.motion_valid=1;vehicle_feedback_update(&s,2,1340000000,1,&v);assert(s.gain==0 && s.actor==2);
    vehicle_feedback_update(&s,2,1350000000,0,&v);memset(pcm,0,sizeof pcm);vehicle_feedback_render(&s,pcm,4800,1350000000);assert(energy()==0);
    puts("PASS: real wheel-engine/rotation response, assembly/player changes, stopped wheel and non-wheel rejection, dismount decay, pause silence, finite continuous tactile PCM and silent speaker.");return 0;
}
