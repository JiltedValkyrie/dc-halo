/* PIÑATA skull glow (GitHub #33; Halo: DCE DEPARTURE, addition, NOT canon: no source names a glow; Cortana's look, Lead 2026-11-06). While the Piñata skull is ON the plasma grenade's glow (thrown, stuck and lying on
 * the floor) cycles through 8 hues, 1.6 s a full cycle (48 game ticks), linear blend between neighbours, a phase of 6 ticks per projectile / pickup slot so two grenades are not the same colour. The core stays 60 %
 * white (draw_energy_shot mixes it), the pulse stays the normal glow's. Cost: the same 8 vertices as the white / blue glow, 24 B rodata, no state. Portable, host tested (tests/pinata_glow_test.c). */
#ifndef DCE_PINATA_GLOW_H
#define DCE_PINATA_GLOW_H

#include <stdint.h>

#define PINATA_HUES 8u
#define PINATA_CYCLE_TICKS 48u   /* 1.6 s at 30 ticks */
#define PINATA_STEP_TICKS (PINATA_CYCLE_TICKS / PINATA_HUES)   /* 6 ticks from one hue to the next */
#define PINATA_SLOT_PHASE 6u     /* ticks of phase a slot */

/* ff4a4a ff9438 f0d840 4ade6a 3ab3ff 5270ff a466ff ff52c4 (Cortana) */
static const uint8_t pinata_hue[PINATA_HUES][3] = {
    { 0xff, 0x4a, 0x4a }, { 0xff, 0x94, 0x38 }, { 0xf0, 0xd8, 0x40 }, { 0x4a, 0xde, 0x6a }, { 0x3a, 0xb3, 0xff }, { 0x52, 0x70, 0xff }, { 0xa4, 0x66, 0xff }, { 0xff, 0x52, 0xc4 },
};

/* 0xRRGGBB at game tick `tick` for the grenade in slot `slot` */
static inline uint32_t pinata_rgb(uint32_t tick, uint32_t slot) {
    const uint32_t t = (tick + slot * PINATA_SLOT_PHASE) % PINATA_CYCLE_TICKS, a = t / PINATA_STEP_TICKS, f = t % PINATA_STEP_TICKS, b = (a + 1u) % PINATA_HUES;
    uint32_t out = 0;
    for (unsigned c = 0; c < 3; c++) {
        const int from = pinata_hue[a][c], to = pinata_hue[b][c];
        const uint32_t v = (uint32_t)(from + (to - from) * (int)f / (int)PINATA_STEP_TICKS);
        out = out << 8 | v;
    }
    return out;
}

#endif
