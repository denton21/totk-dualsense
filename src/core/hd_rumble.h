#pragma once
#include <stdint.h>

typedef struct { float amplitude_low, frequency_low, amplitude_high, frequency_high; } HdValue;
typedef struct {
    HdValue target[2];
    uint64_t received_ns[2];
    double phase[2][2];
    float amplitude[2][2], frequency[2][2];
} HdSynth;

void hd_set(HdSynth *s, int side, const HdValue *v, uint64_t now_ns);
void hd_render(HdSynth *s, float *interleaved4, int frames, uint64_t now_ns, float gain, float curve);
void hd_quiet(HdSynth *s);
