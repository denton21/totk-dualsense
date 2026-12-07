#include "effect_report.h"
#include <math.h>
#include <string.h>

void ds_effect_build(DsEffect *out, const DsEffectInput *in) {
    if (!out) return;
    DsEffectInput none = {0};
    if (!in) in = &none;
    uint8_t *d = out->data;
    memset(d, 0, sizeof out->data);
    // Speaker routing on, hardware speaker volume 100, trigger modes 5 (off) by default.
    d[0] = 0xac; d[1] = 0x80; d[5] = 100; d[7] = 0x30; d[37] = 2; d[10] = d[21] = 5;
    if (in->bow_active) {
        float charge = isfinite(in->bow_charge) ? in->bow_charge : 0;
        charge = charge < 0 ? 0 : charge > 1 ? 1 : charge;
        d[10] = 1; d[11] = 30; d[12] = (uint8_t)(22 + 68 * charge);
    }
    if (in->guard && !in->shield_release && in->guard_contact != 2) {
        d[21] = 1; d[22] = 30;
        d[23] = in->guard_contact == 1 ? 42 : in->parry ? 16 : 28;
    }
}
