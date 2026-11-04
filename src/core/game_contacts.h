#pragma once
#include <stddef.h>
#include <stdint.h>

typedef int (*ContactRead)(uint64_t,void *,size_t);
typedef struct {
    uint64_t weapon,target,token;
    int weapon_kind,tree,material,flurry;
    char target_name[64];
} GameContactView;
typedef struct {
    uint64_t actor,weapon,target,token,at,impact_at;
    int live,weapon_kind,tree,material,flurry;
} ContactFeedback;
int game_contact_read(uint64_t actor,ContactRead read,GameContactView *view);
int contact_feedback_update(ContactFeedback *s,uint64_t actor,uint64_t now,int live,const GameContactView *view);
void contact_feedback_render(const ContactFeedback *s,float *pcm,int frames,uint64_t now);

typedef struct {
    uint64_t source,token;
    int result; // 1: blocked contact, 2: JustGuard contact; never an AS attempt/window.
    char source_name[64];
} GameGuardContactView;
typedef struct {
    uint64_t actor,source,token,at,impact_at;
    int live,last_result,result;
} GuardContactFeedback;
int game_guard_contact_read(uint64_t actor,ContactRead read,GameGuardContactView *view);
int guard_contact_update(GuardContactFeedback *s,uint64_t actor,uint64_t now,int live,const GameGuardContactView *view);
int guard_contact_trigger(const GuardContactFeedback *s,uint64_t now);
void guard_contact_render(const GuardContactFeedback *s,float *pcm,int frames,uint64_t now);
