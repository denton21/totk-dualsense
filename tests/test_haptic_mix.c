#include "haptic_mix.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void block(float *pcm, int frames, float hz, float amplitude) {
    for (int i = 0; i < frames; i++) {
        float value = amplitude * sinf(6.283185307179586f * hz * (float)i / 48000.f);
        pcm[4 * i] = pcm[4 * i + 1] = 0;
        pcm[4 * i + 2] = pcm[4 * i + 3] = value;
    }
}

int main(void) {
    enum { FRAMES = 480 };
    float pcm[FRAMES * 4];
    HapticMix mix;
    // Quiet input keeps both bands at unity.
    haptic_mix_reset(&mix);
    block(pcm, FRAMES, 100, .01f);
    haptic_mix_process(&mix, pcm, FRAMES);
    for (int side = 0; side < 2; side++) for (int band = 0; band < 2; band++) assert(mix.limiter[side][band].gain == 1);
    assert(mix.min_gain == 1 && mix.gain_count > 0);
    // A constant offset is removed by the DC blocker (slow, about 15 Hz).
    haptic_mix_reset(&mix);
    for (int b = 0; b < 10; b++) {
        for (int i = 0; i < FRAMES; i++) pcm[4 * i + 2] = pcm[4 * i + 3] = .5f;
        haptic_mix_process(&mix, pcm, FRAMES);
    }
    assert(fabsf(pcm[4 * (FRAMES - 1) + 2]) < .02f && fabsf(pcm[4 * (FRAMES - 1) + 3]) < .02f);
    // A strong low-frequency rumble limits the low band while the high band stays open.
    haptic_mix_reset(&mix);
    block(pcm, FRAMES, 60, .9f);
    haptic_mix_process(&mix, pcm, FRAMES);
    for (int side = 0; side < 2; side++) {
        assert(mix.limiter[side][0].gain < .9f);
        assert(mix.limiter[side][1].gain > mix.limiter[side][0].gain);
    }
    assert(mix.min_gain < 1 && mix.gain_sum > 0);
    float peak = 0;
    for (int i = 0; i < FRAMES * 4; i++) peak = fmaxf(peak, fabsf(pcm[i]));
    assert(peak <= .95f);
    // Speaker channels are untouched.
    for (int i = 0; i < FRAMES; i++) assert(pcm[4 * i] == 0 && pcm[4 * i + 1] == 0);
    // Reset clears the filters, the limiters and the telemetry.
    haptic_mix_reset(&mix);
    assert(mix.min_gain == 1 && mix.gain_count == 0 && mix.gain_sum == 0);
    assert(mix.limiter[0][0].gain == 1 && mix.dc_out[0] == 0 && mix.low_state[1] == 0);
    // Degenerate calls are ignored.
    haptic_mix_process(NULL, pcm, FRAMES);
    haptic_mix_process(&mix, NULL, FRAMES);
    haptic_mix_process(&mix, pcm, 0);
    puts("PASS: haptic mix DC blocking, two-band limiting, high-band preservation, bounded output, speaker isolation and reset.");
    return 0;
}
