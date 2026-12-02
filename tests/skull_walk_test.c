/* Skull places against the baked collision (tests/test_skull_places_walk.py, GitHub #474 / #331 / #473). Host, strict IEEE, collision.c only.
 * usage: skull_walk_test <dcc> px py pz [sx sy sz radius]
 * The take rules are src/level.c's: the pickup spawns when the feet are within 3.5 wu (3D) of the place (SKULL_SPAWN_REACH), it is taken from a body centre
 * (feet + COLL_RADIUS + half the head: 0.35 standing, 0.25 crouched) within 1.0 wu (SKULL_TAKE_REACH) with the eye (feet + 0.55 / 0.30) seeing it (gameplay_nearest_skull).
 * Line 1: SOLID | OPEN. Line 2: standing / crouched cells in take reach with sight (a 0.05 wu grid of standable floor within 3.5 wu).
 * With a seed (feet) and a radius: a walk flood over the baked collision (0.25 wu cells, step up 0.2, down 0.6, floor normal z >= 0.64; doors, lifts and scripts are
 * NOT modelled, so a NO is inconclusive and a YES is a walkable path): line 3 "WALK n" = flood cells in take reach. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "collision.h"

static float dist3(const float *a, const float *b) {
    const float d0 = a[0] - b[0], d1 = a[1] - b[1], d2 = a[2] - b[2];
    return sqrtf(d0 * d0 + d1 * d1 + d2 * d2);
}

static int cells_in_reach(const float p[3], int crouch, int *sight) {
    const float head = crouch ? COLL_CROUCH_HEAD : COLL_HEAD, eye = crouch ? 0.30f : 0.55f;
    int ok = 0;
    *sight = 0;
    for (float dx = -1.5f; dx <= 1.5f; dx += 0.05f)
        for (float dy = -1.5f; dy <= 1.5f; dy += 0.05f) {
            const float a[3] = { p[0] + dx, p[1] + dy, p[2] + 1.0f }, b[3] = { a[0], a[1], p[2] - 10.0f };
            coll_trace_t t;
            if (!coll_trace_body(a, b, &t) || t.fraction <= 0.0f || t.normal[2] < 0.64f) continue;
            const float feet[3] = { a[0], a[1], a[2] + (b[2] - a[2]) * t.fraction };
            const float c[3] = { feet[0], feet[1], feet[2] + COLL_RADIUS + 0.5f * head };
            if (dist3(c, p) > 1.0f) continue;
            ok++;
            const float from[3] = { feet[0], feet[1], feet[2] + eye };
            coll_trace_t s;
            if (!(coll_trace(from, p, 0.0f, &s) && s.fraction < 0.999f)) (*sight)++;
        }
    return ok;
}

typedef struct { int x, y; float z; } cell_t;

static int walk(const float s0[3], const float p[3], float rad) {
    const float STEP = 0.25f;
    const int n = (int)(rad * 2 / STEP) + 1, cx = n / 2;
    unsigned char *seen = calloc((size_t)n * n, 1);
    cell_t *q = malloc(sizeof(cell_t) * (size_t)n * n);
    if (!seen || !q) { free(seen); free(q); return -1; }
    float s[3] = { s0[0], s0[1], s0[2] };
    { const float a[3] = { s[0], s[1], s[2] + 1.0f }, b[3] = { s[0], s[1], s[2] - 3.0f }; coll_trace_t t; if (coll_trace_body(a, b, &t) && t.fraction > 0) s[2] = a[2] + (b[2] - a[2]) * t.fraction; }
    int qh = 0, qt = 0, reached = 0;
    q[qt++] = (cell_t){ cx, cx, s[2] };
    seen[cx * n + cx] = 1;
    static const int dx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, dy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    while (qh < qt) {
        const cell_t c = q[qh++];
        const float fx = s[0] + (c.x - cx) * STEP, fy = s[1] + (c.y - cx) * STEP;
        const float cen[3] = { fx, fy, c.z + 0.35f };
        if (dist3(cen, p) <= 1.0f) reached++;
        for (int k = 0; k < 8; k++) {
            const int nx = c.x + dx[k], ny = c.y + dy[k];
            if (nx < 0 || ny < 0 || nx >= n || ny >= n || seen[nx * n + ny]) continue;
            const float gx = s[0] + (nx - cx) * STEP, gy = s[1] + (ny - cx) * STEP;
            const float a[3] = { fx, fy, c.z + 0.2f }, b[3] = { gx, gy, c.z + 0.2f };
            coll_trace_t t;
            if (coll_trace_body(a, b, &t) && t.fraction < 0.999f) continue;
            const float a2[3] = { gx, gy, c.z + 0.2f }, b2[3] = { gx, gy, c.z - 0.6f };
            if (!coll_trace_body(a2, b2, &t) || t.fraction <= 0.0f || t.normal[2] < 0.64f) continue;
            seen[nx * n + ny] = 1;
            q[qt++] = (cell_t){ nx, ny, a2[2] + (b2[2] - a2[2]) * t.fraction };
        }
    }
    free(seen);
    free(q);
    return reached;
}

int main(int argc, char **argv) {
    if (argc < 5) return 2;
    if (coll_load(argv[1])) return 3;
    const float p[3] = { (float)atof(argv[2]), (float)atof(argv[3]), (float)atof(argv[4]) };
    printf("%s\n", coll_point_leaf(p) < 0 ? "SOLID" : "OPEN");
    int sd = 0, cr = 0;
    const int stand = cells_in_reach(p, 0, &sd), crouch = cells_in_reach(p, 1, &cr);
    printf("REACH standing %d sight %d crouched %d sight %d\n", stand, sd, crouch, cr);
    if (argc >= 9) {
        const float s[3] = { (float)atof(argv[5]), (float)atof(argv[6]), (float)atof(argv[7]) };
        printf("WALK %d\n", walk(s, p, (float)atof(argv[8])));
    }
    return 0;
}
