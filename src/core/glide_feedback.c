#include "glide_feedback.h"
#include <math.h>
#include <string.h>
int game_glide_read(uint64_t base,uint64_t action,GlideRead read,GameGlide *v){
    memset(v,0,sizeof *v);
    uint64_t type=0,p=0,actor=0,name=0,module=0,component=0,owner=0;uint32_t pause=0;char label[7];
    if(!action || !read(action,&type,8) || type!=base+0x37977c8 ||
       !read(action+8,&p,8) || !p || !read(p+8,&p,8) || !p || !read(p+0x1f8,&actor,8) || !actor ||
       !read(actor+0x218,&name,8) || !read(name,label,7) || memcmp(label,"Player",7) ||
       !read(actor+0x5ac,&pause,4) || (pause&0x40) || !read(actor+0x228,&module,8) || !module ||
       !read(module+0x3a8,&component,8) || !component || !read(component+0x18,&owner,8) || owner!=actor ||
       !read(component+0xb28,v->velocity,sizeof v->velocity))return 0;
    // ExecutePlayerParasailGlide lifecycle, not a jump button or a generic windy sound.
    for(int i=0;i<3;i++)if(!isfinite(v->velocity[i]) || fabsf(v->velocity[i])>150)return 0;
    v->actor=actor;v->action=action;return 1;
}
void game_glide_observe(GameGlide *s,const GameGlide *v,int phase,uint64_t now){
    if(phase<1 || phase>3 || !v->actor || !v->action)return;
    if(s->actor!=v->actor || s->action!=v->action || now<s->seen)*s=(GameGlide){.actor=v->actor,.action=v->action};
    s->seen=now;memcpy(s->velocity,v->velocity,sizeof s->velocity);
    if(phase==1){s->entered=now;s->closed=0;s->active=1;}
    else if(phase==2)s->active=1;
    else{s->closed=now;s->active=0;}
}
int glide_feedback_update(GlideFeedback *s,uint64_t actor,uint64_t now,int live,const GameGlide *v){
    if(!live || !actor){memset(s,0,sizeof *s);return 0;}
    int valid=v->actor==actor && v->seen && now>=v->seen && now-v->seen<=250000000ull;
    int active=valid && v->active;
    if(!s->live || s->actor!=actor || now<s->at){
        *s=(GlideFeedback){.actor=actor,.at=now,.seen=valid?v->seen:0,.flight_at=active?now:0,.live=1,.active=active};
        if(valid){
            memcpy(s->velocity,v->velocity,sizeof s->velocity);s->horizontal=hypotf(v->velocity[0],v->velocity[2]);
            s->descent=fmaxf(0,-v->velocity[1]);s->speed=hypotf(s->horizontal,v->velocity[1]);
        }
        return 0;
    }
    int transition=0;
    if(active && !s->active){
        s->flight_at=now;s->end_at=0;s->turn=0;s->acceleration=0;
        if(v->entered && now>=v->entered && now-v->entered<150000000ull){s->open_at=now;transition=1;}
    }
    if(!active && s->active){
        s->end_at=now;
        if(valid && v->closed && now>=v->closed && now-v->closed<150000000ull){s->close_at=now;transition=-1;}
    }
    if(active && v->seen!=s->seen){
        float speed=sqrtf(v->velocity[0]*v->velocity[0]+v->velocity[1]*v->velocity[1]+v->velocity[2]*v->velocity[2]);
        double dt=s->seen && v->seen>s->seen?(v->seen-s->seen)/1e9:0;
        float turn=0,acceleration=0,a=hypotf(s->velocity[0],s->velocity[2]),b=hypotf(v->velocity[0],v->velocity[2]);
        if(dt>.001 && dt<.25 && a>1 && b>1){
            float cross=s->velocity[2]*v->velocity[0]-s->velocity[0]*v->velocity[2];
            float dot=s->velocity[0]*v->velocity[0]+s->velocity[2]*v->velocity[2];
            turn=fmaxf(-1,fminf(1,(float)(atan2f(cross,dot)/dt)));
        }
        if(dt>.001 && dt<.25)acceleration=fmaxf(-20,fminf(20,(float)((speed-hypotf(a,s->velocity[1]))/dt)));
        float alpha=dt>0 && dt<.25?1-expf((float)-dt/.08f):1;
        s->speed+=(speed-s->speed)*alpha;s->turn+=(turn-s->turn)*alpha;
        s->horizontal+=(b-s->horizontal)*alpha;s->descent+=(fmaxf(0,-v->velocity[1])-s->descent)*alpha;
        s->acceleration+=(acceleration-s->acceleration)*alpha;
        memcpy(s->velocity,v->velocity,sizeof s->velocity);
    }
    s->seen=valid?v->seen:0;s->at=now;s->active=active;return transition;
}
void glide_feedback_render(GlideFeedback *s,float *pcm,int frames,uint64_t now){
    if(!s->live)return;
    int body=s->active || s->render_gain>=.000001f || (s->end_at && now>=s->end_at && now-s->end_at<80000000ull);
    int opening=s->open_at && now>=s->open_at && now-s->open_at<180000000ull;
    int closing=s->close_at && now>=s->close_at && now-s->close_at<90000000ull;
    if(!body && !opening && !closing){s->render_gain=0;return;}
    const double tau=6.283185307179586;
    float horizontal=fminf(s->horizontal,14),descent=fminf(s->descent,15),acceleration=fminf(fmaxf(s->acceleration,0),10);
    float hz[3]={72+1.4f*horizontal+.25f*descent,140+2*horizontal+1.2f*acceleration,225+2*descent+2*acceleration};
    float smooth=1-expf(-1/(48000.f*.01f)),pitch=1-expf(-1/(48000.f*.08f));
    if(!s->render_hz[0])memcpy(s->render_hz,hz,sizeof hz);
    for(int i=0;i<frames;i++){
        uint64_t at=now+(uint64_t)i*1000000000ull/48000;
        float target=0;
        if(s->flight_at && at>=s->flight_at && (s->active || (s->end_at && at>=s->end_at && at-s->end_at<80000000ull))){
            double t=(at-s->flight_at)/1e9,release=s->active?1:1-(at-s->end_at)/80000000.;
            target=2*(.028f+.004f*fminf(s->speed,14))*(1+.012f*acceleration)*(float)(fmin(t/.10,1)*release);
        }
        s->render_gain+=(target-s->render_gain)*smooth;s->render_turn+=(s->turn-s->render_turn)*smooth;
        if(!target && s->render_gain<.000001f)s->render_gain=0;
        float body=0;
        const float weight[3]={.55f,.32f,.13f};
        for(int band=0;band<3;band++){
            s->render_hz[band]+=(hz[band]-s->render_hz[band])*pitch;
            s->phase[band]+=tau*s->render_hz[band]/48000;if(s->phase[band]>=tau)s->phase[band]-=tau;
            body+=weight[band]*(float)sin(s->phase[band]);
        }
        body*=s->render_gain;
        pcm[4*i+2]+=body*(1+.35f*s->render_turn);pcm[4*i+3]+=body*(1-.35f*s->render_turn);
        if(s->open_at && at>=s->open_at && at-s->open_at<180000000ull){
            double t=(at-s->open_at)/1e9;
            float pulse=.27f*(float)(fmin(t/.003,1)*exp(-t/.035)*(.7*sin(tau*95*t)+.3*sin(tau*230*t)));
            pcm[4*i+2]+=pulse;pcm[4*i+3]+=pulse*.9f;
        }
        if(s->close_at && at>=s->close_at && at-s->close_at<90000000ull){
            double t=(at-s->close_at)/1e9;
            float pulse=.12f*(float)(fmin(t/.002,1)*exp(-t/.018)*sin(tau*160*t));
            pcm[4*i+2]+=pulse*.8f;pcm[4*i+3]+=pulse;
        }
    }
}
