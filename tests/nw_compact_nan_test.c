/* NaN and infinity guards of the compact codec's encoder (dce_compact.c clamp_round, axes_pack), built with the MP image's float flags.
 * `x - x == 0` is folded to true under -ffinite-math-only (-ffast-math), so the guards must be compiled without it (mk/mp.mk, dce_compact.o).
 * Driven by tests/test_nw_compact_nan.py: exit 0 and "NAN GUARD OK" when every check holds. Fixed inputs, no randomness. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "dce_compact.h"

static float from_bits(uint32_t bits) { float f; memcpy(&f, &bits, 4); return f; }

int main(void) {
    const float nan_value = from_bits(0x7fc00000u), inf_value = from_bits(0x7f800000u), ninf_value = from_bits(0xff800000u);
    const float forward_nan[3] = {nan_value, 0.0f, 0.0f}, forward_default[3] = {1.0f, 0.0f, 0.0f}, up[3] = {0.0f, 0.0f, 1.0f};
    unsigned failures = 0, checks = 0;
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failures; printf("FAIL line %u: %s\n", (unsigned)__LINE__, #expr); } } while (0)
    /* a position that is not a number or infinite quantizes to 0 (clamp_round), never to a converted float */
    CHECK(dce_position_quantize(nan_value) == 0);
    CHECK(dce_position_quantize(inf_value) == 0);
    CHECK(dce_position_quantize(ninf_value) == 0);
    /* a forward axis that is not a number packs as the default forward (axes_pack's first guard) */
    CHECK(dce_axes_pack(forward_nan, up) == dce_axes_pack(forward_default, up));
    printf("compact NaN guards: %u failures / %u checks\n", failures, checks);
    if (!failures) printf("NAN GUARD OK\n");
    return failures ? 1 : 0;
}
