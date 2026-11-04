#pragma once
#include <stddef.h>
#include <stdint.h>
typedef int (*ResultRead)(uint64_t,void *,size_t);
typedef struct { uint64_t target;int success; } GameEvasionView;
typedef struct {
    uint64_t actor,target,at,dodge_at,break_at;
    int live,evasion_live,success,break_kind;
} ResultFeedback;
int game_evasion_read(uint64_t base,uint64_t actor,ResultRead read,GameEvasionView *view);
int game_break_notice(uint64_t base,uint64_t manager,int kind,int index,int accepted,ResultRead read);
int result_feedback_update(ResultFeedback *s,uint64_t actor,uint64_t now,int live,int valid,const GameEvasionView *view);
int result_feedback_break(ResultFeedback *s,uint64_t actor,uint64_t now,int kind);
int result_shield_release(const ResultFeedback *s,uint64_t now);
void result_feedback_render(const ResultFeedback *s,float *pcm,int frames,uint64_t now);
