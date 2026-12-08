/* Starts beside placed scenery on OpenCE's mover: does a body that is put down within a metre of a prop's hull get shoved or end up in the ground / in the prop? (K2-C4)
 *
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include "-Dmemalign(a,n)=malloc(n)" tests/start_scan_test.c src/actor_mover.c src/bipmove.c src/objcoll.c src/collision.c -lm
 *   start_scan_test <bsp.dcc> <bsp.dcm> <objcoll.pak> <objfeat.pak> <scenery.txt: model_tag x y z yaw pitch roll placement per line> scan <legal|overlap|inside> <starts per instance> <frames> [dmin dmax [sink]]
 *   start_scan_test ...same five files... repro <x> <y> <z> <placement> <ring_lo> <ring_hi>
 *
 * scan: for every scenery instance, a 0.1 wu lattice around its bounds (1.3 wu margin), the floor dropped with the props off, the sphere centre put at rest height (floor + radius + 5 mm) and
 * sorted into three families by what OpenCE would say about the pill standing there (the player's pill: radius 0.2, height 0.3 between the sphere centres):
 *   legal    the centre and the head sphere centre are in free space (no structure or prop hull) and the features' deepest overlap is under 3 mm (bipmove_test_point, the check
 *            collision_fix_pill makes first, collisions.c:1038). `dist` = the horizontal distance to the nearest prop hull, 0.1 .. 1.0 wu by default.
 *   overlap  the centre is free but the pill overlaps a feature (a wall slab, a hull's skirt): collision_fix_pill's first test fails. dist 0.02 .. 1.0.
 *   inside   the centre is inside a prop's hull; dist = how far inside (the smallest horizontal ring with a free point), 0.02 .. 1.0.
 * `sink` (default 0) puts the start that far UNDER its rest height, as the compiled spawn rows do (feet 0.15 - 0.3 wu under the floor; actor_mover.c lift_out_of_solid).
 * At most `starts per instance` of each instance's candidates (the lattice in a fixed xorshift shuffle, the first that fall in the family), 8 headings (45 degree steps), per start: one amove_player_step per rendered frame (dt 1/30, 1.6 wu/s):
 * 12 frames standing (the settle), then `frames` walking. The same start is walked by a marine row actor (amove_step, 12 idle ticks then `frames` ticks of the kind-speed step). Only the player has a placement repair for a pill overlap (pill_repair; OpenCE
 * repairs a biped it teleports, not one the scenario places), so the actor's numbers decide the legal family only and are reported for the others.
 * A walk is a SHOVE when one frame moves the body more than 0.8 wu (one frame is 0.053 wu of walking; the first frame's placement repair is not counted), and it ENDS EMBEDDED when the final
 * sphere centre is inside the structure (solid 5 cm above and 5 cm below the centre: more than 5 cm under the floor) or inside a prop's hull. Prints "KEY value" lines; "unfixable" = starts amove_total_repair_failed counted (the player's pill_repair found nothing free within 0.8 wu, as biped_fix_position returns FALSE), "fixable_bad" = bad walks of the others. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.h"
#include "bipmove.h"
#include "collision.h"
#include "objcoll.h"

#define R COLL_RADIUS
#define MAX_PLACEMENTS 8192
static bipmove_bsp_t legal;
static int render_tag[MAX_PLACEMENTS];
static const float dt = 1.0f / 30.0f, speed = 1.6f, shove_len = 0.8f;

static void rotation(float yaw, float pitch, float roll, float *r) {
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    r[0] = cy * cp; r[1] = cy * sp * sr - sy * cr; r[2] = cy * sp * cr + sy * sr;
    r[3] = sy * cp; r[4] = sy * sp * sr + cy * cr; r[5] = sy * sp * cr - cy * sr;
    r[6] = -sp;     r[7] = cp * sr;                r[8] = cp * cr;
}

static int in_solid(const float c[3]) {   /* sunk: the structure is solid 5 cm above AND 5 cm below the centre (more than 5 cm under a floor; at a ledge's underside or a wall the centre can touch solid on one side, a10g's plate does it with no prop near), or the centre is inside a prop's hull */
    float up[3] = { c[0], c[1], c[2] + 0.05f }, down[3] = { c[0], c[1], c[2] - 0.05f };
    return (bipmove_point_solid(&legal, up) && bipmove_point_solid(&legal, down)) || bipmove_objects_point_solid(c);
}

/* how far inside a prop's hull the point is: the smallest horizontal ring with a free point */
static float free_depth(const float p[3], float limit) {
    for (float r = 0.02f; r <= limit; r += 0.02f)
        for (int k = 0; k < 24; k++) {
            float an = k * 0.2617994f, q[3] = { p[0] + r * cosf(an), p[1] + r * sinf(an), p[2] };
            if (!bipmove_objects_point_solid(q)) return r;
        }
    return limit + 1.0f;
}
/* the horizontal distance from a free point to the nearest prop hull, ring search at three heights of the pill */
static float hull_distance(const float p[3], float limit) {
    for (float r = 0.02f; r <= limit; r += 0.02f)
        for (int k = 0; k < 24; k++) {
            float an = k * 0.2617994f;
            for (int s = 0; s < 3; s++) {
                float q[3] = { p[0] + r * cosf(an), p[1] + r * sinf(an), p[2] + s * 0.15f };
                if (bipmove_objects_point_solid(q)) return r;
            }
        }
    return limit + 1.0f;
}

typedef struct { int shove, embedded; float stepmax; float end[3]; } walk_t;

/* the player: 12 frames standing, then `frames` walking. feet = the lower sphere's centre. */
static walk_t walk_player(const float f0[3], float hx, float hy, int frames) {
    walk_t w = { 0, 0, 0.0f, { 0, 0, 0 } };
    float feet[3] = { f0[0], f0[1], f0[2] }, prev[3] = { f0[0], f0[1], f0[2] }, fall = 0.0f, step = speed * dt;
    int grounded = 0;
    amove_reset(AMOVE_PLAYER_BODY);
    amove_player_in_t in = { { 0, 0 }, { hx, hy }, dt, 0.0f, 0.0f, 1, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
    amove_player_out_t out;
    for (int k = 0; k < 12 + frames; k++) {
        in.delta[0] = k < 12 ? 0.0f : hx * step; in.delta[1] = k < 12 ? 0.0f : hy * step; in.fall_speed = fall; in.airborne = !grounded;
        amove_player_step(&in, feet, &out);
        fall = out.fall_speed; grounded = out.grounded;
        float d = sqrtf((feet[0] - prev[0]) * (feet[0] - prev[0]) + (feet[1] - prev[1]) * (feet[1] - prev[1]) + (feet[2] - prev[2]) * (feet[2] - prev[2]));
        if (k >= 1 && d > w.stepmax) w.stepmax = d;
        memcpy(prev, feet, 12);
    }
    w.shove = w.stepmax > shove_len;
    w.embedded = in_solid(feet);
    memcpy(w.end, feet, 12);
    return w;
}

/* a marine row actor: the position is the biped origin (the sphere centre is R above it) */
static walk_t walk_actor(const float f0[3], float hx, float hy, int frames) {
    walk_t w = { 0, 0, 0.0f, { 0, 0, 0 } };
    amove_body_t who = { GP_INVALID_ID, GP_INVALID_ID, GP_MARINE, 0, atan2f(hy, hx) };
    float pos[3] = { f0[0], f0[1], f0[2] - R }, prev[3], none[3] = { 0, 0, 0 }, step = speed * dt;
    uint32_t tick = 1;
    amove_reset(0);
    memcpy(prev, pos, 12);
    for (int k = 0; k < 12 + frames; k++) {
        float d3[3] = { k < 12 ? 0.0f : hx * step, k < 12 ? 0.0f : hy * step, 0.0f };
        amove_step(0, &who, tick++, pos, k < 12 ? none : d3);
        float d = sqrtf((pos[0] - prev[0]) * (pos[0] - prev[0]) + (pos[1] - prev[1]) * (pos[1] - prev[1]) + (pos[2] - prev[2]) * (pos[2] - prev[2]));
        if (k >= 1 && d > w.stepmax) w.stepmax = d;
        memcpy(prev, pos, 12);
    }
    w.shove = w.stepmax > shove_len;
    float c[3] = { pos[0], pos[1], pos[2] + R };
    w.embedded = in_solid(c);
    memcpy(w.end, c, 12);
    return w;
}

typedef struct { float x, y, z, dist; int place; } samp_t;

static int load_scenery(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    int tag, pl;
    float p[6];
    memset(render_tag, 0xff, sizeof render_tag);
    while (fscanf(f, "%d %f %f %f %f %f %f %d", &tag, p, p + 1, p + 2, p + 3, p + 4, p + 5, &pl) == 8) {
        int e = objcoll_find_model((uint32_t)tag);
        if (e < 0) continue;
        float r[9];
        rotation(p[3], p[4], p[5], r);
        objcoll_add(e, p, r, 1.0f, pl);
        if (pl >= 0 && pl < MAX_PLACEMENTS) render_tag[pl] = tag;
    }
    fclose(f);
    objcoll_build();
    coll_set_extra(objcoll_trace);
    return 0;
}

static int scan(int mode, int per, int frames, float dmin, float dmax, float sink) {
    unsigned long long rs = 88172645463325252ull;
    long starts = 0, unfixable = 0, unfixable_bad = 0, fixable_bad = 0, walks = 0, pl_shove = 0, pl_embed = 0, ac_walks = 0, ac_shove = 0, ac_embed = 0;
    static long model_bad[MAX_PLACEMENTS];
    static int model_tag_seen[MAX_PLACEMENTS];
    int nmodels = 0;
    float pillh = amove_player_height(0.0f);
    int printed = 0;
    for (unsigned o = 0; o < objcoll_count(); o++) {
        const objcoll_instance_t *in = objcoll_instance(o);
        if (in->hi[0] - in->lo[0] > 40 || in->hi[1] - in->lo[1] > 40) continue;
        size_t cap = 20000, ns = 0, nl = 0;
        samp_t *cand = malloc((size_t)per * sizeof *cand + sizeof *cand);
        float (*lat)[2] = malloc(cap * sizeof *lat);
        for (float x = in->lo[0] - 1.3f; x <= in->hi[0] + 1.3f && nl < cap; x += 0.1f)
            for (float y = in->lo[1] - 1.3f; y <= in->hi[1] + 1.3f && nl < cap; y += 0.1f) { lat[nl][0] = x; lat[nl][1] = y; nl++; }
        for (size_t i = nl; i > 1; i--) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; size_t j = rs % i; float tx = lat[i - 1][0], ty = lat[i - 1][1]; lat[i - 1][0] = lat[j][0]; lat[i - 1][1] = lat[j][1]; lat[j][0] = tx; lat[j][1] = ty; }
        for (size_t li = 0; li < nl && ns < (size_t)per; li++) {   /* the lattice in a fixed shuffled order, the first `per` that fall in the family */
            float x = lat[li][0], y = lat[li][1];
            float a[3] = { x, y, in->lo[2] + 0.6f }, b[3] = { x, y, in->lo[2] - 1.5f };
            if (coll_point_leaf(a) < 0) { a[2] = in->lo[2] + 0.2f; if (coll_point_leaf(a) < 0) continue; }
            coll_set_extra(NULL);
            coll_trace_t t;
            int hit = coll_trace(a, b, R, &t);
            coll_set_extra(objcoll_trace);
            if (!hit || t.normal[2] < 0.7f) continue;
            float q[3] = { x, y, a[2] + (b[2] - a[2]) * t.fraction + 0.005f }, top[3] = { q[0], q[1], q[2] + pillh };
            if (coll_point_leaf(q) < 0 || coll_point_leaf(top) < 0) continue;
            int solid = bipmove_objects_point_solid(q) || bipmove_point_solid(&legal, q), solid_top = bipmove_objects_point_solid(top) || bipmove_point_solid(&legal, top);
            bipmove_hit_t dh;
            int overlap = bipmove_test_point(&legal, q, pillh, R, 0.0f, &dh) && dh.t > 0.003f;
            float d;
            if (mode == 0) {
                if (solid || solid_top || overlap) continue;
                d = hull_distance(q, dmax);
            } else if (mode == 1) {
                if (solid || solid_top || !overlap) continue;
                d = hull_distance(q, dmax);
            } else {
                if (bipmove_point_solid(&legal, q) || !bipmove_objects_point_solid(q)) continue;
                d = free_depth(q, dmax);
            }
            if (d < dmin || d > dmax) continue;
            cand[ns++] = (samp_t){ q[0], q[1], q[2], d, in->placement };
        }
        free(lat);
        for (size_t si = 0; si < ns; si++) {
            starts++;
            int bad_start = 0;
            uint32_t failed0 = amove_total_repair_failed;
            for (int h = 0; h < 8; h++) {
                float an = h * 0.78539816f, hx = cosf(an), hy = sinf(an), f0[3] = { cand[si].x, cand[si].y, cand[si].z - sink };
                walk_t p = walk_player(f0, hx, hy, frames), a = walk_actor(f0, hx, hy, frames);
                walks++; ac_walks++;
                if (p.shove) pl_shove++;
                if (p.embedded) pl_embed++;
                if (a.shove) ac_shove++;
                if (a.embedded) ac_embed++;
                if (p.shove || p.embedded || (mode == 0 && (a.shove || a.embedded))) {   /* the overlap / inside families are the PLAYER's pill (pill_repair); the actor numbers are reported only */
                    bad_start = 1;
                    if (printed < 6) {
                        printed++;
                        printf("BAD placement %d start %.3f %.3f %.3f dist %.2f heading %d player step %.2f end %.3f %.3f %.3f embedded %d actor step %.2f embedded %d\n", cand[si].place, cand[si].x, cand[si].y,
                               cand[si].z, cand[si].dist, h * 45, p.stepmax, p.end[0], p.end[1], p.end[2], p.embedded, a.stepmax, a.embedded);
                    }
                }
            }
            int failed = amove_total_repair_failed != failed0;
            if (failed) { unfixable++; if (bad_start) unfixable_bad++; }
            else if (bad_start) fixable_bad++;
            if (bad_start && cand[si].place >= 0 && cand[si].place < MAX_PLACEMENTS && render_tag[cand[si].place] >= 0) {
                int tg = render_tag[cand[si].place], m = 0;
                for (; m < nmodels && model_tag_seen[m] != tg; m++) {}
                if (m == nmodels && nmodels < MAX_PLACEMENTS) model_tag_seen[nmodels++] = tg;
                model_bad[m]++;
            }
        }
        free(cand);
    }
    printf("starts %ld walks %ld\n", starts, walks);
    printf("player_shove %ld player_embedded %ld\n", pl_shove, pl_embed);
    printf("actor_walks %ld actor_shove %ld actor_embedded %ld\n", ac_walks, ac_shove, ac_embed);
    printf("unfixable_starts %ld unfixable_bad %ld fixable_bad %ld\n", unfixable, unfixable_bad, fixable_bad);
    for (int m = 0; m < nmodels; m++) printf("MODEL %d bad_starts %ld\n", model_tag_seen[m], model_bad[m]);
    return 0;
}

/* the reviewer's start: a body put at (x, y, z) beside placement `placement`, and the rings of legal starts around that placement's origin */
static int repro(float x, float y, float z, int placement, float ring_lo, float ring_hi) {
    int inst = objcoll_find_instance(placement);
    if (inst < 0) { printf("no instance\n"); return 3; }
    const objcoll_instance_t *in = objcoll_instance((unsigned)inst);
    float p[3] = { x, y, z };
    float dx = x - in->pos[0], dy = y - in->pos[1];
    printf("start_to_origin %.3f objects_solid %d structure_solid %d depth %.3f\n", sqrtf(dx * dx + dy * dy), bipmove_objects_point_solid(p), bipmove_point_solid(&legal, p), free_depth(p, 3.0f));
    uint32_t failed0 = amove_total_repair_failed;
    int shoves = 0, embedded = 0;
    for (int h = 0; h < 8; h++) {
        walk_t w = walk_player(p, cosf(h * 0.78539816f), sinf(h * 0.78539816f), 30);
        shoves += w.shove; embedded += w.embedded;
    }
    printf("repro_repair_failed %u repro_shoves %d repro_embedded %d\n", (unsigned)(amove_total_repair_failed - failed0), shoves, embedded);
    long ring_starts = 0, ring_bad = 0;
    float pillh = amove_player_height(0.0f);
    for (float rad = ring_lo; rad <= ring_hi; rad += 0.2f)
        for (int k = 0; k < 24; k++) {
            float an = k * 0.2617994f, rx = in->pos[0] + rad * cosf(an), ry = in->pos[1] + rad * sinf(an);
            float a[3] = { rx, ry, z + 0.6f }, b[3] = { rx, ry, z - 1.5f };
            coll_set_extra(NULL);
            coll_trace_t t;
            int hit = coll_trace(a, b, R, &t);
            coll_set_extra(objcoll_trace);
            if (!hit || t.normal[2] < 0.7f) continue;
            float q[3] = { rx, ry, a[2] + (b[2] - a[2]) * t.fraction + 0.005f }, top[3] = { q[0], q[1], q[2] + pillh };
            bipmove_hit_t dh;
            if (in_solid(q) || in_solid(top) || (bipmove_test_point(&legal, q, pillh, R, 0.0f, &dh) && dh.t > 0.003f)) continue;
            ring_starts++;
            int bad = 0;
            for (int h = 0; h < 8; h++) {
                walk_t w = walk_player(q, cosf(h * 0.78539816f), sinf(h * 0.78539816f), 30);
                bad |= w.shove || w.embedded;
            }
            ring_bad += bad;
        }
    printf("ring_starts %ld ring_bad %ld\n", ring_starts, ring_bad);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 8) { fprintf(stderr, "usage\n"); return 2; }
    if (coll_load(argv[1])) return 3;
    amove_set_enabled(1);
    if (objcoll_load(argv[3]) || objcoll_load_features(argv[4])) return 4;
    if (amove_load(argv[2])) return 5;
    if (bipmove_load_files(&legal, argv[1], argv[2])) return 6;
    if (load_scenery(argv[5])) return 7;
    if (!strcmp(argv[6], "scan") && argc >= 10) {
        int mode = !strcmp(argv[7], "legal") ? 0 : !strcmp(argv[7], "overlap") ? 1 : 2;
        return scan(mode, atoi(argv[8]), atoi(argv[9]), argc > 10 ? (float)atof(argv[10]) : 0.1f, argc > 11 ? (float)atof(argv[11]) : 1.0f, argc > 12 ? (float)atof(argv[12]) : 0.0f);
    }
    if (!strcmp(argv[6], "repro") && argc >= 13)
        return repro((float)atof(argv[7]), (float)atof(argv[8]), (float)atof(argv[9]), atoi(argv[10]), (float)atof(argv[11]), (float)atof(argv[12]));
    return 2;
}
