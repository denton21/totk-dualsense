#include "hp_light.h"
#include <math.h>
#include <string.h>

static float mix(float a, float b, float t) { return a + (b - a) * t; }
static uint8_t byte(float value) { return (uint8_t)(value + .5f); }

int hp_light_color(int32_t life, int32_t maximum, uint8_t rgb[3]) {
    if (!rgb || maximum <= 0 || life < 0) return 0;
    float ratio = (float)life / (float)maximum;
    if (ratio > 1) ratio = 1;
    // Three stops, constant brightness: green at full health, amber at half, red at zero.
    static const float stops[3][3] = {{0, 200, 40}, {235, 170, 0}, {235, 15, 10}};
    float t = ratio >= .5f ? (1 - ratio) * 2 : 1 + (.5f - ratio) * 2;
    int from = t < 1 ? 0 : 1;
    float k = t - (float)from;
    for (int i = 0; i < 3; i++) rgb[i] = byte(mix(stops[from][i], stops[from + 1][i], k));
    return 1;
}

int hp_light_frame(int mode, int pulse, int32_t life, int32_t maximum, const uint8_t color[3], uint64_t now_ns, uint8_t rgb[3]) {
    if (!rgb || mode == HP_LIGHT_OFF) return 0;
    if (mode == HP_LIGHT_STATIC) {
        if (!color) return 0;
        memcpy(rgb, color, 3);
        return 1;
    }
    if (!hp_light_color(life, maximum, rgb)) return 0;
    // A slow breath at low health: at most a quarter of the maximum.
    if (pulse && maximum > 0 && (int64_t)life * 4 <= maximum) {
        double phase = (double)(now_ns % 800000000ull) / 800000000.0 * 6.283185307179586;
        float level = .55f + .45f * (float)(.5 + .5 * sin(phase));
        for (int i = 0; i < 3; i++) rgb[i] = (uint8_t)(rgb[i] * level + .5f);
    }
    return 1;
}
