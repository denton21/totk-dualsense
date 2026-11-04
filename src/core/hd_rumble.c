#include "hd_rumble.h"
#include <math.h>
#include <string.h>

static float amplitude(float v) { return isfinite(v) && v > 0 ? fminf(v, 1) : 0; }
static float frequency(float v, float fallback) { return isfinite(v) && v >= 40 && v <= 1250 ? v : fallback; }

void hd_set(HdSynth *s, int side, const HdValue *v, uint64_t now_ns) {
    if (side < 0 || side > 1) return;
    s->target[side] = (HdValue){amplitude(v->amplitude_low), frequency(v->frequency_low, 160),
                               amplitude(v->amplitude_high), frequency(v->frequency_high, 320)};
    s->received_ns[side] = now_ns;
}

void hd_quiet(HdSynth *s) {
    s->received_ns[0] = s->received_ns[1] = 0;
    memset(s->amplitude, 0, sizeof s->amplitude);
}

void hd_render(HdSynth *s, float *pcm, int frames, uint64_t now_ns, float gain, float curve) {
    const double tau = 6.283185307179586;
    const float slew = 1.f - expf(-1.f / (48000 * .0015f)); // 1.5 ms envelope smoothing, continuous phase.
    gain=isfinite(gain)?fmaxf(0,fminf(gain,3)):0;
    curve=isfinite(curve)?fmaxf(.2f,fminf(curve,1.5f)):1;
    // Apply one gain to all four bands, preserving stereo and low/high ratios.
    // Weak Switch amplitudes otherwise fall below the DualSense actuator's perceptual range.
    float peak=0;
    for(int side=0;side<2;side++)if(s->received_ns[side] && now_ns>=s->received_ns[side] && now_ns-s->received_ns[side]<=250000000ull)
        peak=fmaxf(peak,fmaxf(s->target[side].amplitude_low,s->target[side].amplitude_high));
    float calibrated=peak>0?powf(peak,curve)/peak:1;
    for (int i = 0; i < frames; ++i) {
        uint64_t at = now_ns + (uint64_t)i * 1000000000ull / 48000;
        pcm[4*i] = pcm[4*i+1] = 0; // Speaker samples must come from identified game audio, never from haptic tones.
        for (int side = 0; side < 2; ++side) {
            int live = s->received_ns[side] && at >= s->received_ns[side] && at - s->received_ns[side] <= 250000000ull;
            HdValue v = s->target[side];
            float a[2] = {live ? v.amplitude_low : 0, live ? v.amplitude_high : 0};
            float f[2] = {frequency(v.frequency_low, 160), frequency(v.frequency_high, 320)};
            double sum = 0;
            for (int band = 0; band < 2; ++band) {
                s->amplitude[side][band] += (a[band]*gain*calibrated - s->amplitude[side][band]) * slew;
                s->phase[side][band] += tau * f[band] / 48000;
                if (s->phase[side][band] >= tau) s->phase[side][band] -= tau;
                sum += s->amplitude[side][band] * sin(s->phase[side][band]);
                s->frequency[side][band] = f[band];
            }
            // A conservative fixed headroom preserves amplitude ratios and both bands before a final safety bound.
            float sample = (float)sum * .32f;
            pcm[4*i+2+side] = fmaxf(-.85f, fminf(.85f, sample));
        }
    }
}
