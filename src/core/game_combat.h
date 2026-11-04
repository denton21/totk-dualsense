#pragma once
#include <stddef.h>
#include <stdint.h>
typedef int (*CombatRead)(uint64_t,void *,size_t);
typedef struct { int guard,parry; } GameCombatView;
typedef struct {
    uint64_t actor,at,last_guard,raise_at,parry_at;
    int live,guard,parry;
} CombatFeedback;
int game_combat_read(uint64_t actor,CombatRead read,GameCombatView *view);
void combat_feedback_update(CombatFeedback *s,uint64_t actor,uint64_t now,int live,const GameCombatView *view);
void combat_feedback_render(const CombatFeedback *s,float *pcm,int frames,uint64_t now);
