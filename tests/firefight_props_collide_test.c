/* P70 (FIREFIGHT props, Halo: DCE DEPARTURE): the player's body cannot walk through a prop. Every collision tag of a host's objcoll.pak (the CE tags of the props firefight_load_prop_models
 * uses, level.c) is placed at the origin at three yaws; a body (two spheres, collision.c coll_slide_height: the mover FIREFIGHT's player and actors use with no BSP) walks at it from 16
 * directions with the pak as the only world (coll_set_extra(objcoll_trace)). For each direction a ray down the same line (radius 0, the same height) finds the surface of the tag; the body must stop
 * in front of that surface, never beyond it. A line that meets nothing (the gap between the halves of a barricade) is skipped.
 * gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Dmemalign\(a,n\)=malloc\(n\) -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_props_collide_test.c src/objcoll.c src/bipmove.c src/collision.c -lm
 * run: firefight_props_collide_test <objcoll.pak> [...] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "collision.h"
#include "objcoll.h"
#include "firefight.h"

static int failures, walks, skipped, solid_entries;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* FIREFIGHT's hook (level.c firefight_extra_trace) over one prop: a body meets the box, a ray the CE tag */
static ff_world_t g_world;
static int hook(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    ff_hit_t h;
    t->fraction = 1.0f;
    int found = ff_trace(&g_world, a, b, radius, &h);
    if (found) { t->fraction = h.fraction; memcpy(t->normal, h.normal, sizeof(t->normal)); t->push[0] = t->push[1] = 0.0f; t->material = COLL_MATERIAL_NONE; }
    coll_trace_t o;
    if (radius < FF_PROP_RAY_R && objcoll_trace(a, b, radius, &o) && (!found || o.fraction < t->fraction)) { *t = o; found = 1; }
    return found;
}

static void rot(float yaw, float r[9]) {   /* the placements' row major model -> world yaw rotation */
    const float c = cosf(yaw), s = sinf(yaw);
    r[0] = c; r[1] = -s; r[2] = 0; r[3] = s; r[4] = c; r[5] = 0; r[6] = 0; r[7] = 0; r[8] = 1;
}

static void one_pak(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { printf("SKIP %s\n", path); return; }
    uint8_t head[16];
    if (fread(head, 1, 16, f) != 16) { fclose(f); return; }
    uint32_t count;
    memcpy(&count, head + 8, 4);
    uint32_t tags[64];
    float sizes[64][3], bounds[64][6];
    for (uint32_t i = 0; i < count && i < 64; i++) {
        uint8_t row[36];
        if (fread(row, 1, 36, f) != 36) break;
        float v[6];
        memcpy(&tags[i], row, 4);
        memcpy(v, row + 12, 24);
        for (int k = 0; k < 3; k++) sizes[i][k] = v[3 + k] - v[k];
        memcpy(bounds[i], v, sizeof(v));
    }
    fclose(f);
    CHECK(objcoll_load(path) == 0, "load %s", path);
    coll_set_analytic(1);
    coll_set_extra(hook);
    for (uint32_t e = 0; e < count && e < 64; e++) {
        const int entry = objcoll_find_model(tags[e]);
        if (entry < 0) continue;
        if (sizes[e][0] > 3.2f || sizes[e][1] > 3.2f || sizes[e][2] > 4.0f || sizes[e][0] < 0.25f || sizes[e][1] < 0.25f) continue;   /* trees, the pelican wreck, a door or a holo sheet: not props */
        solid_entries++;
        for (int yawk = 0; yawk < 3; yawk++) {
            objcoll_clear();
            const float yaw = (float)yawk * 0.9f + 0.3f;
            const float cx = (bounds[e][0] + bounds[e][3]) * 0.5f, cy = (bounds[e][1] + bounds[e][4]) * 0.5f;   /* the box centre relative to the model origin */
            const float pos[3] = { -(cx * cosf(yaw) - cy * sinf(yaw)), -(cx * sinf(yaw) + cy * cosf(yaw)), -bounds[e][2] };   /* the box centre on (0, 0), the model's lowest point on the floor (level.c firefight_prop_transform) */
            float r[9];
            rot(yaw, r);
            memset(&g_world, 0, sizeof(g_world));
            g_world.arena = &ff_arenas[0];
            g_world.kind[1] = (ff_kind_t){ 1, 0, 1, 100, sizes[e][0] * 0.5f, sizes[e][1] * 0.5f, sizes[e][2], cx, cy, bounds[e][2], 0.0f, 0, 0, 0, 0, { 0 } };
            g_world.prop[0] = (ff_prop_t){ 1, 1, -1, 0.0f, 0.0f, yaw, 0.0f, 0.0f, sizes[e][2], 0.0f };
            g_world.count = 1; g_world.live_count = 1;
            CHECK(objcoll_add(entry, pos, r, 1.0f, 0) == 0, "add");
            CHECK(objcoll_build() == 0, "build");
            for (int dir = 0; dir < 16; dir++) {
                const float ang = (float)dir * (6.2831853f / 16.0f), dx = cosf(ang), dy = sinf(ang);
                float start[3] = { -dx * 5.0f, -dy * 5.0f, 0.2f };
                float centre[3] = { 0.0f, 0.0f, 0.2f };
                coll_trace_t ray;
                if (!objcoll_trace(start, centre, 0.0f, &ray)) { skipped++; continue; }   /* the line passes through a gap or over the tag */
                const float surface = 5.0f * ray.fraction;                                    /* distance from the start to the tag's surface */
                float body[3] = { start[0], start[1], 0.2f };
                const objcoll_instance_t *inst = objcoll_instance(0);
                float through = -1e9f;   /* the farthest the body got along the line while it was still on it */
                for (int step = 0; step < 130; step++) {
                    const float delta[3] = { dx * 0.08f, dy * 0.08f, 0.0f };
                    coll_slide_height(body, delta, COLL_HEAD);
                    const float went = (body[0] - start[0]) * dx + (body[1] - start[1]) * dy, lateral = (body[0] - start[0]) * -dy + (body[1] - start[1]) * dx;
                    if (fabsf(lateral) < 0.05f && went > through) through = went;   /* a body that slid off the line to go round is not walking through */
                    if (getenv("TRACE_ONE") && (int)e == atoi(getenv("TRACE_ONE")) && yawk == atoi(getenv("TRACE_Y")) && dir == atoi(getenv("TRACE_D")) && went > surface - 0.6f && went < surface + 1.5f)
                        printf("step %d went %.3f lateral %.3f body %.3f %.3f\n", step, (double)went, (double)lateral, (double)body[0], (double)body[1]);
                }
                walks++;
                (void)inst;
                if (getenv("PRINT_DEPTH")) printf("entry %u yaw %d dir %d surface %.3f through %.3f\n", (unsigned)e, yawk, dir, (double)surface, (double)through);
                CHECK(through <= surface + 0.02f, "entry %u (%.2f x %.2f x %.2f) yaw %d dir %d: the body went %.3f wu along a line whose first surface is at %.3f", (unsigned)e,
                      (double)sizes[e][0], (double)sizes[e][1], (double)sizes[e][2], yawk, dir, (double)through, (double)surface);
            }
        }
    }
    objcoll_free();
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) one_pak(argv[i]);
    printf("firefight_props_collide_test: %d walks into %d tags, %d lines through gaps skipped, %d failures%s\n", walks, solid_entries, skipped, failures, failures ? " FAILED" : " ok");
    return failures != 0;
}
