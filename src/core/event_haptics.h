#pragma once
#include <stdint.h>
typedef struct { float envelope,low,mid,grain,energy[3],sine[3],cosine[3]; int initialized; } EventVoice;
void event_voice_reset(EventVoice *voice);
void event_voice_render(EventVoice *voice,int profile,const float *planes,int stride,int channels,int frames,float volume,float *out_lr);
typedef struct { uint64_t actor,at; int32_t life,maximum; int live; } DamageTracker;
float damage_update(DamageTracker *tracker,uint64_t actor,uint64_t now,int live,int32_t life,int32_t maximum);
void damage_render(float *pcm,int frames,uint64_t now,uint64_t event,float severity);
