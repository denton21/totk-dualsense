#include "heal_feedback.h"
#include <math.h>

int heal_feedback_update(HealFeedback *s, int32_t life, int32_t maximum, uint64_t now) {
    if (!s) return 0;
    if (maximum <= 0 || life < 0 || life > maximum) { s->live = 0; return 0; }
    int rise = s->live && life > s->last_life ? life - s->last_life : 0;
    int container = s->live && maximum > s->last_maximum;
    s->last_life = life; s->last_maximum = maximum; s->live = 1;
    if (!rise && !container) return 0;
    s->at = now; s->amount = rise > 0 ? rise : 0; s->container = container;
    return 1;
}

void heal_feedback_render(const HealFeedback *s, float *pcm, int frames, uint64_t now) {
    if (!s || !s->live || !s->at || !pcm) return;
    const double tau = 6.283185307179586;
    float gain = fminf(.05f + .01f * (float)s->amount, .14f) * (s->container ? 1.4f : 1);
    for (int i = 0; i < frames; i++) {
        uint64_t at = now + (uint64_t)i * 1000000000ull / 48000;
        if (at < s->at || at - s->at >= 260000000ull) continue;
        double age = (at - s->at) / 1e9;
        float envelope = (float)(fmin(age / .02, 1) * exp(-age / .09));
        // Two voices rising together: warm, not a game rumble.
        float value = gain * envelope * (float)(sin(tau * (170 + 60 * age) * age) + .45 * sin(tau * (255 + 90 * age) * age));
        pcm[4 * i + 2] += value * .7f;
        pcm[4 * i + 3] += value;
    }
}
