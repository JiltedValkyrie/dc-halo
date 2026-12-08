/* Host test of FIREFIGHT's cover posts (69, her second playtest item 20; src/firefight.h ff_cover_place): 8 short walls of one low, cheap kind each, round the arena between 0.45 and
 * 0.75 of the radius, every prop on a legal spot (the cells' rule) with no overlap, only cover kinds, deterministic in the seed, on the plane and on a BSP arena's floor; a body behind a
 * post's middle prop is hidden from the arena's centre by it.
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_cover_test.c -lm */
#include <stdio.h>
#include <string.h>
#include "firefight_arena_set.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* d40's kinds as 70's loader sets them (P70 sizes): barricades small / visor / large / gap and the oxy tank are cover, the field generator is heavy, a computer bank too tall here */
static void kinds(ff_world_t *w) {
    w->kind[1] = (ff_kind_t){ 1, 0, 30, 216, 0.30f, 0.28f, 0.88f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1, 0, 0, { 0 } };
    w->kind[2] = (ff_kind_t){ 1, 0, 14, 252, 0.30f, 0.28f, 0.87f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1, 0, 0, { 0 } };
    w->kind[3] = (ff_kind_t){ 1, 0, 22, 356, 0.62f, 0.20f, 0.87f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1, 0, 0, { 0 } };
    w->kind[4] = (ff_kind_t){ 1, 0, 14, 335, 0.51f, 0.51f, 1.83f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0, { 0 } };
    w->kind[5] = (ff_kind_t){ 1, 0, 10, 124, 0.25f, 0.24f, 0.95f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1, 0, 0, { 0 } };
    w->kind[6] = (ff_kind_t){ 1, 1, 4, 1004, 0.40f, 0.16f, 0.83f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0, { 0 } };
}

static float cover_ground(float x, float y, float *nz);
static const ff_bsp_arena_t *cur;

static float d2(float ax, float ay, float bx, float by) { return (ax - bx) * (ax - bx) + (ay - by) * (ay - by); }

static void check_world(const ff_world_t *w, unsigned *posts_total) {
    const float R = ff_radius(w), ox = ff_origin_x(w), oy = ff_origin_y(w);
    CHECK(w->cover_count <= w->count && w->count <= FF_PROPS_ALL);
    *posts_total += w->cover_count;
    for (unsigned i = 0; i < w->count; i++) {
        ff_prop_t p = w->prop[i];
        CHECK(ff_prop_spot_ok(w, &p));
        for (unsigned j = i + 1; j < w->count; j++) {   /* b2: no two footprints overlap (a post's props may touch), and a scatter prop keeps a body's gap (FF_PROP_GAP) to everything */
            const float g = ff_prop_gap(w, &p, &w->prop[j]);
            CHECK(g >= -1e-3f);
            if (j >= w->cover_count) CHECK(g >= FF_PROP_GAP - 1e-3f);
        }
        if (i < w->cover_count) {
            CHECK(w->kind[p.kind].cover && !w->kind[p.kind].heavy);
            const float r = sqrtf(d2(p.x, p.y, ox, oy));
            CHECK(r >= FF_COVER_R0 * R - 2.5f && r <= FF_COVER_R1 * R + FF_COVER_BEND + 2.5f);   /* round its post (a post is at most ~4 wu long) */
        }
    }
}

int main(void) {
    ffas_init();
    unsigned total = 0, worlds = 0, hidden = 0, middles = 0, min_posts = 1000;
    for (uint32_t seed = 1; seed <= 300; seed++) {
        for (int arena = 0; arena < FF_ARENAS; arena++) {
            ff_world_t w;
            memset(&w, 0, sizeof(w));
            w.seed = seed * 2654435761u;
            w.arena = &ff_arenas[arena];
            kinds(&w);
            ff_props_place(&w);
            check_world(&w, &total);
            worlds++;
            if (w.cover_count < min_posts) min_posts = w.cover_count;
            /* determinism */
            ff_world_t v;
            memset(&v, 0, sizeof(v));
            v.seed = w.seed; v.arena = w.arena;
            kinds(&v);
            ff_props_place(&v);
            CHECK(v.count == w.count && v.cover_count == w.cover_count && !memcmp(v.prop, w.prop, w.count * sizeof(ff_prop_t)));
            /* hidden: a body 0.6 wu behind a 3-prop post's middle prop (away from the centre) is hidden from the centre by that prop's box */
            for (unsigned i = 1; i + 1 < w.cover_count; i++) {
                const ff_prop_t *m = &w.prop[i], *a = &w.prop[i - 1], *b = &w.prop[i + 1];
                if (a->kind != m->kind || b->kind != m->kind) continue;   /* the middle of three of one post */
                const float len = sqrtf(m->x * m->x + m->y * m->y);
                if (len < 1.0f) continue;
                const float body[3] = { m->x + m->x / len * 0.6f, m->y + m->y / len * 0.6f, 0.5f }, eye[3] = { 0.0f, 0.0f, 0.5f };
                ff_hit_t h;
                middles++;
                ff_prop_t live = *m;
                live.live = 1;
                if (ff_prop_trace(&live, &w.kind[m->kind], eye, body, 0.05f, &h)) hidden++;
            }
        }
    }
    /* a BSP arena: the posts round its centre, on the floor test (the same ledge and hole as firefight_arena_test.c) */
    for (unsigned i = 0; i < ffas_n; i++) {
        ff_world_t w;
        memset(&w, 0, sizeof(w));
        w.seed = 77u;
        w.bsp = ffas_list[i];
        w.arena = &ff_arenas[w.bsp->arena];
        w.ground = cover_ground;
        cur = w.bsp;
        kinds(&w);
        ff_props_place(&w);
        unsigned dummy = 0;
        check_world(&w, &dummy);
        CHECK(w.cover_count >= (w.bsp->barrier ? 8u : 0u));   /* OUTPOST M2: a rooms piece keeps its posts in its play area (ff_bsp_near_spot): fewer, or none */
        for (unsigned k = 0; !w.bsp->barrier && k < w.count; k++) CHECK(ff_bsp_near_spot(w.bsp, w.prop[k].x, w.prop[k].y, FF_ROOM_PROP_WU));
        for (unsigned k = 0; k < w.cover_count; k++) CHECK(!(w.prop[k].x - w.prop[k].hx <= w.bsp->centre[0] + 6.0f && w.prop[k].x + w.prop[k].hx > w.bsp->centre[0] + 6.0f));
    }
    CHECK(min_posts >= 6);                     /* b2: at least 6 cover props in every arena of every seed (the posts' share of FF_PROP_TRIS: these 216-356 triangle kinds fit 7 to 12) */
    CHECK(middles > 100 && hidden == middles);  /* every middle prop hides the body behind it from the centre */
    if (failures) return 1;
    printf("firefight_cover_test: ok, %u worlds, %.1f cover props per arena (fewest %u), %u of %u middles hide the body\n", worlds, (double)total / (double)worlds, min_posts, hidden, middles);
    return 0;
}

static float cover_ground(float x, float y, float *nz) {
    (void)y;   /* the arena under test (main sets cur: OUTPOST M2's pieces lie 40 wu or less from another level's, b30a plateau and b30b) */
    *nz = 1.0f;
    return cur ? cur->centre[2] + (x > cur->centre[0] + 6.0f ? 2.0f : 0.0f) : 0.0f;
}
