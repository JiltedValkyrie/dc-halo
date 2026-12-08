/* Host tests for src/bipmove.c (OpenCE's biped movement over the .dcm collision features). Driven by tests/test_bipmove.py; every mode prints
 * one verdict line starting with PASS or FAIL (and numbers) and exits non-zero on a failure.
 *
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Dmemalign\(a,n\)=malloc\(n\) -Isrc -Itests -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -DBIPMOVE_STATS \
 *       tests/bipmove_test.c src/bipmove.c src/collision.c tests/bipmove_oracle.c -lm -o bipmove_test
 *
 * modes (<dcc> <dcm> are the paired files of one BSP, assets_build/<map>/bsp/<name>.dcc / .dcm; <oceb> the raw sbsp tables for the oracle):
 *   query <dcc> <dcm> <cases>            sets of bipmove_query_sphere per "cx cy cz r" line (compared with the python reference)
 *   dump <dcc> <dcm> <first> <count>     decoded surfaces; leaves <dcc> <dcm>: decoded leaf lists; size <dcc> <dcm>: memory and cache fit
 *   diff <dcc> <dcm> <oceb> <moves>      bipmove_move_pill against the independent port (tests/bipmove_oracle.c) on random pill moves
 *   depth <dcc> <dcm> <oceb> <n>         feature depth against the exact polygon distance (brute force over the raw tables)
 *   cap <dcc> <dcm> <oceb> <moves>       the 16 collision limit
 *   synth <dir>                          hand built worlds written by tests/bipmove_fixtures.py
 *   walk <dcc> <dcm> <starts> <ticks> <min_k>      paired straight walks against coll_slide_height + coll_ground
 *   stepup <dcc> <dcm> <places> <ticks> <min_k>    the places where that step-up redo succeeded
 *   bench <dcc> <dcm> <starts> <ticks> <min_k>     host timing, free / blocked, against the same path
 *   neighbours <dcc> <dcm> <truth.bin>   bipmove_surface_neighbour of EVERY ring edge against the neighbours of the raw edge records (int32 per ring entry, surface order)
 *   climbbench <dcc> <dcm> <walkers> <ticks>   host timing of chained climbs_anything walkers (bipmove_update_physics with the stick across every ring edge)
 *   actorflags <dcc> <dcm>               bipmove_actor_step's in_flags: ABSOLUTE_MOVEMENT passes, CROUCHED derives from crouch != 0 (bipeds.c:3956)
 *   golden <dcc> <dcm> <cases>           answers the case lines of tests/oracle/opence_oracle_main.c (Q query, T depth, M move, F fix_pill, P physics)
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "bipmove.h"
#include "collision.h"
#include "bipmove_oracle.h"

static int failures;
static void copy3(float *o, const float *a) { o[0] = a[0]; o[1] = a[1]; o[2] = a[2]; }
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static bipmove_bsp_t g_bsp;
static const char *g_dcc, *g_dcm;

static int load(const char *dcc, const char *dcm) {
    g_dcc = dcc; g_dcm = dcm;
    bipmove_free(&g_bsp);
    if (bipmove_load_files(&g_bsp, dcc, dcm)) {
        printf("FAIL: load %s %s\n", dcc, dcm);
        return -1;
    }
    return 0;
}

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

/* deterministic generator */
static uint64_t rng_state = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { rng_state = rng_state * 6364136223846793005ull + 1442695040888963407ull; return (uint32_t)(rng_state >> 33); }
static float frand(void) { return (float)(rnd() & 0xFFFFFF) / (float)0x1000000; }
static float frange(float a, float b) { return a + (b - a) * frand(); }

/* ---- sample positions on real floors ---------------------------------------------------------------------------------------------- */

typedef struct { float p[3]; } pt_t;

/* Centroids of upward facing surfaces (normal z >= zmin) lifted by `lift`, at most `want`, spread over the surface list. */
static int floor_samples(pt_t *out, int want, float zmin, float lift) {
    int total = 0;
    for (uint32_t s = 0; s < g_bsp.surfaces; s++) {
        bipmove_surface_t sf;
        bipmove_surface(&g_bsp, s, &sf);
        bipmove_plane_t pl;
        bipmove_plane(&g_bsp, sf.plane16, &pl);
        if (pl.n[2] >= zmin)
            total++;
    }
    if (!total)
        return 0;
    int n = 0, seen = 0;
    double stride = (double)total / want;
    double next = 0;
    for (uint32_t s = 0; s < g_bsp.surfaces && n < want; s++) {
        bipmove_surface_t sf;
        bipmove_surface(&g_bsp, s, &sf);
        bipmove_plane_t pl;
        bipmove_plane(&g_bsp, sf.plane16, &pl);
        if (pl.n[2] < zmin)
            continue;
        if (seen++ < next)
            continue;
        next += stride;
        float c[3] = { 0, 0, 0 };
        for (int k = 0; k < sf.n; k++) {
            float v[3];
            bipmove_vertex(&g_bsp, sf.vertex[k], v);
            c[0] += v[0]; c[1] += v[1]; c[2] += v[2];
        }
        for (int i = 0; i < 3; i++) c[i] /= sf.n;
        out[n].p[0] = c[0] + pl.n[0] * lift; out[n].p[1] = c[1] + pl.n[1] * lift; out[n].p[2] = c[2] + pl.n[2] * lift;
        n++;
    }
    return n;
}

/* ---- mode: query ------------------------------------------------------------------------------------------------------------------- */

/* cases file: lines "cx cy cz r"; prints per case "S ids | V ids | E owner:start ..." in discovery order */
static int mode_query(const char *cases) {
    FILE *f = fopen(cases, "r");
    if (!f) { printf("FAIL: cases\n"); return 1; }
    static bipmove_query_t q;
    float c[3], r;
    while (fscanf(f, "%f %f %f %f", &c[0], &c[1], &c[2], &r) == 4) {
        bipmove_query_sphere(&g_bsp, c, r, &q);
        printf("S");
        for (int i = 0; i < q.surface_count; i++) printf(" %u", q.surface[i]);
        printf(" | V");
        for (int i = 0; i < q.vertex_count; i++) printf(" %u", q.vertex[i]);
        printf(" | E");
        for (int i = 0; i < q.edge_count; i++) printf(" %u:%u", q.edge_owner[i], q.edge_start[i]);
        printf(" | L");
        for (int i = 0; i < q.leaf_count; i++) printf(" %u", q.leaf[i]);
        printf("\n");
    }
    fclose(f);
    return 0;
}

/* ---- mode: dump (surface / vertex / leaf tables for the python reference) --------------------------------------------------------- */
static int mode_dump(int first, int count) {
    for (int s = first; s < first + count && (uint32_t)s < g_bsp.surfaces; s++) {
        bipmove_surface_t sf;
        bipmove_surface(&g_bsp, (uint32_t)s, &sf);
        printf("%d %u %u %u %d", s, sf.plane16, sf.flags, sf.n, sf.material);
        for (int k = 0; k < sf.n; k++) {
            float v[3];
            bipmove_vertex(&g_bsp, sf.vertex[k], v);
            printf(" %u %.9g %.9g %.9g", sf.vertex[k], v[0], v[1], v[2]);
        }
        printf(" m%u", sf.valid_mask);
        for (int k = 0; k < sf.n; k++) if (sf.valid_mask >> k & 1) printf(" o%d:%u", k, sf.owner[k]);
        printf("\n");
    }
    return 0;
}

static int mode_leaves(void) {
    static uint16_t buf[4096];
    for (uint32_t l = 0; l < g_bsp.leaves; l++) {
        int n = bipmove_leaf_surfaces(&g_bsp, l, buf, 4096);
        printf("%u %d", l, n);
        for (int i = 0; i < n && i < 4096; i++) printf(" %u", buf[i]);
        printf("\n");
    }
    return 0;
}

/* ---- mode: size -------------------------------------------------------------------------------------------------------------------- */
static int mode_size(void) {
    uint32_t maxleaf = 0, maxblock = 0;
    static uint16_t buf[4096];
    for (uint32_t l = 0; l < g_bsp.leaves; l++) {
        int n = bipmove_leaf_surfaces(&g_bsp, l, buf, 4096);
        if ((uint32_t)n > maxleaf) maxleaf = (uint32_t)n;
    }
    for (uint32_t blk = 0; blk < g_bsp.lblocks; blk++) {
        uint32_t sum = 0;
        for (uint32_t i = 0; i < 8 && blk * 8 + i < g_bsp.leaves; i++) sum += (uint32_t)bipmove_leaf_surfaces(&g_bsp, blk * 8 + i, buf, 4096);
        if (sum > maxblock) maxblock = sum;
    }
    printf("SIZE dcm %zu struct %zu total %zu max_leaf_items %u max_block_items %u (cache slot %d) surfaces %u vertices %u leaves %u\n", g_bsp.dcm_size,
           sizeof g_bsp, bipmove_memory(&g_bsp), maxleaf, maxblock, BIPMOVE_LEAF_ITEMS, g_bsp.surfaces, g_bsp.vertices, g_bsp.leaves);
    return 0;
}

/* ---- mode: diff (bipmove_move_pill against the independent oracle) ------------------------------------------------------------------ */

static float vdist(const float *a, const float *b) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }

/* Random pill moves from floor samples: same inputs to bipmove and to the oracle (raw sbsp tables, bsp2d walk, OpenCE expressions). */
static int mode_diff(const char *oceb, int moves) {
    if (ora_load(oceb)) { printf("FAIL: oracle load %s\n", oceb); return 1; }
    int nsamp = moves / 4 + 1;
    pt_t *samples = malloc(sizeof(pt_t) * (size_t)nsamp);
    nsamp = floor_samples(samples, nsamp, 0.3f, 0.2f);
    int bad = 0, total = 0, hit_moves = 0, count_diff = 0, pos_diff = 0, vel_diff = 0, plane_diff = 0, flag_diff = 0, pen_moves = 0, pen_far = 0;
    double worst_pos = 0, worst_vel = 0;
    for (int i = 0; i < moves && nsamp; i++) {
        const pt_t *s = &samples[i % nsamp];
        float pos[3] = { s->p[0] + frange(-0.3f, 0.3f), s->p[1] + frange(-0.3f, 0.3f), s->p[2] + ((i % 8 == 7) ? frange(-0.15f, 0.0f) : frange(0.0f, 0.4f)) };
        float speed = (i % 3 == 0) ? frange(0.01f, 0.06f) : frange(0.02f, 0.5f);   /* walking ticks and long sweeps */
        float ang = frange(0, 6.2831853f);
        float vel[3] = { cosf(ang) * speed, sinf(ang) * speed, (i % 2) ? -1.0f / 128.0f : frange(-0.1f, 0.1f) };
        float height = (i % 4 == 3) ? 0.3f : 0.0f;   /* the player's pill 0.30 */
        float radius = (i % 5 == 0) ? 0.18f : 0.2f;
        float np[3], nv[3], op[3], ov[3];
        bipmove_hit_t h[16];
        ora_hit_t oh[16];
        int n = bipmove_move_pill(&g_bsp, pos, vel, height, radius, 16, np, nv, h);
        int on = ora_move_pill(pos, vel, height, radius, op, ov, 16, oh);
        total++;
        if (n) hit_moves++;
        /* a start inside a feature makes many t = 0 contacts that tie, and the winner is the first feature in discovery order, which the flat
         * leaf lists may order differently from OpenCE's pruned bsp2d walk (documented in docs/archive/reference/ASSETS.md): those moves are counted apart */
        bipmove_hit_t inside;
        int penetrating = bipmove_test_point(&g_bsp, pos, height, radius, 0.1f, &inside) && inside.t > 1e-4f;
        int moved_bad = 0;
        /* the extra plane after 2-3 clips exists only when a clip normal has k < 0 exactly: a -1e-9 of float noise decides it */
        int nreal = 0, onreal = 0;
        for (int k = 0; k < n; k++) nreal += h[k].surface >= 0;
        for (int k = 0; k < on; k++) onreal += oh[k].surface >= 0;
        if (penetrating) pen_moves++;
        double dp = vdist(np, op), dv = vdist(nv, ov);
        if (!penetrating) {
            if (dp > worst_pos) worst_pos = dp;
            if (dv > worst_vel) worst_vel = dv;
            if (nreal != onreal) { count_diff++; moved_bad = 1; }
            if (dp > 2e-4) { pos_diff++; moved_bad = 1; }
            if (dv > 2e-4) { vel_diff++; moved_bad = 1; }
            for (int k = 0; k < nreal && k < onreal; k++) {
                if (vdist(h[k].plane.n, oh[k].normal) > 1e-3f) { plane_diff++; moved_bad = 1; break; }
                if (h[k].flags != oh[k].flags) { flag_diff++; moved_bad = 1; break; }
            }
        } else if (dp > 0.1) {
            pen_far++;
        }
        if (moved_bad && ++bad <= 4)
            printf("  diff move %d: pos %.9g %.9g %.9g vel %.9g %.9g %.9g h %.2f r %.2f: hits %d vs %d, end %.5f %.5f %.5f vs %.5f %.5f %.5f\n", i, pos[0], pos[1], pos[2], vel[0], vel[1], vel[2],
                   height, radius, n, on, np[0], np[1], np[2], op[0], op[1], op[2]);
    }
    /* grazing contacts (a slide along a wall past the cylinder of an almost coplanar edge) flip on float noise: bound the rate and the size */
    int ok = bad * 500 <= (total - pen_moves) && worst_pos < 5e-3 && worst_vel < 5e-3 && flag_diff == 0;
    printf("%s: moves %d (with hits %d; %d start inside a feature, %d of those end > 0.1 wu apart) clean mismatching %d [real hit count %d, end position %d, end velocity %d, plane %d, flags %d] worst clean |pos| %.2e |vel| %.2e\n",
           ok ? "PASS" : "FAIL", total, hit_moves, pen_moves, pen_far, bad, count_diff, pos_diff, vel_diff, plane_diff, flag_diff, worst_pos, worst_vel);
    free(samples);
    return ok ? 0 : 1;
}

/* ---- mode: synth (hand built worlds from tests/bipmove_fixtures.py) --------------------------------------------------------------- */

static bipmove_kind_t cyborg_kind(float radius, float min_k) {
    bipmove_kind_t k;
    bipmove_kind_default(&k, radius);
    k.minimum_normal_k = min_k;
    return k;
}

static int load_syn(const char *dir, const char *name) {
    char a[1024], b[1024];
    snprintf(a, sizeof a, "%s/%s.dcc", dir, name);
    snprintf(b, sizeof b, "%s/%s.dcm", dir, name);
    return load(a, b);
}

/* an AI tick: world aligned movement (dx, dy) per tick, facing +x, acceleration unlimited like animation driven AI (bipeds.c:3762) */
static int ai_tick(bipmove_actor_t *a, const bipmove_kind_t *k, float origin[3], float dx, float dy, bipmove_physics_t *step) {
    bipmove_input_t in;
    bipmove_input_default(&in);
    in.movement_desired[0] = dx;
    in.movement_desired[1] = dy;
    in.acceleration_maximum = (a->airborne || a->slipping) ? 0.0053333333f : BIPMOVE_REAL_MAX;
    return bipmove_actor_step(&g_bsp, a, k, &in, origin, step);
}

static int near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

static void synth_room(const char *dir) {
    if (load_syn(dir, "room")) { failures++; return; }
    bipmove_kind_t k = cyborg_kind(0.2f, 0.70710677f);
    /* flat floor holds: an AI sphere at rest keeps its place, stays supported on the floor plane */
    bipmove_actor_t a;
    bipmove_actor_init(&a);
    float origin[3] = { 0.5f, -0.4f, 0.0f };
    bipmove_physics_t st;
    int airborne_ticks = 0;
    for (int i = 0; i < 90; i++) {
        ai_tick(&a, &k, origin, 0, 0, &st);
        airborne_ticks += a.airborne;
    }
    CHECK(airborne_ticks == 0, "flat floor: airborne %d ticks", airborne_ticks);
    CHECK(near(origin[2], 0.0f, 1e-4f) && near(origin[0], 0.5f, 1e-4f) && near(origin[1], -0.4f, 1e-4f), "flat floor: drifted to %.5f %.5f %.5f", origin[0], origin[1], origin[2]);
    CHECK(near(a.ground_plane.n[2], 1.0f, 1e-5f) && a.support_surface >= 0, "flat floor: ground plane %.3f support %d", a.ground_plane.n[2], a.support_surface);
    CHECK(fabsf(a.velocity[2]) < 0.01f, "flat floor: velocity z %.5f", a.velocity[2]);

    /* walking on it: 30 ticks of 0.04 wu keep the height */
    for (int i = 0; i < 30; i++)
        ai_tick(&a, &k, origin, 0.04f, 0.0f, &st);
    CHECK(near(origin[0], 0.5f + 1.2f, 2e-3f) && near(origin[2], 0.0f, 1e-4f) && !a.airborne, "walk on flat floor: %.4f %.4f %.4f airborne %d", origin[0], origin[1], origin[2], a.airborne);

    /* falls from 0.8 wu above the floor under global_gravity and lands: about sqrt(2 * 0.8 / g) = 21 ticks */
    bipmove_actor_init(&a);
    float drop[3] = { -1.0f, 1.0f, 0.8f };
    int landed = -1;
    float landing = 0;
    for (int i = 0; i < 60 && landed < 0; i++) {
        ai_tick(&a, &k, drop, 0, 0, &st);
        if (!a.airborne && st.landing_velocity > 0.001f) { landed = i; landing = st.landing_velocity; }
    }
    printf("  fall from 0.8 wu: landed on tick %d, landing velocity %.4f wu/tick, rests at z %.4f (free fall sqrt(2 * 0.8 / g) = %.1f ticks)\n", landed, landing, drop[2], sqrtf(2.0f * 0.8f / BIPMOVE_GRAVITY));
    CHECK(landed >= 19 && landed <= 24, "fall: landed on tick %d", landed);
    CHECK(near(drop[2], 0.0f, 2e-3f), "fall: rests at z %.4f", drop[2]);
    CHECK(landing > 0.05f && landing < 0.12f, "fall: landing velocity %.4f", landing);

    /* FIREFIGHT's TERMINUS: half gravity (bipmove_set_gravity_scale): the same fall takes sqrt(2) times as long and lands sqrt(2) times slower; 1.0 again afterwards gives the old numbers back */
    {
        CHECK(bipmove_gravity_scale() == 1.0f, "gravity scale defaults to 1");
        bipmove_set_gravity_scale(0.5f);
        bipmove_actor_init(&a);
        float half[3] = { -1.0f, 1.0f, 0.8f };
        int half_landed = -1;
        float half_landing = 0;
        for (int i = 0; i < 80 && half_landed < 0; i++) {
            ai_tick(&a, &k, half, 0, 0, &st);
            if (!a.airborne && st.landing_velocity > 0.001f) { half_landed = i; half_landing = st.landing_velocity; }
        }
        printf("  half gravity fall from 0.8 wu: landed on tick %d (full %d), landing velocity %.4f (full %.4f)\n", half_landed, landed, half_landing, landing);
        CHECK(half_landed >= (int)(landed * 1.35f) && half_landed <= (int)(landed * 1.5f) + 1, "half gravity: landed on tick %d, full gravity %d", half_landed, landed);
        CHECK(near(half_landing, landing * 0.7071f, 0.012f), "half gravity: landing velocity %.4f vs %.4f", half_landing, landing * 0.7071f);
        bipmove_set_gravity_scale(-3.0f);   /* a bad scale is 1 */
        CHECK(bipmove_gravity_scale() == 1.0f, "a bad gravity scale reads as 1");
        bipmove_actor_init(&a);
        float again[3] = { -1.0f, 1.0f, 0.8f };
        int again_landed = -1;
        for (int i = 0; i < 60 && again_landed < 0; i++) {
            ai_tick(&a, &k, again, 0, 0, &st);
            if (!a.airborne && st.landing_velocity > 0.001f) again_landed = i;
        }
        CHECK(again_landed == landed, "gravity 1.0 again: landed on tick %d, was %d", again_landed, landed);
    }

    /* wall: a sphere sweeping into the x = 3 wall stops its centre 0.2 short and keeps the sliding part of the move */
    float p[3] = { 2.7f, 0.0f, 0.5f }, v[3] = { 0.5f, 0.2f, 0.0f }, np[3], nv[3];
    bipmove_hit_t h[16];
    int n = bipmove_move_pill(&g_bsp, p, v, 0.0f, 0.2f, 16, np, nv, h);
    CHECK(n == 1 && near(np[0], 2.8f, 1e-4f) && near(np[1], 0.2f, 1e-4f) && near(np[2], 0.5f, 1e-4f), "wall slide: n %d end %.4f %.4f %.4f", n, np[0], np[1], np[2]);
    CHECK(near(h[0].plane.n[0], -1.0f, 1e-5f) && near(nv[0], 0.0f, 1e-5f) && near(nv[1], 0.2f, 1e-5f), "wall slide: normal %.3f velocity %.4f %.4f", h[0].plane.n[0], nv[0], nv[1]);

    /* start inside the wall clearance, moving into it: pushed out to 2.8 (collision_move_point clips the position to the offset plane) */
    float pin[3] = { 2.85f, 0.0f, 0.5f }, vin[3] = { 0.02f, 0.0f, 0.0f };
    n = bipmove_move_pill(&g_bsp, pin, vin, 0.0f, 0.2f, 16, np, nv, h);
    CHECK(n >= 1 && near(np[0], 2.8f, 1e-4f) && near(h[0].t, 0.0f, 1e-6f), "pushed out: n %d x %.5f t %.4f", n, np[0], n ? h[0].t : -1.0f);
    /* moving away from it: not touched (OpenCE ignores features the velocity leaves), the sphere stays inside until it has left */
    float vaway[3] = { -0.02f, 0.0f, 0.0f };
    n = bipmove_move_pill(&g_bsp, pin, vaway, 0.0f, 0.2f, 16, np, nv, h);
    CHECK(n == 0 && near(np[0], 2.83f, 1e-5f), "moving out of a feature is free: n %d x %.5f", n, np[0]);
    /* inside the floor clearance with the pressing velocity of the ground branch: lifted to the floor offset */
    float pf[3] = { 0.0f, 0.0f, 0.15f }, vf[3] = { 0.0f, 0.0f, -1.0f / 128 };
    n = bipmove_move_pill(&g_bsp, pf, vf, 0.0f, 0.2f, 16, np, nv, h);
    CHECK(n >= 1 && near(np[2], 0.2f, 1e-4f), "floor push out: n %d z %.5f", n, np[2]);

    /* corner of two walls: the diagonal move ends on the corner line, velocity gone */
    float pc[3] = { 2.5f, 2.5f, 0.5f }, vc[3] = { 0.5f, 0.5f, 0.0f };
    n = bipmove_move_pill(&g_bsp, pc, vc, 0.0f, 0.2f, 16, np, nv, h);
    CHECK(near(np[0], 2.8f, 1e-3f) && near(np[1], 2.8f, 1e-3f) && near(np[2], 0.5f, 1e-4f) && fabsf(nv[0]) + fabsf(nv[1]) < 1e-4f, "corner: end %.4f %.4f %.4f vel %.5f %.5f", np[0], np[1], np[2], nv[0], nv[1]);
    CHECK(n >= 2, "corner: %d hits", n);
    /* three planes (two walls and the floor): the point where they meet, at rest */
    float pt3[3] = { 2.5f, 2.5f, 0.6f }, vt3[3] = { 0.5f, 0.5f, -0.5f };
    n = bipmove_move_pill(&g_bsp, pt3, vt3, 0.0f, 0.2f, 16, np, nv, h);
    CHECK(near(np[0], 2.8f, 1e-3f) && near(np[1], 2.8f, 1e-3f) && near(np[2], 0.2f, 1e-3f) && fabsf(nv[0]) + fabsf(nv[1]) + fabsf(nv[2]) < 1e-4f, "3 planes: end %.4f %.4f %.4f vel %.5f %.5f %.5f", np[0], np[1], np[2], nv[0], nv[1], nv[2]);
    CHECK(n >= 3, "3 planes: %d hits", n);
    /* crease of floor and wall: the move continues along the crease line */
    float pw[3] = { 2.5f, 0.0f, 0.2f }, vw[3] = { 0.5f, 0.3f, -1.0f / 128 };
    n = bipmove_move_pill(&g_bsp, pw, vw, 0.0f, 0.2f, 16, np, nv, h);
    CHECK(near(np[0], 2.8f, 1e-3f) && near(np[1], 0.3f, 1e-3f) && near(np[2], 0.2f, 1e-3f) && near(nv[1], 0.3f, 1e-3f), "crease: end %.4f %.4f %.4f vel y %.4f hits %d", np[0], np[1], np[2], nv[1], n);

    /* the pill of a player (height 0.30): the ceiling at 3.0 stops the upper sphere, the floor the lower one */
    float pp[3] = { 0.0f, 0.0f, 1.0f }, vup[3] = { 0.0f, 0.0f, 5.0f }, vdn[3] = { 0.0f, 0.0f, -5.0f };
    n = bipmove_move_pill(&g_bsp, pp, vup, 0.3f, 0.2f, 16, np, nv, h);
    CHECK(n == 1 && near(np[2], 3.0f - 0.3f - 0.2f, 1e-4f), "pill ceiling: n %d z %.5f", n, np[2]);
    n = bipmove_move_pill(&g_bsp, pp, vdn, 0.3f, 0.2f, 16, np, nv, h);
    CHECK(n == 1 && near(np[2], 0.2f, 1e-4f), "pill floor: n %d z %.5f", n, np[2]);

    /* the hit cap: max_hits limits the collisions written, here a corner needs 2 and 1 is allowed */
    n = bipmove_move_pill(&g_bsp, pc, vc, 0.0f, 0.2f, 1, np, nv, h);
    CHECK(n == 1, "hit cap 1: %d", n);

    /* collision_fix_pill: a base inside the wall comes out in the room, resting on the floor */
    float inside[3] = { 3.05f, 0.0f, 0.3f }, fixed[3];
    int ok = bipmove_fix_pill(&g_bsp, inside, 0.25f, 0.0f, 0.2f, fixed);
    CHECK(ok && !bipmove_point_solid(&g_bsp, fixed) && fixed[0] <= 2.801f && near(fixed[2], 0.2f, 2e-3f), "fix_pill: ok %d -> %.4f %.4f %.4f", ok, fixed[0], fixed[1], fixed[2]);

    /* the stateless probe leaves actor and origin alone and agrees with the step */
    bipmove_actor_init(&a);
    float o1[3] = { 0.0f, 0.0f, 0.0f }, o2[3] = { 0.0f, 0.0f, 0.0f }, probe_out[3];
    bipmove_input_t in;
    bipmove_input_default(&in);
    in.movement_desired[0] = 0.04f;
    in.acceleration_maximum = BIPMOVE_REAL_MAX;
    ai_tick(&a, &k, o1, 0.0f, 0.0f, NULL);   /* settle one tick */
    memcpy(o2, o1, sizeof o2);
    bipmove_actor_t before = a;
    float origin_before[3] = { o1[0], o1[1], o1[2] };
    bipmove_actor_probe(&g_bsp, &a, &k, &in, o1, probe_out, NULL);
    CHECK(memcmp(&before, &a, sizeof a) == 0 && memcmp(origin_before, o1, sizeof o1) == 0, "probe changed the actor or the origin");
    bipmove_actor_step(&g_bsp, &a, &k, &in, o2, NULL);
    CHECK(memcmp(probe_out, o2, sizeof o2) == 0, "probe %.5f differs from step %.5f", probe_out[0], o2[0]);
}

/* Walk an AI sphere along +x into a low block whose top is `h` high (x 1..2.5, the lip at x = 1 is a convex edge: a cylinder feature). Returns 1 when it
 * is on top of the block (x > 1.7) and not stuck at the lip, and the height of its feet there. The contact normal tilts up to z = (R - h) / R and
 * the move is clipped to that plane, so the sphere rolls over by itself: no step-up code (OpenCE has none). */
static int lip_climb(const char *dir, int centi, float speed, float *top_z) {
    char name[32];
    snprintf(name, sizeof name, "lip_%02d", centi);
    if (load_syn(dir, name)) { failures++; return 0; }
    bipmove_kind_t k = cyborg_kind(0.2f, 0.70710677f);
    bipmove_actor_t a;
    bipmove_actor_init(&a);
    float origin[3] = { -0.5f, 0.0f, 0.0f };
    bipmove_physics_t st;
    for (int i = 0; i < 6; i++)
        ai_tick(&a, &k, origin, 0, 0, &st);
    for (int i = 0; i < 400 && origin[0] <= 1.7f; i++)
        ai_tick(&a, &k, origin, speed, 0.0f, &st);
    *top_z = origin[2];
    return origin[0] > 1.7f && !a.airborne;
}

static const int LIP_CENTI[] = { 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 15, 20, 30 };
#define LIP_COUNT ((int)(sizeof LIP_CENTI / sizeof LIP_CENTI[0]))

static void synth_lips(const char *dir) {
    float z;
    printf("  lips climbed (AI walk 0.04 wu/tick = 1.2 wu/s, run 0.08 = 2.4 wu/s):");
    int walk_limit = 0, run_limit = 0;
    for (int i = 0; i < LIP_COUNT; i++) {
        float zr;
        int w = lip_climb(dir, LIP_CENTI[i], 0.04f, &z), r = lip_climb(dir, LIP_CENTI[i], 0.08f, &zr);
        printf(" %.2f:%c%c", LIP_CENTI[i] / 100.0f, w ? 'W' : '-', r ? 'R' : '-');
        if (w) walk_limit = LIP_CENTI[i];
        if (r) run_limit = LIP_CENTI[i];
        if (LIP_CENTI[i] <= 10)
            CHECK(w, "lip %.2f not climbed at walking speed", LIP_CENTI[i] / 100.0f);
        if (LIP_CENTI[i] >= 15)
            CHECK(!w, "lip %.2f climbed at walking speed", LIP_CENTI[i] / 100.0f);
        if (w)
            CHECK(near(z, LIP_CENTI[i] / 100.0f, 6e-3f), "lip %.2f: feet at %.4f on top", LIP_CENTI[i] / 100.0f, z);
    }
    printf("\n  walking limit %.2f wu, running limit %.2f wu\n", walk_limit / 100.0f, run_limit / 100.0f);
    CHECK(run_limit >= walk_limit, "running climbs less than walking");
}

/* A sphere on a ramp: below the kind's slope limit (minimum_normal_k = cos of the maximum slope angle) the ground branch holds it where it
 * is; above it the support rule says unsupported and gravity slides it down (bipeds.c:2887). Grunts and elites (60 degrees, k 0.5) stand on
 * what a marine or the Chief (45 degrees, k 0.7071) cannot. */
static void ramp_run(const char *dir, int degrees, float min_k, int *airborne_ticks, float *drift_x, float *final_nk, int *end_airborne) {
    char name[32];
    snprintf(name, sizeof name, "ramp%d", degrees);
    if (load_syn(dir, name)) { failures++; return; }
    bipmove_kind_t k = cyborg_kind(0.2f, min_k);
    bipmove_actor_t a;
    bipmove_actor_init(&a);
    float t = tanf((float)degrees * 3.14159265f / 180.0f);
    float origin[3] = { 0.0f, 0.0f, 3.0f * t };
    bipmove_physics_t st;
    int air = 0;
    for (int i = 0; i < 120; i++) {
        ai_tick(&a, &k, origin, 0.0f, 0.0f, &st);
        air += a.airborne;
    }
    *airborne_ticks = air;
    *drift_x = origin[0];
    *final_nk = a.ground_plane.n[2];
    *end_airborne = a.airborne;
}

static void synth_ramps(const char *dir) {
    int air, end_air;
    float dx, nk;
    ramp_run(dir, 30, 0.70710677f, &air, &dx, &nk, &end_air);
    CHECK(air == 0 && fabsf(dx) < 0.02f && near(nk, cosf(30.0f * 3.14159265f / 180), 1e-3f), "ramp 30 (limit 45): airborne %d drift %.4f nk %.4f", air, dx, nk);
    ramp_run(dir, 44, 0.70710677f, &air, &dx, &nk, &end_air);
    CHECK(air == 0 && fabsf(dx) < 0.1f, "ramp 44 (limit 45): airborne %d drift %.4f", air, dx);
    ramp_run(dir, 46, 0.70710677f, &air, &dx, &nk, &end_air);
    CHECK(air > 30 && dx < -2.0f, "ramp 46 (limit 45): airborne %d, slid to x %.3f (should have slid down the ramp)", air, dx);
    ramp_run(dir, 60, 0.70710677f, &air, &dx, &nk, &end_air);
    CHECK(air > 30 && dx < -2.0f, "ramp 60 (limit 45): airborne %d, slid to x %.3f", air, dx);
    ramp_run(dir, 50, 0.5f, &air, &dx, &nk, &end_air);
    CHECK(air == 0 && fabsf(dx) < 0.1f, "ramp 50 (limit 60): airborne %d drift %.4f", air, dx);
    ramp_run(dir, 60, 0.5f, &air, &dx, &nk, &end_air);
    CHECK(air == 0 && fabsf(dx) < 0.15f, "ramp 60 (limit 60, k 0.5 vs cos 60 = 0.5): airborne %d drift %.4f", air, dx);
    /* the player's pill on the same ramp (height 0.30): resting supported below the limit */
    if (load_syn(dir, "ramp30")) { failures++; return; }
    bipmove_kind_t k = cyborg_kind(0.2f, 0.70710677f);
    bipmove_actor_t a;
    bipmove_actor_init(&a);
    float t = tanf(30.0f * 3.14159265f / 180.0f), origin[3] = { 0.0f, 0.0f, 3.0f * t + 0.05f };
    bipmove_input_t in;
    bipmove_input_default(&in);
    in.player = 1;
    in.acceleration_maximum = 0.0106666667f;
    for (int i = 0; i < 60; i++) {
        in.acceleration_maximum = 0.0106666667f;
        bipmove_actor_step(&g_bsp, &a, &k, &in, origin, NULL);
    }
    CHECK(!a.airborne && fabsf(origin[0]) < 0.05f, "pill on ramp 30: airborne %d x %.4f", a.airborne, origin[0]);
}

/* a convex vertical edge is a cylinder feature (collision_features_from_edge): a sphere aimed at the edge of the pillar x 1..2, y -0.5..0.5
 * touches it at distance R from the edge with the contact normal pointing from the edge to the centre. */
static void synth_pillar(const char *dir) {
    if (load_syn(dir, "pillar")) { failures++; return; }
    float p[3] = { 0.6f, 0.9f, 0.3f }, v[3] = { 0.5f, -0.5f, 0.0f }, np[3], nv[3];
    bipmove_hit_t h[16];
    int n = bipmove_move_pill(&g_bsp, p, v, 0.0f, 0.2f, 16, np, nv, h);
    float expect_t = (sqrtf(0.32f) - 0.2f) / sqrtf(0.5f);   /* distance to the edge (1, 0.5) is 0.566, contact at 0.2 */
    CHECK(n >= 1 && near(h[0].t, expect_t, 2e-3f), "cylinder contact: n %d t %.4f expect %.4f", n, n ? h[0].t : -1.0f, expect_t);
    CHECK(n >= 1 && near(h[0].plane.n[0], -0.70710678f, 2e-3f) && near(h[0].plane.n[1], 0.70710678f, 2e-3f) && near(h[0].plane.n[2], 0.0f, 1e-4f), "cylinder normal %.4f %.4f %.4f", h[0].plane.n[0], h[0].plane.n[1], h[0].plane.n[2]);
    float cx = p[0] + v[0] * h[0].t, cy = p[1] + v[1] * h[0].t;
    CHECK(near(sqrtf((cx - 1.0f) * (cx - 1.0f) + (cy - 0.5f) * (cy - 0.5f)), 0.2f, 1e-3f), "contact point is not R from the edge");
    /* the whole move: the sphere slides round the edge, never closer than R to the pillar */
    CHECK(sqrtf((np[0] - 1.0f) * (np[0] - 1.0f) + (np[1] - 0.5f) * (np[1] - 0.5f)) >= 0.2f - 1e-3f || np[1] > 0.7f, "end %.4f %.4f inside the clearance", np[0], np[1]);
    /* the pill: the vertical prisms and lowered cylinder of collision_features_from_line give the same contact at the feet and at the head */
    float pp[3] = { 0.6f, 0.9f, 0.2f };
    n = bipmove_move_pill(&g_bsp, pp, v, 0.3f, 0.2f, 16, np, nv, h);
    CHECK(n >= 1 && near(h[0].t, expect_t, 2e-3f), "pill cylinder contact: n %d t %.4f", n, n ? h[0].t : -1.0f);
    /* over the top of the pillar (1.5 high): the upper sphere of a pill walking at 1.55 clears nothing, at 1.9 it passes */
    float top[3] = { 0.5f, 0.0f, 1.55f - 0.2f - 0.3f }, vtop[3] = { 1.0f, 0.0f, 0.0f };
    n = bipmove_move_pill(&g_bsp, top, vtop, 0.3f, 0.2f, 16, np, nv, h);
    CHECK(n >= 1 && np[0] < 0.81f, "pill head under the pillar top height: stopped at %.3f", np[0]);
    top[2] = 1.51f + 0.2f;   /* the lower sphere clears the pillar top by R */
    n = bipmove_move_pill(&g_bsp, top, vtop, 0.3f, 0.2f, 16, np, nv, h);
    CHECK(n == 0 && near(np[0], 1.5f, 1e-4f), "pill above the pillar: n %d x %.4f", n, np[0]);
}

static void synth_posts(const char *dir) {
    if (load_syn(dir, "posts")) { failures++; return; }
    static bipmove_query_t q;
    float c[3] = { 0.65f, 0.0f, 0.3f };
    bipmove_query_sphere(&g_bsp, c, 0.3f, &q);
    /* post 0 (x 0.475..0.525, y +0.06) and post 1 (x 0.775..0.825, y -0.06) are both within 0.3 */
    int s0 = 0, s1 = 0;
    for (int i = 0; i < q.surface_count; i++) {
        bipmove_surface_t sf;
        bipmove_surface(&g_bsp, q.surface[i], &sf);
        float v[3];
        bipmove_vertex(&g_bsp, sf.vertex[0], v);
        if (v[0] < 0.6f && sf.n >= 3) s0++;
        if (v[0] > 0.6f && v[0] < 1.0f) s1++;
    }
    CHECK(s0 >= 3 && s1 >= 3, "two slab query: faces of post 0 %d, of post 1 %d", s0, s1);
    float p[3] = { 0.0f, 0.0f, 0.2f }, v[3] = { 1.2f, 0.0f, 0.0f }, np[3], nv[3];
    bipmove_hit_t h[16];
    int n = bipmove_move_pill(&g_bsp, p, v, 0.0f, 0.2f, 16, np, nv, h);
    CHECK(n >= 1 && np[0] > 0.2f && np[0] < 1.2f, "posts: first contact n %d end x %.3f", n, np[0]);
}
/* ---- OpenCE legal starts and paired walks ----------------------------------------------------------------------------------------- */

/* Where the port's body rests (feet on the floor) is not always legal for OpenCE (its clearance is the exact sphere): settle the base down onto the floor with
 * the support rule of biped_update_physics and keep the start only if it is supported and not inside any feature (the stage 0 `oce_start`). */
static int legal_start(const float feet[3], const bipmove_kind_t *k, float base_out[3]) {
    float base[3] = { feet[0], feet[1], feet[2] + k->collision_radius };
    int supported = 0;
    for (int i = 0; i < 6 && !supported; i++) {
        bipmove_physics_t p;
        memset(&p, 0, sizeof p);
        p.in_flags = BIPMOVE_IN_AIRBORNE;
        copy3(p.position, base);
        p.velocity[2] = -0.05f + BIPMOVE_GRAVITY;
        p.width = k->collision_radius;
        p.minimum_normal_k = k->minimum_normal_k;
        p.ground_plane = bipmove_depths_of_hell;
        p.existing_support_surface = -1;
        p.ground_tangential_velocity_max = BIPMOVE_REAL_MAX;
        p.forward[0] = 1;
        bipmove_update_physics(&g_bsp, &p);
        copy3(base, p.new_position);
        supported = !(p.out_flags & BIPMOVE_OUT_AIRBORNE);
    }
    bipmove_hit_t in;
    int depth = bipmove_test_point(&g_bsp, base, 0.0f, k->collision_radius, 0.1f, &in) ? 1 : 0;
    if (!supported || (depth && in.t >= 0.003f))
        return 0;
    copy3(base_out, base);
    return 1;
}

typedef struct { float p[3]; } pt3_t;

/* Both movers, same heading and speed, `ticks` ticks. Returns the horizontal progress of each (port body: coll_slide_height with the 0.30 head + coll_ground 0.4
 * as level.c actor_move; OpenCE: one sphere, bipmove_actor_step with unlimited acceleration like animation driven AI). */
static void walk_pair(const float base0[3], const bipmove_kind_t *k, float dx, float dy, int ticks, float *port_progress, float *oce_progress, float *oce_end_z, float *port_end_z, int *oce_supported) {
    float r = k->collision_radius;
    bipmove_actor_t a;
    bipmove_actor_init(&a);
    float origin[3] = { base0[0], base0[1], base0[2] - r };
    float q[3] = { base0[0], base0[1], base0[2] };
    bipmove_physics_t st;
    for (int t = 0; t < ticks; t++) {
        ai_tick(&a, k, origin, dx, dy, &st);
        float d[3] = { dx, dy, 0 };
        coll_slide_height(q, d, COLL_HEAD);
        coll_ground(q, 0.4f);
    }
    *oce_progress = sqrtf((origin[0] - (base0[0])) * (origin[0] - base0[0]) + (origin[1] - base0[1]) * (origin[1] - base0[1]));
    *port_progress = sqrtf((q[0] - base0[0]) * (q[0] - base0[0]) + (q[1] - base0[1]) * (q[1] - base0[1]));
    *oce_end_z = origin[2];
    *port_end_z = q[2] - r;
    *oce_supported = !a.airborne;
}

/* A start the port body can use too (stage 0 floor sample protocol): both spheres of the body in empty leaves, no hit on a short probe move. */
static int port_fits(const float base[3]) {
    float head[3] = { base[0], base[1], base[2] + COLL_HEAD }, to[3] = { base[0] + 0.002f, base[1], base[2] };
    coll_trace_t t;
    return coll_point_leaf(base) >= 0 && coll_point_leaf(head) >= 0 && !coll_trace_body_height(base, to, COLL_HEAD, &t);
}

/* mode walk: paired straight walks on floor samples (the stage 0 chain.c protocol), record the agreement. Walks where either body drops more
 * than 0.6 wu (a ledge: OpenCE falls with gravity, the port body hovers because coll_ground snaps down 0.4 at most) are counted apart. */
static int mode_walk(int starts, int ticks, float min_k) {
    if (coll_load(g_dcc)) { printf("FAIL: coll_load %s\n", g_dcc); return 1; }
    pt_t *samples = malloc(sizeof(pt_t) * (size_t)starts);
    int ns = floor_samples(samples, starts, 0.9f, 0.0f);
    bipmove_kind_t k = cyborg_kind(0.2f, min_k);
    const float speed = 0.04f;
    int shown_less = 0;
    int walks = 0, skipped_port = 0, skipped_oce = 0, same = 0, less = 0, more = 0, port_stuck = 0, oce_stuck = 0, ledge = 0;
    double sum_port = 0, sum_oce = 0;
    for (int i = 0; i < ns; i++) {
        float base[3], pbase[3] = { samples[i].p[0], samples[i].p[1], samples[i].p[2] + k.collision_radius };
        if (!port_fits(pbase)) { skipped_port++; continue; }
        if (!legal_start(samples[i].p, &k, base)) { skipped_oce++; continue; }
        for (int h = 0; h < 4; h++) {
            float ang = frange(0, 6.2831853f);
            float dx = cosf(ang) * speed, dy = sinf(ang) * speed;
            float pp, op, oz, pz;
            int sup;
            walk_pair(base, &k, dx, dy, ticks, &pp, &op, &oz, &pz, &sup);
            if (oz < base[2] - k.collision_radius - 0.6f || pz < base[2] - k.collision_radius - 0.6f) { ledge++; continue; }
            float want = speed * (float)ticks;
            walks++;
            sum_port += pp / want; sum_oce += op / want;
            if (pp < 0.5f * want) port_stuck++;
            if (op < 0.5f * want) oce_stuck++;
            float diff = (op - pp) / want;
            if (fabsf(diff) < 0.1f) same++; else if (diff < 0) less++; else more++;
            if (diff < -0.3f && shown_less++ < 5)
                printf("  oce much less: base %.3f %.3f %.3f heading %.2f %.2f port %.2f oce %.2f\n", base[0], base[1], base[2], dx / speed, dy / speed, pp / want, op / want);
        }
    }
    double n = walks ? walks : 1;
    printf("WALK %d walks (%d floor samples; %d not usable by the port body, %d without an OpenCE legal rest; %d ledge walks excluded), %d ticks x %.2f wu, slope limit k %.4f: mean progress/intended port %.3f oce %.3f; "
           "stuck(<50%%) port %d oce %d; oce vs port within 10%%: %d (%.1f%%), oce less %d (%.1f%%), oce more %d (%.1f%%)\n",
           walks, ns, skipped_port, skipped_oce, ledge, ticks, speed, min_k, sum_port / n, sum_oce / n, port_stuck, oce_stuck, same, 100.0 * same / n, less, 100.0 * less / n, more, 100.0 * more / n);
    free(samples);
    return walks ? 0 : 1;
}

/* mode stepup: the places where the step-up redo succeeded (tests/data/stepup_places_a10a.txt), walked along the logged heading at 0.04 wu/tick */
static int mode_stepup(const char *places, int ticks, float min_k) {
    if (coll_load(g_dcc)) { printf("FAIL: coll_load\n"); return 1; }
    FILE *f = fopen(places, "r");
    if (!f) { printf("FAIL: places file %s\n", places); return 1; }
    bipmove_kind_t k = cyborg_kind(0.2f, min_k);
    char line[256];
    int total = 0, skipped = 0, both = 0, port_only = 0, oce_only = 0, neither = 0, oce_unsupported = 0, shown = 0;
    const float speed = 0.04f;
    while (fgets(line, sizeof line, f)) {
        float x, y, z, dx, dy;
        if (line[0] == '#' || sscanf(line, "%f %f %f %f %f", &x, &y, &z, &dx, &dy) != 5)
            continue;
        total++;
        float feet[3] = { x, y, z }, base[3];
        if (!legal_start(feet, &k, base)) { skipped++; continue; }
        float len = sqrtf(dx * dx + dy * dy);
        float pp, op, oz, pz;
        int sup;
        walk_pair(base, &k, dx / len * speed, dy / len * speed, ticks, &pp, &op, &oz, &pz, &sup);
        float want = speed * (float)ticks;
        int pok = pp >= 0.7f * want, ook = op >= 0.7f * want;
        if (pok && ook) both++; else if (pok) { port_only++; if (shown++ < 3) printf("  port only: feet %.3f %.3f %.3f heading %.2f %.2f: port %.2f oce %.2f\n", x, y, z, dx / len, dy / len, pp / want, op / want); }
        else if (ook) oce_only++; else neither++;
        if (!sup) oce_unsupported++;
    }
    fclose(f);
    int legal = total - skipped;
    printf("STEPUP %d places (%d without an OpenCE legal rest), %d legal, %d ticks x %.2f wu, slope limit k %.4f: both pass %d, port (with the redo) only %d, OpenCE only %d, neither %d => OpenCE passes %d of %d, port %d of %d; oce ended unsupported %d\n",
           total, skipped, legal, ticks, speed, min_k, both, port_only, oce_only, neither, both + oce_only, legal, both + port_only, legal, oce_unsupported);
    return legal ? 0 : 1;
}
/* ---- mode depth: feature depth against the exact polygon distance --------------------------------------------------------------- */

/* collision_features_test_point's deepest feature (the depth a pill base is inside the union of prisms, cylinders and spheres) must equal R minus the exact
 * distance from the point to the nearest front facing polygon (brute force over every surface of the raw tables, fan triangles, closest point on triangle). */
static int mode_depth(const char *oceb, int positions) {
    if (ora_load(oceb)) { printf("FAIL: oracle load %s\n", oceb); return 1; }
    pt_t *samples = malloc(sizeof(pt_t) * (size_t)positions);
    int ns = floor_samples(samples, positions, 0.0f, 0.2f);
    int bad = 0, oracle_bad = 0, inside = 0, n = 0, solid_skipped = 0;
    double worst = 0, worst_oracle = 0, sum = 0;
    for (int i = 0; i < positions && ns; i++) {
        const pt_t *s = &samples[i % ns];
        float p[3] = { s->p[0] + frange(-0.3f, 0.3f), s->p[1] + frange(-0.3f, 0.3f), s->p[2] + frange(-0.25f, 0.3f) };
        if (bipmove_point_solid(&g_bsp, p)) { solid_skipped++; continue; }   /* behind a surface the "front facing only" polygon distance is not the feature depth */
        bipmove_hit_t h;
        float mine = bipmove_test_point(&g_bsp, p, 0.0f, 0.2f, 0.05f, &h) ? h.t : 0.0f;
        float brute = ora_bruteforce_depth(p, 0.2f);
        if (brute < 0) brute = 0;
        float orac = ora_depth(p, 0.0f, 0.2f, NULL);
        double e = fabs(mine - brute), eo = fabs(orac - brute);
        n++;
        sum += e;
        if (brute > 0.001f) inside++;
        if (e > worst) worst = e;
        if (eo > worst_oracle) worst_oracle = eo;
        if (e > 0.002) { bad++; if (bad <= 5) printf("  mismatch %d (%.3f %.3f %.3f): feature depth %.4f brute %.4f oracle %.4f\n", i, p[0], p[1], p[2], mine, brute, orac); }
        if (eo > 0.002) oracle_bad++;
    }
    printf("%s: depth over %d free space positions (%d skipped in solid; %d with a surface within 0.2): mean |error| %.5f worst %.5f, > 0.002: %d; oracle features worst %.5f, > 0.002: %d\n", bad ? "FAIL" : "PASS", n, solid_skipped, inside, sum / (n ? n : 1), worst, bad, worst_oracle, oracle_bad);
    free(samples);
    return bad ? 1 : 0;
}

/* ---- mode cap: the 16 collision limit -------------------------------------------------------------------------------------------- */

/* Random long moves from vertices of the BSP (a10a: 0.45 % of them use all 16 collisions). bipmove never writes more than 16, the oracle agrees on the
 * cases that reach it, and bipmove_update_physics raises the splatter flag at 16 (bipeds.c:2635). */
static int mode_cap(const char *oceb, int moves) {
    if (ora_load(oceb)) { printf("FAIL: oracle load %s\n", oceb); return 1; }
    int hist[BIPMOVE_MAX_HITS + 1] = { 0 };
    int capped = 0, agree = 0, compared = 0, splatter_ok = 1, tries = 0;
    for (int i = 0; i < moves; i++) {
        uint32_t v = rnd() % g_bsp.vertices;
        float p[3];
        bipmove_vertex(&g_bsp, v, p);
        p[0] += frange(-0.5f, 0.5f); p[1] += frange(-0.5f, 0.5f); p[2] += frange(-0.5f, 0.5f);
        bipmove_hit_t start_in;
        if (bipmove_point_solid(&g_bsp, p) || bipmove_test_point(&g_bsp, p, 0.0f, 0.2f, 0.1f, &start_in)) { i--; if (++tries > moves * 20) break; continue; }   /* free space starts only */
        float sp = frange(0.1f, 0.9f), a = frange(0, 6.2831853f), e = frange(-0.75f, 0.75f);
        float vel[3] = { cosf(a) * cosf(e) * sp, sinf(a) * cosf(e) * sp, sinf(e) * sp }, np[3], nv[3];
        float height = (i & 1) ? 0.3f : 0.0f;
        bipmove_hit_t h[BIPMOVE_MAX_HITS + 4];
        int n = bipmove_move_pill(&g_bsp, p, vel, height, 0.2f, 16, np, nv, h);
        CHECK(n >= 0 && n <= BIPMOVE_MAX_HITS, "hit count %d", n);
        hist[n <= BIPMOVE_MAX_HITS ? n : BIPMOVE_MAX_HITS]++;
        if (n == BIPMOVE_MAX_HITS) {
            capped++;
            if (compared < 40) {
                ora_hit_t oh[16];
                float op[3], ov[3];
                int on = ora_move_pill(p, vel, height, 0.2f, op, ov, 16, oh);
                compared++;
                if (on == n && vdist(np, op) < 5e-3f) agree++;
                else if (compared < 14) printf("  cap case %d: oracle hits %d end distance %.4f pos %.9g %.9g %.9g vel %.9g %.9g %.9g h %.1f\n", i, on, vdist(np, op), p[0], p[1], p[2], vel[0], vel[1], vel[2], height);
            }
            if (capped <= 3) {   /* the physics step raises the flag */
                bipmove_physics_t ph;
                memset(&ph, 0, sizeof ph);
                ph.in_flags = BIPMOVE_IN_AIRBORNE;
                copy3(ph.position, p);
                ph.velocity[0] = vel[0]; ph.velocity[1] = vel[1]; ph.velocity[2] = vel[2] + BIPMOVE_GRAVITY;
                ph.height = height; ph.width = 0.2f;
                ph.minimum_normal_k = 0.7071f;
                ph.ground_plane = bipmove_depths_of_hell;
                ph.existing_support_surface = -1;
                ph.airborne_acceleration_maximum = BIPMOVE_REAL_MAX;
                ph.ground_tangential_velocity_max = BIPMOVE_REAL_MAX;
                ph.forward[0] = 1;
                bipmove_update_physics(&g_bsp, &ph);
                if (ph.hit_count >= 16 && !(ph.out_flags & BIPMOVE_OUT_SPLATTER)) splatter_ok = 0;
            }
        }
    }
    CHECK(splatter_ok, "the splatter flag was not set at 16 collisions");
    CHECK(capped > 0, "no move reached 16 collisions in %d moves", moves);
    CHECK(compared == 0 || agree * 4 >= compared * 3, "oracle agrees on %d of %d capped moves", agree, compared);
    printf("%s: %d moves, hits histogram", failures ? "FAIL" : "PASS", moves);
    for (int i = 0; i <= BIPMOVE_MAX_HITS; i++) printf(" %d:%d", i, hist[i]);
    printf("; %d reached the cap of 16, oracle agrees on %d of %d compared\n", capped, agree, compared);
    return failures ? 1 : 0;
}

/* ---- mode bench: host timing ------------------------------------------------------------------------------------------------------ */

/* Every tick of recorded walks is timed on its own (a clock read pair is about 50 ns, a tick 3-10 us), tick by tick in the order of the walks (one actor after the
 * other: the decode caches stay warm) and round robin over the walks (many actors alternate: the caches see all of them). The OpenCE mover is bipmove_actor_step
 * (one sphere, animation driven AI); the current path is coll_slide_height + coll_ground, exactly as level.c actor_move calls them. */

typedef struct { bipmove_actor_t a; float origin[3]; float dx, dy; } otick_t;
typedef struct { float q[3]; float dx, dy; } ptick_t;

#if defined(__x86_64__) || defined(__i386__)
#include <x86intrin.h>
static double tsc_per_second;
static inline uint64_t stamp(void) { return __rdtsc(); }
static void calibrate(void) { double t0 = now(); uint64_t c0 = stamp(); while (now() - t0 < 0.1) { } tsc_per_second = (double)(stamp() - c0) / (now() - t0); }
#else
static double tsc_per_second = 1e9;
static inline uint64_t stamp(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec; }
static void calibrate(void) { }
#endif

static void stats_print(const char *label, const bipmove_stats_t *s, double calls) {
    printf("  %-8s per tick: bsp3d nodes %.1f leaves %.1f leaf items %.1f plane matches %.1f surface tests %.1f | surface block decodes %.2f vertex decodes %.1f | features sph %.1f cyl %.1f prism %.1f | feature tests %.1f in %.2f iterations\n",
           label, (double)s->node_visits / calls, (double)s->leaves / calls, (double)s->leaf_items / calls, (double)s->plane_matches / calls, (double)s->surface_tests / calls,
           (double)s->surface_decodes / calls, (double)s->vertex_decodes / calls, (double)s->f_spheres / calls, (double)s->f_cylinders / calls, (double)s->f_prisms / calls,
           (double)s->feature_tests / calls, (double)s->move_iterations / calls);
}

static int mode_bench(int starts, int ticks, float min_k) {
    if (coll_load(g_dcc)) { printf("FAIL: coll_load\n"); return 1; }
    calibrate();
    pt_t *samples = malloc(sizeof(pt_t) * (size_t)starts);
    int ns = floor_samples(samples, starts, 0.9f, 0.0f);
    bipmove_kind_t k = cyborg_kind(0.2f, min_k);
    const float speed = 0.04f;
    int max_walks = ns * 4;
    otick_t *orec = malloc((size_t)max_walks * (size_t)ticks * sizeof *orec);
    ptick_t *prec = malloc((size_t)max_walks * (size_t)ticks * sizeof *prec);
    uint8_t *oblocked = malloc((size_t)max_walks * (size_t)ticks), *pblocked = malloc((size_t)max_walks * (size_t)ticks);
    int walks = 0;
    for (int i = 0; i < ns; i++) {
        float base[3], pbase[3] = { samples[i].p[0], samples[i].p[1], samples[i].p[2] + k.collision_radius };
        if (!port_fits(pbase) || !legal_start(samples[i].p, &k, base)) continue;
        for (int h = 0; h < 4; h++, walks++) {
            float ang = frange(0, 6.2831853f), dx = cosf(ang) * speed, dy = sinf(ang) * speed;
            bipmove_actor_t a;
            bipmove_actor_init(&a);
            float origin[3] = { base[0], base[1], base[2] - k.collision_radius }, q[3] = { base[0], base[1], base[2] };
            for (int t = 0; t < ticks; t++) {
                size_t idx = (size_t)walks * (size_t)ticks + (size_t)t;
                otick_t *r = &orec[idx];
                r->a = a; copy3(r->origin, origin); r->dx = dx; r->dy = dy;
                float before[3] = { origin[0], origin[1], origin[2] };
                ai_tick(&a, &k, origin, dx, dy, NULL);
                oblocked[idx] = sqrtf((origin[0] - before[0]) * (origin[0] - before[0]) + (origin[1] - before[1]) * (origin[1] - before[1])) < 0.9f * speed;
                ptick_t *pr = &prec[idx];
                copy3(pr->q, q); pr->dx = dx; pr->dy = dy;
                float d[3] = { dx, dy, 0 }, b4[3] = { q[0], q[1], q[2] };
                coll_slide_height(q, d, COLL_HEAD);
                coll_ground(q, 0.4f);
                pblocked[idx] = sqrtf((q[0] - b4[0]) * (q[0] - b4[0]) + (q[1] - b4[1]) * (q[1] - b4[1])) < 0.9f * speed;
            }
        }
    }
    size_t total = (size_t)walks * (size_t)ticks;
    printf("BENCH (host x86-64, gcc -O2, one core, TSC %.2f GHz; NOT Dreamcast numbers): %d walks x %d ticks x %.2f wu from %d floor samples, AI sphere radius 0.2, slope limit k %.4f\n", tsc_per_second * 1e-9, walks, ticks, speed, ns, min_k);
    size_t bo = 0, bp = 0;
    for (size_t i = 0; i < total; i++) { bo += oblocked[i]; bp += pblocked[i]; }
    printf("  blocked share (the move ends under 90%% of the intended length): OpenCE %.1f%%, current path %.1f%% of ticks\n", 100.0 * (double)bo / (double)total, 100.0 * (double)bp / (double)total);
    volatile float sink = 0;
    const int reps = 6;
    for (int order = 0; order < 2; order++) {   /* 0: one walk after the other, 1: round robin over the walks */
        double osum[2] = { 0, 0 }, psum[2] = { 0, 0 };
        size_t ocnt[2] = { 0, 0 }, pcnt[2] = { 0, 0 };
        for (int rp = 0; rp < reps; rp++) {
            for (size_t n = 0; n < total; n++) {
                size_t w = order ? n % (size_t)walks : n / (size_t)ticks, t = order ? n / (size_t)walks : n % (size_t)ticks;
                size_t idx = w * (size_t)ticks + t;
                otick_t r = orec[idx];
                bipmove_input_t in;
                bipmove_input_default(&in);
                in.movement_desired[0] = r.dx; in.movement_desired[1] = r.dy;
                in.acceleration_maximum = (r.a.airborne || r.a.slipping) ? 0.0053333333f : BIPMOVE_REAL_MAX;
                uint64_t c0 = stamp();
                bipmove_actor_step(&g_bsp, &r.a, &k, &in, r.origin, NULL);
                uint64_t c1 = stamp();
                osum[oblocked[idx]] += (double)(c1 - c0); ocnt[oblocked[idx]]++;
                sink += r.origin[0];
                float q[3] = { prec[idx].q[0], prec[idx].q[1], prec[idx].q[2] }, d[3] = { prec[idx].dx, prec[idx].dy, 0 };
                uint64_t p0 = stamp();
                coll_slide_height(q, d, COLL_HEAD);
                coll_ground(q, 0.4f);
                uint64_t p1 = stamp();
                psum[pblocked[idx]] += (double)(p1 - p0); pcnt[pblocked[idx]]++;
                sink += q[0];
            }
        }
        double us = 1e6 / tsc_per_second;
        double o_all = (osum[0] + osum[1]) / (double)(ocnt[0] + ocnt[1]) * us, p_all = (psum[0] + psum[1]) / (double)(pcnt[0] + pcnt[1]) * us;
        printf("  %s: OpenCE mover %.2f us/tick (free %.2f, blocked %.2f) | current coll_slide_height + coll_ground %.2f us/tick (free %.2f, blocked %.2f) | ratio all %.2f free %.2f blocked %.2f\n",
               order ? "round robin over walks" : "walk after walk        ", o_all, osum[0] / (double)ocnt[0] * us, osum[1] / (double)ocnt[1] * us, p_all, psum[0] / (double)pcnt[0] * us, psum[1] / (double)pcnt[1] * us,
               o_all / p_all, (osum[0] / (double)ocnt[0]) / (psum[0] / (double)pcnt[0]), (osum[1] / (double)ocnt[1]) / (psum[1] / (double)pcnt[1]));
    }
    {   /* counters per tick */
        memset(&bipmove_stats, 0, sizeof bipmove_stats);
        size_t m = total < 20000 ? total : 20000;
        for (size_t i = 0; i < m; i++) {
            otick_t r = orec[i];
            bipmove_input_t in;
            bipmove_input_default(&in);
            in.movement_desired[0] = r.dx; in.movement_desired[1] = r.dy;
            in.acceleration_maximum = (r.a.airborne || r.a.slipping) ? 0.0053333333f : BIPMOVE_REAL_MAX;
            bipmove_actor_step(&g_bsp, &r.a, &k, &in, r.origin, NULL);
        }
        stats_print("OpenCE", &bipmove_stats, (double)m);
    }
    {   /* where the time goes: the query alone, the pill */
        size_t m = total < 20000 ? total : 20000;
        static bipmove_query_t q;
        uint64_t c0 = stamp();
        for (int rp = 0; rp < reps; rp++)
            for (size_t i = 0; i < m; i++) {
                const otick_t *r = &orec[i];
                float c[3] = { r->origin[0] + r->dx * 0.5f, r->origin[1] + r->dy * 0.5f, r->origin[2] + 0.2f };
                bipmove_query_sphere(&g_bsp, c, speed * 0.5f + 0.2f + 0.0625f, &q);
                sink += (float)q.surface_count;
            }
        uint64_t c1 = stamp();
        printf("  query alone (bsp3d descent, leaf lists, surface tests, prism build): %.2f us/tick\n", (double)(c1 - c0) / tsc_per_second / ((double)m * reps) * 1e6);
        c0 = stamp();
        for (int rp = 0; rp < reps; rp++)
            for (size_t i = 0; i < m; i++) {
                const otick_t *r = &orec[i];
                float base[3] = { r->origin[0], r->origin[1], r->origin[2] + 0.2f }, v[3] = { r->dx * 1.4f, r->dy * 1.4f, -1.0f / 128 }, cp[3], cv[3];
                bipmove_hit_t h[16];
                bipmove_move_pill(&g_bsp, base, v, 0.3f, 0.2f, 16, cp, cv, h);
                sink += cp[0];
            }
        c1 = stamp();
        printf("  player pill (height 0.30, run speed) move_pill alone: %.2f us/move\n", (double)(c1 - c0) / tsc_per_second / ((double)m * reps) * 1e6);
        c0 = stamp();
        for (int rp = 0; rp < reps; rp++)
            for (size_t i = 0; i < m; i++) {
                otick_t r = orec[i];
                bipmove_input_t in;
                bipmove_input_default(&in);
                in.movement_desired[0] = r.dx; in.movement_desired[1] = r.dy;
                in.acceleration_maximum = (r.a.airborne || r.a.slipping) ? 0.0053333333f : BIPMOVE_REAL_MAX;
                float np[3];
                bipmove_actor_probe(&g_bsp, &r.a, &k, &in, r.origin, np, NULL);
                sink += np[0];
            }
        c1 = stamp();
        printf("  stateless probe (bipmove_actor_probe, a copy of the state): %.2f us/probe\n", (double)(c1 - c0) / tsc_per_second / ((double)m * reps) * 1e6);
    }
    free(orec); free(prec); free(oblocked); free(pblocked); free(samples);
    (void)sink;
    return 0;
}

/* ---- mode neighbours: every ring edge's neighbour (table or run time sphere query) against the raw edge records ----------------------------------------- */

static int mode_neighbours(const char *truth_path) {
    FILE *f = fopen(truth_path, "rb");
    if (!f) { printf("FAIL: truth file\n"); return 1; }
    unsigned long edges = 0, bad = 0, missed = 0, wrong = 0, none_expected = 0;
    double t_lookup = 0;
    for (uint32_t s = 0; s < g_bsp.surfaces; s++) {
        bipmove_surface_t sf;
        bipmove_surface(&g_bsp, s, &sf);
        for (unsigned k = 0; k < sf.n; k++) {
            int32_t want;
            if (fread(&want, 4, 1, f) != 1) { printf("FAIL: truth file too short\n"); fclose(f); return 1; }
            double t0 = now();
            int32_t got = bipmove_surface_neighbour(&g_bsp, s, k);
            t_lookup += now() - t0;
            edges++;
            none_expected += want < 0;
            if (got != want) {
                bad++;
                missed += got < 0;
                wrong += got >= 0;
                if (bad <= 5) printf("  surface %u ring edge %u: got %d want %d\n", s, k, got, want);
            }
        }
    }
    int32_t extra;
    if (fread(&extra, 4, 1, f) == 1) { printf("FAIL: truth file too long\n"); fclose(f); return 1; }
    fclose(f);
    printf("%s: NEIGH %lu ring edges (%lu open), %lu differ (%lu not found, %lu other surface); table rows %u, %.3f us per lookup\n", bad ? "FAIL" : "PASS", edges, none_expected, bad, missed, wrong,
           g_bsp.neigh_count, 1e6 * t_lookup / (double)edges);
    return bad ? 1 : 0;
}

/* ---- mode climbbench: cost of the climbs_anything stick (neighbour across every ring edge at run time) ----------------------------------------------------- */

typedef struct { float pos[3], vel[3]; bipmove_plane_t gp; int32_t support; int airborne; float ang, pitch, speed, side, up; } walker_t;

static int mode_climbbench(int count, int ticks) {
    walker_t *ws = calloc((size_t)count, sizeof *ws);
    const float width = 0.2f;
    for (int i = 0; i < count; i++) {
        uint32_t sid = rnd() % g_bsp.surfaces;
        bipmove_surface_t sf;
        bipmove_surface(&g_bsp, sid, &sf);
        bipmove_plane_t pl;
        bipmove_plane(&g_bsp, sf.plane16, &pl);
        unsigned k = rnd() % sf.n, k1 = k + 1 == sf.n ? 0 : k + 1;
        float a[3], c[3];
        bipmove_vertex(&g_bsp, sf.vertex[k], a); bipmove_vertex(&g_bsp, sf.vertex[k1], c);
        float t = frand(), lift = width * frange(1.0f, 1.4f);
        for (int j = 0; j < 3; j++) ws[i].pos[j] = a[j] + (c[j] - a[j]) * t + pl.n[j] * lift;
        ws[i].gp = pl; ws[i].support = (int32_t)sid;
        ws[i].ang = frange(0, 6.2831853f); ws[i].pitch = frange(-0.6f, 0.6f);
        ws[i].speed = frange(0, 0.05f); ws[i].side = frange(-0.03f, 0.03f); ws[i].up = frange(-0.03f, 0.03f);
    }
    unsigned long sticks = 0, supported = 0, total = 0;
    double t0 = now();
    for (int tick = 0; tick < ticks; tick++) {
        for (int i = 0; i < count; i++) {
            walker_t *w = &ws[i];
            if (frand() < 0.06f) {
                w->ang += frange(-1.5f, 1.5f); w->pitch += frange(-0.5f, 0.5f);
                if (w->pitch > 1.2f) w->pitch = 1.2f;
                if (w->pitch < -1.2f) w->pitch = -1.2f;
                w->speed = frange(0, 0.05f); w->side = frange(-0.03f, 0.03f); w->up = frange(-0.03f, 0.03f);
            }
            bipmove_physics_t ph;
            memset(&ph, 0, sizeof ph);
            ph.in_flags = (uint16_t)(BIPMOVE_IN_CLIMB_ANYTHING | (w->airborne ? BIPMOVE_IN_AIRBORNE : 0));
            copy3(ph.position, w->pos);
            ph.forward[0] = cosf(w->ang); ph.forward[1] = sinf(w->ang);
            ph.aiming[0] = cosf(w->ang) * cosf(w->pitch); ph.aiming[1] = sinf(w->ang) * cosf(w->pitch); ph.aiming[2] = sinf(w->pitch);
            copy3(ph.velocity, w->vel);
            ph.movement_desired[0] = w->speed; ph.movement_desired[1] = w->side; ph.movement_desired[2] = w->up;
            ph.acceleration_maximum = w->airborne ? 0.0107f : BIPMOVE_REAL_MAX;
            ph.airborne_acceleration_maximum = 0.0053f;
            ph.width = width;
            ph.ground_tangential_velocity_max = BIPMOVE_REAL_MAX;
            ph.minimum_normal_k = 0.5f;
            ph.downhill_k0 = -0.5f; ph.downhill_k1 = -0.9f; ph.downhill_velocity_scale = 1.25f; ph.uphill_k0 = 0.5f; ph.uphill_k1 = 0.9f; ph.uphill_velocity_scale = 0.65f;
            ph.ground_plane = w->gp;
            ph.existing_support_surface = w->support;
            bipmove_update_physics(&g_bsp, &ph);
            total++;
            sticks += ph.stick_surface >= 0;
            supported += ph.support_surface >= 0;
            copy3(w->pos, ph.new_position); copy3(w->vel, ph.new_velocity);
            w->gp = ph.ground_plane; w->support = ph.support_surface; w->airborne = (ph.out_flags & BIPMOVE_OUT_AIRBORNE) != 0;
        }
    }
    double dt = now() - t0;
    printf("PASS: CLIMBBENCH %lu climber ticks, %lu stuck to a neighbour, %lu with a support surface: %.3f us per tick\n", total, sticks, supported, 1e6 * dt / (double)total);
    free(ws);
    return 0;
}

/* ---- mode actorflags: the in_flags bipmove_actor_step hands biped_update_physics (bipeds.c:3956-3980) ----------------------------------------------------- */

static int mode_actorflags(void) {
    static const uint16_t sets[] = { 0, BIPMOVE_IN_ABSOLUTE_MOVEMENT, BIPMOVE_IN_CROUCHED, BIPMOVE_IN_TRYING_TO_STAND, BIPMOVE_IN_CROUCHED | BIPMOVE_IN_TRYING_TO_STAND,
                                     BIPMOVE_IN_ABSOLUTE_MOVEMENT | BIPMOVE_IN_TRYING_TO_STAND | BIPMOVE_IN_DEAD, BIPMOVE_IN_NO_COLLISION | BIPMOVE_IN_PASS_THROUGH_BIPEDS };
    bipmove_kind_t kind;
    bipmove_kind_default(&kind, 0.2f);
    int checked = 0;
    for (unsigned si = 0; si < sizeof sets / sizeof sets[0]; si++) {
        for (int crouch = 0; crouch < 2; crouch++) {
            for (int airborne = 0; airborne < 2; airborne++) {
                bipmove_actor_t a;
                bipmove_actor_init(&a);
                a.airborne = (uint8_t)airborne;
                bipmove_input_t in;
                bipmove_input_default(&in);
                in.flags = sets[si];
                in.crouch = crouch ? 0.5f : 0.0f;
                float origin[3] = { 0.0f, 0.0f, 500.0f };       /* far from every surface */
                bipmove_physics_t step;
                bipmove_actor_step(&g_bsp, &a, &kind, &in, origin, &step);
                unsigned want = sets[si] & (BIPMOVE_IN_DEAD | BIPMOVE_IN_NO_COLLISION | BIPMOVE_IN_PASS_THROUGH_BIPEDS | BIPMOVE_IN_ABSOLUTE_MOVEMENT);
                if (crouch) {
                    want |= BIPMOVE_IN_CROUCHED;
                    want |= sets[si] & BIPMOVE_IN_TRYING_TO_STAND;
                }
                if (airborne)
                    want |= BIPMOVE_IN_AIRBORNE;
                checked++;
                CHECK(step.in_flags == want, "set %u crouch %d airborne %d: in_flags %#x, want %#x", si, crouch, airborne, step.in_flags, want);
            }
        }
    }
    printf("%s: ACTORFLAGS %d combinations\n", failures ? "FAIL" : "PASS", checked);
    return failures ? 1 : 0;
}

/* ---- mode golden: the case lines of tests/oracle/opence_oracle_main.c answered by bipmove (surface and vertex ids are .dcm ids) ---------------------------- */

static int mode_golden(const char *cases) {
    FILE *f = fopen(cases, "r");
    if (!f) { printf("FAIL: cases\n"); return 1; }
    char line[512];
    static bipmove_query_t q;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == 'Q') {
            float c[3], r;
            if (sscanf(line + 1, "%f %f %f %f", &c[0], &c[1], &c[2], &r) != 4) continue;
            bipmove_query_sphere(&g_bsp, c, r, &q);
            printf("Q S");
            for (int i = 0; i < q.surface_count; i++) printf(" %u", q.surface[i]);
            printf(" | V");
            for (int i = 0; i < q.vertex_count; i++) printf(" %u", q.vertex[i]);
            printf(" | E");
            for (int i = 0; i < q.edge_count; i++) printf(" %u:%u", q.edge_owner[i], q.edge_start[i]);
            printf(" | L\n");
        } else if (line[0] == 'T') {
            float p[3], height, width;
            bipmove_hit_t d;
            if (sscanf(line + 1, "%f %f %f %f %f", &p[0], &p[1], &p[2], &height, &width) != 5) continue;
            printf("T %.9g\n", bipmove_test_point(&g_bsp, p, height, width, 0.1f, &d) ? d.t : 0.0f);
        } else if (line[0] == 'F') {
            float p[3], distance, height, width, out[3];
            if (sscanf(line + 1, "%f %f %f %f %f %f", &p[0], &p[1], &p[2], &distance, &height, &width) != 6) continue;
            copy3(out, p);   /* like the oracle: a failed repair leaves the position as it was */
            int ok = bipmove_fix_pill(&g_bsp, p, distance, height, width, out);
            printf("F %d %.9g %.9g %.9g\n", ok, out[0], out[1], out[2]);
        } else if (line[0] == 'P') {   /* biped_update_physics: the fields in the order of tests/oracle/opence_physics.inc */
            unsigned in_flags;
            long existing, player;
            bipmove_physics_t ph;
            memset(&ph, 0, sizeof ph);
            int got = sscanf(line + 1, "%u %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %ld %f %f %ld", &in_flags,
                             &ph.position[0], &ph.position[1], &ph.position[2], &ph.forward[0], &ph.forward[1], &ph.forward[2], &ph.aiming[0], &ph.aiming[1], &ph.aiming[2],
                             &ph.velocity[0], &ph.velocity[1], &ph.velocity[2], &ph.crouch_velocity, &ph.movement_desired[0], &ph.movement_desired[1], &ph.movement_desired[2],
                             &ph.movement_penalty, &ph.acceleration_maximum, &ph.airborne_acceleration_maximum, &ph.height, &ph.width, &ph.ground_tangential_velocity_max,
                             &ph.ground_tangential_angle, &ph.minimum_normal_k, &ph.downhill_k0, &ph.downhill_k1, &ph.downhill_velocity_scale, &ph.uphill_k0, &ph.uphill_k1,
                             &ph.uphill_velocity_scale, &ph.ground_plane.n[0], &ph.ground_plane.n[1], &ph.ground_plane.n[2], &ph.ground_plane.d, &existing,
                             &ph.standing_height, &ph.collision_radius, &player);
            if (got != 39) { printf("P bad %d\n", got); continue; }
            ph.in_flags = (uint16_t)in_flags;
            ph.existing_support_surface = (int32_t)existing;
            ph.check_stand = player != 0;
            bipmove_update_physics(&g_bsp, &ph);
            printf("P %u %ld %ld %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n", (unsigned)ph.out_flags, (long)ph.support_surface, (long)ph.stick_surface, ph.new_position[0],
                   ph.new_position[1], ph.new_position[2], ph.new_velocity[0], ph.new_velocity[1], ph.new_velocity[2], ph.landing_velocity, ph.collision_velocity, ph.ground_plane.n[0],
                   ph.ground_plane.n[1], ph.ground_plane.n[2], ph.ground_plane.d);
        } else if (line[0] == 'L') {
            bipmove_plane_t a, b;
            float pt[3] = { 0, 0, 0 }, dir[3] = { 0, 0, 0 };
            if (sscanf(line + 1, "%f %f %f %f %f %f %f %f", &a.n[0], &a.n[1], &a.n[2], &a.d, &b.n[0], &b.n[1], &b.n[2], &b.d) != 8) continue;
            int ok = bipmove_line_from_planes(&a, &b, pt, dir);
            printf("L %d %.9g %.9g %.9g %.9g %.9g %.9g\n", ok, pt[0], pt[1], pt[2], dir[0], dir[1], dir[2]);
        } else if (line[0] == 'K') {
            bipmove_plane_t a, b, c;
            float pt[3] = { 0, 0, 0 };
            if (sscanf(line + 1, "%f %f %f %f %f %f %f %f %f %f %f %f", &a.n[0], &a.n[1], &a.n[2], &a.d, &b.n[0], &b.n[1], &b.n[2], &b.d, &c.n[0], &c.n[1], &c.n[2], &c.d) != 12) continue;
            int ok = bipmove_point_from_planes(&a, &b, &c, pt);
            printf("K %d %.9g %.9g %.9g\n", ok, pt[0], pt[1], pt[2]);
        } else if (line[0] == 'M') {
            float p[3], v[3], height, radius, np[3], nv[3];
            int maxc;
            bipmove_hit_t h[16];
            if (sscanf(line + 1, "%f %f %f %f %f %f %f %f %d", &p[0], &p[1], &p[2], &v[0], &v[1], &v[2], &height, &radius, &maxc) != 9) continue;
            int n = bipmove_move_pill(&g_bsp, p, v, height, radius, maxc, np, nv, h);
            printf("M %d %.9g %.9g %.9g %.9g %.9g %.9g\n", n, np[0], np[1], np[2], nv[0], nv[1], nv[2]);
            for (int i = 0; i < n; i++)
                printf("H %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %d %d %d %d\n", h[i].t, h[i].point[0], h[i].point[1], h[i].point[2], h[i].plane.n[0], h[i].plane.n[1], h[i].plane.n[2],
                       h[i].plane.d, h[i].surface, h[i].flags, h[i].breakable, h[i].material);
        }
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: bipmove_test <mode> ...\n"); return 2; }
    const char *mode = argv[1];
    if (!strcmp(mode, "query") && argc >= 5) { if (load(argv[2], argv[3])) return 1; return mode_query(argv[4]); }
    if (!strcmp(mode, "dump") && argc >= 6) { if (load(argv[2], argv[3])) return 1; return mode_dump(atoi(argv[4]), atoi(argv[5])); }
    if (!strcmp(mode, "leaves") && argc >= 4) { if (load(argv[2], argv[3])) return 1; return mode_leaves(); }
    if (!strcmp(mode, "size") && argc >= 4) { if (load(argv[2], argv[3])) return 1; return mode_size(); }
    if (!strcmp(mode, "diff") && argc >= 6) { if (load(argv[2], argv[3])) return 1; return mode_diff(argv[4], atoi(argv[5])); }
    if (!strcmp(mode, "synth") && argc >= 3) { synth_room(argv[2]); synth_ramps(argv[2]); synth_pillar(argv[2]); synth_posts(argv[2]); synth_lips(argv[2]); printf("%s: synth\n", failures ? "FAIL" : "PASS"); return failures ? 1 : 0; }
    if (!strcmp(mode, "walk") && argc >= 7) { if (load(argv[2], argv[3])) return 1; return mode_walk(atoi(argv[4]), atoi(argv[5]), (float)atof(argv[6])); }
    if (!strcmp(mode, "stepup") && argc >= 7) { if (load(argv[2], argv[3])) return 1; return mode_stepup(argv[4], atoi(argv[5]), (float)atof(argv[6])); }
    if (!strcmp(mode, "depth") && argc >= 6) { if (load(argv[2], argv[3])) return 1; return mode_depth(argv[4], atoi(argv[5])); }
    if (!strcmp(mode, "cap") && argc >= 6) { if (load(argv[2], argv[3])) return 1; return mode_cap(argv[4], atoi(argv[5])); }
    if (!strcmp(mode, "bench") && argc >= 7) { if (load(argv[2], argv[3])) return 1; return mode_bench(atoi(argv[4]), atoi(argv[5]), (float)atof(argv[6])); }
    if (!strcmp(mode, "neighbours") && argc >= 5) { if (load(argv[2], argv[3])) return 1; return mode_neighbours(argv[4]); }
    if (!strcmp(mode, "climbbench") && argc >= 6) { if (load(argv[2], argv[3])) return 1; return mode_climbbench(atoi(argv[4]), atoi(argv[5])); }
    if (!strcmp(mode, "actorflags") && argc >= 4) { if (load(argv[2], argv[3])) return 1; return mode_actorflags(); }
    if (!strcmp(mode, "golden") && argc >= 5) { if (load(argv[2], argv[3])) return 1; return mode_golden(argv[4]); }
    printf("unknown mode\n");
    return 2;
}
