#include "limiter.h"
#include <math.h>

void limiter_reset(DsLimiter *limiter) { if (limiter) limiter->gain = 1; }

float limiter_gain(DsLimiter *limiter, float peak, int frames, float rate, float ceiling, float release_seconds) {
    if (!limiter) return 1;
    if (!isfinite(limiter->gain) || limiter->gain <= 0) limiter->gain = 1;
    if (!(peak >= 0) || !isfinite(peak)) peak = 0;
    if (!(ceiling > 0) || !isfinite(ceiling)) ceiling = 1;
    if (!(rate > 0) || !isfinite(rate)) rate = 48000;
    if (!(release_seconds > 0) || !isfinite(release_seconds)) release_seconds = .1f;
    if (frames < 0) frames = 0;
    float wanted = peak > ceiling ? ceiling / peak : 1;
    if (wanted < limiter->gain) limiter->gain = wanted;
    else limiter->gain = fminf(wanted, limiter->gain + (1 - limiter->gain) * (1 - expf(-frames / (rate * release_seconds))));
    return limiter->gain;
}
