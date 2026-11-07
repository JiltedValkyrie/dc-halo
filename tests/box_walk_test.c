/* Host replay of the player's mover and the projectile trace against placed object collision (src/actor_mover.c amove_player_step_aim, src/objcoll.c objcoll_trace) on a real
 * level BSP: tests/test_box_collision.py bakes boxes (tools/assets/box_collision.py), places them on a built map and reads the answers.
 *
 *   box_walk_test <level.dcc> <level.dcm> <objcoll.pak> <objfeat.pak> <scenery.txt: tag x y z yaw pitch roll> <script.txt>
 * script lines (floats in wu, the feet are the lower sphere's centre as level.c passes them):
 *   settle x y z n              stand at x y z, step n times without a push; prints "SETTLE x y z grounded"
 *   walk x y z dx dy n          settle 40 steps there, then n steps of (dx, dy) wu each; prints "WALK x y z grounded blocked_steps"
 *   ray x0 y0 z0 x1 y1 z1 r     objcoll_trace of a sphere of radius r; prints "RAY fraction nx ny nz"
 *   cost x y z n                n still steps (after the reset); prints "COST avg_us features objparts objtests vdec"
 * Prints only the lines it is asked for, one per script line. Exit 2 on a load failure. */
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "actor_mover.h"
#include "bipmove.h"
#include "collision.h"
#include "objcoll.h"

static void rotation(float yaw, float pitch, float roll, float *r) {
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    r[0] = cy * cp; r[1] = cy * sp * sr - sy * cr; r[2] = cy * sp * cr + sy * sr;
    r[3] = sy * cp; r[4] = sy * sp * sr + cy * cr; r[5] = sy * sp * cr - cy * sr;
    r[6] = -sp;     r[7] = cp * sr;                r[8] = cp * cr;
}
static double now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }

static float feet[3], fall_speed;
static int airborne;

static int step(float dx, float dy, amove_player_out_t *out) {
    float len = sqrtf(dx * dx + dy * dy), hx = len > 1e-6f ? dx / len : 1.0f, hy = len > 1e-6f ? dy / len : 0.0f;
    amove_player_in_t in = { { dx, dy }, { hx, hy }, 1.0f / 30.0f, 0.0f, fall_speed, airborne, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
    int rc = amove_player_step_aim(&in, NULL, feet, out);
    fall_speed = out->fall_speed;
    airborne = !out->grounded;
    return rc;
}
static void stand(float x, float y, float z) {
    amove_reset_all();
    feet[0] = x; feet[1] = y; feet[2] = z; fall_speed = 0; airborne = 1;
}

int main(int argc, char **argv) {
    if (argc < 7) { fprintf(stderr, "usage: box_walk_test level.dcc level.dcm objcoll.pak objfeat.pak scenery.txt script.txt\n"); return 2; }
    if (coll_load(argv[1]) != 0 || objcoll_load(argv[3]) || objcoll_load_features(argv[4])) { fprintf(stderr, "load failed\n"); return 2; }
    FILE *sc = fopen(argv[5], "r");
    if (!sc) return 2;
    int tag, placed = 0;
    float p[6];
    while (fscanf(sc, "%d %f %f %f %f %f %f", &tag, p, p + 1, p + 2, p + 3, p + 4, p + 5) == 7) {
        int e = objcoll_find_model((uint32_t)tag);
        if (e < 0) continue;
        float r[9];
        rotation(p[3], p[4], p[5], r);
        objcoll_add(e, p, r, 1.0f, 0);
        placed++;
    }
    fclose(sc);
    objcoll_build();
    coll_set_extra(objcoll_trace);
    amove_set_enabled(1);
    if (amove_load(argv[2]) != 0 || !amove_on()) { fprintf(stderr, "mover load failed\n"); return 2; }
    printf("placed %d\n", placed);
    FILE *sf = fopen(argv[6], "r");
    if (!sf) return 2;
    char cmd[32];
    while (fscanf(sf, "%31s", cmd) == 1) {
        amove_player_out_t out;
        if (!strcmp(cmd, "settle")) {
            float x, y, z; int n;
            if (fscanf(sf, "%f %f %f %d", &x, &y, &z, &n) != 4) return 2;
            stand(x, y, z);
            for (int i = 0; i < n; i++) step(0, 0, &out);
            printf("SETTLE %.4f %.4f %.4f %d\n", feet[0], feet[1], feet[2], !airborne);
        } else if (!strcmp(cmd, "walk")) {
            float x, y, z, dx, dy; int n, blocked = 0;
            if (fscanf(sf, "%f %f %f %f %f %d", &x, &y, &z, &dx, &dy, &n) != 6) return 2;
            stand(x, y, z);
            for (int i = 0; i < 40; i++) step(0, 0, &out);
            for (int i = 0; i < n; i++) { step(dx, dy, &out); blocked += out.blocked; }
            printf("WALK %.4f %.4f %.4f %d %d\n", feet[0], feet[1], feet[2], !airborne, blocked);
        } else if (!strcmp(cmd, "ray")) {
            float a[3], b[3], r;
            if (fscanf(sf, "%f %f %f %f %f %f %f", a, a + 1, a + 2, b, b + 1, b + 2, &r) != 7) return 2;
            coll_trace_t t;
            memset(&t, 0, sizeof t);
            t.fraction = 1.0f;
            int hit = objcoll_trace(a, b, r, &t);
            printf("RAY %.4f %.3f %.3f %.3f %d\n", t.fraction, t.normal[0], t.normal[1], t.normal[2], hit);
        } else if (!strcmp(cmd, "cost")) {
            float x, y, z; int n;
            if (fscanf(sf, "%f %f %f %d", &x, &y, &z, &n) != 4) return 2;
            stand(x, y, z);
            for (int i = 0; i < 40; i++) step(0, 0, &out);
            bipmove_stats_t s0 = bipmove_stats;
            double t0 = now_us();
            for (int i = 0; i < n; i++) step(0, 0, &out);
            double us = (now_us() - t0) / n;
            bipmove_stats_t s1 = bipmove_stats;
            printf("COST %.3f %.1f %.2f %.1f %.1f\n", us, (double)(s1.f_spheres + s1.f_cylinders + s1.f_prisms - s0.f_spheres - s0.f_cylinders - s0.f_prisms) / n,
                   (double)(s1.obj_parts - s0.obj_parts) / n, (double)(s1.obj_surface_tests - s0.obj_surface_tests) / n, (double)(s1.vertex_decodes - s0.vertex_decodes) / n);
        }
    }
    fclose(sf);
    return 0;
}
