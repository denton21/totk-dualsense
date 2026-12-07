#include "heartbeat.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void) {
    Heartbeat h = {0};
    float pcm[480 * 4];
    // A quarter HP or more is silent.
    assert(!heartbeat_update(&h, 3, 12, 0));
    assert(!heartbeat_update(&h, 12, 12, 0));
    assert(!heartbeat_update(&h, 5, 0, 0));
    for (int i = 0; i < 480; i++) pcm[4 * i + 2] = pcm[4 * i + 3] = 0;
    heartbeat_render(&h, pcm, 480, 0);
    for (int i = 0; i < 480; i++) assert(pcm[4 * i + 2] == 0 && pcm[4 * i + 3] == 0);
    // Below a quarter it starts at once; lower HP means a shorter period.
    assert(heartbeat_update(&h, 2, 12, 1000) && h.live && h.severity > .3f);
    Heartbeat low = {0};
    assert(heartbeat_update(&low, 1, 12, 1000) && low.severity > h.severity);
    // Render 2 s: the beat advances and produces haptic output, silent on the speaker.
    uint64_t first_next = h.next_at;
    for (int i = 0; i < 480; i++) pcm[4 * i + 2] = pcm[4 * i + 3] = 0;
    double energy = 0;
    for (int block = 0; block < 200; block++) {
        heartbeat_render(&h, pcm, 480, 1000 + (uint64_t)block * 480 * 1000000000ull / 48000);
        for (int i = 0; i < 480; i++) {
            energy += fabs(pcm[4 * i + 2]) + fabs(pcm[4 * i + 3]);
            assert(isfinite(pcm[4 * i + 2]) && isfinite(pcm[4 * i + 3]));
            assert(fabsf(pcm[4 * i + 2]) < 1 && fabsf(pcm[4 * i + 3]) < 1);
        }
    }
    assert(energy > 0 && h.next_at > first_next + 1000000000ull);
    // Recovery stops it.
    assert(!heartbeat_update(&h, 12, 12, 3000000000ull) && !h.live);
    // Degenerate calls are ignored.
    heartbeat_render(NULL, pcm, 480, 0);
    heartbeat_render(&h, NULL, 480, 0);
    puts("PASS: heartbeat threshold, severity/rate, continuous render, bounds and recovery.");
    return 0;
}
