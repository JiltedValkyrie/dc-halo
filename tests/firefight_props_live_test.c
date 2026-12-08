/* Host test of the b2 prop fixes (her report 2026-10-26, v0.3.8 Build 2: "props pop in" and "stuck in props"; src/firefight.h; Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only):
 *  - every placed prop is live (drawn and solid) all the time, and the arena's drawn triangles fit FF_PROP_TRIS, with the real b30 and c40 host kinds (sizes, octagons and drawn
 *    triangles measured from the hosts' models.pak / models_a.pak tiers, the blobs level.c loads in a run), in every flat arena row with its OUTPOST profile;
 *  - no two props closer than a body's gap (FF_PROP_GAP), the cover posts' props touch;
 *  - ff_unstick walks a body out of TWO overlapping props without turning back (the old push went A -> B -> A);
 *  - the props' heights are measured from their own floor (ff_prop_t.fz: a BSP arena's floor is not z 0);
 *  - the body shape is the octagon, so a round rock has no invisible diagonal corners.
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_props_live_test.c -lm */
#include <stdio.h>
#include <string.h>
#include "firefight.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* A host kind: its model (the class), the table's weight, heavy flag and whole triangles (the cover rule), the drawn tier's triangles, bind box half extents and height, octagon. */
typedef struct { const char *name; unsigned weight, heavy, rowtris, drawn; float hx, hy, h, oct[8]; } host_kind_t;
static const host_kind_t b30[] = {
    { "scenery\\c_storage\\c_storage", 22, 0, 112, 112, 0.240f, 0.420f, 0.840f, { 0.240f, 0.414f, 0.420f, 0.414f, 0.240f, 0.414f, 0.420f, 0.414f } },
    { "scenery\\trees\\tree_leafy_fallentrunk_short", 12, 0, 96, 96, 0.671f, 0.316f, 0.568f, { 0.671f, 0.661f, 0.316f, 0.685f, 0.671f, 0.683f, 0.316f, 0.640f } },
    { "scenery\\trees\\tree_leafy_fallentrunk", 8, 0, 104, 104, 1.356f, 0.325f, 0.599f, { 1.356f, 1.143f, 0.325f, 1.143f, 1.356f, 1.172f, 0.325f, 1.106f } },
    { "scenery\\trees\\tree_leafy_stump", 10, 0, 104, 104, 0.915f, 0.949f, 1.826f, { 0.915f, 0.740f, 0.949f, 0.808f, 0.915f, 0.738f, 0.949f, 0.703f } },
    { "scenery\\trees\\tree_leafy_stump_crouch", 10, 0, 120, 120, 0.608f, 0.598f, 0.602f, { 0.608f, 0.523f, 0.598f, 0.546f, 0.608f, 0.502f, 0.598f, 0.519f } },
    { "scenery\\rocks\\boulder\\boulder", 14, 0, 31, 31, 0.671f, 0.602f, 0.723f, { 0.671f, 0.707f, 0.602f, 0.623f, 0.671f, 0.617f, 0.602f, 0.654f } },
    { "scenery\\rocks\\boulder_crouch", 10, 0, 84, 84, 0.625f, 0.333f, 1.246f, { 0.625f, 0.510f, 0.333f, 0.493f, 0.625f, 0.483f, 0.333f, 0.454f } },
    { "scenery\\rocks\\boulder_doublewide", 8, 0, 98, 98, 1.039f, 0.659f, 2.817f, { 1.039f, 0.885f, 0.659f, 0.784f, 1.039f, 0.776f, 0.659f, 0.816f } },
    { "scenery\\c_uplink\\c_uplink", 4, 1, 993, 993, 0.444f, 0.420f, 1.386f, { 0.444f, 0.414f, 0.420f, 0.413f, 0.444f, 0.413f, 0.420f, 0.414f } },
    { "scenery\\c_field_generator", 3, 1, 1004, 514, 0.359f, 0.141f, 0.817f, { 0.359f, 0.278f, 0.141f, 0.277f, 0.359f, 0.266f, 0.141f, 0.266f } },
};
static const host_kind_t c40[] = {   /* tree_pine_snowsmall is 7.8 wu tall: the loader leaves it out */
    { "scenery\\c_storage\\c_storage", 22, 0, 112, 112, 0.240f, 0.420f, 0.840f, { 0.240f, 0.414f, 0.420f, 0.414f, 0.240f, 0.414f, 0.420f, 0.414f } },
    { "levels\\b40\\scenery\\b40_metal_small", 14, 0, 24, 24, 0.027f, 0.215f, 0.797f, { 0.027f, 0.171f, 0.215f, 0.171f, 0.027f, 0.171f, 0.215f, 0.171f } },
    { "levels\\b40\\scenery\\b40_metal_wide", 12, 0, 48, 48, 0.049f, 0.744f, 1.587f, { 0.049f, 0.561f, 0.744f, 0.561f, 0.049f, 0.561f, 0.744f, 0.561f } },
    { "levels\\b40\\scenery\\b40_metal_tall", 10, 0, 44, 44, 0.016f, 0.427f, 1.799f, { 0.016f, 0.313f, 0.427f, 0.313f, 0.016f, 0.313f, 0.427f, 0.313f } },
    { "scenery\\rocks\\boulder_snow_small", 12, 0, 604, 100, 0.571f, 0.562f, 0.915f, { 0.463f, 0.563f, 0.513f, 0.457f, 0.571f, 0.514f, 0.562f, 0.540f } },
    { "scenery\\rocks\\boulder_granite_large", 6, 0, 604, 100, 1.164f, 1.145f, 2.138f, { 0.966f, 1.178f, 1.071f, 0.944f, 1.164f, 1.041f, 1.145f, 1.113f } },
    { "levels\\c40\\scenery\\c40_snowbush_dark", 8, 0, 63, 63, 0.316f, 0.376f, 0.923f, { 0.316f, 0.400f, 0.376f, 0.388f, 0.316f, 0.363f, 0.376f, 0.272f } },
    { "levels\\c40\\scenery\\c40_snowbushsmall_dark", 8, 0, 54, 54, 0.162f, 0.197f, 0.393f, { 0.162f, 0.247f, 0.197f, 0.194f, 0.162f, 0.183f, 0.197f, 0.155f } },
    { "scenery\\c_field_generator", 4, 1, 1004, 514, 0.359f, 0.141f, 0.817f, { 0.359f, 0.278f, 0.141f, 0.277f, 0.359f, 0.266f, 0.141f, 0.266f } },
};

static void host_kinds(ff_world_t *w, const host_kind_t *k, unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        ff_kind_t *d = &w->kind[i + 1];
        memset(d, 0, sizeof(*d));
        d->valid = 1; d->heavy = (uint8_t)k[i].heavy; d->weight = (uint8_t)k[i].weight; d->tris = (uint16_t)k[i].drawn;
        d->hx = k[i].hx; d->hy = k[i].hy; d->h = k[i].h;
        d->oct_ok = 1; memcpy(d->oct, k[i].oct, sizeof(d->oct));
        d->cover = (uint8_t)ff_kind_is_cover(k[i].rowtris, (int)k[i].heavy, 0, k[i].h);   /* level.c: the table's whole triangles decide the cover kinds */
        d->cls = outpost_prop_class(k[i].name);
    }
}

static float g_floor;
static float flat_ground(float x, float y, float *nz) { (void)x; (void)y; *nz = 1.0f; return g_floor; }

/* One tick of unstick as level.c applies it on the plane (the sweep meets nothing there). Returns 0 when the body is out. */
static int tick(const ff_world_t *w, float c[3], float last[2], int *turned) {
    float out[2];
    if (!ff_unstick(w, c, FF_BODY_R, 0.12f, out)) return 0;
    if (last[0] * out[0] + last[1] * out[1] < 0.0f) *turned = 1;   /* the move went back the way it came */
    c[0] += out[0]; c[1] += out[1];
    last[0] = out[0]; last[1] = out[1];
    return 1;
}

int main(void) {
    /* 1. every placed prop is live, the drawn triangles fit, the gaps hold: both hosts, every flat arena row with its OUTPOST profile, 300 seeds */
    {
        const struct { const char *host; const host_kind_t *k; unsigned n; } hosts[] = { { "b30", b30, 10 }, { "c40", c40, 9 } };
        for (unsigned hh = 0; hh < 2; hh++)
            for (int row = 0; row < FF_ARENAS; row++) {
                unsigned most = 0, most_tris = 0, sum = 0;
                for (uint32_t seed = 1; seed <= 300; seed++) {
                    ff_world_t w;
                    memset(&w, 0, sizeof(w));
                    w.seed = seed * 2654435761u + 0x1f123bb5u;   /* level.c's seed shape */
                    w.arena = &ff_arenas[row];
                    w.prof = outpost_props_profile(ff_arenas[row].name);
                    host_kinds(&w, hosts[hh].k, hosts[hh].n);
                    ff_props_place(&w);
                    CHECK(ff_props_update(&w, 3.0f, -2.0f) == (w.count > 0));
                    unsigned tris = 0;
                    for (unsigned i = 0; i < w.count; i++) {
                        CHECK(w.prop[i].live);
                        tris += w.kind[w.prop[i].kind].tris;
                        for (unsigned j = 0; j < i; j++) {
                            const float g = ff_prop_gap(&w, &w.prop[i], &w.prop[j]);
                            CHECK(g >= -1e-3f);                                       /* no overlap, ever */
                            if (i >= w.cover_count) CHECK(g >= FF_PROP_GAP - 1e-3f);   /* a scatter prop keeps a body's gap to everything */
                        }
                    }
                    CHECK(w.live_count == w.count && w.live_tris == tris && tris <= FF_PROP_TRIS && w.count <= FF_PROPS_ALL);
                    for (int k = 0; k < 20; k++) CHECK(ff_props_update(&w, -15.0f + 1.5f * (float)k, 7.0f) == 0);   /* walking about changes nothing: no pop-in */
                    for (unsigned i = 0; i < w.count; i++) CHECK(w.prop[i].live);
                    sum += w.count;
                    if (w.count > most) most = w.count;
                    if (tris > most_tris) most_tris = tris;
                }
                printf("%s %-12s %.1f props on average, most %u, drawn triangles at most %u of %u\n", hosts[hh].host, ff_arenas[row].name, (double)sum / 300.0, most, most_tris, FF_PROP_TRIS);
            }
    }
    /* 2. no ping-pong: two props that overlap (A's grown shape reaches into B's) and a body anywhere inside both or either: ff_unstick never turns it back and frees it within 30 ticks */
    {
        static const float pairs[4][5] = {   /* B's offset x, y, yaw, A's yaw, half extent */
            { 0.9f, 0.0f, 0.0f, 0.0f, 0.4f }, { 0.8f, 0.3f, 0.6f, 0.2f, 0.4f }, { 0.0f, 0.95f, 1.2f, 0.0f, 0.5f }, { 0.7f, 0.7f, 0.785f, 0.0f, 0.35f } };
        unsigned bodies = 0, freed = 0, turned_any = 0, worst = 0;
        for (int pr = 0; pr < 4; pr++) {
            ff_world_t w;
            memset(&w, 0, sizeof(w));
            w.arena = &ff_arenas[FF_ARENA_PURGATORY];
            const float he = pairs[pr][4];
            w.kind[1] = (ff_kind_t){ 1, 0, 1, 100, he, he, 0.9f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0, { 0 } };
            w.prop[0] = (ff_prop_t){ 1, 1, -1, 4.0f, 3.0f, pairs[pr][3], he, he, 0.9f, 0.0f };
            w.prop[1] = (ff_prop_t){ 1, 1, -1, 4.0f + pairs[pr][0], 3.0f + pairs[pr][1], pairs[pr][2], he, he, 0.9f, 0.0f };
            w.count = 2; w.live_count = 2; w.placed = w.chosen = 1;
            for (int i = -12; i <= 12; i++)
                for (int j = -12; j <= 12; j++) {
                    float c[3] = { 4.0f + pairs[pr][0] * 0.5f + 0.08f * (float)i, 3.0f + pairs[pr][1] * 0.5f + 0.08f * (float)j, FF_BODY_R };
                    if (!ff_prop_holds(&w, &w.prop[0], c, FF_BODY_R) && !ff_prop_holds(&w, &w.prop[1], c, FF_BODY_R)) continue;
                    bodies++;
                    float last[2] = { 0.0f, 0.0f };
                    int turned = 0, t = 0;
                    while (t < 30 && tick(&w, c, last, &turned)) t++;
                    freed += t < 30 && !ff_prop_holds(&w, &w.prop[0], c, FF_BODY_R) && !ff_prop_holds(&w, &w.prop[1], c, FF_BODY_R);
                    turned_any += (unsigned)turned;
                    if ((unsigned)t > worst) worst = (unsigned)t;
                }
        }
        printf("two props: %u bodies inside, %u freed, %u turned back, at most %u ticks\n", bodies, freed, turned_any, worst);
        CHECK(bodies > 200 && freed == bodies && turned_any == 0 && worst <= 12);
        /* the pinch: two props 0.3 wu apart (narrower than a body), the body between them inside both grown shapes: it leaves along the slot, not into either */
        ff_world_t w;
        memset(&w, 0, sizeof(w));
        w.arena = &ff_arenas[FF_ARENA_PURGATORY];
        w.kind[1] = (ff_kind_t){ 1, 0, 1, 100, 0.5f, 0.5f, 0.9f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0, { 0 } };
        w.prop[0] = (ff_prop_t){ 1, 1, -1, 4.0f, 3.0f, 0.0f, 0.5f, 0.5f, 0.9f, 0.0f };
        w.prop[1] = (ff_prop_t){ 1, 1, -1, 5.3f, 3.0f, 0.0f, 0.5f, 0.5f, 0.9f, 0.0f };
        w.count = 2; w.live_count = 2;
        float c[3] = { 4.65f, 3.1f, FF_BODY_R }, last[2] = { 0, 0 };
        int turned = 0, t = 0;
        CHECK(ff_prop_holds(&w, &w.prop[0], c, FF_BODY_R) && ff_prop_holds(&w, &w.prop[1], c, FF_BODY_R));
        while (t < 30 && tick(&w, c, last, &turned)) t++;
        printf("pinch: out in %d ticks at (%.3f %.3f)\n", t, (double)c[0], (double)c[1]);
        CHECK(t < 30 && !turned && !ff_prop_holds(&w, &w.prop[0], c, FF_BODY_R) && !ff_prop_holds(&w, &w.prop[1], c, FF_BODY_R));
        CHECK(c[1] > 3.1f + 0.3f && fabsf(c[0] - 4.65f) < 0.5f);   /* out along the slot (+y, the nearer end), not through either prop */
    }
    /* 3. the props' heights from their own floor (a BSP arena: ICEFALL's -0.57, LANDFALL's 2.4): placed on it, a body on top is not "inside", a body at the side is stopped */
    {
        static const float floors[3] = { -0.57f, 2.4f, -8.5f };
        for (int f = 0; f < 3; f++) {
            ff_bsp_arena_t a;
            memset(&a, 0, sizeof(a));
            a.map = "test"; a.barrier = 1; a.near_dm = 100; a.up_dm = 250; a.radius = 18.0f; a.centre[2] = floors[f]; a.start_count = 1; a.starts[0][2] = floors[f];
            a.pick = FF_PICKS;
            ff_world_t w;
            memset(&w, 0, sizeof(w));
            w.seed = 1234u; w.arena = &ff_arenas[FF_ARENA_PURGATORY]; w.bsp = &a; w.ground = flat_ground;
            g_floor = floors[f];
            host_kinds(&w, c40, 9);
            ff_props_place(&w);
            ff_props_update(&w, 0.0f, 0.0f);
            CHECK(w.count > 0);
            for (unsigned i = 0; i < w.count; i++) CHECK(fabsf(w.prop[i].fz - floors[f]) < 1e-5f);
            const ff_prop_t *p = &w.prop[0];
            const ff_kind_t *kd = &w.kind[p->kind];
            float out[2];
            const float on_top[3] = { p->x, p->y, p->fz + kd->h + FF_BODY_R }, inside[3] = { p->x, p->y, p->fz + FF_BODY_R };
            CHECK(!ff_prop_holds(&w, p, on_top, FF_BODY_R));
            CHECK(ff_prop_holds(&w, p, inside, FF_BODY_R));
            int on_any = 0;
            for (unsigned i = 0; i < w.count; i++) on_any |= ff_prop_holds(&w, &w.prop[i], on_top, FF_BODY_R);
            CHECK(!on_any && !ff_unstick(&w, on_top, FF_BODY_R, 0.12f, out));   /* standing on a rock: no shove off its top */
            ff_hit_t h;
            const float from[3] = { p->x - 3.0f, p->y, p->fz + FF_BODY_R }, to[3] = { p->x, p->y, p->fz + FF_BODY_R };
            CHECK(ff_prop_trace(p, kd, from, to, FF_BODY_R, &h) && h.fraction > 0.0f && h.fraction < 1.0f);   /* walking at it on its floor: stopped at its side */
            const float hi_a[3] = { p->x - 3.0f, p->y, p->fz + kd->h + FF_BODY_R + 0.01f }, hi_b[3] = { p->x, p->y, p->fz + kd->h + FF_BODY_R + 0.01f };
            CHECK(!ff_prop_trace(p, kd, hi_a, hi_b, FF_BODY_R, &h));   /* over its top: free */
        }
    }
    /* 4. the body shape: a round rock (the same extent all round) stops a body at its radius + the body's on the diagonal too; the old grown box stopped it 0.33 wu further out */
    {
        ff_world_t w;
        memset(&w, 0, sizeof(w));
        w.arena = &ff_arenas[FF_ARENA_PURGATORY];
        w.kind[1] = (ff_kind_t){ 1, 0, 1, 100, 0.6f, 0.6f, 0.9f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 1, { 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f } };
        w.prop[0] = (ff_prop_t){ 1, 1, -1, 5.0f, 2.0f, 0.3f, 0.6f, 0.6f, 0.9f, 0.0f };
        w.count = 1; w.live_count = 1;
        float worst = 0.0f;
        for (int k = 0; k < 64; k++) {   /* 64 headings at the centre: the stop distance is the true round outline (0.8) within the octagon's 8 % */
            const float an = (float)k * (6.2831853f / 64.0f), ca = cosf(an), sa = sinf(an);
            const float a[3] = { 5.0f + 3.0f * ca, 2.0f + 3.0f * sa, FF_BODY_R }, b[3] = { 5.0f, 2.0f, FF_BODY_R };
            ff_hit_t h;
            CHECK(ff_trace(&w, a, b, FF_BODY_R, &h));
            const float stop = 3.0f * (1.0f - h.fraction);
            CHECK(stop >= 0.8f - 1e-3f);
            if (stop - 0.8f > worst) worst = stop - 0.8f;
        }
        printf("round rock: stopped at most %.3f wu outside its outline (the grown box: 0.331 on the diagonal)\n", (double)worst);
        CHECK(worst <= 0.8f * 0.0824f + 1e-3f);   /* 1 / cos(22.5 degrees) - 1 of the grown radius */
        /* a kind with no measured octagon: its box with the corners cut, so the diagonal stops at (hx + hy) sin 45 + r, not the grown corner */
        w.kind[1] = (ff_kind_t){ 1, 0, 1, 100, 0.6f, 0.6f, 0.9f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0, { 0 } };
        w.prop[0].yaw = 0.0f;
        const float a[3] = { 8.0f, 5.0f, FF_BODY_R }, b[3] = { 5.0f, 2.0f, FF_BODY_R };
        ff_hit_t h;
        CHECK(ff_trace(&w, a, b, FF_BODY_R, &h));
        CHECK(fabsf(3.0f * 1.41421356f * (1.0f - h.fraction) - (1.2f * FF_SIN45 + FF_BODY_R)) < 2e-3f);
    }
    printf(failures ? "firefight_props_live_test: %d FAILED\n" : "firefight_props_live_test: ok\n", failures);
    return failures != 0;
}
