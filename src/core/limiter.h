#pragma once

// Peak limiter: instant attack to the ceiling, exponential release toward unity.
typedef struct { float gain; } DsLimiter;

void limiter_reset(DsLimiter *limiter);
// Takes the peak of one block and returns the gain to apply to it. rate is the output sample
// rate; release_seconds is the time constant of the recovery.
float limiter_gain(DsLimiter *limiter, float peak, int frames, float rate, float ceiling, float release_seconds);
