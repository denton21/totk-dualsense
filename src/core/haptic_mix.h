#pragma once
#include <stdint.h>
#include "limiter.h"

// Haptic sources of one rendered block, in mixing order. Each belongs to a user gain group.
enum {
    HAPTIC_SOURCE_HD, HAPTIC_SOURCE_BOW, HAPTIC_SOURCE_DAMAGE, HAPTIC_SOURCE_COMBAT, HAPTIC_SOURCE_CONTACT,
    HAPTIC_SOURCE_GUARD, HAPTIC_SOURCE_RESULT, HAPTIC_SOURCE_GLIDE, HAPTIC_SOURCE_VEHICLE, HAPTIC_SOURCE_HEAL,
    HAPTIC_SOURCE_HEART, HAPTIC_SOURCE_EVENT, HAPTIC_SOURCE_COUNT
};
enum { HAPTIC_GROUP_HD, HAPTIC_GROUP_EVENT, HAPTIC_GROUP_COMBAT, HAPTIC_GROUP_BACKGROUND, HAPTIC_GROUP_COUNT };

// DC blocker and two-band limiter for the summed haptic signal (channels 2/3 of the
// 4-channel USB stream). The low band keeps a slower release, so a heavy rumble does not
// pump the high-frequency detail (edges, parries, material grain) away.
typedef struct {
    float dc_in[2], dc_out[2];
    float low_state[2];
    DsLimiter limiter[2][2];   // side, band: 0 low, 1 high
    float min_gain, gain_sum;
    uint64_t gain_count;
} HapticMix;

void haptic_mix_reset(HapticMix *mix);
// Processes interleaved 4-channel PCM in place; only channels 2 and 3 (haptics) change.
void haptic_mix_process(HapticMix *mix, float *pcm, int frames);
