/* Host test of src/firefight.h (FIREFIGHT piece A): the streamed props, the analytic sweep, the barrier. gcc -std=c11 -Wall -Wextra -Werror -I src tests/firefight_test.c -lm */
#include <stdio.h>
#include <string.h>
#include "firefight.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 1e-3f)

/* A world with the kinds of a host: the d40 barricades, the oxy tank and the field generator (sizes of the collision tags, triangles of models.json), every prop of the arena placed. */
static ff_world_t world_arena(uint32_t seed, int arena) {
    ff_world_t w;
    memset(&w, 0, sizeof(w));
    w.seed = seed;
    w.arena = &ff_arenas[arena];
    w.kind[1] = (ff_kind_t){ 1, 0, 30, 216, 0.30f, 0.28f, 0.88f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0 };
    w.kind[2] = (ff_kind_t){ 1, 0, 14, 252, 0.30f, 0.28f, 0.87f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0 };
    w.kind[3] = (ff_kind_t){ 1, 0, 22, 356, 0.62f, 0.63f, 0.87f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0 };
    w.kind[4] = (ff_kind_t){ 1, 0, 14, 335, 0.51f, 0.51f, 0.83f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0 };
    w.kind[5] = (ff_kind_t){ 1, 0, 10, 124, 0.25f, 0.24f, 0.95f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0 };
    w.kind[6] = (ff_kind_t){ 1, 1, 4, 1004, 0.40f, 0.16f, 0.83f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0 };
    ff_props_place(&w);
    return w;
}
static ff_world_t world(uint32_t seed, float x, float y) {
    ff_world_t w = world_arena(seed, FF_ARENA_PURGATORY);
    ff_props_update(&w, x, y);
    return w;
}

int main(void) {
    /* the same seed always makes the same arena; another seed does not; no kinds, no props */
    {
        ff_world_t a = world(1234u, 0, 0), b = world(1234u, 0, 0), c = world(99u, 0, 0);
        CHECK(a.count == b.count && a.count > 0);
        CHECK(!memcmp(a.prop, b.prop, sizeof(ff_prop_t) * a.count));
        CHECK(!(a.count == c.count && !memcmp(a.prop, c.prop, sizeof(ff_prop_t) * a.count)));
        ff_world_t none;
        memset(&none, 0, sizeof(none));
        none.seed = 1234u;
        ff_props_place(&none);
        CHECK(none.count == 0 && ff_props_update(&none, 0, 0) == 0);   /* a host with no kind has no props, and nothing draws as a primitive */
    }
    /* the placed set over many seeds and both arenas: valid kinds, inside the barrier with the whole footprint, off the start and the ring, no two overlapping, at most FF_HEAVY_MAX heavy ones */
    for (int arena = 0; arena < FF_ARENAS; arena++) {
        unsigned total = 0, runs = 0, most = 0;
        for (uint32_t seed = 1; seed < 300; seed++) {
            ff_world_t w = world_arena(seed, arena);
            const ff_arena_t *ar = &ff_arenas[arena];
            CHECK(w.count <= FF_PROPS_ALL);
            unsigned heavy = 0;
            total += w.count; runs++;
            if (w.count > most) most = w.count;
            for (unsigned i = 0; i < w.count; i++) {
                const ff_prop_t *p = &w.prop[i];
                CHECK(p->kind > 0 && p->kind < FF_KINDS_MAX && w.kind[p->kind].valid && p->inst == -1 && !p->live);
                heavy += w.kind[p->kind].heavy != 0;
                const float ra = p->hx > p->hy ? p->hx : p->hy;
                CHECK(p->x * p->x + p->y * p->y >= FF_CLEAR_R * FF_CLEAR_R);
                CHECK(sqrtf(p->x * p->x + p->y * p->y) + ra <= ar->radius - 1.0f + 1e-3f);
                for (unsigned r = 0; r < FF_RING_ITEMS; r++) {
                    float rp[2];
                    ff_ring_pos(r, ar->ring_r, rp);
                    CHECK((p->x - rp[0]) * (p->x - rp[0]) + (p->y - rp[1]) * (p->y - rp[1]) >= FF_RING_CLEAR * FF_RING_CLEAR);
                }
                for (unsigned j = 0; j < i; j++) {
                    const ff_prop_t *q = &w.prop[j];
                    const float rb = q->hx > q->hy ? q->hx : q->hy, d2 = (p->x - q->x) * (p->x - q->x) + (p->y - q->y) * (p->y - q->y);
                    CHECK(d2 >= (ra + rb) * (ra + rb) - 1e-3f);
                }
            }
            CHECK(heavy <= FF_HEAVY_MAX);
        }
        printf("%s: %.1f props placed on average, most %u\n", ff_arenas[arena].name, (double)total / runs, most);
        CHECK(total / runs >= 8);
    }
    /* every kind of the host is picked somewhere, and the weights order them */
    {
        unsigned seen[FF_KINDS_MAX] = { 0 };
        for (uint32_t seed = 1; seed < 100; seed++) { ff_world_t w = world_arena(seed, 0); for (unsigned i = 0; i < w.count; i++) seen[w.prop[i].kind]++; }
        for (unsigned k = 1; k <= 6; k++) CHECK(seen[k] > 0);
        CHECK(seen[7] == 0 && seen[0] == 0);
        CHECK(seen[1] > seen[5]);
    }
    /* the footprint turns with the yaw: the axis aligned bound of the kind's box at that angle */
    {
        ff_world_t w = world_arena(77u, 0);
        for (unsigned i = 0; i < w.count; i++) {
            const ff_prop_t *p = &w.prop[i];
            const ff_kind_t *kd = &w.kind[p->kind];
            const float c = fabsf(cosf(p->yaw)), sn = fabsf(sinf(p->yaw));
            CHECK(fabsf(p->hx - (c * kd->hx + sn * kd->hy)) < 2e-3f);
            CHECK(fabsf(p->hy - (sn * kd->hx + c * kd->hy)) < 2e-3f && NEAR(p->h, kd->h));
        }
    }
    /* a wreck (box_only): a ray meets its box too; a tagged prop leaves the ray to the CE collision tag (objcoll); a body meets the box of either */
    {
        ff_world_t w;
        memset(&w, 0, sizeof(w));
        w.arena = &ff_arenas[0];
        w.kind[1] = (ff_kind_t){ 1, 0, 1, 100, 0.5f, 0.5f, 0.8f, 0, 0, 0, 0.0f, 0, 0, 0 };   /* tagged */
        w.kind[2] = (ff_kind_t){ 1, 0, 1, 100, 0.5f, 0.5f, 0.8f, 0, 0, 0, 1.5707963f, 1, 0, 0 };   /* a wreck on its side */
        w.prop[0] = (ff_prop_t){ 1, 1, -1, 6.0f, 0.0f, 0.0f, 0.5f, 0.5f, 0.8f };
        w.prop[1] = (ff_prop_t){ 2, 1, -1, 0.0f, 6.0f, 0.0f, 0.5f, 0.5f, 0.8f };
        w.count = 2; w.live_count = 2;
        ff_hit_t h;
        const float ra[3] = { 3.0f, 0.0f, 0.4f }, rb[3] = { 9.0f, 0.0f, 0.4f }, wa[3] = { 0.0f, 3.0f, 0.4f }, wb[3] = { 0.0f, 9.0f, 0.4f };
        CHECK(!ff_trace(&w, ra, rb, 0.0f, &h));                       /* the tagged prop: a ray is the objcoll tag's business */
        CHECK(ff_trace(&w, ra, rb, 0.2f, &h) && NEAR(ra[0] + (rb[0] - ra[0]) * h.fraction, 6.0f - 0.5f - 0.2f));   /* a body stops at its box */
        CHECK(ff_trace(&w, wa, wb, 0.0f, &h) && NEAR(wa[1] + (wb[1] - wa[1]) * h.fraction, 6.0f - 0.5f));   /* the wreck: the ray hits the box */
    }
    /* a body inside a prop is never trapped (her 2nd playtest: stuck in a prop): its two spheres agree on the way out, it can walk out, it is stopped only going deeper, and ff_unstick walks it out in a few ticks */
    {
        static const float shapes[4][3] = { { 0.30f, 0.28f, 0.88f }, { 0.62f, 0.63f, 0.87f }, { 1.30f, 0.30f, 0.60f }, { 0.50f, 1.20f, 0.90f } };
        unsigned bodies = 0, walked_out = 0, unstuck = 0, ticks_worst = 0;
        for (int s = 0; s < 4; s++)
            for (int yk = 0; yk < 3; yk++) {
                ff_world_t w;
                memset(&w, 0, sizeof(w));
                w.arena = &ff_arenas[0];
                w.kind[1] = (ff_kind_t){ 1, 0, 1, 100, shapes[s][0], shapes[s][1], shapes[s][2], 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0 };
                const float yaw = 0.4f + 1.1f * (float)yk;
                w.prop[0] = (ff_prop_t){ 1, 1, -1, 5.0f, 2.0f, yaw, shapes[s][0], shapes[s][1], shapes[s][2] };
                w.count = 1; w.live_count = 1;
                const shz_sincos_t sc = shz_sincosf(yaw);
                for (int i = -4; i <= 4; i++)
                    for (int j = -4; j <= 4; j++) {
                        const float lx = (float)i * (shapes[s][0] + 0.2f) * 0.22f, ly = (float)j * (shapes[s][1] + 0.2f) * 0.22f;   /* inside the grown box */
                        const float sx = 5.0f + sc.cos * lx - sc.sin * ly, sy = 2.0f + sc.sin * lx + sc.cos * ly;
                        bodies++;
                        /* (1) walking radially out with the two spheres (feet 0.2, head 0.5), the sweep alone */
                        float pos[3] = { sx, sy, 0.2f };
                        float dx = sc.cos * lx - sc.sin * ly, dy = sc.sin * lx + sc.cos * ly;
                        float dl = sqrtf(dx * dx + dy * dy);
                        if (dl < 1e-4f) { dx = 1.0f; dy = 0.0f; dl = 1.0f; }
                        dx /= dl; dy /= dl;
                        int out = 0;
                        for (int tick = 0; tick < 90 && !out; tick++) {
                            float rem[2] = { dx * 0.07f, dy * 0.07f };
                            for (int it = 0; it < 3; it++) {
                                float b0[3] = { pos[0] + rem[0], pos[1] + rem[1], 0.2f }, b1[3] = { b0[0], b0[1], 0.5f }, a1[3] = { pos[0], pos[1], 0.5f };
                                ff_hit_t h0, h1;
                                const int f0 = ff_trace(&w, pos, b0, 0.2f, &h0), f1 = ff_trace(&w, a1, b1, 0.2f, &h1);
                                if (!f0 && !f1) { pos[0] = b0[0]; pos[1] = b0[1]; break; }
                                const ff_hit_t *h = (f0 && (!f1 || h0.fraction <= h1.fraction)) ? &h0 : &h1;
                                pos[0] += rem[0] * h->fraction; pos[1] += rem[1] * h->fraction;
                                const float dot = rem[0] * h->normal[0] + rem[1] * h->normal[1], left = 1.0f - h->fraction;
                                rem[0] = (rem[0] - h->normal[0] * dot) * left; rem[1] = (rem[1] - h->normal[1] * dot) * left;
                            }
                            float tmp[2];
                            const float c[3] = { pos[0], pos[1], 0.2f };
                            out = !ff_unstick(&w, c, 0.2f, 1.0f, tmp);
                        }
                        walked_out += (unsigned)out;
                        /* (2) standing still: ff_unstick alone, a tick at a time (0.12 wu), gets it out */
                        float p2[3] = { sx, sy, 0.2f };
                        int t2 = 0;
                        float mv[2];
                        while (t2 < 60 && ff_unstick(&w, p2, 0.2f, 0.12f, mv)) { p2[0] += mv[0]; p2[1] += mv[1]; t2++; }
                        unstuck += t2 < 60;
                        if ((unsigned)t2 > ticks_worst) ticks_worst = (unsigned)t2;
                    }
            }
        printf("unstick: %u bodies inside a prop, %u walked out, %u unstuck by ff_unstick, at most %u ticks\n", bodies, walked_out, unstuck, ticks_worst);
        CHECK(walked_out == bodies && unstuck == bodies && ticks_worst <= 12);
        /* a body above the top, or outside, is not touched */
        ff_world_t w;
        memset(&w, 0, sizeof(w));
        w.arena = &ff_arenas[0];
        w.kind[1] = (ff_kind_t){ 1, 0, 1, 100, 0.6f, 0.6f, 0.8f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0 };
        w.prop[0] = (ff_prop_t){ 1, 1, -1, 5.0f, 2.0f, 0.0f, 0.6f, 0.6f, 0.8f };
        w.count = 1; w.live_count = 1;
        float mv[2];
        const float above[3] = { 5.0f, 2.0f, 1.0f }, beside[3] = { 6.2f, 2.0f, 0.2f };
        CHECK(!ff_unstick(&w, above, 0.2f, 0.12f, mv) && !ff_unstick(&w, beside, 0.2f, 0.12f, mv));
        w.prop[0].live = 0;
        const float inside[3] = { 5.0f, 2.0f, 0.2f };
        CHECK(!ff_unstick(&w, inside, 0.2f, 0.12f, mv));   /* a prop that is not live is not there */
    }
    /* cover kinds: low and cheap and standing, never heavy or a vehicle */
    {
        CHECK(ff_kind_is_cover(216, 0, 0, 0.88f) && ff_kind_is_cover(356, 0, 0, 0.87f) && ff_kind_is_cover(31, 0, 0, 0.73f));   /* barricades, a boulder */
        CHECK(!ff_kind_is_cover(1004, 1, 0, 0.83f) && !ff_kind_is_cover(764, 0, 1, 0.9f) && !ff_kind_is_cover(604, 0, 0, 0.8f));   /* the field generator, a wreck, a 604 triangle boulder */
        CHECK(!ff_kind_is_cover(100, 0, 0, 0.3f) && !ff_kind_is_cover(100, 0, 0, 1.8f));   /* too low, too tall */
    }
    /* the live set: nearest first inside the triangle budget, the close ones always, hysteresis on the edge */
    {
        ff_world_t w = world_arena(4242u, 0);
        CHECK(w.live_count == 0);
        CHECK(ff_props_update(&w, 6.0f, 2.0f) == 1 && w.live_count > 0 && w.live_count <= FF_PROPS_MAX);
        CHECK(w.live_tris <= FF_LIVE_TRIS + 1004u + 4u * 356u);   /* the budget, plus whatever stands within the protected radius */
        for (unsigned i = 0; i < w.count; i++) {
            const float d2 = (w.prop[i].x - 6.0f) * (w.prop[i].x - 6.0f) + (w.prop[i].y - 2.0f) * (w.prop[i].y - 2.0f);
            if (d2 <= FF_LIVE_PROTECT * FF_LIVE_PROTECT) CHECK(w.prop[i].live);   /* solid ground near the player, whatever the budget */
        }
        CHECK(ff_props_update(&w, 6.2f, 2.0f) == 0);   /* a third of a cell has not passed: no new choice */
        /* walking a straight line over the whole arena: a prop comes on once and goes off once, never flickers; the running sum stays near the budget */
        unsigned flips[FF_PROPS_ALL] = { 0 }, most_tris = 0;
        uint8_t was[FF_PROPS_ALL] = { 0 };
        for (int step = 0; step <= 360; step++) {
            ff_props_update(&w, -17.0f + 0.1f * (float)step, 3.0f);
            for (unsigned i = 0; i < w.count; i++) { if (w.prop[i].live != was[i]) flips[i]++; was[i] = w.prop[i].live; }
            if (w.live_tris > most_tris) most_tris = w.live_tris;
        }
        unsigned worst = 0;
        for (unsigned i = 0; i < w.count; i++) if (flips[i] > worst) worst = flips[i];
        printf("walk across: a prop changes state %u times at most; live triangles at most %u of %d\n", worst, most_tris, FF_LIVE_TRIS);
        CHECK(worst <= 2);
        CHECK(most_tris <= (unsigned)((float)FF_LIVE_TRIS * FF_LIVE_KEEP) + 1004u + 4u * 356u);
        /* standing and stepping back and forth across the edge: after the first choices nothing changes */
        w = world_arena(4242u, 0);
        ff_props_update(&w, 1.0f, 8.0f);
        unsigned changes = 0;
        for (int n = 0; n < 40; n++) changes += (unsigned)ff_props_update(&w, 1.0f + (float)(n & 1) * 1.1f, 8.0f);
        CHECK(changes <= 4);
    }
    /* the floor: a body falling stops with its centre at the radius; one resting there does not fall; one rising is free */
    {
        ff_world_t w = world(7u, 0, 0);
        ff_hit_t h;
        const float a[3] = { 0, 0, 1.0f }, b[3] = { 0, 0, 0.0f };
        CHECK(ff_trace(&w, a, b, 0.2f, &h) && NEAR(h.fraction, 0.8f / 1.0f) && h.normal[2] == 1.0f);
        const float r0[3] = { 0, 0, 0.2f }, r1[3] = { 0, 0, 0.15f };
        CHECK(ff_trace(&w, r0, r1, 0.2f, &h) && h.fraction == 0.0f);
        const float u1[3] = { 0, 0, 0.5f };
        CHECK(!ff_trace(&w, r0, u1, 0.2f, &h));
        const float low[3] = { 0, 0, 0.1f }, climbing[3] = { 0, 0, 0.12f };
        CHECK(!ff_trace(&w, low, climbing, 0.2f, &h));   /* under the floor and moving up: free to come out */
    }
    /* the barrier: walking out stops at FF_RADIUS - radius with the normal back into the arena; walking in from outside is free */
    {
        ff_world_t w = world(7u, 0, 0);
        ff_hit_t h;
        const float a[3] = { FF_RADIUS - 1.0f, 0, 0.2f }, b[3] = { FF_RADIUS + 1.0f, 0, 0.2f };
        CHECK(ff_trace(&w, a, b, 0.2f, &h));
        const float stop = a[0] + (b[0] - a[0]) * h.fraction;
        CHECK(NEAR(stop, FF_RADIUS - 0.2f));
        CHECK(h.normal[0] < -0.99f && NEAR(h.normal[2], 0.0f));
        const float c[3] = { 0, -(FF_RADIUS - 1.0f), 0.2f }, d[3] = { 0, -(FF_RADIUS + 2.0f), 0.2f };
        CHECK(ff_trace(&w, c, d, 0.2f, &h) && h.normal[1] > 0.99f);
        const float out[3] = { FF_RADIUS + 1.0f, 0, 0.2f }, in[3] = { FF_RADIUS - 2.0f, 0, 0.2f };
        CHECK(!ff_trace(&w, out, in, 0.2f, &h));
        const float inside[3] = { 5.0f, 0, 0.2f }, still[3] = { 5.2f, 0, 0.2f };
        CHECK(!ff_trace(&w, inside, still, 0.2f, &h));
    }
    /* the barrier's glow: nothing far, rising, 1 at the edge and past it */
    {
        CHECK(ff_barrier_alpha(&ff_arenas[0], 0.0f) == 0.0f && ff_barrier_alpha(&ff_arenas[0], FF_RADIUS - FF_BARRIER_FADE) == 0.0f);
        float last = 0.0f;
        for (float r = FF_RADIUS - FF_BARRIER_FADE; r <= FF_RADIUS; r += 0.1f) { const float v = ff_barrier_alpha(&ff_arenas[0], r); CHECK(v >= last); last = v; }
        CHECK(ff_barrier_alpha(&ff_arenas[0], FF_RADIUS) == 1.0f && ff_barrier_alpha(&ff_arenas[0], FF_RADIUS + 5.0f) == 1.0f);
    }
    /* the wall fades in per stretch of wall by its distance from the camera (her request 2026-10-26): none at 10 wu, smooth in to full strength at 5, brighter again to the touch */
    {
        CHECK(ff_barrier_alpha_d(10.0f) == 0.0f && ff_barrier_alpha_d(12.0f) == 0.0f && ff_barrier_alpha_d(100.0f) == 0.0f);          /* nothing from 10 wu out: the segment is skipped */
        CHECK(fabsf(ff_barrier_alpha_d(7.5f) - 0.275f) < 1e-4f);                                                                      /* 7.5 wu: smoothstep 0.5 x 0.55 */
        CHECK(fabsf(ff_barrier_alpha_d(5.0f) - 0.55f) < 1e-4f);                                                                       /* 5 wu: fully faded in, 0.55 */
        CHECK(fabsf(ff_barrier_alpha_d(2.0f) - 0.82f) < 1e-4f);                                                                       /* 2 wu: 0.55 + 0.45 x 0.6 */
        CHECK(ff_barrier_alpha_d(0.0f) == 1.0f && ff_barrier_alpha_d(-1.0f) == 1.0f);                                                 /* at the touch: 1 */
        float last = 0.0f;
        for (float d = 10.0f; d >= 0.0f; d -= 0.05f) { const float v = ff_barrier_alpha_d(d); CHECK(v >= last - 1e-6f); last = v; }   /* monotone towards the wall */
        const float a[3] = { 0, 0, 0 }, b[3] = { 4, 0, 0 };
        CHECK(fabsf(ff_segment_distance(2.0f, 3.0f, a, b) - 3.0f) < 1e-5f && fabsf(ff_segment_distance(-3.0f, 4.0f, a, b) - 5.0f) < 1e-5f && fabsf(ff_segment_distance(7.0f, 4.0f, a, b) - 5.0f) < 1e-5f);   /* beside, past either end */
        int shown = 0;   /* a camera 3 wu from the wall of a 22 wu ring: the 48 segments within 10 wu, not the whole ring */
        for (int i = 0; i < 48; i++) {
            const float a0 = (float)i * (6.2831853f / 48.0f), a1 = (float)(i + 1) * (6.2831853f / 48.0f);
            const float p0[3] = { 22.0f * cosf(a0), 22.0f * sinf(a0), 0.0f }, p1[3] = { 22.0f * cosf(a1), 22.0f * sinf(a1), 0.0f };
            shown += ff_barrier_alpha_d(ff_segment_distance(19.0f, 0.0f, p0, p1)) > 0.0f;
        }
        CHECK(shown >= 8 && shown <= 16);
    }
    /* a walk: a body pushed at the barrier from many directions never gets a step that ends outside it */
    {
        ff_world_t w = world(31u, 0, 0);
        for (int dir = 0; dir < 36; dir++) {
            float pos[3] = { 0, 0, 0.2f };
            const float ca = cosf((float)dir * 0.17453f), sa = sinf((float)dir * 0.17453f);
            for (int step = 0; step < 400; step++) {
                const float to[3] = { pos[0] + ca * 0.1f, pos[1] + sa * 0.1f, pos[2] };
                ff_hit_t h;
                if (ff_trace(&w, pos, to, 0.2f, &h)) {   /* what coll_slide does with a hit: stop at the fraction */
                    pos[0] += (to[0] - pos[0]) * h.fraction; pos[1] += (to[1] - pos[1]) * h.fraction;
                } else { pos[0] = to[0]; pos[1] = to[1]; }
                ff_props_update(&w, pos[0], pos[1]);
                CHECK(pos[0] * pos[0] + pos[1] * pos[1] <= (FF_RADIUS - 0.2f + 1e-3f) * (FF_RADIUS - 0.2f + 1e-3f));
            }
        }
    }
    /* the ring: 12 inner items on ring_r, 8 ammo boxes 1.6 wu further out, no two closer than a pickup's reach and all inside the barrier, in every arena */
    for (int a = 0; a < FF_ARENAS; a++) {
        float pos[FF_RING_ITEMS][2];
        for (unsigned i = 0; i < FF_RING_ITEMS; i++) {
            ff_ring_pos(i, ff_arenas[a].ring_r, pos[i]);
            const float r = sqrtf(pos[i][0] * pos[i][0] + pos[i][1] * pos[i][1]);
            CHECK(NEAR(r, i < FF_RING_INNER ? ff_arenas[a].ring_r : ff_arenas[a].ring_r + 1.6f) && r < ff_arenas[a].radius - 2.0f);
        }
        for (unsigned i = 0; i < FF_RING_ITEMS; i++)
            for (unsigned j = i + 1; j < FF_RING_ITEMS; j++) {
                const float dx = pos[i][0] - pos[j][0], dy = pos[i][1] - pos[j][1];
                CHECK(dx * dx + dy * dy > 0.8f * 0.8f);
            }
    }
    /* the arena table: TERMINUS is smaller and darker, half gravity, mayhem; PURGATORY is the old arena */
    {
        CHECK(FF_ARENAS == 8 && ff_arenas[0].radius == FF_RADIUS && ff_arenas[0].gravity_scale == 1.0f && !ff_arenas[0].mayhem);
        CHECK(ff_arenas[1].radius == 14.0f && ff_arenas[1].gravity_scale == 0.5f && ff_arenas[1].mayhem && ff_arenas[1].ring_r == 4.0f);
        for (int a = 0; a < FF_ARENAS; a++) {
            const ff_arena_t *ar = &ff_arenas[a];
            CHECK(ar->ring_r > FF_CLEAR_R && ar->ring_r < ar->radius - 2.0f && ar->spawn_r < ar->radius - 1.0f && ar->spawn_r > ar->ring_r + 3.0f);
            /* the barrier of this arena */
            ff_world_t w = world_arena(1u, a);
            ff_hit_t h;
            const float a0[3] = { ar->radius - 1.0f, 0, 0.2f }, b0[3] = { ar->radius + 1.0f, 0, 0.2f };
            CHECK(ff_trace(&w, a0, b0, 0.2f, &h) && NEAR(a0[0] + (b0[0] - a0[0]) * h.fraction, ar->radius - 0.2f));
        }
        /* a walk inside TERMINUS never ends outside its smaller barrier */
        ff_world_t w = world_arena(77u, 1);
        for (int dir = 0; dir < 36; dir++) {
            float pos[3] = { 0, 0, 0.2f };
            const float ca = cosf((float)dir * 0.17453f), sa = sinf((float)dir * 0.17453f);
            for (int step = 0; step < 300; step++) {
                const float to[3] = { pos[0] + ca * 0.1f, pos[1] + sa * 0.1f, pos[2] };
                ff_hit_t h;
                if (ff_trace(&w, pos, to, 0.2f, &h)) { pos[0] += (to[0] - pos[0]) * h.fraction; pos[1] += (to[1] - pos[1]) * h.fraction; }
                else { pos[0] = to[0]; pos[1] = to[1]; }
                ff_props_update(&w, pos[0], pos[1]);
                CHECK(pos[0] * pos[0] + pos[1] * pos[1] <= (14.0f - 0.2f + 1e-3f) * (14.0f - 0.2f + 1e-3f));
            }
        }
        CHECK(ff_barrier_alpha(&ff_arenas[1], 14.0f - FF_BARRIER_FADE) == 0.0f && ff_barrier_alpha(&ff_arenas[1], 14.0f) == 1.0f);
    }
    printf(failures ? "firefight_test: %d FAILED\n" : "firefight_test: ok\n", failures);
    return failures != 0;
}
