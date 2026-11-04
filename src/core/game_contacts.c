#include "game_contacts.h"
#include <math.h>
#include <string.h>

static int actor_name(uint64_t actor,ContactRead read,char name[64]){
    uint64_t p=0;
    return actor && read(actor+0x218,&p,8) && p && read(p,name,64) && memchr(name,0,64);
}
static uint64_t actor_link(uint64_t link,ContactRead read){
    uint64_t entry=0,actor=0;uint32_t generation=0,current=0;
    if(!read(link+8,&entry,8) || !entry || !read(link+0x10,&generation,4) || generation==UINT32_MAX ||
       !read(entry+0x48,&current,4) || current!=generation || !read(entry+0x40,&actor,8))return 0;
    return actor;
}
static int contact_material(uint64_t target,uint64_t actor,uint64_t weapon,uint64_t token,ContactRead read){
    uint64_t module=0,hit=0,owner=0,ring=0,records=0;int capacity=0,count=0;
    if(!read(target+0x228,&module,8) || !module || !read(module+0x428,&hit,8) || !hit ||
       !read(hit+0x18,&owner,8) || owner!=target || !read(hit+0x50,&ring,8) || !ring ||
       !read(ring+8,&capacity,4) || !read(ring+0x18,&count,4) || capacity<0 || capacity>256 || count<0 || count>capacity ||
       !count || !read(ring+0x10,&records,8) || !records)return 0;
    for(int i=0;i<count;i++){
        uint64_t record=records+(uint64_t)i*0x1c0,other_token=0;uint8_t mode=0;int material=0;
        if(!read(record+0x38,&other_token,8) || other_token!=token || !read(record+0x94,&mode,1))continue;
        uint64_t source=actor_link(record+((mode&1)?0x78:0x60),read);
        // Read the receiving body's material, never the weapon-side/outgoing material or a cached last-damage value.
        if((source==weapon || source==actor) && read(record+0x28,&material,4))return material>=1 && material<=23?material:0;
    }
    return 0;
}
int game_contact_read(uint64_t actor,ContactRead read,GameContactView *v){
    memset(v,0,sizeof *v);
    char name[64];uint32_t flags=0;uint64_t module=0,equipment=0,owner=0;
    if(!actor_name(actor,read,name) || strcmp(name,"Player") || !read(actor+0x5ac,&flags,4) || (flags&0x40) ||
       !read(actor+0x228,&module,8) || !module || !read(module+0x230,&equipment,8) || !equipment ||
       !read(equipment+0x18,&owner,8) || owner!=actor)return 0;
    // Original EquipmentUser slot 0 is the current melee actor link; generation prevents reused-link matches.
    uint64_t weapon=actor_link(equipment+0x20,read);
    if(!weapon)return 1;
    if(!actor_name(weapon,read,name))return 0;
    int kind=!strncmp(name,"Weapon_Sword_",13)?1:!strncmp(name,"Weapon_Lsword_",14)?2:!strncmp(name,"Weapon_Spear_",13)?3:0;
    if(!kind)return 1;
    uint64_t hit=0,ring=0,records=0;int capacity=0,count=0;
    if(!read(weapon+0x228,&module,8) || !module || !read(module+0x428,&hit,8) || !hit ||
       !read(hit+0x18,&owner,8) || owner!=weapon || !read(hit+0x58,&ring,8))return 0;
    if(!ring)return 1;
    if(!read(ring+8,&capacity,4) || !read(ring+0x18,&count,4) || capacity<0 || capacity>256 || count<0 || count>capacity)return 0;
    if(!count)return 1;
    if(!read(ring+0x10,&records,8) || !records)return 0;
    // Same 0xa8 contact records as QueryEquipmentUserIsAtHit. Do not infer a hit from an AS attack window.
    for(int i=0;i<count;i++){
        uint64_t record=records+(uint64_t)i*0xa8,target=actor_link(record+0x60,read),token=0;
        if(!target || target==actor || target==weapon || !actor_name(target,read,name))continue;
        if(!read(record+0x38,&token,8))return 0;
        v->weapon=weapon;v->target=target;v->token=token;v->weapon_kind=kind;
        v->tree=!strncmp(name,"Obj_Tree",8);v->material=contact_material(target,actor,weapon,token,read);
        memcpy(v->target_name,name,64);return 1;
    }
    return 1;
}

int contact_feedback_update(ContactFeedback *s,uint64_t actor,uint64_t now,int live,const GameContactView *v){
    if(!live || !actor){memset(s,0,sizeof *s);return 0;}
    int fresh=!s->live || s->actor!=actor || now<s->at;
    if(fresh){*s=(ContactFeedback){.actor=actor,.weapon=v->weapon,.target=v->target,.token=v->token,.at=now,.live=1};return 0;}
    int changed=v->weapon && (s->weapon!=v->weapon || s->target!=v->target || s->token!=v->token);
    s->actor=actor;s->at=now;s->live=1;
    if(v->weapon){s->weapon=v->weapon;s->target=v->target;s->token=v->token;}
    // First snapshots and focus recovery establish a baseline, never replay a contact already in progress.
    if(!changed || (s->impact_at && now-s->impact_at<35000000ull))return 0;
    s->impact_at=now;s->weapon_kind=v->weapon_kind;s->tree=v->tree;s->material=v->material;s->flurry=v->flurry;return 1;
}
void contact_feedback_render(const ContactFeedback *s,float *pcm,int frames,uint64_t now){
    if(!s->live || !s->impact_at)return;
    const double tau=6.283185307179586;
    double decay=s->weapon_kind==2?.029:s->weapon_kind==3?.013:.019;
    float gain=s->weapon_kind==2?.23f:s->weapon_kind==3?.14f:.18f;
    double low=s->tree?95:110,high=s->tree?180:245;
    double tail=0;
    if(s->material>=7 && s->material<=9){low=100;high=285;decay*=.75;}
    else if(s->material>=12 && s->material<=15){low=125;high=300;tail=.075;}
    else if(s->material==16){low=80;high=170;decay*=.85;}
    else if(s->material==17 || s->material==19){low=180;high=330;tail=.032;}
    else if(s->material==18 || s->material==21){low=65;high=120;decay*=.60;gain*=.75f;}
    else if(s->material==20){low=110;high=270;decay*=.8;}
    else if(s->material==22 || s->material==23){low=70;high=145;decay*=.85;}
    if(s->flurry){gain*=1.15f;decay*=.85;}
    for(int i=0;i<frames;i++){
        uint64_t at=now+(uint64_t)i*1000000000ull/48000;
        if(at<s->impact_at || at-s->impact_at>=160000000ull)continue;
        double age=(at-s->impact_at)/1e9;
        float value=gain*(float)(fmin(age/.0015,1)*(.72*exp(-age/decay)*sin(tau*low*age)+.28*exp(-age/.008)*sin(tau*high*age)+
                    (tail?.18*exp(-age/tail)*sin(tau*(high-25)*age):0)));
        pcm[4*i+2]+=value*.55f;pcm[4*i+3]+=value;
    }
}

int game_guard_contact_read(uint64_t actor,ContactRead read,GameGuardContactView *v){
    memset(v,0,sizeof *v);
    char name[64];uint32_t pause=0;uint64_t module=0,hit=0,owner=0,ring=0,records=0;int capacity=0,count=0;
    if(!actor_name(actor,read,name) || strcmp(name,"Player") || !read(actor+0x5ac,&pause,4) || (pause&0x40) ||
       !read(actor+0x228,&module,8) || !module || !read(module+0x428,&hit,8) || !hit ||
       !read(hit+0x18,&owner,8) || owner!=actor || !read(hit+0x50,&ring,8))return 0;
    if(!ring)return 1;
    if(!read(ring+8,&capacity,4) || !read(ring+0x18,&count,4) || capacity<0 || capacity>256 || count<0 || count>capacity)return 0;
    if(!count)return 1;
    if(!read(ring+0x10,&records,8) || !records)return 0;
    // Incoming records have stride 0x1c0, unlike the melee/AtHit records (0xa8).
    for(int i=0;i<count;i++){
        uint64_t record=records+(uint64_t)i*0x1c0,token=0;uint8_t flags=0,mode=0;
        if(!read(record+0xb,&flags,1))return 0;
        if(!(flags&3))continue;
        if(!read(record+0x94,&mode,1) || !read(record+0x38,&token,8))return 0;
        // Same source-link selection as original main+0x1bf3d50: +0x78 when mode bit 0 is set, else +0x60.
        uint64_t source=actor_link(record+((mode&1)?0x78:0x60),read);
        if(!source || source==actor || !actor_name(source,read,name))continue;
        int result=(flags&2)?2:1;
        if(result>v->result){v->source=source;v->token=token;v->result=result;memcpy(v->source_name,name,64);}
        if(result==2)break;
    }
    return 1;
}
int guard_contact_update(GuardContactFeedback *s,uint64_t actor,uint64_t now,int live,const GameGuardContactView *v){
    if(!live || !actor){memset(s,0,sizeof *s);return 0;}
    if(!s->live || s->actor!=actor || now<s->at){
        *s=(GuardContactFeedback){.actor=actor,.source=v->source,.token=v->token,.at=now,.live=1,.last_result=v->result};return 0;
    }
    int same=v->source==s->source && v->token==s->token;
    int changed=v->result && (!same || v->result>s->last_result);
    s->at=now;
    if(v->result){s->source=v->source;s->token=v->token;if(!same || v->result>s->last_result)s->last_result=v->result;}
    if(!changed || (v->result<2 && s->impact_at && now-s->impact_at<35000000ull))return 0;
    s->impact_at=now;s->result=v->result;return 1;
}
int guard_contact_trigger(const GuardContactFeedback *s,uint64_t now){
    if(!s->live || !s->impact_at || now<s->impact_at)return 0;
    return now-s->impact_at<(s->result==2?140000000ull:70000000ull)?s->result:0;
}
void guard_contact_render(const GuardContactFeedback *s,float *pcm,int frames,uint64_t now){
    if(!s->live || !s->impact_at)return;
    const double tau=6.283185307179586;
    for(int i=0;i<frames;i++){
        uint64_t at=now+(uint64_t)i*1000000000ull/48000;
        if(at<s->impact_at || at-s->impact_at>=180000000ull)continue;
        double age=(at-s->impact_at)/1e9,attack=fmin(age/.0015,1);
        float value=s->result==2?
            .30f*(float)(attack*(.65*exp(-age/.018)*sin(tau*245*age)+.20*exp(-age/.009)*sin(tau*330*age)+.15*exp(-age/.032)*sin(tau*75*age))):
            .18f*(float)(attack*(.78*exp(-age/.029)*sin(tau*85*age)+.22*exp(-age/.011)*sin(tau*170*age)));
        pcm[4*i+2]+=value;pcm[4*i+3]+=value*(s->result==2?.65f:.35f);
    }
}
