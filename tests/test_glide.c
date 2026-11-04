#include "glide_feedback.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static unsigned char memory[0x10000];
static float pcm[4800*4],split[4800*4];
static int read_fake(uint64_t at,void *out,size_t n){if(at<0x10000000 || at+n>0x10010000)return 0;memcpy(out,memory+at-0x10000000,n);return 1;}
static void q(int at,uint64_t v){memcpy(memory+at,&v,8);}
static void d(int at,int v){memcpy(memory+at,&v,4);}
static double energy(int side){double v=0;for(int i=0;i<4800;i++)v+=pcm[4*i+2+side]*pcm[4*i+2+side];return v;}
int main(void){
    uint64_t base=0x7000000000ull;
    q(0,base+0x37977c8);q(8,0x10001000);q(0x1008,0x10002000);q(0x21f8,0x10003000);
    q(0x3218,0x10004000);memcpy(memory+0x4000,"Player",7);q(0x3228,0x10005000);
    q(0x53a8,0x10006000);q(0x6018,0x10003000);float velocity[3]={0,-3,8};memcpy(memory+0x6b28,velocity,12);
    GameGlide v,source={0};
    assert(game_glide_read(base,0x10000000,read_fake,&v) && v.actor==0x10003000 && v.velocity[2]==8);
    q(0,base+0x37977d0);assert(!game_glide_read(base,0x10000000,read_fake,&v));q(0,base+0x37977c8);
    q(0x6018,0x10007000);assert(!game_glide_read(base,0x10000000,read_fake,&v));q(0x6018,0x10003000);
    d(0x35ac,0x40);assert(!game_glide_read(base,0x10000000,read_fake,&v));d(0x35ac,0);
    memcpy(memory+0x4000,"Enemy_",7);assert(!game_glide_read(base,0x10000000,read_fake,&v));memcpy(memory+0x4000,"Player",7);
    float bad=NAN;memcpy(memory+0x6b28,&bad,4);assert(!game_glide_read(base,0x10000000,read_fake,&v));memcpy(memory+0x6b28,velocity,12);
    assert(game_glide_read(base,0x10000000,read_fake,&v));
    game_glide_observe(&source,&v,1,1000000000);assert(source.active && source.entered==1000000000);
    game_glide_observe(&source,&v,2,1010000000);assert(source.active && source.entered==1000000000);
    GlideFeedback s={0};GameGlide empty={0};
    assert(!glide_feedback_update(&s,v.actor,1010000000,1,&source) && s.active && !s.open_at); // Connection mid-flight.
    assert(!glide_feedback_update(&s,v.actor,1020000000,0,&source) && !s.live);
    assert(!glide_feedback_update(&s,v.actor,1030000000,1,&empty));
    game_glide_observe(&source,&v,1,1040000000);assert(glide_feedback_update(&s,v.actor,1040000000,1,&source)==1 && s.open_at);
    assert(!glide_feedback_update(&s,v.actor,1050000000,1,&source));
    s.open_at=0;GlideFeedback partial=s;
    glide_feedback_render(&s,pcm,4800,1240000000);double moving=energy(0);assert(moving>8);
    glide_feedback_render(&partial,split,2400,1240000000);glide_feedback_render(&partial,split+2400*4,2400,1290000000);
    for(int i=0;i<4800*4;i++){assert(isfinite(pcm[i]) && fabsf(pcm[i])<.25f && fabsf(pcm[i]-split[i])<.00001f);if(i%4<2)assert(pcm[i]==0);}
    printf("Glider moving RMS %.4f, carrier %.1f/%.1f/%.1f Hz\n",sqrt(moving/4800),s.render_hz[0],s.render_hz[1],s.render_hz[2]);
    GlideFeedback descending=s;descending.speed=3;descending.horizontal=0;descending.descent=3;descending.render_gain=0;
    memset(pcm,0,sizeof pcm);glide_feedback_render(&descending,pcm,4800,1240000000);assert(moving>2*energy(0) && descending.render_hz[0]<s.render_hz[0]);
    GlideFeedback accelerate=s;accelerate.acceleration=10;memset(pcm,0,sizeof pcm);
    glide_feedback_render(&accelerate,pcm,4800,1340000000);assert(accelerate.render_hz[2]>s.render_hz[2]+10 && accelerate.render_gain>s.render_gain);
    source.velocity[0]=3;source.velocity[2]=7;source.seen=1090000000;
    glide_feedback_update(&s,v.actor,1090000000,1,&source);assert(s.turn>0);
    memset(pcm,0,sizeof pcm);glide_feedback_render(&s,pcm,4800,1240000000);assert(energy(0)>energy(1));
    float previous_acceleration=fabsf(s.acceleration);source.seen=1190000000;glide_feedback_update(&s,v.actor,1190000000,1,&source);assert(fabsf(s.acceleration)<previous_acceleration); // Constant measured velocity is not acceleration.
    game_glide_observe(&source,&v,3,1400000000);assert(glide_feedback_update(&s,v.actor,1400000000,1,&source)==-1 && !s.active);
    memset(pcm,0,sizeof pcm);glide_feedback_render(&s,pcm,4800,1400000000);
    memset(pcm,0,sizeof pcm);glide_feedback_render(&s,pcm,4800,1500000000);assert(energy(0)<.01 && energy(1)<.01);
    memset(pcm,0,sizeof pcm);glide_feedback_render(&s,pcm,4800,1600000000);assert(energy(0)<.0000001);
    game_glide_observe(&source,&v,1,1700000000);assert(glide_feedback_update(&s,v.actor,1700000000,1,&source)==1);
    s.close_at=0;assert(!glide_feedback_update(&s,v.actor,1960000000,1,&source) && !s.active && !s.close_at);
    memset(pcm,0,sizeof pcm);glide_feedback_render(&s,pcm,4800,2100000000);assert(energy(0)<.00001);
    assert(!glide_feedback_update(&s,v.actor+8,2200000000,1,&source) && !s.active && !s.open_at);
    memset(pcm,0,sizeof pcm);glide_feedback_render(&s,pcm,4800,2200000000);assert(energy(0)==0);
    puts("PASS: real Player parasail lifecycle, type/owner/pause/velocity gates, speed and turn response, no stale opening, callback expiry, quiet pause, silent speaker and continuous finite tactile PCM.");return 0;
}
