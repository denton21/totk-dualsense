#include "game_results.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static unsigned char memory[0x10000];
static float pcm[4800*4],split[4800*4];
static const uint64_t base=0x7000000000ull;
static int read_fake(uint64_t at,void *out,size_t n){
    if(at==base+0x395e090 && n==8){uint64_t v=0x10000100;memcpy(out,&v,8);return 1;}
    if(at==base+0x395ea40 && n==8){uint64_t v=0x10000200;memcpy(out,&v,8);return 1;}
    if(at<0x10000000 || at+n>0x10010000)return 0;
    memcpy(out,memory+at-0x10000000,n);return 1;
}
static void q(int at,uint64_t v){memcpy(memory+at,&v,8);}
static void d(int at,int v){memcpy(memory+at,&v,4);}
static double energy(int side){double v=0;for(int i=0;i<4800;i++)v+=pcm[4*i+2+side]*pcm[4*i+2+side];return v;}
int main(void){
    q(0x218,0x10001000);memcpy(memory+0x1000,"Player",7);q(0x228,0x10002000);
    q(0x2268,0x10003000);q(0x3018,0x10000000);q(0x23a8,0x10004000);q(0x4018,0x10000000);
    q(0x4ac8,0x10005000);d(0x4ad0,42);q(0x5040,0x10006000);d(0x5048,42);
    q(0x100,0x10008000);q(0xb1d0,0x1000c038);q(0xc040,0x1000b1c8);q(0xc030,0x10003000);
    q(0xc010,0x10005000);d(0xc018,42);memory[0xc02c]=1;
    GameEvasionView v;
    assert(game_evasion_read(base,0x10000000,read_fake,&v) && !v.success); // Available window, no successful dodge.
    memory[0xc02c]=3;assert(game_evasion_read(base,0x10000000,read_fake,&v) && v.success && v.target==0x10006000);
    d(0x5048,43);assert(!game_evasion_read(base,0x10000000,read_fake,&v));d(0x5048,42);
    d(0x4ad0,43);assert(!game_evasion_read(base,0x10000000,read_fake,&v));d(0x4ad0,42);
    q(0x3018,0x10006000);assert(!game_evasion_read(base,0x10000000,read_fake,&v));q(0x3018,0x10000000);
    q(0x4018,0x10006000);assert(!game_evasion_read(base,0x10000000,read_fake,&v));q(0x4018,0x10000000);
    d(0x5ac,0x40);assert(!game_evasion_read(base,0x10000000,read_fake,&v));d(0x5ac,0);
    q(0xc030,0x10007000);q(0xc040,0x1000c038);assert(!game_evasion_read(base,0x10000000,read_fake,&v)); // Corrupt cycle bounded.
    q(0xc040,0x1000b1c8);assert(game_evasion_read(base,0x10000000,read_fake,&v) && !v.success);q(0xc030,0x10003000);
    assert(game_evasion_read(base,0x10000000,read_fake,&v) && v.success);
    q(0x200,0x1000d000);q(0xd610,0x1000e000);memory[0xe001]=1;d(0xe004,3);d(0xe158,4);
    assert(game_break_notice(base,0x1000e000,4,2,1,read_fake)==2);
    assert(!game_break_notice(base,0x1000e000,4,2,0,read_fake));
    assert(!game_break_notice(base,0x1000e000,1,2,1,read_fake)); // Wear warning, never a break.
    assert(!game_break_notice(base,0x1000e000,4,8,1,read_fake));
    assert(!game_break_notice(base,0x1000e000,3,2,1,read_fake)); // Accepted slot must match request.
    assert(!game_break_notice(base,0x1000f000,4,2,1,read_fake)); // Different manager.
    d(0xe004,2);assert(!game_break_notice(base,0x1000e000,4,2,1,read_fake));d(0xe004,3);
    for(int kind=3;kind<=5;kind++){d(0xe158,kind);assert(game_break_notice(base,0x1000e000,kind,2,1,read_fake)==kind-2);}
    ResultFeedback s={0};GameEvasionView none={0};
    assert(!result_feedback_update(&s,1,1000000000,1,1,&v) && !s.dodge_at); // Initial/recovered snapshot is a baseline.
    assert(!result_feedback_update(&s,1,1010000000,1,1,&none));
    assert(result_feedback_update(&s,1,1020000000,1,1,&v));
    assert(!result_feedback_update(&s,1,1030000000,1,1,&v));
    result_feedback_render(&s,pcm,4800,1020000000);assert(energy(0)>1 && energy(1)>1);
    result_feedback_render(&s,split,2400,1020000000);result_feedback_render(&s,split+2400*4,2400,1070000000);
    for(int i=0;i<4800*4;i++){assert(isfinite(pcm[i]));assert(fabsf(pcm[i]-split[i])<.00001f);if(i%4<2)assert(pcm[i]==0);}
    assert(!result_feedback_update(&s,1,1040000000,1,0,&none));
    assert(!result_feedback_update(&s,1,1050000000,1,1,&v)); // No replay after a failed read.
    assert(!result_feedback_break(&s,2,1100000000,2));
    assert(result_feedback_break(&s,1,1100000000,2) && result_shield_release(&s,1100000000));
    assert(!result_feedback_break(&s,1,1110000000,2));
    assert(!result_shield_release(&s,1250000000));
    s.dodge_at=0;memset(pcm,0,sizeof pcm);result_feedback_render(&s,pcm,4800,1100000000);assert(energy(0)>5*energy(1));
    memset(pcm,0,sizeof pcm);assert(result_feedback_break(&s,1,1300000000,1));result_feedback_render(&s,pcm,4800,1300000000);assert(energy(1)>5*energy(0));
    for(int i=0;i<4800*4;i++){assert(isfinite(pcm[i]) && fabsf(pcm[i])<.82f);if(i%4<2)assert(pcm[i]==0);}
    assert(!result_feedback_update(&s,1,1310000000,0,1,&v) && !s.live && !result_shield_release(&s,1310000000));
    memset(pcm,0,sizeof pcm);result_feedback_render(&s,pcm,4800,1310000000);for(int i=0;i<4800*4;i++)assert(pcm[i]==0);
    assert(!result_feedback_update(&s,2,1320000000,1,1,&v) && !s.dodge_at && !s.break_at);
    puts("PASS: consumed dodge versus available window, matching Player/target generations, bounded registry, accepted break queue versus wear/rejection, no stale replay, channel isolation, finite deterministic tactile rendering.");return 0;
}
