/* F-TORCH-C (NORMAL MAPS multi-pass): the one palette of the grey term maps, and the inverted copy that replaces the second palette.
 * A grey map holds 0.5 + 0.5 v / m as a byte k. The positive half of a term reads it through P(k) = [2k/255 - 1]+. The negative half used to read it through a second palette Q(k) = [1 - 2k/255]+, which needed
 * a second 256 entry PAL8 bank: a level has none (bank 0 is the held skull's map on every campaign map, bank 1 holds the HUD / subtitle / dossier 4 bit palettes, bank 2 the sun ramp, bank 3 is the one this
 * palette takes; b40 / c40's volume light has bank 3 and so no multi-pass). Q(k) = P(255 - k) for every k (the ramp below, bit for bit), so the negative half of a cross term is the same palette read through the
 * INVERTED map (255 - k), kept as three more maps per material (NxNy, NxNz, NyNz; a square is never negative). The PVR looks the palette up before it filters, so a bilinear sample of the inverted map is the
 * sample Q gave (tests/torch_c_palette_test.c). Ruled by Lead 2026-11-30 (Option A); Cortana checks it with a render.
 * Host-testable: only the ramp, no hardware. */
#ifndef DCE_TORCH_C_PALETTE_H
#define DCE_TORCH_C_PALETTE_H

#include <stdint.h>
#include <sh4zam/shz_scalar.h>   /* shz_clampf: the ramp's clamp (SH4ZAM first; 256 entries once a load, the float is exact for these integers) */

/* P(q), the ARGB8888 entry q of the bank: grey = [2q/255 - 1]+ x 255 = max(0, 2q - 255), exact in integers. */
static inline uint32_t torch_c_pal_p(unsigned q) {
    const float g = shz_clampf((float)(2 * (int)q - 255), 0.0f, 255.0f);
    return 0xff000000u | (unsigned)g * 0x010101u;
}
/* Q(q), the retired second palette: grey = [1 - 2q/255]+ x 255 = max(0, 255 - 2q); the reference the inverted map is tested against (Q(q) == P(255 - q) for all q). */
static inline uint32_t torch_c_pal_q(unsigned q) {
    const float g = shz_clampf((float)(255 - 2 * (int)q), 0.0f, 255.0f);
    return 0xff000000u | (unsigned)g * 0x010101u;
}

#endif
