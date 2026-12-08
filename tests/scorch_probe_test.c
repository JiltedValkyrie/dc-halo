/* src/scorch_probe.h: the scorch rule of OpenCE decals.c:2305-2329 (structure and media only, never an object), with the probe swept against a real
 * door panel of src/devices.c (plain box: the closed panel of a small door).
 *   gcc -std=gnu17 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/scorch_probe_test.c src/devices.c -lm */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "devices.h"
#include "scorch_probe.h"

/* devices.c sweeps a box with a baked collision model through coll_model_trace; this test only adds plain boxes. */
int coll_model_trace(const coll_model_t *m, const float a[3], const float b[3], float radius, coll_trace_t *t) {
    (void)m; (void)a; (void)b; (void)radius;
    t->fraction = 1;
    return 0;
}

static const float IDENT[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};

/* The fraction at which segment a -> b crosses the plane x = wall (1: it does not), the stand-in of the BSP's coll_trace. */
static float wall_fraction(const float a[3], const float b[3], float wall) {
    if ((a[0] < wall) == (b[0] < wall)) return 1.0f;
    return (wall - a[0]) / (b[0] - a[0]);
}

/* scorch_fit's corner trace on a floor z = 0 for x < *ledge, nothing past it (the drop is deeper than the reach) */
static int floor_hover(void *ctx, const float c[3], const float n[3], float *hover, float hit_n[3]) {
    (void)n;
    if (c[0] >= *(const float *)ctx) return 0;
    *hover = c[2];
    hit_n[0] = 0.0f; hit_n[1] = 0.0f; hit_n[2] = 1.0f;
    return 1;
}

/* a floor z = 0 with a pit (no surface within the reach) over the box pit[0] <= x <= pit[1], pit[2] <= y <= pit[3] */
static int pit_hover(void *ctx, const float c[3], const float n[3], float *hover, float hit_n[3]) {
    (void)n;
    const float *pit = (const float *)ctx;
    if (c[0] >= pit[0] && c[0] <= pit[1] && c[1] >= pit[2] && c[1] <= pit[3]) return 0;
    *hover = c[2];
    hit_n[0] = 0.0f; hit_n[1] = 0.0f; hit_n[2] = 1.0f;
    return 1;
}

int main(void) {
    static devices_t d;
    devices_init(&d);
    /* a closed door panel 0.1 wu thick, its face at x = 1.95, standing in a doorway of the BSP wall x = 2 */
    const float p[3] = {2.0f, 0.0f, 0.0f}, lo[3] = {-0.05f, -0.6f, 0.0f}, hi[3] = {0.05f, 0.6f, 2.0f};
    assert(!devices_add(&d, 4, p, IDENT, lo, hi));
    float n[3];

    /* a round fired along +x from the origin meets the panel at its face (the port's hitscan: devices_trace in world_trace_n) */
    const float from[3] = {0.0f, 0.0f, 1.0f}, to[3] = {10.0f, 0.0f, 1.0f}, dir[3] = {1.0f, 0.0f, 0.0f};
    const float f = devices_trace(&d, from, to, 0.0f, n);
    assert(f < 1.0f && n[0] < 0.0f);
    const float hit[3] = {from[0] + (to[0] - from[0]) * f, 0.0f, 1.0f};
    assert(fabsf(hit[0] - 1.95f) < 0.011f);   /* the plain box stops 0.001 of the 10 wu trace (0.01 wu) before its face */

    /* the probe through that point: it starts in the free space the round crossed and meets the panel just past the point */
    const float probe_len = SCORCH_PROBE_BACK_WU + SCORCH_PROBE_AHEAD_WU, at_point = SCORCH_PROBE_BACK_WU / probe_len;
    float a[3], b[3];
    scorch_probe_segment(hit, dir, a, b);
    assert(fabsf(a[0] - (hit[0] - SCORCH_PROBE_BACK_WU)) < 1e-5f && fabsf(b[0] - (hit[0] + SCORCH_PROBE_AHEAD_WU)) < 1e-5f);
    const float on_panel = devices_trace(&d, a, b, 0.0f, n);
    assert(on_panel > at_point - 0.01f && on_panel < at_point + 0.02f);
    /* a 1000 wu hitscan stops 1 wu before a plain box: the probe still reaches the face */
    const float far_hit[3] = {1.95f - 1.0f, 0.0f, 1.0f};
    scorch_probe_segment(far_hit, dir, a, b);
    assert(devices_trace(&d, a, b, 0.0f, n) < 1.0f);
    /* the reach keeps a wide margin over that 1 wu: 4 wu ahead (a 1.1 wu reach left 0.1 wu); even a hit 3.5 wu short of the face still meets it */
    assert(SCORCH_PROBE_AHEAD_WU >= 4.0f && SCORCH_PROBE_AHEAD_WU >= 4.0f * (1000.0f * 0.001f));
    const float short_hit[3] = {1.95f - 3.5f, 0.0f, 1.0f};
    scorch_probe_segment(short_hit, dir, a, b);
    assert(devices_trace(&d, a, b, 0.0f, n) < 1.0f);
    scorch_probe_segment(hit, dir, a, b);
    /* the doorway has no BSP face here (the wall stops at the frame): no scorch on the panel, it would hang in the air once the door opens */
    assert(!scorch_on_structure(1.0f, on_panel, 1.0f));
    /* a panel flush with a BSP face (a wall's plane through the panel's face) still counts as the panel: OpenCE puts nothing on the object */
    assert(!scorch_on_structure(on_panel, on_panel, 1.0f));

    /* the same round on the BSP wall beside the door (y = 1, outside the panel): the panel is not on the probe, the scorch lands */
    const float wall_hit[3] = {2.0f, 1.0f, 1.0f};
    scorch_probe_segment(wall_hit, dir, a, b);
    const float panel_beside = devices_trace(&d, a, b, 0.0f, n), world = wall_fraction(a, b, 2.0f);
    assert(panel_beside == 1.0f && fabsf(world - at_point) < 1e-4f);
    assert(scorch_on_structure(world, panel_beside, 1.0f));

    /* a pocket door slid into the wall: its panel lies 0.05 wu behind the BSP face the round struck; the BSP is met first, the scorch lands (the order decides, not the reach) */
    devices_clear_area(&d);
    const float pocket[3] = {2.1f, 1.0f, 0.0f};
    assert(!devices_add(&d, 5, pocket, IDENT, lo, hi));
    const float behind = devices_trace(&d, a, b, 0.0f, n);
    assert(behind < 1.0f && behind > world + SCORCH_PROBE_TIE);
    assert(scorch_on_structure(world, behind, 1.0f));

    /* placed scenery (objcoll): the hook makes coll_trace's fraction the prop's, a tie with objcoll_trace: no scorch; a prop behind the struck wall: the scorch lands */
    assert(!scorch_on_structure(at_point, 1.0f, at_point));
    assert(scorch_on_structure(at_point, 1.0f, at_point + 0.05f));
    /* #38 a weapon on the floor: a pickup is in none of the probe's traces (level.c fx_scorch_probe: coll_trace, objcoll_trace, devices_trace), so a ray through it meets the floor behind: the scorch lies on
     * the floor, never on the weapon; a prop (crate, placed scenery) in front of the floor wins the ray: no scorch at all */
    {
        const float floor_hit = 0.6f, crate = 0.4f;
        assert(scorch_on_structure(floor_hit, 1.0f, 1.0f));    /* through the weapon's box: only the floor is met */
        assert(!scorch_on_structure(floor_hit, 1.0f, crate));  /* a crate first: none */
        assert(!scorch_on_structure(floor_hit, crate, 1.0f));  /* a lift / piston panel first: none */
        assert(!scorch_on_structure(1.0f, 1.0f, crate));       /* a crate and no floor within the reach: none */
    }
    /* nothing met (an airburst): the scorch is not refused (the vehicle hull test is level.c's, before the probe) */
    assert(scorch_on_structure(1.0f, 1.0f, 1.0f));

    /* a blast (no direction): straight down through the detonation point */
    const float zero[3] = {0.0f, 0.0f, 0.0f}, blast[3] = {5.0f, 5.0f, 0.02f};
    scorch_probe_segment(blast, zero, a, b);
    assert(fabsf(a[2] - (0.02f + SCORCH_PROBE_BACK_WU)) < 1e-5f && fabsf(b[2] - (0.02f - SCORCH_PROBE_AHEAD_WU)) < 1e-5f && a[0] == 5.0f && b[1] == 5.0f);

    /* a non-unit direction is normalised: the probe keeps its length */
    const float longdir[3] = {0.0f, 3.0f, 4.0f};
    scorch_probe_segment(blast, longdir, a, b);
    const float len = sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
    assert(fabsf(len - probe_len) < 1e-4f);

    /* the blast direction in GP_EVENT_EXPLOSION target[1..2] (scorch_dir_pack / unpack): 0 0 is straight down; every direction comes back */
    float packed[2], back[3];
    scorch_dir_pack(zero, packed);
    assert(packed[0] == 0.0f && packed[1] == 0.0f);
    scorch_dir_unpack(packed, back);
    assert(back[0] == 0.0f && back[1] == 0.0f && back[2] == -1.0f);
    static const float dirs[][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0.6f, -0.8f, 0}, {0.3f, 0.4f, 0.866f},
                                    {-0.5f, -0.5f, 0.7071f}, {0.2f, -0.1f, -0.97f}, {-0.7f, 0.1f, -0.7f}, {0, 3, 4}};
    for (unsigned i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
        scorch_dir_pack(dirs[i], packed);
        assert(fabsf(packed[0]) <= 1.0f && fabsf(packed[1]) <= 1.0f);
        scorch_dir_unpack(packed, back);
        const float l = sqrtf(dirs[i][0] * dirs[i][0] + dirs[i][1] * dirs[i][1] + dirs[i][2] * dirs[i][2]);
        for (int k = 0; k < 3; k++) assert(fabsf(back[k] - dirs[i][k] / l) < 1e-4f);
    }

    /* a rocket on the closed panel's face 1 wu above the floor (z = 0): the old down probe misses the panel and meets the floor, so the scorch landed and
     * hung on the door; probed into the face it struck (the packed -normal) it meets the panel first: no scorch */
    devices_clear_area(&d);
    assert(!devices_add(&d, 4, p, IDENT, lo, hi));
    const float into_face[3] = {1.0f, 0.0f, 0.0f};
    scorch_dir_pack(into_face, packed);
    scorch_dir_unpack(packed, back);
    scorch_probe_segment(hit, zero, a, b);
    const float floor_f = (a[2] - 0.0f) / (a[2] - b[2]);
    assert(devices_trace(&d, a, b, 0.0f, n) == 1.0f && floor_f < 1.0f && scorch_on_structure(floor_f, 1.0f, 1.0f));
    scorch_probe_segment(hit, back, a, b);
    assert(!scorch_on_structure(1.0f, devices_trace(&d, a, b, 0.0f, n), 1.0f));

    /* F-DECAL-CENTRE shrink to fit, on a floor z = 0 that ends at x = ledge (a drop past it): a blast scorch 1.0 wu half size at x 0 */
    {
        float ledge = 100.0f, hov[4];
        unsigned failed = 0;
        const float at[3] = {0.0f, 0.0f, 0.0f}, up[3] = {0.0f, 0.0f, 1.0f};
        assert(scorch_fit(at, up, 0.3f, 1.0f, floor_hover, &ledge, hov, &failed) == 1.0f && failed == 0);   /* open floor: full size, 4 traces */
        ledge = 0.5f;   /* at rot 0.3 the corners reach 1.25 s out along x: 1.25 and 0.63 hang past the ledge, at s 0.25 (0.31) they all stand on it */
        const float s = scorch_fit(at, up, 0.3f, 1.0f, floor_hover, &ledge, hov, &failed);
        assert(s == 0.25f && failed == 0);
        ledge = 0.1f;   /* the centre on the lip: no size fits, no scorch (never a quad in the air) */
        assert(scorch_fit(at, up, 0.3f, 1.0f, floor_hover, &ledge, hov, &failed) == 0.0f && failed != 0);
        /* the frame is the one draw_decals draws: corners at +-s along t and u, perpendicular, in the surface */
        float t[3], u[3];
        scorch_decal_frame(up, 0.3f, t, u);
        assert(fabsf(t[0] * u[0] + t[1] * u[1] + t[2] * u[2]) < 1e-5f && fabsf(t[2]) < 1e-6f && fabsf(u[2]) < 1e-6f);
        assert(fabsf(t[0] * t[0] + t[1] * t[1] - 1.0f) < 1e-4f);
        /* the HIGH blast size (FX_DECAL_BLAST_MAX 1.8): centred near a straight ledge at any spin, a quad that fits lies on the floor everywhere (a straight edge
         * that cuts the square leaves a corner past it), sampled on a 9 x 9 grid */
        for (int r = 0; r < 16; r++)
            for (int e = 0; e < 12; e++) {
                const float rot = 0.3927f * (float)r;
                ledge = 0.05f + 0.25f * (float)e;
                const float got = scorch_fit(at, up, rot, 1.8f, floor_hover, &ledge, hov, &failed);
                scorch_decal_frame(up, rot, t, u);
                for (int gx = -4; gx <= 4; gx++)
                    for (int gy = -4; gy <= 4; gy++) {
                        const float x = t[0] * got * 0.25f * (float)gx + u[0] * got * 0.25f * (float)gy;
                        assert(got == 0.0f || x < ledge + 1e-4f);
                    }
            }
        /* a pit between the corners (a notch the corners step over): the edge midpoint over it fails the 1.8 size, half the size stands clear */
        const float pit[4] = { 1.5f, 2.5f, -0.3f, 0.3f };   /* rot 0: u = +x, so the +u edge's midpoint is (1.8, 0); the corners are at (+-1.8, -+1.8) */
        scorch_decal_frame(up, 0.0f, t, u);
        assert(fabsf(u[0] - 1.0f) < 1e-4f);
        const float sp = scorch_fit(at, up, 0.0f, 1.8f, pit_hover, (void *)pit, hov, &failed);
        assert(sp == 0.9f && failed == 0);
        assert(scorch_fit(at, up, 0.0f, 0.5f, pit_hover, (void *)pit, hov, &failed) == 0.5f);   /* under SCORCH_FIT_MID_S: the corners only */
    }
    /* F-DECAL-EDGE: the decal cell half a texel in; zero size (sheet not loaded) leaves it */
    {
        float uv[4] = {0.0f, 0.0f, 0.5f, 0.5f};
        scorch_uv_inset(uv, 64, 128);
        assert(fabsf(uv[0] - 0.5f / 64.0f) < 1e-7f && fabsf(uv[2] - (0.5f - 0.5f / 64.0f)) < 1e-7f);
        assert(fabsf(uv[1] - 0.5f / 128.0f) < 1e-7f && fabsf(uv[3] - (0.5f - 0.5f / 128.0f)) < 1e-7f);
        float same[4] = {0.0f, 0.0f, 0.5f, 0.5f};
        scorch_uv_inset(same, 0, 0);
        assert(same[0] == 0.0f && same[1] == 0.0f && same[2] == 0.5f && same[3] == 0.5f);
        float half_w[4] = {0.0f, 0.0f, 0.5f, 0.5f}, half_h[4] = {0.0f, 0.0f, 0.5f, 0.5f};   /* one side 0 (Parity): the cell is left whole too */
        scorch_uv_inset(half_w, 0, 128);
        scorch_uv_inset(half_h, 64, 0);
        assert(half_w[0] == 0.0f && half_w[1] == 0.0f && half_w[2] == 0.5f && half_w[3] == 0.5f);
        assert(half_h[0] == 0.0f && half_h[1] == 0.0f && half_h[2] == 0.5f && half_h[3] == 0.5f);
    }
    /* F-DECAL-SIZES: the tag's radius bounds (weapons.bin v16 bytes, 1 / 1000 wu), picked at the hit point (decals.c :1744-1751, seeded by the origin ^ 0xdeadc0de, :1533-1538) */
    {
        const float at[3] = {1.25f, -3.5f, 0.75f}, near[3] = {1.26f, -3.5f, 0.75f};
        assert(scorch_decal_pick(0, 0, at, 1000.0f, 0.035f) == 0.035f);       /* no size (older weapons.bin, no decal): the old radius */
        const float r = scorch_decal_pick(20, 60, at, 1000.0f, 0.035f);
        assert(r >= 0.020f && r <= 0.060f);                                     /* within the tag's bounds */
        assert(scorch_decal_pick(20, 60, at, 1000.0f, 0.035f) == r);           /* the same hit: the same size */
        assert(fabsf(scorch_decal_pick(40, 40, at, 1000.0f, 0.035f) - 0.040f) < 1e-6f);   /* a fixed size */
        unsigned differ = 0;
        float lo = 1.0f, hi = 0.0f;
        for (int i = 0; i < 64; i++) {
            const float p2[3] = {near[0] + 0.01f * (float)i, near[1], near[2]};
            const float q = scorch_decal_pick(20, 60, p2, 1000.0f, 0.035f);
            differ += q != r; if (q < lo) lo = q; if (q > hi) hi = q;
            assert(q >= 0.020f && q <= 0.060f);
        }
        assert(differ > 56 && hi - lo > 0.03f);                                 /* nearby holes are not all one size */
    }

    printf("scorch probe test passed\n");
    return 0;
}
