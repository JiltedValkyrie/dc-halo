#ifndef OUTPOST_KILLZ_H
#define OUTPOST_KILLZ_H
/* OUTPOST kill floor (hardware report 2026-10-26: "I knocked an enemy underground and now can't finish the wave").
 *
 * OpenCE: a unit that leaves the BSP is flagged _object_outside_of_map (objects.c:2004-2024: no cluster at its position), takes the falling
 * damage of its maximum fall (bipeds.c:841-848, game_globals falling damage) and a non-player biped that fell outside is erased
 * (bipeds.c:851-871 "fell outside world and was erased"; bipeds.c:4189 biped_check_discard, position.z < -2000). The player is never erased:
 * an outside player is simply not in the map (players.c:933).
 *
 * Halo: DCE DEPARTURE: the port has no outside-of-map test (its mover keeps a body that clipped through a floor on the void side), so a map's
 * floor is the lowest rendered BSP chunk that touches the arena's circle minus OKZ_MARGIN_WU (okz_lowest_circle, level.c firefight_killz_floor). A body below it:
 *   enemy / other unit  -> killed in place (the wave counts the kill as any non-player kill: no style points, no score beyond the wave rule);
 *   Chief bot, player   -> put back on the last ground it stood on (okz_safe_t) and killed THERE, so the existing downed / revive path
 *                          (firefight_allies.h ffa_player_died / ffa_bot_died copy the body position) has a body a friend can reach;
 *   a vehicle under the floor -> whoever rides it dies (level.c vehicle_riders_die), the player put on his last ground first.
 * Only FIREFIGHT / OUTPOST arenas on a real level (ff_world.bsp). */
#include <stddef.h>
#include <sh4zam/shz_sh4zam.h>
#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#define OKZ_MARGIN_WU 4.0f        /* the floor sits this far below the lowest chunk of the arena */
#define OKZ_NONE 1.0e30f          /* "no BSP seen": okz_floor of it is above everything, okz_below never fires */

typedef struct { float pos[3]; uint8_t valid; } okz_safe_t;

/* The floor z of a map whose lowest chunk bound is `lowest`; OKZ_NONE (no chunk) gives a floor that never kills. */
static inline float okz_floor(float lowest) { return lowest >= OKZ_NONE * 0.5f ? -OKZ_NONE : lowest - OKZ_MARGIN_WU; }
static inline int okz_below(float z, float floor_z) { return z < floor_z; }

/* #398 (2026-11-15, OUTPOST contract 4 THE CLIFFSIDE: she fell off the cliff into the pit under the arena, landed on the pit floor, which the probed ground above counted as part of the arena,
 * so the floor sat 143 wu under the plateau and nothing fired): the floor never sits more than OKZ_DEEP_WU under the arena's baked cells (starts, spawns, ring, vehicles, drive). A fall into a pit
 * deeper than that is a fall out of the arena: the same kill as a fall under the floor (put back on the last ground, killed there). Measured on every contract circle (docs memo_398): the area
 * cells never lie lower than the lowest baked cell (0.2 wu at most), so no walkable ground is lost; the pits it ends are THE CLIFFSIDE 143 wu, GRAV LIFT FIELD 50, SHUTTLE BAY 172, SHUTTLE BAY
 * FLOODED 172, INDEX VAULT 48 (HIGH GROUND, the plateau: 19 -> the floor rises 3 wu). Where the probed ground is within 16 wu of the cells the floor is what it was. OKZ_NONE spot: unchanged. */
#define OKZ_DEEP_WU 20.0f
static inline float okz_floor_deep(float floor_z, float spot_low) {
    if (spot_low >= OKZ_NONE * 0.5f) return floor_z;
    const float deep = spot_low - OKZ_DEEP_WU;
    return deep > floor_z ? deep : floor_z;
}

/* The lowest bound z (lo[2]) of the boxes that touch the arena's circle (centre cx, cy, radius r) in xy: the ground a body inside the barrier can stand on is in one of them. Boxes are read
 * from `first` at `stride` bytes, lo / hi at the byte offsets (level.c passes its bsp_chunk table). OKZ_NONE when none touches. The whole level's lowest chunk would put the floor
 * 100+ wu under an arena on a plateau (HIGH GROUND: -181 against the plateau's 22), so a body stuck under the arena would never reach it. */
static inline float okz_lowest_circle(const void *first, size_t stride, size_t lo_off, size_t hi_off, unsigned count, float cx, float cy, float r) {
    float best = OKZ_NONE;
    for (unsigned i = 0; i < count; i++) {
        const float *lo = (const float *)((const char *)first + (size_t)i * stride + lo_off), *hi = (const float *)((const char *)first + (size_t)i * stride + hi_off);
        const float dx = lo[0] > cx ? lo[0] - cx : cx > hi[0] ? cx - hi[0] : 0.0f, dy = lo[1] > cy ? lo[1] - cy : cy > hi[1] ? cy - hi[1] : 0.0f;
        if (shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)) <= r * r && lo[2] < best) best = lo[2];
    }
    return best;
}

/* The lowest ground of an arena's circle by probing it: a grid of `step` wu over the circle (centre cx, cy, radius r), `ground(user, x, y)` = the height of the first surface under that
 * point or OKZ_NONE. This is the arena's real collision ground (level.c traces the BSP down from over the centre's height), not the level's chunk boxes: a cliff chunk that reaches
 * the circle puts the chunk floor 100+ wu down (HIGH GROUND: -181 against the plateau at 22) where the ground under the circle bottoms out at 2.63. OKZ_NONE when nothing was hit. */
static inline float okz_probe_circle(float cx, float cy, float r, float step, float (*ground)(void *user, float x, float y), void *user) {
    float best = OKZ_NONE;
    if (!(step > 0.0f) || !(r > 0.0f)) return best;
    for (float x = -r; x <= r; x += step)
        for (float y = -r; y <= r; y += step) {
            if (shz_vec2_magnitude_sqr(shz_vec2_init(x, y)) > r * r) continue;
            const float z = ground(user, cx + x, cy + y);
            if (z < best) best = z;
        }
    return best;
}

/* A body standing on the ground above the floor remembers where. */
static inline void okz_note(okz_safe_t *s, const float p[3], float floor_z, int grounded) {
    if (grounded && p[2] >= floor_z) { dce_memcpy(s->pos, p, 12); s->valid = 1; }
}
/* Where a fallen friend is put: its last ground, else `fallback` (the player's last ground, or the player). 0 when there is nowhere. */
static inline int okz_place(const okz_safe_t *s, const okz_safe_t *fallback, float out[3]) {
    if (s && s->valid) { dce_memcpy(out, s->pos, 12); return 1; }
    if (fallback && fallback->valid) { dce_memcpy(out, fallback->pos, 12); return 1; }
    return 0;
}
#endif
