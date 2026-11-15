/* #383 host test: a sentinel's path question, the old answer (the biped walk, amove_probe_reach) against the new one (coll_path_3d, OpenCE ai/path.c:695 path_3d_available),
 * from hover spots over a grid of floor spots of a real BSP, 8 headings x 3 lengths. Prints one line of counts and host microseconds (tests/test_flyer_ray.py reads it). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "actor_mover.h"
#include "collision.h"
#include "gameplay.h"

static double now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }

/* flyer_ray_test dcc pairs: one "ax ay az bx by bz" ray a line, prints "reach vision" a line (coll_path_3d's answer, coll_trace_vision's fraction: the solid hull alone) */
static int pairs(const char *dcc, const char *path) {
    FILE *f = fopen(path, "r");
    if (coll_load(dcc) != 0 || !f) { fprintf(stderr, "load\n"); return 2; }
    float a[3], b[3];
    while (fscanf(f, "%f %f %f %f %f %f", &a[0], &a[1], &a[2], &b[0], &b[1], &b[2]) == 6) {
        coll_trace_t v;
        coll_trace_vision(a, b, &v);
        printf("%.6f %.6f\n", coll_path_3d(a, b), v.fraction);
    }
    fclose(f);
    return 0;
}

/* flyer_ray_test dcc dcm solid: from hover spots of d40c's floor, a ray to a wall and 0.5 wu into it; the way back out (from inside the solid) must be open,
 * the way in blocked. Prints "SOLID exits N hit H entries E hit K". */
static int solid(void) {
    unsigned long exits = 0, exit_hits = 0, entries = 0, entry_hits = 0;
    for (float x = -60.0f; x <= -30.0f; x += 2.0f)
        for (float y = -25.0f; y <= 0.0f; y += 2.0f)
            for (float zz = 20.0f; zz > -20.0f; zz -= 8.0f) {
                float top[3] = { x, y, zz }, bot[3] = { x, y, zz - 8.0f };
                coll_trace_t t;
                if (!coll_trace(top, bot, 0.0f, &t) || t.fraction <= 0.0f || t.fraction >= 1.0f || t.normal[2] < 0.7f) continue;
                const float e[3] = { x, y, zz - 8.0f * t.fraction + 1.0f };
                if (coll_point_leaf(e) < 0) continue;
                for (int h = 0; h < 8; h++) {
                    const float a = 0.7853982f * (float)h, far[3] = { e[0] + cosf(a) * 12.0f, e[1] + sinf(a) * 12.0f, e[2] };
                    coll_trace_t v, s;
                    if (!coll_trace_vision(e, far, &v) || v.fraction > 0.9f) continue;
                    coll_trace_structure(e, far, 0.0f, &s);
                    if (s.fraction < v.fraction) continue;   /* a sheet before the wall: not this question */
                    const float k = v.fraction + 0.5f / 12.0f, w[3] = { e[0] + cosf(a) * 12.0f * k, e[1] + sinf(a) * 12.0f * k, e[2] };
                    int thin = 0;
                    for (float q = 0.05f; q <= 0.5f && !thin; q += 0.05f) {   /* solid all the way in: a wall thinner than 0.5 wu has a gap, and the way out re-enters from it */
                        const float kq = v.fraction + q / 12.0f, wq[3] = { e[0] + cosf(a) * 12.0f * kq, e[1] + sinf(a) * 12.0f * kq, e[2] };
                        thin = coll_point_leaf(wq) >= 0;
                    }
                    if (thin) continue;
                    exits++; exit_hits += coll_path_3d(w, e) < 1.0f;
                    entries++; entry_hits += coll_path_3d(e, w) < 1.0f;
                }
            }
    printf("SOLID exits %lu hit %lu entries %lu hit %lu\n", exits, exit_hits, entries, entry_hits);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 3) return pairs(argv[1], argv[2]);
    if (argc == 4 && !strcmp(argv[3], "solid")) return coll_load(argv[1]) != 0 ? 2 : solid();
    if (argc < 10) { fprintf(stderr, "flyer_ray_test dcc dcm x0 y0 x1 y1 ztop zbot step\n"); return 2; }
    if (coll_load(argv[1]) != 0 || amove_load(argv[2]) != 0) { fprintf(stderr, "load\n"); return 2; }
    const float x0 = (float)atof(argv[3]), y0 = (float)atof(argv[4]), x1 = (float)atof(argv[5]), y1 = (float)atof(argv[6]);
    const float zt = (float)atof(argv[7]), zb = (float)atof(argv[8]), st = (float)atof(argv[9]);
    static const float lens[3] = { 2.0f, 6.0f, 12.0f };
    unsigned long n = 0, walk_open = 0, ray_open = 0, both_open = 0, ray_bad = 0;
    double walk_us = 0.0, ray_us = 0.0;
    for (float x = x0; x <= x1; x += st)
        for (float y = y0; y <= y1; y += st)
            for (float zz = zt; zz > zb; zz -= 8.0f) {
                float top[3] = { x, y, zz }, bot[3] = { x, y, zz - 8.0f };
                coll_trace_t t;
                if (!coll_trace(top, bot, 0.0f, &t) || t.fraction <= 0.0f || t.fraction >= 1.0f || t.normal[2] < 0.7f) continue;
                const float fz = zz - 8.0f * t.fraction + 0.01f;
                float body[3] = { x, y, fz + 1.0f };   /* a sentinel hovers: its pos is the body centre */
                if (coll_point_leaf(body) < 0) continue;
                for (int h = 0; h < 8; h++)
                    for (int l = 0; l < 3; l++) {
                        const float a = 0.7853982f * (float)h;
                        const float to[3] = { x + cosf(a) * lens[l], y + sinf(a) * lens[l], body[2] };
                        float pos[3] = { x, y, fz }, d[3] = { to[0] - x, to[1] - y, 0.0f }, reach = 1.0f;
                        amove_body_t who = { 100u, GP_INVALID_ID, (uint8_t)GP_SENTINEL_K, 0, a };
                        double t0 = now_us();
                        amove_probe_reach(&who, pos, d, &reach);
                        double t1 = now_us();
                        const float r = coll_path_3d(body, to);
                        double t2 = now_us();
                        walk_us += t1 - t0; ray_us += t2 - t1; n++;
                        const int wo = reach >= 0.999f, ro = r >= 0.999f;
                        walk_open += (unsigned)wo; ray_open += (unsigned)ro; both_open += (unsigned)(wo && ro);
                        if (!(r >= 0.0f && r <= 1.0f)) ray_bad++;
                        /* the rule itself: a miss is 1; a hit with more than sqrt(0.1) wu of ray left is its t */
                        coll_trace_t c;
                        const int hit = coll_trace_structure(body, to, 0.0f, &c) && c.fraction < 1.0f;
                        const float dx = to[0] - body[0], dy = to[1] - body[1], left = (1.0f - c.fraction) * (1.0f - c.fraction) * (dx * dx + dy * dy);
                        const float want = !hit || left < 0.1f ? 1.0f : c.fraction;
                        if (fabsf(want - r) > 1.0e-6f) ray_bad++;
                    }
            }
    printf("FLYER n %lu walk_open %lu ray_open %lu both_open %lu bad %lu walk_us %.2f ray_us %.2f\n", n, walk_open, ray_open, both_open, ray_bad,
           n ? walk_us / (double)n : 0.0, n ? ray_us / (double)n : 0.0);
    return n && !ray_bad ? 0 : 1;
}
