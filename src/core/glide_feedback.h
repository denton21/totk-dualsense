#pragma once
#include <stddef.h>
#include <stdint.h>
typedef int (*GlideRead)(uint64_t,void *,size_t);
typedef struct {
    uint64_t actor,action,seen,entered,closed;
    float velocity[3];
    int active;
} GameGlide;
typedef struct {
    uint64_t actor,at,seen,flight_at,end_at,open_at,close_at;
    float speed,horizontal,descent,acceleration,turn,velocity[3];
    float render_gain,render_turn,render_hz[3];
    double phase[3];
    int live,active;
} GlideFeedback;
int game_glide_read(uint64_t base,uint64_t action,GlideRead read,GameGlide *sample);
void game_glide_observe(GameGlide *source,const GameGlide *sample,int phase,uint64_t now);
int glide_feedback_update(GlideFeedback *s,uint64_t actor,uint64_t now,int live,const GameGlide *source);
void glide_feedback_render(GlideFeedback *s,float *pcm,int frames,uint64_t now);
