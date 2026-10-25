/* 9c SH4ZAM cleanup (lead 2026-10-25, AGENTS.md "SH4ZAM first"): the FIREFIGHT math moved to SH4ZAM must give the old results within float tolerance.
 * The *_ref functions are the pre-cleanup bodies (git 2be5380), kept here only as the reference; zero vectors included (the NaN lesson: shz_sqrtf keeps 0 at 0).
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/sh4zam/include tests/sh4zam_firefight_test.c -lm */
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "firefight_waves.h"
#include "firefight_tp.h"
#include "firefight_revive.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
#define NEAR(a, b, e) (fabsf((a) - (b)) <= (e))

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
static inline void ff_ring_pos_ref(unsigned i, float ring_r, float out[2]) {
    const int outer = i >= FF_RING_INNER;   /* the ammo ring: 1.6 wu further out, a half step round so a box sits between two inner items */
    const float a = outer ? ((float)(i - FF_RING_INNER) + 0.5f) * (6.2831853f / (float)FF_RING_OUTER) : (float)i * (6.2831853f / (float)FF_RING_INNER);
    const float r = outer ? ring_r + 1.6f : ring_r;
    out[0] = r * cosf(a);
    out[1] = r * sinf(a);
}

static inline ff_prop_t ff_cell_prop_ref(const ff_arena_t *arena, uint32_t seed, int32_t cx, int32_t cy) {
    ff_prop_t p = { FF_PROP_NONE, 0, 0, 0, 0, 0, 0, 0, 0 };
    const uint32_t h = ff_hash(seed, cx, cy);
    if ((h & 0xffu) >= 115u) return p;                     /* about 45 % of the cells hold a prop */
    const uint32_t k = (h >> 8) & 0xffu;
    const float jx = (float)((h >> 16) & 0xffu) * (1.0f / 255.0f), jy = (float)((h >> 24) & 0xffu) * (1.0f / 255.0f);
    p.x = ((float)cx + 0.15f + 0.7f * jx) * FF_CELL;
    p.y = ((float)cy + 0.15f + 0.7f * jy) * FF_CELL;
    const int turned = (int)((h >> 3) & 1u);                  /* walls lie along x or along y */
    p.quarter = 0;
    if (k < arena->mix[0]) { p.kind = FF_PROP_CRATE; p.hx = p.hy = 0.25f; p.h = 0.5f; p.colour = 0x8a7a5a; }
    else if (k < arena->mix[1]) { p.kind = FF_PROP_PILLAR; p.hx = p.hy = 0.2f; p.h = 1.6f; p.colour = 0x9aa0a8; }
    else if (k < arena->mix[2]) { p.kind = FF_PROP_WALL; p.hx = turned ? 0.15f : 0.9f; p.hy = turned ? 0.9f : 0.15f; p.h = 0.5f; p.colour = 0x707880; }
    else { p.kind = FF_PROP_SLAB; p.hx = p.hy = 0.35f; p.h = 0.28f; p.colour = 0xb09060; }
    p.quarter = (uint8_t)(p.kind == FF_PROP_WALL ? (turned ? 1u : 0u) : ((h >> 5) & 3u));
    if (arena->prop_tint != 1.0f) {   /* the arena's palette: every channel scaled */
        const uint32_t r = (uint32_t)((float)(p.colour >> 16 & 255u) * arena->prop_tint), g = (uint32_t)((float)(p.colour >> 8 & 255u) * arena->prop_tint), b = (uint32_t)((float)(p.colour & 255u) * arena->prop_tint);
        p.colour = r << 16 | g << 8 | b;
    }
    const float cl = FF_CLEAR_R + (p.hx > p.hy ? p.hx : p.hy);
    if (p.x * p.x + p.y * p.y < cl * cl) { p.kind = FF_PROP_NONE; return p; }
    for (unsigned i = 0; i < FF_RING_ITEMS; i++) {
        float r[2];
        ff_ring_pos_ref(i, arena->ring_r, r);
        const float dx = p.x - r[0], dy = p.y - r[1], c = FF_RING_CLEAR + (p.hx > p.hy ? p.hx : p.hy);
        if (dx * dx + dy * dy < c * c) { p.kind = FF_PROP_NONE; return p; }
    }
    if (p.x * p.x + p.y * p.y > (arena->radius - 1.0f) * (arena->radius - 1.0f)) p.kind = FF_PROP_NONE;   /* none against the barrier */
    return p;
}

static inline int ff_trace_ref(const ff_world_t *w, const float a[3], const float b[3], float radius, ff_hit_t *hit) {
    hit->fraction = 1.0f; hit->normal[0] = hit->normal[1] = 0.0f; hit->normal[2] = 1.0f;
    int found = 0;
    /* the floor: the sphere centre may not go below `radius`. A body already at or under it that moves down stops there at once (it cannot fall through). */
    if (b[2] < a[2] && b[2] < radius) {
        float f = a[2] <= radius + 1e-5f ? 0.0f : (a[2] - radius) / (a[2] - b[2]);
        if (f < 1.0f) { hit->fraction = f; hit->normal[0] = hit->normal[1] = 0.0f; hit->normal[2] = 1.0f; found = 1; }
    }
    /* the barrier: the centre stays within FF_RADIUS - radius of the axis; the normal faces the arena. */
    {
        const float lim = ff_arena_of(w)->radius - radius, lim2 = lim * lim;
        const float dx = b[0] - a[0], dy = b[1] - a[1];
        const float qa = dx * dx + dy * dy, c = a[0] * a[0] + a[1] * a[1] - lim2;
        if (qa > 1e-12f && b[0] * b[0] + b[1] * b[1] > lim2) {
            const float qb = 2.0f * (a[0] * dx + a[1] * dy), disc = qb * qb - 4.0f * qa * c;
            float t = 0.0f;
            if (c >= 0.0f) t = 0.0f;                       /* already outside: stop, the slide pushes along the wall */
            else if (disc > 0.0f) t = (-qb + sqrtf(disc)) / (2.0f * qa);
            if (t < hit->fraction && t >= 0.0f && t < 1.0f) {
                const float px = a[0] + dx * t, py = a[1] + dy * t, len = sqrtf(px * px + py * py);
                hit->fraction = t;
                hit->normal[0] = len > 1e-6f ? -px / len : 0.0f; hit->normal[1] = len > 1e-6f ? -py / len : 0.0f; hit->normal[2] = 0.0f;
                found = 1;
            }
        }
    }
    for (unsigned i = 0; i < w->count; i++) {
        const ff_prop_t *p = &w->prop[i];
        ff_hit_t h;
        if (p->kind == FF_PROP_PILLAR) {
            const float rr = p->hx + radius;
            const float dx = b[0] - a[0], dy = b[1] - a[1], ox = a[0] - p->x, oy = a[1] - p->y;
            const float qa = dx * dx + dy * dy, c = ox * ox + oy * oy - rr * rr;
            if (a[2] >= p->h + radius && b[2] >= p->h + radius) continue;   /* above it the whole way */
            if (qa < 1e-12f || c <= 0.0f) continue;        /* not moving across, or already inside */
            const float qb = 2.0f * (ox * dx + oy * dy), disc = qb * qb - 4.0f * qa * c;
            if (disc <= 0.0f || qb >= 0.0f) continue;
            const float t = (-qb - sqrtf(disc)) / (2.0f * qa);
            if (t <= 0.0f || t >= hit->fraction) continue;
            const float z = a[2] + (b[2] - a[2]) * t;
            if (z >= p->h + radius) continue;               /* it passes over the top */
            const float hx = ox + dx * t, hy = oy + dy * t, len = sqrtf(hx * hx + hy * hy);
            hit->fraction = t;
            hit->normal[0] = len > 1e-6f ? hx / len : 1.0f; hit->normal[1] = len > 1e-6f ? hy / len : 0.0f; hit->normal[2] = 0.0f;
            found = 1;
            continue;
        }
        const float lo[3] = { p->x - p->hx - radius, p->y - p->hy - radius, -1e3f }, hi[3] = { p->x + p->hx + radius, p->y + p->hy + radius, p->h + radius };
        if (ff_ray_box(a, b, lo, hi, &h) && h.fraction < hit->fraction) { *hit = h; found = 1; }
    }
    return found;
}

static inline void ff_props_build_ref(ff_world_t *w, float px, float py) {
    const int32_t c0x = (int32_t)floorf((px - FF_LIVE_R) / FF_CELL), c1x = (int32_t)floorf((px + FF_LIVE_R) / FF_CELL);
    const int32_t c0y = (int32_t)floorf((py - FF_LIVE_R) / FF_CELL), c1y = (int32_t)floorf((py + FF_LIVE_R) / FF_CELL);
    float dist[FF_PROPS_MAX];
    w->count = 0;
    for (int32_t cy = c0y; cy <= c1y; cy++)
        for (int32_t cx = c0x; cx <= c1x; cx++) {
            const ff_prop_t p = ff_cell_prop_ref(ff_arena_of(w), w->seed, cx, cy);
            if (p.kind == FF_PROP_NONE) continue;
            const float dx = p.x - px, dy = p.y - py, d = dx * dx + dy * dy;
            if (d > FF_LIVE_R * FF_LIVE_R) continue;
            unsigned at = w->count;
            if (w->count < FF_PROPS_MAX) w->count++;
            else if (d >= dist[FF_PROPS_MAX - 1]) continue;
            else at = FF_PROPS_MAX - 1;
            while (at > 0 && dist[at - 1] > d) { dist[at] = dist[at - 1]; w->prop[at] = w->prop[at - 1]; at--; }
            dist[at] = d;
            w->prop[at] = p;
        }
    unsigned meshes = 0;   /* the nearest props of a kind the host has a model for become models: the box of the model replaces the primitive's (the same cell, the same place) */
    for (unsigned i = 0; i < w->count && meshes < FF_PROP_MODELS_MAX; i++) {
        ff_prop_t *p = &w->prop[i];
        const ff_model_dim_t *m = &w->dim[p->kind];
        if (!m->valid) continue;
        const int odd = p->quarter & 1;
        p->hx = odd ? m->hy : m->hx; p->hy = odd ? m->hx : m->hy; p->h = m->h;
        if (p->kind == FF_PROP_PILLAR) p->hx = p->hy = p->hx > p->hy ? p->hx : p->hy;   /* a cylinder: the larger half extent */
        p->mesh = 1;
        meshes++;
    }
    w->centre[0] = px; w->centre[1] = py;
    w->built = 1;
}

static inline float ff_floor_at_ref(const ff_world_t *w, float x, float y) {
    float z = 0.0f;
    for (unsigned i = 0; i < w->count; i++) {
        const ff_prop_t *p = &w->prop[i];
        if (p->kind == FF_PROP_PILLAR) {
            const float dx = x - p->x, dy = y - p->y;
            if (dx * dx + dy * dy < p->hx * p->hx && p->h > z) z = p->h;
        } else if (fabsf(x - p->x) < p->hx && fabsf(y - p->y) < p->hy && p->h > z) z = p->h;
    }
    return z;
}

static inline void ff_spawn_point_ref(uint32_t seed, int wave, unsigned n, float spawn_r, const float player[2], float out[3]) {
    const float min_dist = spawn_r * FF_SPAWN_MIN_DIST * (1.0f / FF_SPAWN_R);   /* the same share of the circle in every arena (10 of 14) */
    const float start = (float)(ff_hash(seed, wave * 131 + 7, (int32_t)n) & 0xffffu) * (6.2831853f / 65536.0f);
    float best = -1.0f, bx = spawn_r, by = 0.0f;
    for (int k = 0; k < 8; k++) {
        const float a = start + (float)k * (6.2831853f / 8.0f), x = spawn_r * cosf(a), y = spawn_r * sinf(a);
        const float dx = x - player[0], dy = y - player[1], d = sqrtf(dx * dx + dy * dy);
        if (d >= min_dist) { best = d; bx = x; by = y; break; }
        if (d > best) { best = d; bx = x; by = y; }
    }
    out[0] = bx; out[1] = by;
    out[2] = atan2f(player[1] - by, player[0] - bx);   /* the yaw: facing the player */
}

static inline void fftp_spring_clamp_ref(fftp_spring_t *s, const float target[3], float max) {
    const float d[3] = { s->pos[0] - target[0], s->pos[1] - target[1], s->pos[2] - target[2] };
    const float l2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    if (l2 <= max * max || l2 <= 0.0f) return;
    const float k = max * shz_inv_sqrtf(l2);
    for (int i = 0; i < 3; i++) s->pos[i] = target[i] + d[i] * k;
}

static inline int fftp_converge_ref(const float eye[3], const float fwd[3], const float p[3], float min_ahead, float cos_max, float out[3]) {
    const float d[3] = { p[0] - eye[0], p[1] - eye[1], p[2] - eye[2] };
    const float ahead = d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2];
    const float l2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    if (ahead < min_ahead || l2 <= 1e-8f) { for (int i = 0; i < 3; i++) out[i] = fwd[i]; return 0; }
    const float inv = shz_inv_sqrtf(l2);
    float n[3] = { d[0] * inv, d[1] * inv, d[2] * inv };
    const float c = ahead * inv;
    if (c < cos_max) {   /* rotate fwd toward n by the largest angle allowed */
        float perp[3] = { n[0] - fwd[0] * c, n[1] - fwd[1] * c, n[2] - fwd[2] * c };
        const float p2 = perp[0] * perp[0] + perp[1] * perp[1] + perp[2] * perp[2];
        const float pinv = p2 > 1e-12f ? shz_inv_sqrtf(p2) : 0.0f;
        const float s = shz_sqrtf(1.0f - cos_max * cos_max);
        for (int i = 0; i < 3; i++) n[i] = fwd[i] * cos_max + perp[i] * pinv * s;
    }
    for (int i = 0; i < 3; i++) out[i] = n[i];
    return 1;
}

static inline int ffv_inside_ref(const ffv_t *v, const float who[3]) {
    const float dx = who[0] - v->pos[0], dy = who[1] - v->pos[1];
    return dx * dx + dy * dy <= FFV_RADIUS * FFV_RADIUS;
}

#pragma GCC diagnostic pop

static float frand(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return (float)(*s >> 8) * (1.0f / 16777216.0f); }

int main(void) {
    uint32_t s = 12345u;
    /* ff_ring_pos: sincos */
    for (unsigned i = 0; i < FF_RING_ITEMS; i++) for (int k = 0; k < 3; k++) {
        const float r = 3.0f + 4.0f * (float)k;
        float a[2], b[2];
        ff_ring_pos(i, r, a); ff_ring_pos_ref(i, r, b);
        CHECK(NEAR(a[0], b[0], 2e-3f * r) && NEAR(a[1], b[1], 2e-3f * r));
    }
    /* ff_cell_prop: the same kind in (nearly) every cell; a cell may flip only at a boundary (the clearances are compared in float) */
    for (int ar = 0; ar < FF_ARENAS; ar++) {
        int same = 0, total = 0;
        for (int cy = -12; cy <= 12; cy++) for (int cx = -12; cx <= 12; cx++) {
            const ff_prop_t p = ff_cell_prop(&ff_arenas[ar], 77u, cx, cy), q = ff_cell_prop_ref(&ff_arenas[ar], 77u, cx, cy);
            total++; same += p.kind == q.kind;
            if (p.kind == q.kind) CHECK(NEAR(p.x, q.x, 1e-4f) && NEAR(p.y, q.y, 1e-4f));
        }
        CHECK(same >= total - 2);
    }
    /* ff_trace: barrier, pillars, boxes, the floor; a zero move and a start on the axis (zero vectors) */
    {
        ff_world_t w;
        memset(&w, 0, sizeof(w));
        w.seed = 9u;
        ff_props_build(&w, 0.0f, 0.0f);
        int pillars = 0;
        for (unsigned i = 0; i < w.count; i++) pillars += w.prop[i].kind == FF_PROP_PILLAR;
        CHECK(w.count > 0);
        for (int n = 0; n < 200; n++) {   /* the live set and the floor height: the same props, the same tops */
            const float px = (frand(&s) * 2 - 1) * 16.0f, py = (frand(&s) * 2 - 1) * 16.0f;
            ff_world_t u, v;
            memset(&u, 0, sizeof(u)); memset(&v, 0, sizeof(v));
            u.seed = v.seed = 9u + (uint32_t)(n % 5); u.arena = v.arena = &ff_arenas[n & 1];
            ff_props_build(&u, px, py); ff_props_build_ref(&v, px, py);
            CHECK(u.count == v.count);
            int same = 0;
            for (unsigned i = 0; i < u.count && i < v.count; i++) same += u.prop[i].kind == v.prop[i].kind && NEAR(u.prop[i].x, v.prop[i].x, 1e-4f);
            CHECK(same >= (int)u.count - 2);   /* two props at (nearly) equal distance may swap places */
            for (int k = 0; k < 20; k++) {
                const float x = (frand(&s) * 2 - 1) * 9.0f + px, y = (frand(&s) * 2 - 1) * 9.0f + py;
                CHECK(NEAR(ff_floor_at(&u, x, y), ff_floor_at_ref(&u, x, y), 1e-5f) || NEAR(ff_floor_at(&u, x, y), ff_floor_at_ref(&v, x, y), 1e-5f));
            }
        }
        for (int n = 0; n < 4000; n++) {
            const float R = ff_arena_of(&w)->radius * 1.1f;
            float a[3] = { (frand(&s) * 2 - 1) * R, (frand(&s) * 2 - 1) * R, frand(&s) * 2.0f }, b[3] = { (frand(&s) * 2 - 1) * R, (frand(&s) * 2 - 1) * R, frand(&s) * 2.0f };
            if (n % 97 == 0) memcpy(b, a, sizeof(b));                 /* a zero move */
            if (n % 89 == 0) { a[0] = a[1] = 0.0f; }                    /* on the axis */
            if (n % 83 == 0 && pillars) {                               /* aimed through a pillar */
                for (unsigned i = 0; i < w.count; i++) if (w.prop[i].kind == FF_PROP_PILLAR) { b[0] = w.prop[i].x; b[1] = w.prop[i].y; b[2] = 0.5f; a[2] = 0.5f; break; }
            }
            const float rad = (n & 1) ? 0.3f : 0.0f;
            ff_hit_t h, g;
            const int f = ff_trace(&w, a, b, rad, &h), e = ff_trace_ref(&w, a, b, rad, &g);
            CHECK(f == e);
            if (f == e && f) {
                CHECK(NEAR(h.fraction, g.fraction, 1e-3f));
                CHECK(NEAR(h.normal[0], g.normal[0], 2e-3f) && NEAR(h.normal[1], g.normal[1], 2e-3f) && NEAR(h.normal[2], g.normal[2], 2e-3f));
                CHECK(h.normal[0] == h.normal[0] && h.normal[1] == h.normal[1]);   /* no NaN */
            }
        }
    }
    /* ff_spawn_point: the spot, and the yaw within the SH4ZAM atan2 error */
    for (int n = 0; n < 500; n++) {
        const float pl[2] = { (frand(&s) * 2 - 1) * 12.0f, (frand(&s) * 2 - 1) * 12.0f };
        float a[3], b[3];
        ff_spawn_point(31u + (uint32_t)n, n % 10, (unsigned)n, 14.0f, pl, a);
        ff_spawn_point_ref(31u + (uint32_t)n, n % 10, (unsigned)n, 14.0f, pl, b);
        CHECK(NEAR(a[0], b[0], 0.03f) && NEAR(a[1], b[1], 0.03f));
        float dy = a[2] - b[2];
        if (dy > 3.14159265f) dy -= 6.2831853f;
        if (dy < -3.14159265f) dy += 6.2831853f;
        CHECK(fabsf(dy) <= 0.0125f);   /* shz_atan2f: at most 0.0102 rad (0.58 deg) from libm atan2f, measured over the circle */
    }
    {   /* the player on a spawn spot: zero distance */
        const float pl[2] = { 14.0f, 0.0f };
        float a[3];
        ff_spawn_point(1u, 0, 0u, 14.0f, pl, a);
        CHECK(a[0] == a[0] && a[1] == a[1] && a[2] == a[2]);
    }
    /* fftp: the clamp and the convergence */
    for (int n = 0; n < 1000; n++) {
        const float t[3] = { frand(&s) * 4 - 2, frand(&s) * 4 - 2, frand(&s) * 4 - 2 };
        fftp_spring_t x = { { t[0] + frand(&s) - 0.5f, t[1] + frand(&s) - 0.5f, t[2] + frand(&s) - 0.5f }, { 0, 0, 0 }, 1 }, y = x;
        if (n % 50 == 0) memcpy(x.pos, t, sizeof(t)), memcpy(y.pos, t, sizeof(t));   /* zero offset */
        fftp_spring_clamp(&x, t, 0.4f); fftp_spring_clamp_ref(&y, t, 0.4f);
        CHECK(NEAR(x.pos[0], y.pos[0], 1e-4f) && NEAR(x.pos[1], y.pos[1], 1e-4f) && NEAR(x.pos[2], y.pos[2], 1e-4f));
        float f[3] = { frand(&s) * 2 - 1, frand(&s) * 2 - 1, frand(&s) * 2 - 1 };
        const float fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (fl < 1e-3f) continue;
        for (int i = 0; i < 3; i++) f[i] /= fl;
        const float e[3] = { 0, 0, 0 }, p[3] = { frand(&s) * 40 - 20, frand(&s) * 40 - 20, frand(&s) * 40 - 20 };
        float o1[3], o2[3];
        const int r1 = fftp_converge(e, f, (n % 40 == 0) ? e : p, 1.0f, 0.9f, o1), r2 = fftp_converge_ref(e, f, (n % 40 == 0) ? e : p, 1.0f, 0.9f, o2);
        CHECK(r1 == r2);
        CHECK(NEAR(o1[0], o2[0], 1e-4f) && NEAR(o1[1], o2[1], 1e-4f) && NEAR(o1[2], o2[2], 1e-4f));
    }
    /* ffv_inside and the allies' radius test / nearest distance: the same answer away from the edge */
    for (int n = 0; n < 2000; n++) {
        ffv_t v;
        memset(&v, 0, sizeof(v));
        v.pos[0] = frand(&s) * 10 - 5; v.pos[1] = frand(&s) * 10 - 5;
        float who[3] = { v.pos[0] + (frand(&s) * 2 - 1) * FFV_RADIUS * 1.5f, v.pos[1] + (frand(&s) * 2 - 1) * FFV_RADIUS * 1.5f, 0 };
        if (n % 100 == 0) { who[0] = v.pos[0]; who[1] = v.pos[1]; }   /* zero distance: inside */
        const float d2 = (who[0] - v.pos[0]) * (who[0] - v.pos[0]) + (who[1] - v.pos[1]) * (who[1] - v.pos[1]);
        if (fabsf(d2 - FFV_RADIUS * FFV_RADIUS) > 1e-3f) CHECK(ffv_inside(&v, who) == ffv_inside_ref(&v, who));
        const float sd = shz_vec2_distance_sqr(shz_vec2_init(who[0], who[1]), shz_vec2_init(v.pos[0], v.pos[1]));   /* the allies' form (firefight_allies.h :118 / :189) */
        CHECK(NEAR(sd, d2, 1e-4f * (1.0f + d2)));
    }
    if (failures) { printf("sh4zam_firefight_test: %d of %d checks failed\n", failures, checks); return 1; }
    printf("sh4zam_firefight_test: ok (%d checks)\n", checks);
    return 0;
}
