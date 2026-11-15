/* Rocket and mortar exhaust puffs (fx.c fx_trail): life and start alpha by PARTICLES pool size.
 * OpenCE source (<OpenCE checkout>/source): effects/contrails.c :766-773 point_generation_rate x density and
 * contrail_compute_new_point_count (the rocket's exhaust contrail, cont 2134 b30: 15 points per second at the 30 Hz tick, points
 * living 1.4-3.4 s, mean 2.4 s); render/render_contrails.c :150-235 draws them with a long held alpha of about 0.1-0.25.
 * DREAMCAST POOL-LIMIT DEPARTURE: the port spawns one puff every other tick (FX_TRAIL_PUFFS_PER_SECOND per rocket) into the shared
 * particle ring of 32..256 slots. At OpenCE's 2.4 s one rocket would hold 36 of the 32-slot pool, so every tier keeps a rocket to at
 * most a quarter of its pool: puffs per second x life <= cap / 4. The port's puff alpha falls linearly from 1 to 0, so a longer puff
 * starts at 0.6 / life: its peak and its time-integrated weight never exceed the 0.6 s puff this replaces (0.6 s at 32 slots would
 * be 9 of 32, 28 %, so 32 uses 0.5 s). The puffs share the one particle ring with blood and impacts: at the 32 tier two rockets fill about 15 of the
 * 32 slots, about half the pool. Host pin: tests/fx_test.c. */
#ifndef FX_TRAIL_H
#define FX_TRAIL_H

#define FX_TRAIL_PUFFS_PER_SECOND 15.0f   /* one puff every other tick at TICKS_PER_SECOND 30 */
#define FX_TRAIL_REF_LIFE 0.6f            /* the former single puff life: its alpha 1 -> 0 is the weight a longer puff must not exceed */

/* Puff life in seconds for a particle pool of `cap` slots (fx_set_cap: 32, 64, 128 or 256 at the four PARTICLES tiers). */
static inline float fx_trail_life(unsigned cap) {
    if (cap >= 256u) return 2.4f;   /* 36 of 256 slots: OpenCE's mean; no longer needed */
    if (cap >= 128u) return 2.0f;   /* 30 of 128 (23 %); 2.4 s would be 36 of 128 (no menu step since the settings diet; a pool of 128 or more) */
    if (cap >= 96u) return 1.5f;    /* 22.5 of 96 (23 %): Balanced since the settings diet (her order 2026-11-15) */
    if (cap >= 64u) return 1.0f;    /* 15 of 64 (23 %) */
    return 0.5f;                    /* 7.5 of 32 (23 %) */
}

/* Start alpha of a puff of `life` seconds: 1 up to the reference life, then REF / life. */
static inline float fx_trail_alpha(float life) {
    return life > FX_TRAIL_REF_LIFE ? FX_TRAIL_REF_LIFE / life : 1.0f;
}

#endif
