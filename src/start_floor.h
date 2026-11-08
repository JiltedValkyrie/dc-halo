#ifndef START_FLOOR_H
#define START_FLOOR_H
/* #54 (dev START POINT, F-DEBUG-START-POINTS): a fallback __start_<bsp> point is the centre of the BSP switch trigger volume into that BSP (convert_campaign.py, no floor
 * snap), so it can float 28-54 wu above the floor (c10 interiors / exteriorb, c20_2..4) or sit in solid (d40g). After the BSP loads, level.c checks the point against
 * the collision BSP and, when it is bad, moves the player to the nearest cluster centre with a floor under it. A developer tool: OpenCE has no start point list.
 * Pure over src/collision.c (host-tested, tests/test_start_floor.py). Not called by a normal start. */
#include "collision.h"
#include <sh4zam/shz_sh4zam.h>

#define START_FLOOR_MAX_DROP 2.0f   /* Lead 11-07: more than this to the floor is a fall */
#define START_FLOOR_ROOM 1.5f       /* a candidate floor needs this much open space over it */
#define START_FLOOR_MOVED 0.5f      /* feet this far from the point after the quiet opening: its script teleported him, level.c skips the check */

enum { START_FLOOR_OK, START_FLOOR_FALL, START_FLOOR_SOLID };

/* The floor under feet (structure only): START_FLOOR_OK with *floor_z within START_FLOOR_MAX_DROP, START_FLOOR_FALL (none that near), START_FLOOR_SOLID (feet in solid). */
static inline int start_floor_check(const float feet[3], float *floor_z) {
    const float a[3] = { feet[0], feet[1], feet[2] + 0.05f }, b[3] = { feet[0], feet[1], feet[2] - START_FLOOR_MAX_DROP - 0.05f };
    if (coll_point_leaf(a) < 0) return START_FLOOR_SOLID;
    coll_trace_t t;
    if (!coll_trace_structure(a, b, 0.0f, &t) || t.fraction >= 1.0f) return START_FLOOR_FALL;
    *floor_z = shz_lerpf(a[2], b[2], t.fraction);
    return START_FLOOR_OK;
}

/* The first floor going down the column (x, y) from top to bottom with START_FLOOR_ROOM open over it; 0 when none. */
static inline int start_floor_column(float x, float y, float top, float bottom, float *floor_z) {
    float p[3] = { x, y, top };
    while (p[2] > bottom && coll_point_leaf(p) < 0) p[2] -= 0.25f;   /* out of a ceiling slab first */
    while (p[2] > bottom) {
        const float b[3] = { x, y, bottom };
        coll_trace_t t;
        if (!coll_trace_structure(p, b, 0.0f, &t) || t.fraction >= 1.0f) return 0;
        const float z = shz_lerpf(p[2], bottom, t.fraction);
        const float room[3] = { x, y, z + START_FLOOR_ROOM };
        if (coll_point_leaf(room) >= 0) { *floor_z = z; return 1; }
        p[2] = z - 0.25f;
        while (p[2] > bottom && coll_point_leaf(p) < 0) p[2] -= 0.25f;   /* through the slab to the next open space */
    }
    return 0;
}

/* The candidate box (render cluster bounds) nearest to feet whose centre column has a floor inside the box (+- 1 wu), scored by 3D distance from feet to that floor
 * point. out = the floor point. Returns the box index, -1 when none has one. */
static inline int start_floor_pick(const float feet[3], const float (*lo)[3], const float (*hi)[3], int n, float out[3]) {
    int best = -1;
    float best_d2 = 0.0f;
    for (int c = 0; c < n; c++) {
        if (!(lo[c][0] <= hi[c][0]) || hi[c][2] - lo[c][2] > 1e6f) continue;   /* empty or world-spanning (a set without surfaces) */
        const float cx = 0.5f * (lo[c][0] + hi[c][0]), cy = 0.5f * (lo[c][1] + hi[c][1]);
        float z;
        if (!start_floor_column(cx, cy, hi[c][2] + 1.0f, lo[c][2] - 1.0f, &z)) continue;
        const float dx = cx - feet[0], dy = cy - feet[1], dz = z - feet[2], d2 = shz_mag_sqr3f(dx, dy, dz);
        if (best < 0 || d2 < best_d2) { best = c; best_d2 = d2; out[0] = cx; out[1] = cy; out[2] = z; }
    }
    return best;
}

#endif
