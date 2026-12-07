#include "effect_report.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static DsEffect build(DsEffectInput in) { DsEffect e; ds_effect_build(&e, &in); return e; }

int main(void) {
    // Defaults: speaker routing, hardware volume, trigger modes off, no resistance.
    DsEffect base = build((DsEffectInput){0});
    assert(base.data[0] == 0xac && base.data[1] == 0x80 && base.data[5] == 100);
    assert(base.data[7] == 0x30 && base.data[37] == 2);
    assert(base.data[10] == 5 && base.data[21] == 5);
    assert(base.data[11] == 0 && base.data[12] == 0 && base.data[22] == 0 && base.data[23] == 0);
    // A NULL input is the same as an all-zero one and a NULL output is ignored.
    DsEffect none; ds_effect_build(&none, NULL);
    assert(!memcmp(none.data, base.data, sizeof base.data));
    ds_effect_build(NULL, &(DsEffectInput){0});
    // Bow: R2 resists with the charge in a bounded range.
    DsEffect bow = build((DsEffectInput){.bow_active = 1, .bow_charge = .5f});
    assert(bow.data[10] == 1 && bow.data[11] == 30 && bow.data[12] == 22 + 34);
    assert(bow.data[21] == 5);
    assert(build((DsEffectInput){.bow_active = 1, .bow_charge = 5}).data[12] == 90);
    assert(build((DsEffectInput){.bow_active = 1, .bow_charge = -1}).data[12] == 22);
    // Guard contact: a block is strongest, a parry window next, a plain guard weakest.
    DsEffect block = build((DsEffectInput){.guard = 1, .guard_contact = 1});
    assert(block.data[21] == 1 && block.data[22] == 30 && block.data[23] == 42);
    assert(block.data[10] == 5);
    assert(build((DsEffectInput){.guard = 1, .guard_contact = 0, .parry = 1}).data[23] == 16);
    assert(build((DsEffectInput){.guard = 1, .guard_contact = 0}).data[23] == 28);
    // A JustGuard contact, a shield release or no guard leaves L2 at its default.
    assert(build((DsEffectInput){.guard = 1, .guard_contact = 2}).data[21] == 5);
    assert(build((DsEffectInput){.guard = 1, .guard_contact = 1, .shield_release = 1}).data[21] == 5);
    assert(build((DsEffectInput){.guard = 0, .guard_contact = 1}).data[21] == 5);
    // Both triggers at once.
    DsEffect both = build((DsEffectInput){.bow_active = 1, .bow_charge = 1, .guard = 1, .guard_contact = 1});
    assert(both.data[10] == 1 && both.data[21] == 1);
    puts("PASS: effect report defaults, bow resistance, guard/parry contact and independence of both triggers.");
    return 0;
}
