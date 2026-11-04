#include "game_combat.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
static unsigned char memory[0x5000];
static float pcm[4800*4];
static int read_fake(uint64_t at,void *out,size_t n){if(at<0x10000000 || at+n>0x10005000)return 0;memcpy(out,memory+at-0x10000000,n);return 1;}
static void q(int at,uint64_t value){memcpy(memory+at,&value,8);}
static void d(int at,int value){memcpy(memory+at,&value,4);}
int main(void){
    q(0x218,0x10001000);memcpy(memory+0x1000,"Player",7);
    q(0x228,0x10001100);q(0x1140,0x10001200);q(0x1218,0x10001300);q(0x1318,0x10001400);
    d(0x1418,2);q(0x1420,0x10001500);q(0x1500,0x10001700);q(0x1548,0x10001800);
    q(0x1760,0x10002000);q(0x1860,0x10002300);d(0x2020,1);d(0x20a0,1);d(0x2320,1);d(0x23a0,1);
    GameCombatView v;
    q(0x2040,1ull<<5);assert(game_combat_read(0x10000000,read_fake,&v) && v.guard && !v.parry);
    q(0x2340,1ull<<56);assert(game_combat_read(0x10000000,read_fake,&v) && v.guard && v.parry);
    q(0x1548,0);assert(game_combat_read(0x10000000,read_fake,&v) && v.guard && !v.parry);
    q(0x1548,0x99999999);assert(!game_combat_read(0x10000000,read_fake,&v) && !v.guard);
    q(0x1548,0x10001800);
    d(0x5ac,0x40);assert(!game_combat_read(0x10000000,read_fake,&v) && !v.guard && !v.parry);d(0x5ac,0);
    memcpy(memory+0x1000,"Enemy",6);assert(!game_combat_read(0x10000000,read_fake,&v));memcpy(memory+0x1000,"Player",7);
    d(0x1418,65);assert(!game_combat_read(0x10000000,read_fake,&v));d(0x1418,2);
    d(0x23a0,2);assert(!game_combat_read(0x10000000,read_fake,&v));d(0x23a0,1);
    q(0x2040,0);q(0x2340,0);assert(game_combat_read(0x10000000,read_fake,&v) && !v.guard && !v.parry);
    CombatFeedback s={0};combat_feedback_update(&s,1,1000000000,1,&v);
    v.guard=1;combat_feedback_update(&s,1,1010000000,1,&v);assert(s.guard && s.raise_at==1010000000);
    v.guard=0;combat_feedback_update(&s,1,1030000000,1,&v);assert(s.guard);
    combat_feedback_update(&s,1,1070000000,1,&v);assert(!s.guard);
    v.parry=1;combat_feedback_update(&s,1,1100000000,1,&v);assert(s.guard && s.parry && s.parry_at==1100000000);
    combat_feedback_update(&s,1,1110000000,1,&v);assert(s.parry_at==1100000000);
    combat_feedback_render(&s,pcm,4800,1100000000);double energy=0;
    for(int i=0;i<4800;i++){assert(pcm[4*i]==0 && pcm[4*i+1]==0);energy+=fabs(pcm[4*i+2]);}assert(energy>1);
    memset(pcm,0,sizeof pcm);combat_feedback_render(&s,pcm,4800,1400000000);
    for(int i=0;i<4800*4;i++)assert(pcm[i]==0);
    combat_feedback_update(&s,2,1120000000,1,&v);assert(!s.raise_at && !s.parry_at);
    combat_feedback_update(&s,2,1130000000,0,&v);assert(!s.live && !s.guard && !s.parry_at);
    memset(pcm,0,sizeof pcm);combat_feedback_render(&s,pcm,4800,1130000000);for(int i=0;i<4800*4;i++)assert(pcm[i]==0);
    puts("PASS: Player-owned AS guard/parry bits, inactive layers, pause/wrong actor/bounds, transition-only pulses, rebuild grace, no stale actor/focus pulses, speaker isolation.");return 0;
}
