#include "hp_light.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int near(int a, int b) { return a > b ? a - b <= 2 : b - a <= 2; }

int main(void) {
    uint8_t rgb[3], base[3];
    assert(!hp_light_color(10, 0, rgb));
    assert(!hp_light_color(-1, 10, rgb));
    assert(!hp_light_color(10, 10, NULL));
    // Full health is green, zero health is red, half is amber.
    assert(hp_light_color(24, 24, rgb) && rgb[0] < 10 && rgb[1] > 190 && rgb[2] < 60);
    assert(hp_light_color(12, 24, rgb) && rgb[0] > 225 && rgb[1] > 160 && rgb[2] < 10);
    assert(hp_light_color(0, 24, rgb) && rgb[0] > 225 && rgb[1] < 25 && rgb[2] < 20);
    // Over-healed values clamp to full and the ramp moves from green to red as health drops.
    uint8_t over[3], previous[3];
    assert(hp_light_color(30, 24, over));
    assert(near(over[0], 0) && near(over[1], 200) && near(over[2], 40));
    assert(hp_light_color(24, 24, previous));
    for (int life = 23; life >= 0; life--) {
        assert(hp_light_color(life, 24, rgb));
        assert(rgb[0] >= previous[0] && rgb[1] <= previous[1] + 1);
        previous[0] = rgb[0]; previous[1] = rgb[1]; previous[2] = rgb[2];
    }
    // Modes: off sends nothing, static sends its color, hp ignores the static one.
    const uint8_t blue[3] = {0, 0, 255};
    assert(!hp_light_frame(HP_LIGHT_OFF, 1, 24, 24, blue, 0, rgb));
    assert(hp_light_frame(HP_LIGHT_STATIC, 0, 0, 0, blue, 0, rgb) && !memcmp(rgb, blue, 3));
    assert(!hp_light_frame(HP_LIGHT_STATIC, 0, 24, 24, NULL, 0, rgb));
    assert(!hp_light_frame(HP_LIGHT_HP, 0, 10, 0, blue, 0, rgb));
    // The low-health pulse dims the base color and changes over time; full health never pulses.
    assert(hp_light_frame(HP_LIGHT_HP, 0, 3, 24, NULL, 0, base));
    uint8_t a[3], b[3];
    assert(hp_light_frame(HP_LIGHT_HP, 1, 3, 24, NULL, 0, a));
    assert(hp_light_frame(HP_LIGHT_HP, 1, 3, 24, NULL, 200000000ull, b));
    assert(memcmp(a, b, 3));
    for (int i = 0; i < 3; i++) assert(a[i] <= base[i]);
    assert(hp_light_frame(HP_LIGHT_HP, 1, 24, 24, NULL, 0, a) && hp_light_frame(HP_LIGHT_HP, 1, 24, 24, NULL, 200000000ull, b));
    assert(!memcmp(a, b, 3));
    puts("PASS: HP lightbar ramp green/amber/red, clamping, invalid values, monotonic colour, modes and low-health pulse.");
    return 0;
}
