#include "game_results.h"
#include <math.h>
#include <string.h>
static uint64_t link_actor(uint64_t link,ResultRead read){
    uint64_t entry=0,actor=0;uint32_t generation=0,current=0;
    if(!read(link+8,&entry,8) || !entry || !read(link+0x10,&generation,4) || generation==UINT32_MAX ||
       !read(entry+0x48,&current,4) || current!=generation || !read(entry+0x40,&actor,8))return 0;
    return actor;
}
int game_evasion_read(uint64_t base,uint64_t actor,ResultRead read,GameEvasionView *v){
    memset(v,0,sizeof *v);
    uint64_t name=0,module=0,key=0,owner=0,world=0;uint32_t pause=0;char label[7];
    if(!actor || !read(actor+0x218,&name,8) || !read(name,label,7) || memcmp(label,"Player",7) ||
       !read(actor+0x5ac,&pause,4) || (pause&0x40) || !read(actor+0x228,&module,8) || !module ||
       !read(module+0x268,&key,8) || !key || !read(key+0x18,&owner,8) || owner!=actor ||
       !read(base+0x395e090,&world,8) || !world || !read(world,&world,8) || !world)return 0;
    // Original main+1b86918 / 1db1624: intrusive registry keyed by the Player-owned component.
    uint64_t head=world+0x31a8+0x20,node=0;
    if(!read(head+8,&node,8))return 0;
    for(int i=0;i<128;i++){
        if(node==head)return 1;
        if(node<0x38)return 0;
        uint64_t data=node-0x38,candidate=0;
        if(!read(data+0x30,&candidate,8))return 0;
        if(candidate==key){
            uint8_t flags=0;
            if(!read(data+0x2c,&flags,1))return 0;
            // Bit 0 alone is merely an available dodge window. main+1bd0f04 consumes it through
            // 1b86934 / 1db1688, setting bit 1 and storing the same target in PlayerComponent+ac0.
            if((flags&3)!=3)return 1;
            uint64_t target=link_actor(data+8,read),player_component=0;
            if(!target || target==actor || !read(module+0x3a8,&player_component,8) || !player_component ||
               !read(player_component+0x18,&owner,8) || owner!=actor || link_actor(player_component+0xac0,read)!=target)return 0;
            v->target=target;v->success=1;return 1;
        }
        if(!read(node+8,&node,8))return 0;
    }
    return 0;
}
int game_break_notice(uint64_t base,uint64_t manager,int kind,int index,int accepted,ResultRead read){
    if(!accepted || kind<3 || kind>5 || index<0 || index>=8 || !manager)return 0;
    uint64_t ui=0,current=0;int count=0,record=-1;uint8_t enabled=0;
    if(!read(base+0x395ea40,&ui,8) || !ui || !read(ui,&ui,8) || !ui ||
       !read(ui+0x610,&current,8) || current!=manager || !read(manager+1,&enabled,1) || !enabled ||
       !read(manager+4,&count,4) || count<=index || count>8 ||
       !read(manager+8+(uint64_t)index*0xa8,&record,4) || record!=kind)return 0;
    // SimpleInfo enum has None=-1: actual accepted requests are 3 weapon / 4 shield / 5 bow.
    return kind-2;
}
int result_feedback_update(ResultFeedback *s,uint64_t actor,uint64_t now,int live,int valid,const GameEvasionView *v){
    if(!live || !actor){memset(s,0,sizeof *s);return 0;}
    if(!s->live || s->actor!=actor || now<s->at){
        *s=(ResultFeedback){.actor=actor,.target=v->target,.at=now,.live=1,.evasion_live=valid,.success=valid && v->success};return 0;
    }
    int pulse=valid && s->evasion_live && v->success && !s->success;
    s->at=now;s->evasion_live=valid;s->success=valid && v->success;s->target=s->success?v->target:0;
    if(pulse)s->dodge_at=now;
    return pulse;
}
int result_feedback_break(ResultFeedback *s,uint64_t actor,uint64_t now,int kind){
    if(!s->live || s->actor!=actor || kind<1 || kind>3 || now<s->at ||
       (s->break_at && s->break_kind==kind && now-s->break_at<75000000ull))return 0;
    s->break_at=now;s->break_kind=kind;return 1;
}
int result_shield_release(const ResultFeedback *s,uint64_t now){
    return s->live && s->break_kind==2 && s->break_at && now>=s->break_at && now-s->break_at<150000000ull;
}
void result_feedback_render(const ResultFeedback *s,float *pcm,int frames,uint64_t now){
    if(!s->live)return;
    const double tau=6.283185307179586;
    for(int i=0;i<frames;i++){
        uint64_t at=now+(uint64_t)i*1000000000ull/48000;
        if(s->dodge_at && at>=s->dodge_at && at-s->dodge_at<200000000ull){
            double t=(at-s->dodge_at)/1e9;
            float value=.18f*(float)(fmin(t/.003,1)*exp(-t/.040)*sin(tau*(160*t+350*t*t)));
            pcm[4*i+2]+=value;pcm[4*i+3]-=value*.85f;
        }
        if(s->break_at && at>=s->break_at && at-s->break_at<240000000ull){
            double t=(at-s->break_at)/1e9;
            double v=.7*exp(-t/.035)*sin(tau*65*t);
            for(int j=0;j<3;j++){
                double d=t-j*.019;
                if(d>=0)v+=.24*fmin(d/.0015,1)*exp(-d/.010)*sin(tau*(270+30*j)*d);
            }
            float value=.36f*(float)(fmin(t/.0015,1)*v);
            float left=s->break_kind==2?1.f:.40f,right=s->break_kind==2?.40f:1.f;
            if(s->break_kind==3){left*=.75f;right*=.75f;}
            pcm[4*i+2]+=value*left;pcm[4*i+3]+=value*right;
        }
    }
}
