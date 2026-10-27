/* FIREFIGHT's loot beacons (Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only): a light shaft and a sparkle on every pickup lying in the arena (the drops of the wave's enemies and the wave-end
 * loot), so the player finds them across the floor. OpenCE marks no pickup (a weapon or an ammo box lies on the floor; multiplayer has no loot beacon either), and the arena is a flat
 * fan with props where a dropped card or a 30 cm box is easy to lose, so her playtest asked for a visible marker. One additive streak (the shaft) and one additive flash (the glow at the
 * base) per pickup, plus one small spark rising along the shaft: three quads, 12 vertices; the numbers and the colours in one place, host tested (tests/ff_beacon_test.c). */
#ifndef DCE_FF_BEACON_H
#define DCE_FF_BEACON_H

#include <stdint.h>
#include "gameplay.h"

#define FFL_REACH 40.0f          /* wu from the camera: farther pickups get no beacon (the shaft would be a pixel wide anyway) */
#define FFL_MAX 12               /* beacons per frame (the nearest in the pool's order; a wave drops fewer than this) */
#define FFL_BASE_LIFT 0.10f      /* wu above the pickup's position where the shaft starts */
#define FFL_SHAFT_HEIGHT 1.8f    /* wu of shaft */
#define FFL_SHAFT_WIDTH 0.05f    /* wu wide */
#define FFL_MIN_PX 1.4f          /* the least half width on the screen, in output pixels */
#define FFL_GLOW_SIZE 0.22f      /* wu: the glow at the base, pulsing 75 to 100 % */
#define FFL_SPARK_SIZE 0.06f     /* wu: the spark that rises along the shaft (one rise a second and a half) */
#define FFL_FLOOR_HALF 0.36f     /* wu: the floor glow is one flat square this wide on every side of the pickup (the glow sprite is round inside it) */
#define FFL_FLOOR_LIFT 0.02f     /* wu above the floor: clear of the world's own depth */
#define FFL_FLOOR_LEVEL 0.6f     /* the glow's strength (the beam colour x this, additive) */
#define FFL_FLOOR_MAX 32         /* floor glows a frame: 4 vertices each, 128 of the frame's list */
#define FFL_VERTS 300            /* beacons are drawn while more than this many vertices are left in the frame's list (the world and the fights come first) */

/* The colour of a pickup by its kind (gameplay.h GP_PICKUP_*): a health kit green, a shield (overshield) blue, a grenade orange, a weapon white-cyan, an ammo box yellow. Opaque, additive
 * blend in the draw. */
static inline uint32_t ffl_rgb(unsigned kind) {
    if (kind == GP_PICKUP_HEALTH) return 0xff40ff60u;
    if (kind == GP_PICKUP_SHIELD) return 0xff50a0ffu;
    if (kind >= GP_PICKUP_GRENADE && kind < GP_PICKUP_WEAPON) return 0xffffa040u;
    if (kind >= GP_PICKUP_WEAPON && kind < GP_PICKUP_AMMO) return 0xffd0f0ffu;
    if (kind == GP_PICKUP_SUPPLY) return 0xffe080ffu;   /* SUPPLY (src/ff_loot.h): violet, no other pickup has it */
    return 0xffffe060u;   /* ammo, and anything new */
}
/* an RGB with its channels scaled by s (0..1), alpha kept */
static inline uint32_t ffl_scale(uint32_t argb, float s) {
    if (s < 0.0f) s = 0.0f;
    if (s > 1.0f) s = 1.0f;
    return (argb & 0xff000000u) | (uint32_t)((float)(argb >> 16 & 255u) * s) << 16 | (uint32_t)((float)(argb >> 8 & 255u) * s) << 8 | (uint32_t)((float)(argb & 255u) * s);
}

#endif
