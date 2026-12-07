#include "limiter.h"
#include <assert.h>
#include <stdio.h>

static int close_to(float a, float b, float eps) { return a > b ? a - b <= eps : b - a <= eps; }

int main(void) {
    DsLimiter l = {1};
    limiter_reset(&l);
    assert(l.gain == 1);
    // A quiet block leaves the gain at unity.
    assert(limiter_gain(&l, .1f, 240, 48000, .72f, .1f) == 1);
    // A loud block is limited in the same block: ceiling / peak.
    float g = limiter_gain(&l, 1.44f, 240, 48000, .72f, .1f);
    assert(close_to(g, .5f, 1e-5f));
    // Release is gradual and monotonic, and never above what the current peak wants.
    float previous = g;
    for (int i = 0; i < 20; i++) {
        g = limiter_gain(&l, 0, 240, 48000, .72f, .1f);
        assert(g >= previous && g <= 1);
        previous = g;
    }
    assert(g > .5f && g < 1);
    // A new loud block pulls it back down immediately.
    assert(close_to(limiter_gain(&l, 1.44f, 240, 48000, .72f, .1f), .5f, 1e-5f));
    // Invalid inputs do not poison the state.
    assert(limiter_gain(&l, 0, -5, 0, -1, -1) >= 0 && l.gain > 0 && l.gain <= 1);
    assert(limiter_gain(NULL, 2, 240, 48000, .72f, .1f) == 1);
    DsLimiter bad = {0};
    assert(close_to(limiter_gain(&bad, 2, 240, 48000, .72f, .1f), .36f, 1e-5f));
    puts("PASS: limiter instant attack, monotonic release, re-attack and invalid-input recovery.");
    return 0;
}
