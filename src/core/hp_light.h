#pragma once
#include <stdint.h>

enum { HP_LIGHT_HP = 0, HP_LIGHT_OFF, HP_LIGHT_STATIC };

// Maps Player HP to the DualSense lightbar color.
// Returns 0 when the values are unusable (nothing should be sent), else fills rgb with a
// continuous green -> amber -> red ramp and returns 1.
int hp_light_color(int32_t life, int32_t maximum, uint8_t rgb[3]);

// The color to send: HP follows health, with an optional pulse at or below 25%; OFF sends
// nothing; STATIC uses color. now_ns drives the pulse phase. Returns 0 when nothing should be
// sent, else fills rgb and returns 1.
int hp_light_frame(int mode, int pulse, int32_t life, int32_t maximum, const uint8_t color[3], uint64_t now_ns, uint8_t rgb[3]);
