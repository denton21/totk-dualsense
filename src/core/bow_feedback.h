#pragma once
#include <stdint.h>
typedef struct { double phase; float tension; } BowFeedback;
int bow_feedback_active(int game_key_held,int charge_valid,float charge);
void bow_feedback_render(BowFeedback *s,float *pcm,int frames,uint64_t now,int drawn,float charge,uint64_t confirmed_shot);
