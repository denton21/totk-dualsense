#include "game_combat.h"
#include <string.h>
#include <math.h>

int game_combat_read(uint64_t actor,CombatRead read,GameCombatView *v){
    memset(v,0,sizeof *v);
    uint64_t name=0,module=0,p=0,manager=0,records=0;uint32_t flags=0;char label[7];int count=0;
    if(!actor || !read(actor+0x218,&name,8) || !read(name,label,7) || memcmp(label,"Player",7) ||
       !read(actor+0x5ac,&flags,4) || (flags&0x40))return 0;
    // Same Player-owned AS-controller chain used by QueryASGetHoldEventGuard/JustGuard in 1.4.3.
    if(!read(actor+0x228,&module,8) || !module || !read(module+0x40,&p,8) || !p ||
       !read(p+0x18,&p,8) || !p || !read(p+0x18,&manager,8) || !manager ||
       !read(manager+0x18,&count,4) || count<1 || count>64 || !read(manager+0x20,&records,8) || !records)return 0;
    uint64_t combined=0;
    for(int i=0;i<count;i++){
        uint64_t impl=0,info=0,events=0;int capacity=0,active=0;
        if(!read(records+(uint64_t)i*72,&impl,8))return 0;
        if(!impl)continue;
        if(!read(impl+0x60,&info,8))return 0;
        if(!info)continue;
        if(!read(info+0x20,&capacity,4) || !read(info+0xa0,&active,4) || capacity<0 || capacity>512 || active<0 || active>capacity ||
           !read(info+0x40,&events,8))return 0;
        combined|=events;
    }
    // Original Guard query tests bit 5 at +0x40; JustGuard tests bit 24 at +0x44 (=56).
    v->guard=(combined&(1ull<<5))!=0;v->parry=(combined&(1ull<<56))!=0;return 1;
}

void combat_feedback_update(CombatFeedback *s,uint64_t actor,uint64_t now,int live,const GameCombatView *v){
    if(!live || !actor){memset(s,0,sizeof *s);return;}
    int raised=v->guard || v->parry;
    if(!s->live || s->actor!=actor || now<s->at){
        *s=(CombatFeedback){.actor=actor,.at=now,.last_guard=raised?now:0,.live=1,.guard=raised,.parry=v->parry};return;
    }
    if(raised)s->last_guard=now;
    // Ignore one-frame animation-layer rebuilds; invalid world/focus/pause bypass this and clear immediately.
    int guard=raised || (s->guard && now>=s->last_guard && now-s->last_guard<50000000ull);
    if(guard && !s->guard)s->raise_at=now;
    if(v->parry && !s->parry && (!s->parry_at || now-s->parry_at>200000000ull))s->parry_at=now;
    s->guard=guard;s->parry=v->parry;s->at=now;
}

void combat_feedback_render(const CombatFeedback *s,float *pcm,int frames,uint64_t now){
    if(!s->live)return;
    const double tau=6.283185307179586;
    for(int i=0;i<frames;i++){
        uint64_t at=now+(uint64_t)i*1000000000ull/48000;float raise=0,parry=0;
        if(s->raise_at && at>=s->raise_at && at-s->raise_at<90000000ull){
            double age=(at-s->raise_at)/1e9;raise=.04f*(float)(fmin(age/.003,1)*exp(-age/.022)*sin(tau*115*age));
        }
        if(s->parry_at && at>=s->parry_at && at-s->parry_at<110000000ull){
            double age=(at-s->parry_at)/1e9;parry=.09f*(float)(fmin(age/.002,1)*exp(-age/.025)*sin(tau*235*age));
        }
        pcm[4*i+2]+=raise+parry;pcm[4*i+3]+=raise*.3f+parry*.45f;
    }
}
