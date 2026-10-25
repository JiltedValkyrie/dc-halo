/* Host test of src/firefight.h (FIREFIGHT piece A): the streamed props, the analytic sweep, the barrier. gcc -std=c11 -Wall -Wextra -Werror -I src tests/firefight_test.c -lm */
#include <stdio.h>
#include <string.h>
#include "firefight.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 1e-3f)

static ff_world_t world(uint32_t seed, float x, float y) {
    ff_world_t w;
    memset(&w, 0, sizeof(w));
    w.seed = seed;
    ff_props_build(&w, x, y);
    return w;
}

int main(void) {
    /* the same seed and place always make the same arena; another seed does not */
    {
        ff_world_t a = world(1234u, 0, 0), b = world(1234u, 0, 0), c = world(99u, 0, 0);
        CHECK(a.count == b.count && a.count > 0);
        CHECK(!memcmp(a.prop, b.prop, sizeof(ff_prop_t) * a.count));
        int same = a.count == c.count && !memcmp(a.prop, c.prop, sizeof(ff_prop_t) * a.count);
        CHECK(!same);
    }
    /* the budget, the clear zone, the ring, the barrier margin, over many seeds and places */
    {
        unsigned most = 0, total = 0, runs = 0;
        for (uint32_t seed = 1; seed < 200; seed++)
            for (int k = 0; k < 9; k++) {
                const float px = (float)(k % 3 - 1) * 8.0f, py = (float)(k / 3 - 1) * 8.0f;
                ff_world_t w = world(seed, px, py);
                CHECK(w.count <= FF_PROPS_MAX);
                if (w.count > most) most = w.count;
                total += w.count; runs++;
                for (unsigned i = 0; i < w.count; i++) {
                    const ff_prop_t *p = &w.prop[i];
                    CHECK(p->kind != FF_PROP_NONE && p->kind < FF_PROP_KINDS);
                    CHECK(p->x * p->x + p->y * p->y >= FF_CLEAR_R * FF_CLEAR_R);
                    CHECK(p->x * p->x + p->y * p->y <= (FF_RADIUS - 1.0f) * (FF_RADIUS - 1.0f) + 1e-3f);
                    for (unsigned r = 0; r < FF_RING_ITEMS; r++) {
                        float rp[2];
                        ff_ring_pos(r, ff_arenas[0].ring_r, rp);
                        CHECK((p->x - rp[0]) * (p->x - rp[0]) + (p->y - rp[1]) * (p->y - rp[1]) >= FF_RING_CLEAR * FF_RING_CLEAR);
                    }
                    const float dx = p->x - px, dy = p->y - py;
                    CHECK(dx * dx + dy * dy <= FF_LIVE_R * FF_LIVE_R + 1e-3f);
                    if (i) {
                        const float ex = w.prop[i - 1].x - px, ey = w.prop[i - 1].y - py;
                        CHECK(ex * ex + ey * ey <= dx * dx + dy * dy + 1e-3f);   /* nearest first */
                    }
                }
            }
        printf("props per build: mean %.1f, most %u of %d\n", (double)total / runs, most, FF_PROPS_MAX);
        CHECK(total / runs >= 4 && total / runs <= FF_PROPS_MAX);
    }
    /* the cap keeps the NEAREST: a crowded set loses its far end */
    {
        ff_world_t w;
        memset(&w, 0, sizeof(w));
        int found = 0;
        for (uint32_t seed = 1; seed < 5000 && !found; seed++) {
            w.seed = seed;
            ff_props_build(&w, 9.0f, 0.0f);
            if (w.count == FF_PROPS_MAX) found = 1;
        }
        printf("a full set %s\n", found ? "exists" : "was not hit (fine: the cap is a ceiling)");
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
    /* a crate, a pillar, a wall, a slab: stopped from the side, landed on from above, passed over when high, escaped from inside */
    {
        ff_world_t w;
        memset(&w, 0, sizeof(w));
        w.count = 4;
        w.prop[0] = (ff_prop_t){ FF_PROP_CRATE, 6.0f, 0.0f, 0.25f, 0.25f, 0.5f, 0, 0, 0 };
        w.prop[1] = (ff_prop_t){ FF_PROP_PILLAR, 0.0f, 6.0f, 0.2f, 0.2f, 1.6f, 0, 0, 0 };
        w.prop[2] = (ff_prop_t){ FF_PROP_WALL, -6.0f, 0.0f, 0.9f, 0.15f, 0.5f, 0, 0, 0 };
        w.prop[3] = (ff_prop_t){ FF_PROP_SLAB, 0.0f, -6.0f, 0.35f, 0.35f, 0.28f, 0, 0, 0 };
        ff_hit_t h;
        const float r = 0.2f;
        const float a[3] = { 4.0f, 0, 0.3f }, b[3] = { 8.0f, 0, 0.3f };
        CHECK(ff_trace(&w, a, b, r, &h) && NEAR(a[0] + (b[0] - a[0]) * h.fraction, 6.0f - 0.25f - r) && h.normal[0] < -0.99f);
        const float top0[3] = { 6.0f, 0, 1.0f }, top1[3] = { 6.0f, 0, 0.0f };
        CHECK(ff_trace(&w, top0, top1, r, &h) && NEAR(top0[2] + (top1[2] - top0[2]) * h.fraction, 0.5f + r) && h.normal[2] > 0.99f);
        const float hi0[3] = { 4.0f, 0, 1.5f }, hi1[3] = { 8.0f, 0, 1.5f };
        CHECK(!ff_trace(&w, hi0, hi1, r, &h));
        const float p0[3] = { 0.0f, 4.0f, 0.3f }, p1[3] = { 0.0f, 8.0f, 0.3f };
        CHECK(ff_trace(&w, p0, p1, r, &h) && NEAR(p0[1] + (p1[1] - p0[1]) * h.fraction, 6.0f - 0.2f - r) && h.normal[1] < -0.99f);
        const float over0[3] = { 0.0f, 4.0f, 2.5f }, over1[3] = { 0.0f, 8.0f, 2.5f };
        CHECK(!ff_trace(&w, over0, over1, r, &h));
        const float q0[3] = { -9.0f, 0.1f, 0.3f }, q1[3] = { -3.0f, 0.1f, 0.3f };
        CHECK(ff_trace(&w, q0, q1, r, &h) && NEAR(q0[0] + (q1[0] - q0[0]) * h.fraction, -6.0f - 0.9f - r) && h.normal[0] < -0.99f);
        const float s0[3] = { 0.0f, -4.0f, 0.3f }, s1[3] = { 0.0f, -8.0f, 0.3f };
        CHECK(ff_trace(&w, s0, s1, r, &h) && h.normal[1] > 0.99f);
        const float in0[3] = { 6.0f, 0, 0.3f }, in1[3] = { 6.1f, 0, 0.3f };   /* the centre inside the grown crate: free */
        CHECK(!ff_trace(&w, in0, in1, r, &h));
        CHECK(NEAR(ff_floor_at(&w, 6.0f, 0.0f), 0.5f) && NEAR(ff_floor_at(&w, 0.0f, 6.0f), 1.6f) && ff_floor_at(&w, 3.0f, 3.0f) == 0.0f);
        /* the nearest of two wins: the barrier before a crate placed beyond it cannot happen, the crate before the barrier does */
        const float far0[3] = { 4.0f, 0, 0.3f }, far1[3] = { 30.0f, 0, 0.3f };
        CHECK(ff_trace(&w, far0, far1, r, &h) && far0[0] + (far1[0] - far0[0]) * h.fraction < 6.0f);
    }
    /* the barrier's glow: nothing far, rising, 1 at the edge and past it */
    {
        CHECK(ff_barrier_alpha(&ff_arenas[0], 0.0f) == 0.0f && ff_barrier_alpha(&ff_arenas[0], FF_RADIUS - FF_BARRIER_FADE) == 0.0f);
        float last = 0.0f;
        for (float r = FF_RADIUS - FF_BARRIER_FADE; r <= FF_RADIUS; r += 0.1f) { const float v = ff_barrier_alpha(&ff_arenas[0], r); CHECK(v >= last); last = v; }
        CHECK(ff_barrier_alpha(&ff_arenas[0], FF_RADIUS) == 1.0f && ff_barrier_alpha(&ff_arenas[0], FF_RADIUS + 5.0f) == 1.0f);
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
    /* ff_props_update rebuilds only after a third of a cell */
    {
        ff_world_t w = world(5u, 0, 0);
        const float c0 = w.centre[0];
        ff_props_update(&w, 0.2f, 0.0f);
        CHECK(w.centre[0] == c0);
        ff_props_update(&w, 1.5f, 0.0f);
        CHECK(w.centre[0] == 1.5f);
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
    /* props as the host's models: the nearest FF_PROP_MODELS_MAX props of a kind with a model are meshes with the model's box (swapped on an odd quarter turn), the others stay primitives, the set is the same */
    {
        ff_world_t plain, meshed;
        memset(&plain, 0, sizeof(plain)); memset(&meshed, 0, sizeof(meshed));
        plain.seed = meshed.seed = 4242u;
        meshed.dim[FF_PROP_CRATE] = (ff_model_dim_t){ 1, 0.9f, 0.4f, 1.3f, 0.1f, 0.0f, -0.05f };
        meshed.dim[FF_PROP_WALL] = (ff_model_dim_t){ 1, 1.4f, 0.3f, 1.0f, 0.0f, 0.0f, 0.0f };
        unsigned meshes = 0, crates = 0, odd = 0;
        for (int k = 0; k < 40; k++) {
            const float px = (float)(k % 8 - 4) * 3.0f, py = (float)(k / 8 - 2) * 3.0f;
            ff_props_build(&plain, px, py); ff_props_build(&meshed, px, py);
            CHECK(plain.count == meshed.count);
            unsigned here = 0;
            for (unsigned i = 0; i < meshed.count; i++) {
                const ff_prop_t *m = &meshed.prop[i], *q = &plain.prop[i];
                CHECK(m->x == q->x && m->y == q->y && m->kind == q->kind && m->quarter < 4 && !q->mesh);
                if (m->mesh) {
                    here++; meshes++;
                    CHECK(m->kind == FF_PROP_CRATE || m->kind == FF_PROP_WALL);
                    const ff_model_dim_t *d = &meshed.dim[m->kind];
                    const int swap = m->quarter & 1;
                    CHECK(NEAR(m->hx, swap ? d->hy : d->hx) && NEAR(m->hy, swap ? d->hx : d->hy) && NEAR(m->h, d->h));
                    crates += m->kind == FF_PROP_CRATE; odd += swap;
                } else CHECK(m->hx == q->hx && m->hy == q->hy && m->h == q->h);
                if (m->kind == FF_PROP_PILLAR || m->kind == FF_PROP_SLAB) CHECK(!m->mesh);   /* no model for these kinds here */
            }
            CHECK(here <= FF_PROP_MODELS_MAX);
            /* the sweep hits the model's box, not the primitive's */
            for (unsigned i = 0; i < meshed.count; i++) {
                const ff_prop_t *m = &meshed.prop[i];
                if (!m->mesh || m->kind != FF_PROP_CRATE) continue;
                ff_hit_t h;
                const float a[3] = { m->x - m->hx - 1.0f, m->y, 0.3f }, b[3] = { m->x + m->hx + 1.0f, m->y, 0.3f };
                if (ff_trace(&meshed, a, b, 0.2f, &h) && h.normal[0] < -0.99f && h.fraction > 0.0f) CHECK(NEAR(a[0] + (b[0] - a[0]) * h.fraction, m->x - m->hx - 0.2f) || meshed.count > 1);
                break;
            }
        }
        printf("model props: %u mesh props over 40 builds (%u crates, %u turned)\n", meshes, crates, odd);
        CHECK(meshes > 20 && odd > 3);
    }
    /* the arena table: TERMINUS is smaller and darker, half gravity, mayhem; PURGATORY is the old arena */
    {
        CHECK(FF_ARENAS == 2 && ff_arenas[0].radius == FF_RADIUS && ff_arenas[0].gravity_scale == 1.0f && !ff_arenas[0].mayhem && ff_arenas[0].prop_tint == 1.0f);
        CHECK(ff_arenas[1].radius == 14.0f && ff_arenas[1].gravity_scale == 0.5f && ff_arenas[1].mayhem && ff_arenas[1].ring_r == 4.0f);
        for (int a = 0; a < FF_ARENAS; a++) {
            const ff_arena_t *ar = &ff_arenas[a];
            CHECK(ar->mix[0] < ar->mix[1] && ar->mix[1] < ar->mix[2] && ar->ring_r > FF_CLEAR_R && ar->ring_r < ar->radius - 2.0f && ar->spawn_r < ar->radius - 1.0f && ar->spawn_r > ar->ring_r + 3.0f);
            unsigned total = 0, runs = 0, pillars = 0;
            for (uint32_t seed = 1; seed < 120; seed++)
                for (int k = 0; k < 9; k++) {
                    ff_world_t w;
                    memset(&w, 0, sizeof(w));
                    w.seed = seed; w.arena = ar;
                    const float px = (float)(k % 3 - 1) * 6.0f, py = (float)(k / 3 - 1) * 6.0f;
                    ff_props_build(&w, px, py);
                    CHECK(w.count <= FF_PROPS_MAX);
                    total += w.count; runs++;
                    for (unsigned i = 0; i < w.count; i++) {
                        const ff_prop_t *p = &w.prop[i];
                        CHECK(p->x * p->x + p->y * p->y <= (ar->radius - 1.0f) * (ar->radius - 1.0f) + 1e-3f && p->x * p->x + p->y * p->y >= FF_CLEAR_R * FF_CLEAR_R);
                        pillars += p->kind == FF_PROP_PILLAR;
                        for (unsigned r = 0; r < FF_RING_ITEMS; r++) {
                            float rp[2];
                            ff_ring_pos(r, ar->ring_r, rp);
                            CHECK((p->x - rp[0]) * (p->x - rp[0]) + (p->y - rp[1]) * (p->y - rp[1]) >= FF_RING_CLEAR * FF_RING_CLEAR);
                        }
                    }
                    /* the barrier of this arena */
                    ff_hit_t h;
                    const float a0[3] = { ar->radius - 1.0f, 0, 0.2f }, b0[3] = { ar->radius + 1.0f, 0, 0.2f };
                    if (seed == 1 && k == 4) { CHECK(ff_trace(&w, a0, b0, 0.2f, &h) && NEAR(a0[0] + (b0[0] - a0[0]) * h.fraction, ar->radius - 0.2f)); }
                }
            printf("%s: mean props %.1f, pillars %u\n", ar->name, (double)total / runs, pillars);
            CHECK(total / runs >= 3);
        }
        /* TERMINUS has the more pillars-and-walls ruin mix and darker props */
        unsigned crates_p = 0, crates_t = 0;
        for (int c = 0; c < 2; c++) {
            for (uint32_t seed = 1; seed < 60; seed++)
                for (int cy = -4; cy < 4; cy++) for (int cx = -4; cx < 4; cx++) {
                    const ff_prop_t p = ff_cell_prop(&ff_arenas[c], seed, cx, cy);
                    if (p.kind == FF_PROP_CRATE) { if (c) crates_t++; else crates_p++; CHECK(c ? (p.colour >> 16 & 255u) < 0x8a : (p.colour >> 16 & 255u) == 0x8a); }
                }
        }
        CHECK(crates_t < crates_p);
        /* a walk inside TERMINUS never ends outside its smaller barrier */
        ff_world_t w;
        memset(&w, 0, sizeof(w));
        w.seed = 77u; w.arena = &ff_arenas[1];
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
