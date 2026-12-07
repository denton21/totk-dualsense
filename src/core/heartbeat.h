#pragma once
#include <stdint.h>

// Low-health heartbeat: a lub-dub pair whose rate rises as HP falls below a quarter.
typedef struct {
    uint64_t next_at, beat_at;
    int live;
    float severity;
} Heartbeat;

// 1 while the heartbeat is active; severity grows from 0 at a quarter HP to 1 at zero.
int heartbeat_update(Heartbeat *h, int32_t life, int32_t maximum, uint64_t now);
// Adds the thumps to the haptic channels (2/3) of 48 kHz interleaved PCM.
void heartbeat_render(Heartbeat *h, float *pcm, int frames, uint64_t now);
