#include "haptic_mix.h"
#include <math.h>
#include <string.h>

enum { CHUNK = 256 };
static float split_coefficient(void) {
    static float coefficient;
    if (!coefficient) coefficient = 1 - expf(-6.283185307179586f * 120.f / 48000.f);   // one-pole split at 120 Hz
    return coefficient;
}

void haptic_mix_reset(HapticMix *mix) {
    if (!mix) return;
    memset(mix, 0, sizeof *mix);
    for (int side = 0; side < 2; side++)
        for (int band = 0; band < 2; band++) limiter_reset(&mix->limiter[side][band]);
    mix->min_gain = 1;
}

void haptic_mix_process(HapticMix *mix, float *pcm, int frames) {
    if (!mix || !pcm || frames <= 0) return;
    const float coefficient = split_coefficient();
    for (int at = 0; at < frames; at += CHUNK) {
        int n = frames - at < CHUNK ? frames - at : CHUNK;
        float low[2][CHUNK], high[2][CHUNK], peak[2][2] = {{0}};
        for (int i = 0; i < n; i++) for (int side = 0; side < 2; side++) {
            float x = pcm[4 * (at + i) + 2 + side];
            // DC blocker (about 15 Hz) keeps offsets out of the actuator.
            float y = x - mix->dc_in[side] + .998f * mix->dc_out[side];
            mix->dc_in[side] = x; mix->dc_out[side] = y;
            mix->low_state[side] += (y - mix->low_state[side]) * coefficient;
            low[side][i] = mix->low_state[side]; high[side][i] = y - low[side][i];
            peak[side][0] = fmaxf(peak[side][0], fabsf(low[side][i]));
            peak[side][1] = fmaxf(peak[side][1], fabsf(high[side][i]));
        }
        for (int side = 0; side < 2; side++) for (int band = 0; band < 2; band++) {
            float gain = limiter_gain(&mix->limiter[side][band], peak[side][band], n, 48000.f,
                                      band ? .35f : .55f, band ? .03f : .08f);
            if (gain < mix->min_gain) mix->min_gain = gain;
            mix->gain_sum += gain; mix->gain_count++;
        }
        for (int i = 0; i < n; i++) for (int side = 0; side < 2; side++) {
            float value = low[side][i] * mix->limiter[side][0].gain + high[side][i] * mix->limiter[side][1].gain;
            pcm[4 * (at + i) + 2 + side] = fmaxf(-.95f, fminf(.95f, value));
        }
    }
}
