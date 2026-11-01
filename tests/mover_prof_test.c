/* Host test for src/mover_prof.h: the Mover page's accounts. bipmove_stats counters to page fields (the structure's share = total less the objects'), the delta of two snapshots,
 * the average and slowest call over a window, the "other" time. */
#include <stdio.h>
#include <string.h>
#include "mover_prof.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static mp_t mp;

static void conversion(void) {
    bipmove_stats_t s;
    memset(&s, 0, sizeof(s));
    s.calls = 3; s.node_visits = 100; s.obj_nodes = 40; s.leaf_items = 50; s.obj_leaf_items = 10; s.surface_tests = 30; s.obj_surface_tests = 5;
    s.surface_decodes = 7; s.obj_surface_decodes = 3; s.leaf_decodes = 4; s.obj_leaf_decodes = 4; s.vertex_decodes = 90; s.obj_vertex_decodes = 20;
    s.f_spheres = 1; s.f_cylinders = 2; s.f_prisms = 3; s.feature_tests = 11; s.move_iterations = 6; s.obj_gathers = 3; s.obj_parts = 5;
    s.surface_rejects = 20; s.obj_surface_rejects = 5; s.xf_points = 30; s.xf_vecs = 12; s.us_struct = 10; s.us_gather = 20; s.us_parts = 30; s.us_move = 40; s.clock_reads = 16; s.leaves = 9;
    mp_vec_t v;
    mp_from_stats(&s, &v);
    CHECK(v.v[MPF_NODES] == 60 && v.v[MPF_ITEMS] == 40 && v.v[MPF_TESTS] == 25 && v.v[MPF_SDEC] == 4 && v.v[MPF_LDEC] == 0 && v.v[MPF_VDEC] == 70);   /* the structure's share */
    CHECK(v.v[MPF_ONODES] == 40 && v.v[MPF_OTESTS] == 5 && v.v[MPF_ODEC] == 7 && v.v[MPF_OVDEC] == 20 && v.v[MPF_OGATH] == 3 && v.v[MPF_OPARTS] == 5);   /* the objects' */
    CHECK(v.v[MPF_REJECTS] == 15 && v.v[MPF_OREJECTS] == 5);   /* the structure's share is the total less the objects' */
    CHECK(v.v[MPF_XFORMS] == 42);   /* points + vectors moved into object space */
    CHECK(v.v[MPF_FEATS] == 6 && v.v[MPF_FTESTS] == 11 && v.v[MPF_ITERS] == 6 && v.v[MPF_CALLS] == 3 && v.v[MPF_LEAVES] == 9 && v.v[MPF_CLOCKS] == 16);
    CHECK(v.v[MPF_US_STRUCT] == 10 && v.v[MPF_US_GATHER] == 20 && v.v[MPF_US_PARTS] == 30 && v.v[MPF_US_MOVE] == 40 && v.v[MPF_US] == 0 && v.v[MPF_US_CLIP] == 0);
    /* a delta: every counter, newer minus older */
    bipmove_stats_t a = s, d;
    a.node_visits += 7; a.obj_nodes += 2; a.calls += 1; a.us_move += 5; a.clock_reads += 2; a.obj_gathers += 1;
    mp_delta(&a, &s, &d);
    CHECK(d.node_visits == 7 && d.obj_nodes == 2 && d.calls == 1 && d.us_move == 5 && d.clock_reads == 2 && d.obj_gathers == 1 && d.vertex_decodes == 0 && d.us_struct == 0);
    mp_vec_t dv;
    mp_from_stats(&d, &dv);
    CHECK(dv.v[MPF_NODES] == 5 && dv.v[MPF_ONODES] == 2);
}

static void window(void) {
    memset(&mp, 0, sizeof(mp));
    for (unsigned f = 0; f < MP_WINDOW; f++) {
        for (unsigned k = 0; k < 8; k++) {   /* eight steps a frame, 1000 us, 100 of them in the clip; one is slow on frame 5 */
            mp_vec_t v;
            memset(&v, 0, sizeof(v));
            v.v[MPF_US] = (f == 5 && k == 3) ? 9000 : 1000; v.v[MPF_US_CLIP] = 100; v.v[MPF_US_STRUCT] = 300; v.v[MPF_US_GATHER] = 150; v.v[MPF_US_PARTS] = 250; v.v[MPF_US_MOVE] = 100;
            v.v[MPF_NODES] = 30; v.v[MPF_SDEC] = (f == 5 && k == 3) ? 50 : 1; v.v[MPF_OGATH] = 2; v.v[MPF_CALLS] = 1;
            v.v[MPF_FAR] = k < 2 ? 100u : 0u; v.v[MPF_FREE] = k < 6 ? 100u : 0u;   /* 2 of 8 steps far, 6 of 8 free: the averages are percents (tenths x10) */
            mp_add(&mp, MK_STEP, &v);
        }
        if (f % 4 == 0) {   /* a probe every fourth frame: 10 mover calls */
            mp_vec_t v;
            memset(&v, 0, sizeof(v));
            v.v[MPF_US] = 20000; v.v[MPF_CALLS] = 10; v.v[MPF_NODES] = 400;
            mp_add(&mp, MK_PROBE, &v);
        }
        mp_frame_end(&mp);
    }
    CHECK(mp.valid && mp.frames == 0 && mp.out.frames == MP_WINDOW);
    CHECK(mp.out.n_x10[MK_STEP] == 80 && mp.out.n_x10[MK_PROBE] == 2);   /* 8 steps a frame; 30 probes in 120 frames = 0.25 -> 2 tenths */
    const uint32_t steps = 120u * 8u, slow = 8000;
    CHECK(mp.out.avg_x10[MK_STEP][MPF_US] == (steps * 1000u + slow) * 10u / steps);                    /* one slow call in 960 */
    CHECK(mp.out.avg_x10[MK_STEP][MPF_US_CLIP] == 1000 && mp.out.avg_x10[MK_STEP][MPF_OGATH] == 20 && mp.out.avg_x10[MK_STEP][MPF_NODES] == 300);
    CHECK(mp.out.avg_x10[MK_STEP][MPF_FAR] == 250 && mp.out.avg_x10[MK_STEP][MPF_FREE] == 750);   /* 25.0 % far, 75.0 % free */
    CHECK(mp.out.worst[MK_STEP].v[MPF_US] == 9000 && mp.out.worst[MK_STEP].v[MPF_SDEC] == 50);          /* the slowest call keeps all its fields */
    CHECK(mp.out.avg_x10[MK_PROBE][MPF_CALLS] == 100 && mp.out.worst[MK_PROBE].v[MPF_NODES] == 400);   /* 10 mover calls a probe */
    CHECK(mp.k[MK_STEP].n == 0 && mp.k[MK_PROBE].n == 0);                                              /* the window started again */
    CHECK(mp_other_us(1000, 100, 300, 150, 250, 100) == 100 && mp_other_us(100, 100, 300, 0, 0, 0) == 0);   /* never negative */
    mp_add(&mp, MK_KINDS, &(mp_vec_t){ { 1 } });                                                        /* a kind past the table is ignored */
    CHECK(mp.k[MK_STEP].n == 0);
}

int main(void) {
    conversion();
    window();
    CHECK(sizeof(mp_t) < 3072);   /* heap only while the tab is up */
    if (failures) { printf("mover_prof_test: %d failure(s)\n", failures); return 1; }
    printf("mover_prof_test: ok\n");
    return 0;
}
