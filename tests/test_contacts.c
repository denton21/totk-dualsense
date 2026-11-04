#include "game_contacts.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static unsigned char memory[0x10000];
static float pcm[4800*4],split[4800*4];
static int read_fake(uint64_t at,void *out,size_t n){if(at<0x10000000 || at+n>0x10010000)return 0;memcpy(out,memory+at-0x10000000,n);return 1;}
static void q(int at,uint64_t value){memcpy(memory+at,&value,8);}
static void d(int at,int value){memcpy(memory+at,&value,4);}
int main(void){
    q(0x218,0x10001000);memcpy(memory+0x1000,"Player",7);q(0x228,0x10001100);
    q(0x1330,0x10002000);q(0x2018,0x10000000);
    q(0x2028,0x10003000);d(0x2030,444);q(0x3040,0x10004000);d(0x3048,444);
    q(0x4218,0x10005000);memcpy(memory+0x5000,"Weapon_Lsword_168",17);q(0x4228,0x10005100);
    q(0x5528,0x10006000);q(0x6018,0x10004000);q(0x6058,0x10007000);
    d(0x7008,4);d(0x7018,1);q(0x7010,0x10007100);
    q(0x7138,0x2000001f7ull);q(0x7168,0x10008000);d(0x7170,1047);
    q(0x8040,0x10009000);d(0x8048,1047);q(0x9218,0x10009800);memcpy(memory+0x9800,"Obj_TreeBurned_A_01",19);
    GameContactView v,empty={0};
    assert(game_contact_read(0x10000000,read_fake,&v) && v.weapon==0x10004000 && v.target==0x10009000 && v.tree && v.weapon_kind==2 && v.token==0x2000001f7ull);
    q(0x9228,0x1000b000);q(0xb428,0x1000c000);q(0xc018,0x10009000);q(0xc050,0x1000d000);
    d(0xd008,4);d(0xd018,2);q(0xd010,0x1000e000);
    q(0xe1f8,0x2000001f7ull);d(0xe1e8,12);memory[0xe254]=1;q(0xe240,0x10003000);d(0xe248,444);
    assert(game_contact_read(0x10000000,read_fake,&v) && v.material==12);
    d(0xe248,445);assert(game_contact_read(0x10000000,read_fake,&v) && !v.material);d(0xe248,444);
    q(0xe1f8,0x2000001f6ull);assert(game_contact_read(0x10000000,read_fake,&v) && !v.material);q(0xe1f8,0x2000001f7ull);
    q(0xc018,0x10004000);assert(game_contact_read(0x10000000,read_fake,&v) && !v.material);q(0xc018,0x10009000);
    d(0xe1e8,0);assert(game_contact_read(0x10000000,read_fake,&v) && !v.material); // Undefined material remains generic.
    d(0x8048,1048);assert(game_contact_read(0x10000000,read_fake,&v) && !v.weapon);d(0x8048,1047);
    d(0x3048,445);assert(game_contact_read(0x10000000,read_fake,&v) && !v.weapon);d(0x3048,444);
    q(0x2018,0x10009000);assert(!game_contact_read(0x10000000,read_fake,&v));q(0x2018,0x10000000);
    q(0x6018,0x10009000);assert(!game_contact_read(0x10000000,read_fake,&v));q(0x6018,0x10004000);
    d(0x5ac,0x40);assert(!game_contact_read(0x10000000,read_fake,&v));d(0x5ac,0);
    memcpy(memory+0x1000,"Enemy",6);assert(!game_contact_read(0x10000000,read_fake,&v));memcpy(memory+0x1000,"Player",7);
    d(0x7018,5);assert(!game_contact_read(0x10000000,read_fake,&v));d(0x7018,0);
    assert(game_contact_read(0x10000000,read_fake,&v) && !v.weapon);d(0x7018,1);
    assert(game_contact_read(0x10000000,read_fake,&v));
    ContactFeedback s={0};
    assert(!contact_feedback_update(&s,1,1000000000,1,&empty));
    assert(contact_feedback_update(&s,1,1010000000,1,&v));
    assert(!contact_feedback_update(&s,1,1020000000,1,&v));
    assert(!contact_feedback_update(&s,1,1050000000,1,&empty));
    assert(!contact_feedback_update(&s,1,1080000000,1,&v));
    v.token+=2;assert(contact_feedback_update(&s,1,1200000000,1,&v));
    contact_feedback_render(&s,pcm,4800,1200000000);
    contact_feedback_render(&s,split,2400,1200000000);contact_feedback_render(&s,split+2400*4,2400,1250000000);
    double left=0,right=0;
    for(int i=0;i<4800;i++){
        assert(pcm[4*i]==0 && pcm[4*i+1]==0);left+=fabs(pcm[4*i+2]);right+=fabs(pcm[4*i+3]);
        for(int c=0;c<4;c++){assert(isfinite(pcm[4*i+c]) && fabs(pcm[4*i+c])<.24);assert(fabs(pcm[4*i+c]-split[4*i+c])<1e-5);}
    }
    assert(right>left && left>1);
    assert(!contact_feedback_update(&s,2,1210000000,1,&v) && !s.impact_at);
    assert(!contact_feedback_update(&s,2,1220000000,0,&v) && !s.live);
    memset(pcm,0,sizeof pcm);contact_feedback_render(&s,pcm,4800,1220000000);
    for(int i=0;i<4800*4;i++)assert(pcm[i]==0);
    assert(!contact_feedback_update(&s,2,1230000000,1,&v) && !s.impact_at);
    // Player incoming contact pool: second record is at +0x1c0, not the outgoing +0xa8 stride.
    q(0x1528,0x10002500);q(0x2518,0x10000000);q(0x2550,0x10002600);
    d(0x2608,4);d(0x2618,2);q(0x2610,0x10002800);
    memory[0x280b]=1;memory[0x2894]=1;q(0x2838,0x2000000b1ull);q(0x2880,0x10008000);d(0x2888,1047);
    memory[0x29cb]=3;q(0x29f8,0x2000000c8ull);q(0x2a28,0x10008000);d(0x2a30,1047);
    memset(memory+0x9800,0,64);memcpy(memory+0x9800,"Enemy_Bokoblin_Junior",sizeof "Enemy_Bokoblin_Junior");
    GameGuardContactView guard,none={0};
    assert(game_guard_contact_read(0x10000000,read_fake,&guard) && guard.result==2 && guard.source==0x10009000 && guard.token==0x2000000c8ull);
    memory[0x29cb]=0;assert(game_guard_contact_read(0x10000000,read_fake,&guard) && guard.result==1 && guard.token==0x2000000b1ull);
    memory[0x280b]=0;assert(game_guard_contact_read(0x10000000,read_fake,&guard) && !guard.result);memory[0x280b]=1;
    d(0x8048,1048);assert(game_guard_contact_read(0x10000000,read_fake,&guard) && !guard.result);d(0x8048,1047);
    q(0x2518,0x10009000);assert(!game_guard_contact_read(0x10000000,read_fake,&guard));q(0x2518,0x10000000);
    d(0x5ac,0x40);assert(!game_guard_contact_read(0x10000000,read_fake,&guard));d(0x5ac,0);
    d(0x2618,5);assert(!game_guard_contact_read(0x10000000,read_fake,&guard));d(0x2618,2);
    assert(game_guard_contact_read(0x10000000,read_fake,&guard) && guard.result==1);
    GuardContactFeedback block={0};
    assert(!guard_contact_update(&block,1,2000000000,1,&none));
    assert(guard_contact_update(&block,1,2010000000,1,&guard) && guard_contact_trigger(&block,2010000000)==1);
    assert(!guard_contact_update(&block,1,2020000000,1,&guard));
    assert(!guard_contact_update(&block,1,2050000000,1,&none));
    assert(!guard_contact_update(&block,1,2090000000,1,&guard) && !guard_contact_trigger(&block,2090000000));
    memset(pcm,0,sizeof pcm);guard_contact_render(&block,pcm,4800,2010000000);
    double normal85=0,normal245=0;
    for(int i=0;i<4800;i++){
        assert(pcm[4*i]==0 && pcm[4*i+1]==0 && isfinite(pcm[4*i+2]));
        assert(fabs(pcm[4*i+3]-.35f*pcm[4*i+2])<1e-6);
        normal85+=pcm[4*i+2]*sin(6.283185307179586*85*i/48000);normal245+=pcm[4*i+2]*sin(6.283185307179586*245*i/48000);
    }
    assert(normal85>3*fabs(normal245));
    guard.result=2;assert(guard_contact_update(&block,1,2100000000,1,&guard));
    assert(guard_contact_trigger(&block,2230000000)==2 && !guard_contact_trigger(&block,2250000000));
    guard.result=1;assert(!guard_contact_update(&block,1,2110000000,1,&guard));
    guard.result=2;assert(!guard_contact_update(&block,1,2120000000,1,&guard)); // No replay after downgrade/upgrade of the same contact.
    memset(pcm,0,sizeof pcm);memset(split,0,sizeof split);
    guard_contact_render(&block,pcm,4800,2100000000);
    guard_contact_render(&block,split,2400,2100000000);guard_contact_render(&block,split+2400*4,2400,2150000000);
    double perfect85=0,perfect245=0;
    for(int i=0;i<4800;i++){
        assert(pcm[4*i]==0 && pcm[4*i+1]==0 && fabs(pcm[4*i+2])<.31);
        assert(fabs(pcm[4*i+3]-.65f*pcm[4*i+2])<1e-6);
        perfect85+=pcm[4*i+2]*sin(6.283185307179586*85*i/48000);perfect245+=pcm[4*i+2]*sin(6.283185307179586*245*i/48000);
        for(int c=0;c<4;c++)assert(fabs(pcm[4*i+c]-split[4*i+c])<1e-5);
    }
    assert(perfect245>2*fabs(perfect85));
    assert(!guard_contact_update(&block,2,2130000000,1,&guard) && !block.impact_at);
    assert(!guard_contact_update(&block,2,2140000000,0,&guard) && !block.live && !guard_contact_trigger(&block,2140000000));
    memset(pcm,0,sizeof pcm);guard_contact_render(&block,pcm,4800,2140000000);for(int i=0;i<4800*4;i++)assert(pcm[i]==0);
    ContactFeedback texture={.live=1,.weapon_kind=1,.impact_at=3000000000ull};double wood_tail=0,metal_tail=0;
    int materials[]={7,12,16,17,18,19,20,22};
    for(unsigned m=0;m<sizeof materials/sizeof *materials;m++){
        texture.material=materials[m];memset(pcm,0,sizeof pcm);contact_feedback_render(&texture,pcm,4800,3000000000ull);
        double tail=0;
        for(int i=0;i<4800;i++){
            for(int c=0;c<4;c++)assert(isfinite(pcm[4*i+c]) && fabsf(pcm[4*i+c])<.82f);
            assert(pcm[4*i]==0 && pcm[4*i+1]==0);
            if(i>=1920)tail+=pcm[4*i+3]*pcm[4*i+3];
        }
        if(texture.material==16)wood_tail=tail;
        if(texture.material==12)metal_tail=tail;
    }
    assert(metal_tail>5*wood_tail); // Metal rings; wood damps. Not merely a volume preset.
    puts("PASS: owned melee contacts, matched receiving-body material/token/source, generation/owner/pause/bounds gates, no air-hit inference or repeated/stale pulses, distinct material decay, finite stereo tactile signal and silent speaker.");return 0;
}
