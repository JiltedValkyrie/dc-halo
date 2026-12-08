/* Walks next to placed scenery on OpenCE's mover (K2-C2: the props are features of collision_move_pill) against the fallback slide, for the player and for a marine row actor.
 *
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include "-Dmemalign(a,n)=malloc(n)" tests/prop_walk_test.c src/actor_mover.c src/bipmove.c src/objcoll.c src/collision.c -lm
 *   prop_walk_test <bsp.dcc> <bsp.dcm> <objcoll.pak> <objfeat.pak> <scenery.txt: model_tag x y z yaw pitch roll per line> [max starts]
 *
 * The starts are a 0.2 wu lattice around every scenery instance (floor dropped, standing legal for the player's pill and free of every prop for the player and the marine sphere), 8 headings,
 * 3 wu at 1.6 wu/s (dt 1/30). A "hard block" is a walk where the best of the two movers makes at least 2.5 wu and this one stops under half of it. The player's walk is amove_player_step
 * (nothing to clip: no door panels here, and NO step of any kind: K2-C2 deleted the prop lip step), the actor's amove_step; the other mover is the fallback two-sphere slide
 * (coll_slide_height with the gravity trace, objcoll_trace for the props). Prints "KEY value" lines. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.h"
#include "bipmove.h"
#include "collision.h"
#include "objcoll.h"

#define R COLL_RADIUS
static const float dt = 1.0f / 30.0f, speed = 1.6f, walk_len = 3.0f;
static bipmove_bsp_t legal;

static void rotation(float yaw, float pitch, float roll, float *r) {
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    r[0] = cy * cp; r[1] = cy * sp * sr - sy * cr; r[2] = cy * sp * cr + sy * sr;
    r[3] = sy * cp; r[4] = sy * sp * sr + cy * cr; r[5] = sy * sp * cr - cy * sr;
    r[6] = -sp;     r[7] = cp * sr;                r[8] = cp * cr;
}

/* the fallback: coll_slide_height + the gravity trace (level.c move_body and the player's fall), props through the coll_trace hook */
static double walk_fallback(const float f0[3], float hx, float hy) {
    float feet[3] = { f0[0], f0[1], f0[2] }, fall = 0.0f, step = speed * dt;
    int grounded = 1, frames = (int)ceilf(walk_len / step - 1e-4f);
    for (int f = 0; f < frames; f++) {
        float move[3] = { hx * step, hy * step, 0.0f };
        coll_slide_height(feet, move, COLL_HEAD);
        fall += 3.2f * dt;
        float end[3] = { feet[0], feet[1], feet[2] - (fall * dt + (grounded ? COLL_STEP : 0.0f)) };
        coll_trace_t t;
        coll_trace_body_height(feet, end, COLL_HEAD, &t);
        feet[2] += (end[2] - feet[2]) * t.fraction;
        grounded = t.fraction < 1.0f && t.normal[2] >= 0.7f;
        if (t.fraction < 1.0f) fall = 0.0f;
    }
    return hypot((double)(feet[0] - f0[0]), (double)(feet[1] - f0[1]));
}

static double walk_player(const float f0[3], float hx, float hy) {
    float feet[3] = { f0[0], f0[1], f0[2] }, start[3] = { 0, 0, 0 }, fall = 0.0f, step = speed * dt;
    int grounded = 0, frames = (int)ceilf(walk_len / step - 1e-4f);
    amove_reset(AMOVE_PLAYER_BODY);
    amove_player_in_t in = { { 0, 0 }, { hx, hy }, dt, 0.0f, 0.0f, 1, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
    amove_player_out_t out;
    for (int k = 0; k < 12 + frames; k++) {   /* 12 frames to settle, then the walk */
        in.delta[0] = k < 12 ? 0.0f : hx * step; in.delta[1] = k < 12 ? 0.0f : hy * step; in.fall_speed = fall; in.airborne = !grounded;
        amove_player_step(&in, feet, &out);
        fall = out.fall_speed; grounded = out.grounded;
        if (k == 11) memcpy(start, feet, 12);
    }
    return hypot((double)(feet[0] - start[0]), (double)(feet[1] - start[1]));
}

static double walk_actor(const float f0[3], float hx, float hy, int fallback) {
    amove_body_t who = { GP_INVALID_ID, GP_INVALID_ID, GP_MARINE, 0, atan2f(hy, hx) };
    float pos[3] = { f0[0], f0[1], f0[2] - R }, s0[3], none[3] = { 0, 0, 0 }, step = speed * dt;
    int frames = (int)ceilf(walk_len / step - 1e-4f);
    uint32_t tick = 1;
    if (fallback) {
        memcpy(s0, pos, 12);
        for (int f = 0; f < frames; f++) {
            float d[3] = { hx * step, hy * step, 0.0f };
            pos[2] += R;
            coll_slide_height(pos, d, COLL_HEAD);
            coll_ground(pos, 0.4f);
            pos[2] -= R;
        }
        return hypot((double)(pos[0] - s0[0]), (double)(pos[1] - s0[1]));
    }
    amove_reset(0);
    for (int k = 0; k < 12; k++) amove_step(0, &who, tick++, pos, none);
    memcpy(s0, pos, 12);
    for (int f = 0; f < frames; f++) {
        float d[3] = { hx * step, hy * step, 0.0f };
        amove_step(0, &who, tick++, pos, d);
    }
    return hypot((double)(pos[0] - s0[0]), (double)(pos[1] - s0[1]));
}

typedef struct { float x, y, z; } samp_t;

int main(int argc, char **argv) {
    if (argc < 6) { fprintf(stderr, "usage\n"); return 2; }
    int cap = argc > 6 ? atoi(argv[6]) : 800;
    if (coll_load(argv[1])) return 3;
    amove_set_enabled(1);
    if (objcoll_load(argv[3]) || objcoll_load_features(argv[4])) return 4;
    if (amove_load(argv[2])) return 5;
    if (bipmove_load_files(&legal, argv[1], argv[2])) return 6;
    FILE *f = fopen(argv[5], "r");
    if (!f) return 7;
    int tag;
    float p[6];
    while (fscanf(f, "%d %f %f %f %f %f %f", &tag, p, p + 1, p + 2, p + 3, p + 4, p + 5) == 7) {
        int e = objcoll_find_model((uint32_t)tag);
        if (e < 0) continue;
        float r[9];
        rotation(p[3], p[4], p[5], r);
        objcoll_add(e, p, r, 1.0f, 0);
    }
    fclose(f);
    objcoll_build();
    coll_set_extra(objcoll_trace);
    size_t ncap = 4096, ns = 0;
    samp_t *cand = malloc(ncap * sizeof *cand);
    unsigned long long rs = 88172645463325252ull;
    for (unsigned o = 0; o < objcoll_count(); o++) {
        const objcoll_instance_t *in = objcoll_instance(o);
        if (in->hi[0] - in->lo[0] > 40 || in->hi[1] - in->lo[1] > 40) continue;
        size_t first = ns;
        for (float x = in->lo[0] - 1.0f; x <= in->hi[0] + 1.0f; x += 0.2f)
            for (float y = in->lo[1] - 1.0f; y <= in->hi[1] + 1.0f; y += 0.2f) {
                float a[3] = { x, y, in->lo[2] + 0.6f }, b[3] = { x, y, in->lo[2] - 1.5f };
                if (coll_point_leaf(a) < 0) { a[2] = in->lo[2] + 0.2f; if (coll_point_leaf(a) < 0) continue; }
                coll_set_extra(NULL);
                coll_trace_t t;
                int hit = coll_trace(a, b, R, &t);
                coll_set_extra(objcoll_trace);
                if (!hit || t.normal[2] < 0.7f) continue;
                float q[3] = { x, y, a[2] + (b[2] - a[2]) * t.fraction + 0.01f };
                int ok = 1;
                for (int k = 0; k < 8 && ok; k++) {
                    float an = k * 0.78539816f, w[3] = { q[0] + 0.19f * cosf(an), q[1] + 0.19f * sinf(an), q[2] + 0.02f };
                    if (coll_point_leaf(w) < 0) ok = 0;
                    w[2] = q[2] + COLL_HEAD;
                    if (coll_point_leaf(w) < 0) ok = 0;
                }
                if (!ok) continue;
                float top[3] = { q[0], q[1], q[2] + 0.04f };
                coll_trace_t tt;
                if (coll_trace_body(q, top, &tt) && tt.fraction < 1.0f) continue;
                bipmove_hit_t dh;
                if (bipmove_test_point(&legal, q, amove_player_height(0.0f), R, 0.0f, &dh) && dh.t > 0.003f) continue;   /* the pill must stand legally (structure and props: the provider is on) */
                int bad = 0;
                for (int k = 0; k < 4 && !bad; k++) {
                    float an = k * 1.5707963f;
                    for (int s = 0; s < 2; s++) {
                        float pa[3] = { q[0], q[1], q[2] + (s ? COLL_HEAD : 0.0f) }, pb[3] = { pa[0] + 0.002f * cosf(an), pa[1] + 0.002f * sinf(an), pa[2] };
                        coll_trace_t pt;
                        if (objcoll_trace(pa, pb, R, &pt) && pt.fraction < 1.0f) bad = 1;
                    }
                }
                if (bad) continue;
                if (ns == ncap) { ncap *= 2; cand = realloc(cand, ncap * sizeof *cand); }
                cand[ns++] = (samp_t){ q[0], q[1], q[2] };
            }
        if (ns - first > 100) {   /* at most 100 starts an instance: a random subset */
            for (size_t i = ns - 1; i > first; i--) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; size_t j = first + rs % (i - first + 1); samp_t tmp = cand[i]; cand[i] = cand[j]; cand[j] = tmp; }
            ns = first + 100;
        }
    }
    if (ns > (size_t)cap) {
        for (size_t i = ns - 1; i > 0; i--) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; size_t j = rs % (i + 1); samp_t tmp = cand[i]; cand[i] = cand[j]; cand[j] = tmp; }
        ns = (size_t)cap;
    }
    long paths = 0, hb_new = 0, hb_fb = 0, act_paths = 0, act_new = 0, act_fb = 0;
    for (size_t si = 0; si < ns; si++)
        for (int h = 0; h < 8; h++) {
            float an = h * 0.78539816f, hx = cosf(an), hy = sinf(an), f0[3] = { cand[si].x, cand[si].y, cand[si].z };
            float e3[3] = { f0[0] + hx * walk_len, f0[1] + hy * walk_len, f0[2] };
            int near = 0;
            for (int s = 0; s < 2 && !near; s++) {
                float pa[3] = { f0[0], f0[1], f0[2] + (s ? COLL_HEAD : 0.0f) }, pb[3] = { e3[0], e3[1], e3[2] + (s ? COLL_HEAD : 0.0f) };
                coll_trace_t t;
                if (objcoll_trace(pa, pb, R + 0.05f, &t) && t.fraction < 1.0f) near = 1;
            }
            if (!near) continue;
            double nw = walk_player(f0, hx, hy), fb = walk_fallback(f0, hx, hy), best = nw > fb ? nw : fb;
            paths++;
            if (best >= 0.8333 * walk_len) {
                if (nw < 0.5 * best) hb_new++;
                if (fb < 0.5 * best) hb_fb++;
            }
            double an2 = walk_actor(f0, hx, hy, 0), af = walk_actor(f0, hx, hy, 1), ab = an2 > af ? an2 : af;
            if (ab >= 0.8333 * walk_len) {
                act_paths++;
                if (an2 < 0.5 * ab) act_new++;
                if (af < 0.5 * ab) act_fb++;
            }
        }
    printf("starts %zu walks %ld\n", ns, paths);
    printf("player_hard_blocks_mover %ld fallback %ld\n", hb_new, hb_fb);
    printf("actor_walks %ld actor_blocked_mover %ld fallback %ld\n", act_paths, act_new, act_fb);
    return 0;
}
