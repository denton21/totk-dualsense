#include "heal_feedback.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void) {
    HealFeedback s = {0};
    float pcm[480 * 4];
    // The first valid reading is a baseline, never an event.
    assert(!heal_feedback_update(&s, 12, 12, 1000));
    // A rise triggers once with its amount and time.
    assert(heal_feedback_update(&s, 15, 12 + 3, 2000));
    assert(s.amount == 3 && s.container == 1 && s.at == 2000);
    // No change, or a drop, does not trigger.
    assert(!heal_feedback_update(&s, 15, 15, 3000));
    assert(!heal_feedback_update(&s, 9, 15, 4000));
    assert(heal_feedback_update(&s, 13, 15, 5000) && s.amount == 4 && s.container == 0);
    // A new container alone triggers with no HP amount.
    assert(heal_feedback_update(&s, 13, 16, 6000) && s.container == 1 && s.amount == 0);
    // Invalid readings clear the baseline; the next valid one is not a heal.
    assert(!heal_feedback_update(&s, 20, 0, 7000));
    assert(!heal_feedback_update(&s, 20, 20, 8000));
    // Rendering is stereo haptic only, silent on the speaker, and expires.
    HealFeedback event = {0};
    heal_feedback_update(&event, 10, 20, 0);
    heal_feedback_update(&event, 14, 20, 48000);
    for (int i = 0; i < 480; i++) pcm[4 * i] = (float)i, pcm[4 * i + 1] = -(float)i, pcm[4 * i + 2] = pcm[4 * i + 3] = 0;
    heal_feedback_render(&event, pcm, 480, 48000);
    int moved = 0;
    for (int i = 0; i < 480; i++) {
        assert(pcm[4 * i] == (float)i && pcm[4 * i + 1] == -(float)i);
        moved |= fabsf(pcm[4 * i + 2]) > 0 || fabsf(pcm[4 * i + 3]) > 0;
    }
    assert(moved);
    for (int i = 0; i < 480; i++) pcm[4 * i + 2] = pcm[4 * i + 3] = 0;
    heal_feedback_render(&event, pcm, 480, 48000 + 300000000ull);
    for (int i = 0; i < 480; i++) assert(pcm[4 * i + 2] == 0 && pcm[4 * i + 3] == 0);
    // No event: silent.
    HealFeedback none = {0};
    for (int i = 0; i < 480; i++) pcm[4 * i + 2] = pcm[4 * i + 3] = 0;
    heal_feedback_render(&none, pcm, 480, 0);
    for (int i = 0; i < 480; i++) assert(pcm[4 * i + 2] == 0 && pcm[4 * i + 3] == 0);
    puts("PASS: heal detection baseline/rise/container/invalid readings and haptic-only expiring render.");
    return 0;
}
