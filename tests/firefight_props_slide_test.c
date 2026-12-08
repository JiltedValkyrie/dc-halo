/* FIREFIGHT / OUTPOST props: a body slides along a prop and never sticks (her report 2026-10-27: "stuck on props", flat arenas; Halo: DCE DEPARTURE world, OpenCE slide rule).
 * The flat arenas' player and actors move with collision.c coll_slide_height against firefight.h ff_trace (the props' grown octagons). The slide leaves a body exactly ON the face it
 * hit; the old ff_oct_sweep then took a start a hair inside the shape for a hit at fraction 0 with the normal of whatever slab lay behind the body, so every bump of the slide clipped
 * the move against a wrong face and the body stood still with a free way along the prop. OpenCE (physics/collisions.c collision_move_point :1273, clip_velocity_to_plane :1227) only
 * stops a move INTO the face the point lies on and keeps the rest of the move along it. Here: real b30 prop kinds placed by ff_props_place (40 seeds), bodies walk straight lines
 * for 150 ticks; a tick that moves (almost) nothing while the wish projected on the touched face is free counts as a stick, and no body may stick 3 ticks in a row.
 * gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Dmemalign\(a,n\)=malloc\(n\) -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_props_slide_test.c src/collision.c -lm */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "collision.h"
#include "firefight.h"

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

static ff_world_t g_world;
static int hook(const float a[3], const float b[3], float radius, coll_trace_t *t) {   /* level.c firefight_extra_trace: a body meets the octagons */
    ff_hit_t h;
    t->fraction = 1.0f;
    const int found = ff_trace(&g_world, a, b, radius, &h);
    if (found) { t->fraction = h.fraction; memcpy(t->normal, h.normal, sizeof(t->normal)); t->push[0] = t->push[1] = 0.0f; t->material = COLL_MATERIAL_NONE; }
    return found;
}
static unsigned rs = 12345u;
static float rnd(void) { rs = rs * 1103515245u + 12345u; return (float)((rs >> 8) & 0xffffu) / 65535.0f; }

int main(void) {
    coll_set_analytic(1);
    coll_set_extra(hook);
    unsigned ticks = 0, sticks = 0, worst = 0, walks = 0;
    for (uint32_t seed = 1; seed <= 40; seed++) {
        memset(&g_world, 0, sizeof(g_world));
        g_world.seed = seed * 2654435761u + 0x1f123bb5u;
        g_world.arena = &ff_arenas[0];
        for (unsigned i = 0; i < sizeof(b30) / sizeof(b30[0]); i++) {
            ff_kind_t *d = &g_world.kind[i + 1];
            d->valid = 1; d->heavy = (uint8_t)b30[i].heavy; d->weight = (uint8_t)b30[i].weight; d->tris = (uint16_t)b30[i].drawn;
            d->hx = b30[i].hx; d->hy = b30[i].hy; d->h = b30[i].h; d->oct_ok = 1; memcpy(d->oct, b30[i].oct, sizeof(d->oct));
        }
        ff_props_place(&g_world);
        ff_props_update(&g_world, 0.0f, 0.0f);
        for (int walk = 0; walk < 60; walk++) {
            float pos[3] = { (rnd() - 0.5f) * 24.0f, (rnd() - 0.5f) * 24.0f, COLL_RADIUS };
            const float ang = rnd() * 6.2831853f, d[3] = { cosf(ang) * 0.06f, sinf(ang) * 0.06f, 0.0f };   /* the run step at 30 Hz */
            int inside = 0;
            for (unsigned i = 0; i < g_world.count; i++) inside |= ff_prop_holds(&g_world, &g_world.prop[i], pos, COLL_RADIUS);
            if (inside) continue;
            walks++;
            unsigned run = 0;
            for (int f = 0; f < 150; f++, ticks++) {
                const float b[2] = { pos[0], pos[1] };
                coll_slide_height(pos, d, COLL_HEAD);
                const float moved = sqrtf((pos[0] - b[0]) * (pos[0] - b[0]) + (pos[1] - b[1]) * (pos[1] - b[1]));
                if (moved >= 0.003f) { run = 0; continue; }
                const float e[3] = { pos[0] + d[0], pos[1] + d[1], pos[2] };
                coll_trace_t h;
                coll_trace_body_height(pos, e, COLL_HEAD, &h);
                const float nl = sqrtf(h.normal[0] * h.normal[0] + h.normal[1] * h.normal[1]);
                if (h.fraction >= 1.0f || nl < 1e-6f) { run = 0; continue; }
                const float nx = h.normal[0] / nl, ny = h.normal[1] / nl, dn = d[0] * nx + d[1] * ny, tg[3] = { d[0] - nx * dn, d[1] - ny * dn, 0.0f };
                if (sqrtf(tg[0] * tg[0] + tg[1] * tg[1]) < 0.02f) { run = 0; continue; }   /* (nearly) head on: stopping is right */
                const float e2[3] = { pos[0] + tg[0], pos[1] + tg[1], pos[2] };
                coll_trace_t h2;
                coll_trace_body_height(pos, e2, COLL_HEAD, &h2);
                if (h2.fraction <= 0.5f) { run = 0; continue; }   /* a crease: no free way along */
                sticks++;
                if (++run > worst) worst = run;
            }
        }
    }
    const int ok = worst < 3 && walks > 1000;
    printf("%u walks, %u ticks, %u stuck ticks with a free way along the prop, longest run %u%s\n", walks, ticks, sticks, worst, ok ? " ok" : " FAIL");
    return ok ? 0 : 1;
}
