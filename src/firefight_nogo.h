/* OUTPOST M2: a BSP arena's kill volumes and no-go cells (Halo: DCE DEPARTURE for the mode; the death is the level's own rule). INDEX VAULT, her answer: "Fall = death, like the campaign".
 * Baked by tools/assets/arena_bake.py into src/firefight_arenas.h; portable C, no level code, so the allies' AI (firefight_allies.h) and the host tests use it as it is.
 *
 *   box   the level's kill volumes in the arena (c20 fall_killer3 round the Index shaft): the trigger volumes the level's script tests the player in and kills him (c20 fall_killerz,
 *         volume_test_object + damage_object). A FIREFIGHT run has no level script, so level.c firefight_kill_volumes tests these boxes itself, the open box of campaign.c
 *         campaign_contains (Halo's scenario_trigger_volume_test_point). No wall is added: a fall is a death, as in the campaign.
 *   bits  the no-go cells (1 wu, row-major from (gx, gy)): the cells over a kill volume where the area's floor is missing (the shaft: open air down into the volume), grown by one cell
 *         (the lip). The bots' move and cover picks keep out of them (ff_nogo_blocks); the bake keeps no spawn, ring spot or start on one. A bot counts them only when its height
 *         is within gz0 .. gz1 (the volumes' height, a little under to a little over: a volume far under or over a room does not count).
 *   holes the same grid with the open air cells only (no lip): a bot standing on the lip may walk out, never across a hole (ff_nogo_blocks). NULL: no cell counts as a hole.
 * Every bound is in decimetres (int16: +-3276.7 wu), as the bake rounds them (a box outwards). */
#ifndef DCE_FIREFIGHT_NOGO_H
#define DCE_FIREFIGHT_NOGO_H

#include <math.h>
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#define FFNG_BOXES 2
#define FFNG_STEP 0.5f            /* wu between two cell tests along a bot's move (the cells are 1 wu) */
#define FFNG_SAMPLES 64           /* at most this many along one move (32 wu: further than any pick) */
typedef struct {
    uint8_t boxes;                /* kill volumes in box[] */
    uint8_t gw, gh;               /* the no-go grid, cells of 1 wu (0: none) */
    int16_t box[FFNG_BOXES][6];   /* x0 y0 z0 x1 y1 z1, dm */
    int16_t gx, gy, gz0, gz1;     /* the grid's low corner; the bots' height gate (dm) */
    const uint8_t *bits;          /* gw * gh bits, row-major, bit (j * gw + i) of byte >> 3: the no-go cells (holes and lip) */
    const uint8_t *holes;         /* the same layout: the open air cells only, NULL none */
} ff_nogo_t;

/* The player (or any point) in a kill volume: the open box of campaign_contains. */
static inline int ff_nogo_kills(const ff_nogo_t *n, const float p[3]) {
    for (unsigned k = 0; n && k < n->boxes && k < FFNG_BOXES; k++) {
        const int16_t *b = n->box[k];
        if (p[0] > 0.1f * (float)b[0] && p[0] < 0.1f * (float)b[3] && p[1] > 0.1f * (float)b[1] && p[1] < 0.1f * (float)b[4] && p[2] > 0.1f * (float)b[2] && p[2] < 0.1f * (float)b[5]) return 1;
    }
    return 0;
}
/* A body inside a kill volume's xy box and under its top (fallen into the shaft, not standing on the floor round it): dead for good, not downed (firefight_allies.h ffa_fell_lost). */
static inline int ff_nogo_fell(const ff_nogo_t *n, const float p[3]) {
    for (unsigned k = 0; n && k < n->boxes && k < FFNG_BOXES; k++) {
        const int16_t *b = n->box[k];
        if (p[0] > 0.1f * (float)b[0] && p[0] < 0.1f * (float)b[3] && p[1] > 0.1f * (float)b[1] && p[1] < 0.1f * (float)b[4] && p[2] < 0.1f * (float)b[5]) return 1;
    }
    return 0;
}
/* The grid's bit under (x, y) of one layer: 1 set, 0 clear or off the grid. */
static inline int ff_nogo_bit(const ff_nogo_t *n, const uint8_t *layer, float x, float y) {
    if (!n || !layer || !n->gw || !n->gh) return 0;
    const float fx = shz_floorf(x - 0.1f * (float)n->gx), fy = shz_floorf(y - 0.1f * (float)n->gy);
    if (fx < 0.0f || fy < 0.0f || fx >= (float)n->gw || fy >= (float)n->gh) return 0;
    const unsigned i = (unsigned)fx + (unsigned)fy * n->gw;
    return (layer[i >> 3] >> (i & 7u)) & 1u;
}
/* The no-go cell under (x, y) (a hole or the lip); and an open air cell only. */
static inline int ff_nogo_cell(const ff_nogo_t *n, float x, float y) { return n ? ff_nogo_bit(n, n->bits, x, y) : 0; }
static inline int ff_nogo_hole(const ff_nogo_t *n, float x, float y) { return n ? ff_nogo_bit(n, n->holes, x, y) : 0; }
/* A move of a body standing at from[] to (tx, ty) is barred: it ends on a no-go cell, or its straight line crosses one (tested every FFNG_STEP). A body already on a no-go cell (the lip)
 * may walk over the lip to a clear cell, never over a hole cell. Off the height gate nothing is barred. SH4ZAM has no grid walk: the sampling loop is hand-written (the length
 * shz_sqrtf of shz_vec2_magnitude_sqr, the cell shz_floorf). */
static inline int ff_nogo_blocks(const ff_nogo_t *n, const float from[3], float tx, float ty) {
    if (!n || !n->bits || from[2] < 0.1f * (float)n->gz0 || from[2] > 0.1f * (float)n->gz1) return 0;
    if (ff_nogo_cell(n, tx, ty)) return 1;
    const int lip = ff_nogo_cell(n, from[0], from[1]);   /* on the lip: only the holes bar the way out */
    const float dx = tx - from[0], dy = ty - from[1], len = shz_vec2_magnitude(shz_vec2_init(dx, dy));   /* zero-safe (from == target): shz_sqrtf inside (tests/test_zero_vector.py) */
    unsigned steps = (unsigned)(len * (1.0f / FFNG_STEP)) + 1u;
    if (steps > FFNG_SAMPLES) steps = FFNG_SAMPLES;
    const float k = shz_invf((float)steps);
    for (unsigned s = 1; s < steps; s++) {
        const float t = (float)s * k, x = from[0] + dx * t, y = from[1] + dy * t;
        if (lip ? ff_nogo_hole(n, x, y) : ff_nogo_cell(n, x, y)) return 1;
    }
    return 0;
}

/* The way round a shaft (OUTPOST M2, INDEX VAULT; Halo: DCE DEPARTURE, the bots are the port's). The portal route (ffa_route_goal) is per cluster, so inside the one chamber a goal across the
 * shaft is a straight line over it. ff_nogo_steer, once a tick per walking bot:
 *   - a goal on the lip (the player at the edge, a pack) is pulled back towards the bot to the first clear point, at most FFNG_PULL_WU (a hole: no goal). A downed body on the lip
 *     (to_body: the revive walk) is walked to as it is when the line meets no hole (the lip is floor; the revive circle, FFV_RADIUS 1.4 wu, may be smaller than the pull);
 *   - a clear straight line: walk it (side forgotten);
 *   - else a side step: the point FFNG_SIDE_WU[] from the bot at the smallest turn off the goal's bearing (FFNG_TURNS degrees) whose own move is clear, the last side first (side, kept
 *     by the caller per bot, so the bot keeps going round the same way); each tick from the new place, so it goes round the shaft's edge until the line is clear.
 * Returns FFNG_STRAIGHT (goal[] may be pulled back), FFNG_DETOUR (goal[] = the side step) or FFNG_HOLD (nothing clear: stand). */
#define FFNG_PULL_WU 2.0f
enum { FFNG_STRAIGHT, FFNG_DETOUR, FFNG_HOLD };
/* The line from[] -> (tx, ty) meets a hole cell (or ends on one); the lip does not count. Off the height gate nothing does. */
static inline int ff_nogo_holes_on(const ff_nogo_t *n, const float from[3], float tx, float ty) {
    if (!n || !n->holes || from[2] < 0.1f * (float)n->gz0 || from[2] > 0.1f * (float)n->gz1) return 0;
    if (ff_nogo_hole(n, tx, ty)) return 1;
    const float dx = tx - from[0], dy = ty - from[1], len = shz_vec2_magnitude(shz_vec2_init(dx, dy));   /* zero-safe (from == target): shz_sqrtf inside (tests/test_zero_vector.py) */
    unsigned steps = (unsigned)(len * (1.0f / FFNG_STEP)) + 1u;
    if (steps > FFNG_SAMPLES) steps = FFNG_SAMPLES;
    const float k = shz_invf((float)steps);
    for (unsigned s = 1; s < steps; s++) if (ff_nogo_hole(n, from[0] + dx * (float)s * k, from[1] + dy * (float)s * k)) return 1;
    return 0;
}
static inline int ff_nogo_steer(const ff_nogo_t *n, const float from[3], float goal[2], int to_body, int8_t *side) {
    if (!ff_nogo_blocks(n, from, goal[0], goal[1])) { *side = 0; return FFNG_STRAIGHT; }
    if (to_body && ff_nogo_cell(n, goal[0], goal[1]) && !ff_nogo_holes_on(n, from, goal[0], goal[1]) && shz_vec2_distance(shz_vec2_init(from[0], from[1]), shz_vec2_init(goal[0], goal[1])) <= FFNG_PULL_WU + 1.0f) {
        *side = 0; return FFNG_STRAIGHT;   /* the last steps to a body on the lip */
    }
    const shz_vec2_t f = shz_vec2_init(from[0], from[1]);
    shz_vec2_t g = shz_vec2_init(goal[0], goal[1]);
    if (ff_nogo_cell(n, g.x, g.y)) {   /* on the lip or a hole: back along the line to the first clear point */
        if (ff_nogo_hole(n, g.x, g.y)) return FFNG_HOLD;
        const float len = shz_vec2_distance(f, g);
        const shz_vec2_t back = shz_vec2_scale(shz_vec2_normalize_safe(shz_vec2_sub(f, g)), FFNG_STEP);
        int found = 0;
        for (float d = FFNG_STEP; d <= FFNG_PULL_WU && d < len; d += FFNG_STEP) {
            g = shz_vec2_add(g, back);
            if (!ff_nogo_cell(n, g.x, g.y)) { found = 1; break; }
        }
        if (!found) return FFNG_HOLD;
        goal[0] = g.x; goal[1] = g.y;
        if (!ff_nogo_blocks(n, from, g.x, g.y)) { *side = 0; return FFNG_STRAIGHT; }
    }
    static const float dist[2] = { 3.0f, 2.0f }, turn[4] = { 0.5235988f, 1.0471976f, 1.5707963f, 2.0943951f };   /* FFNG_SIDE_WU; FFNG_TURNS 30, 60, 90, 120 degrees */
    const shz_vec2_t dir = shz_vec2_normalize_safe(shz_vec2_sub(g, f));
    const int first = *side < 0 ? -1 : 1;
    for (unsigned di = 0; di < 2; di++)
        for (unsigned ti = 0; ti < 4; ti++)
            for (int sk = 0; sk < 2; sk++) {
                const int s = sk ? -first : first;
                const shz_vec2_t c = shz_vec2_add(f, shz_vec2_scale(shz_vec2_rotate(dir, (float)s * turn[ti]), dist[di]));
                if (ff_nogo_blocks(n, from, c.x, c.y)) continue;
                goal[0] = c.x; goal[1] = c.y; *side = (int8_t)s;
                return FFNG_DETOUR;
            }
    return FFNG_HOLD;
}

#endif
