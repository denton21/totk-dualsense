#include "vehicle_feedback.h"
#include <math.h>
#include <string.h>
void vehicle_feedback_update(VehicleFeedback *s,uint64_t actor,uint64_t now,int live,const GameVehicle *v){
    if(!live || !actor){memset(s,0,sizeof *s);return;}
    if(s->actor!=actor || now<s->at || (v->integrator && s->integrator!=v->integrator))
        *s=(VehicleFeedback){.actor=actor,.hz=65,.target_hz=65};
    s->at=now;s->integrator=v->integrator;s->target_gain=0;s->active=0;
    if(v->control && v->wheels && v->motion_valid){
        float engine=fabsf(v->engine),rotation=fabsf(v->rotation);
        if(engine>.05f && rotation>.05f){
            s->active=1;s->target_gain=fminf(.11f,.02f+.009f*engine)*fminf(rotation/2,1);
            s->target_hz=65+3*fminf(rotation,12);
        }
    }
}
void vehicle_feedback_render(VehicleFeedback *s,float *pcm,int frames,uint64_t now){
    if(!s->actor)return;
    const double tau=6.283185307179586;
    float target=now>=s->at && now-s->at<=200000000ull?s->target_gain:0;
    float attack=1-expf(-1/(48000.f*.06f)),release=1-expf(-1/(48000.f*.08f)),pitch=1-expf(-1/(48000.f*.08f));
    for(int i=0;i<frames;i++){
        s->gain+=(target-s->gain)*(target>s->gain?attack:release);s->hz+=(s->target_hz-s->hz)*pitch;
        s->phase[0]=fmod(s->phase[0]+tau*s->hz/48000,tau);s->phase[1]=fmod(s->phase[1]+tau*(s->hz*2.13f)/48000,tau);
        float value=s->gain*(float)(.7*sin(s->phase[0])+.3*sin(s->phase[1]));
        pcm[4*i+2]+=value;pcm[4*i+3]+=value;
    }
}
