#pragma once
#include <stdint.h>

// The 47-byte DualSense output report that SDL_SendGamepadEffect takes: speaker routing,
// adaptive triggers and the default touchpad light. The lightbar is set separately
// (SDL_SetGamepadLED) so its color does not depend on this report.
typedef struct { uint8_t data[47]; } DsEffect;

typedef struct {
    int bow_active;     // the bowstring is in hand: R2 resists
    float bow_charge;   // 0..1
    int guard;          // shield raised in the live world
    int parry;          // parry window open
    int guard_contact;  // 0 none, 1 blocked, 2 JustGuard
    int shield_release; // the shield was just broken or released
} DsEffectInput;

void ds_effect_build(DsEffect *out, const DsEffectInput *in);
