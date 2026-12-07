#pragma once
#include <stdint.h>

// Player recovery: a HP rise between two valid readings, or a new heart container.
typedef struct {
    int32_t last_life, last_maximum;
    uint64_t at;
    int amount, container, live;
} HealFeedback;

// 1 when HP or the maximum rose since the previous valid reading (fills the event).
int heal_feedback_update(HealFeedback *s, int32_t life, int32_t maximum, uint64_t now);
// Soft rising recovery texture; writes only the haptic channels (2/3).
void heal_feedback_render(const HealFeedback *s, float *pcm, int frames, uint64_t now);
