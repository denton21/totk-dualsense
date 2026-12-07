#include "heartbeat.h"
#include <math.h>
#include <stddef.h>

enum { PERIOD_SLOW = 1000000000, PERIOD_FAST = 450000000 };   // ns, at a quarter HP and at zero

static uint64_t period(const Heartbeat *h) {
    return (uint64_t)((float)PERIOD_SLOW - (float)(PERIOD_SLOW - PERIOD_FAST) * h->severity);
}

int heartbeat_update(Heartbeat *h, int32_t life, int32_t maximum, uint64_t now) {
    if (!h) return 0;
    // Strictly below a quarter: at exactly 25% the effect would be silent anyway.
    if (maximum <= 0 || life < 0 || life > maximum || (int64_t)life * 4 >= maximum) {
        h->live = 0; h->next_at = 0; h->beat_at = 0; h->severity = 0;
        return 0;
    }
    h->severity = 1 - (float)life / (.25f * (float)maximum);
    if (!h->live || !h->next_at) { h->next_at = now; h->beat_at = 0; }
    h->live = 1;
    return 1;
}

void heartbeat_render(Heartbeat *h, float *pcm, int frames, uint64_t now) {
    if (!h || !h->live || !pcm) return;
    const double tau = 6.283185307179586;
    const uint64_t step = 1000000000ull / 48000;
    const uint64_t gap = period(h);
    for (int i = 0; i < frames; i++) {
        uint64_t at = now + (uint64_t)i * step;
        if (!h->next_at) h->next_at = at;
        while (at >= h->next_at) { h->beat_at = h->next_at; h->next_at += gap; }
        if (!h->beat_at || at < h->beat_at) continue;
        uint64_t age = at - h->beat_at;
        float value = 0;
        for (int thump = 0; thump < 2; thump++) {
            uint64_t offset = thump ? 180000000ull : 0;
            if (age < offset) continue;
            double t = (double)(age - offset) / 1e9;
            if (t >= .20) continue;
            double decay = thump ? .030 : .045;
            value += (thump ? .55f : 1.f) * (float)(exp(-t / decay) * sin(tau * (thump ? 72 : 52) * t));
        }
        float amplitude = .16f * h->severity;
        pcm[4 * i + 2] += value * amplitude * .9f;
        pcm[4 * i + 3] += value * amplitude;
    }
}
