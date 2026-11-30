/* SH4DOW MAP (shadow_map.h): the mask rasteriser, the texture pack and the slots. Plain -O2, one copy: inlined into level.c's hot draw they cost 9 KB of text. */
#include "shadow_map.h"

void shmap_tri(shmap_bits_t *b, int grid, const float p0[2], const float p1[2], const float p2[2]) {
    const float *p[3] = { p0, p1, p2 };
    float ymin = p0[1], ymax = p0[1];
    for (int k = 1; k < 3; k++) { if (p[k][1] < ymin) ymin = p[k][1]; if (p[k][1] > ymax) ymax = p[k][1]; }
    int j0 = ymin < 0.5f ? 0 : shmap_ceil_pos(ymin - 0.5f);
    int j1 = ymax < 0.5f ? 0 : shmap_ceil_pos(ymax - 0.5f);   /* exclusive: the last centre below ymax */
    if (j1 > grid) j1 = grid;
    if (j0 >= j1) return;
    float slope[3];
    for (int e = 0; e < 3; e++) {
        const float *a = p[e], *c = p[(e + 1) % 3];
        const float dy = c[1] - a[1];
        slope[e] = (dy > 1.0e-6f || dy < -1.0e-6f) ? (c[0] - a[0]) / dy : 0.0f;
    }
    for (int j = j0; j < j1; j++) {
        const float y = (float)j + 0.5f;
        float xl = 1.0e9f, xr = -1.0e9f;
        for (int e = 0; e < 3; e++) {
            const float *a = p[e], *c = p[(e + 1) % 3];
            if ((y >= a[1]) == (y >= c[1])) continue;   /* the row's centre is not between the edge's ends */
            const float x = a[0] + (y - a[1]) * slope[e];
            if (x < xl) xl = x;
            if (x > xr) xr = x;
        }
        if (xl > xr) continue;
        const float lo = xl - 0.5f, hi = xr - 0.5f;   /* sample i is inside when xl <= i + 0.5 < xr */
        int i0 = lo <= 0.0f ? 0 : shmap_ceil_pos(lo);
        int i1 = hi <= 0.0f ? 0 : shmap_ceil_pos(hi);
        if (i1 > grid) i1 = grid;
        if (i0 >= i1) continue;
        const uint64_t upto = i1 >= 64 ? ~0ull : ((1ull << i1) - 1ull);
        const uint64_t from = i0 >= 64 ? ~0ull : ((1ull << i0) - 1ull);
        b->row[j] |= upto & ~from;
    }
}

unsigned shmap_texture_rows(const shmap_bits_t *b, const shmap_cfg_t *cfg, float scale, int r0, int nr, uint16_t *out) {
    static const uint8_t pop4[16] = { 0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4 };   /* sub <= 4: no popcount call on the SH-4 */
    const int side = cfg->side, sub = cfg->sub;
    const uint64_t mask = (1ull << sub) - 1ull;
    unsigned total = 0;
    const float per = scale / (float)(sub * sub);
    for (int j = r0; j < r0 + nr; j++)
        for (int i = 0; i < side; i++) {
            unsigned cov = 0;
            for (int k = 0; k < sub; k++) cov += pop4[(b->row[j * sub + k] >> (i * sub)) & mask];
            total += cov;
            const int edge = i == 0 || j == 0 || i == side - 1 || j == side - 1;
            float a = edge ? 0.0f : (float)cov * per;
            if (a > 1.0f) a = 1.0f;
            const unsigned r = (unsigned)(a * 31.0f + 0.5f), g = (unsigned)(a * 63.0f + 0.5f);
            out[(j - r0) * side + i] = (uint16_t)(r << 11 | g << 5 | r);
        }
    return total;
}

unsigned shmap_texture(const shmap_bits_t *b, const shmap_cfg_t *cfg, float scale, uint16_t *out) {
    return shmap_texture_rows(b, cfg, scale, 0, cfg->side, out);
}

int shmap_build(const float (*pts)[3], unsigned nv, const uint16_t *tris, unsigned nt, unsigned tri_stride,
                              const float q[3], const float n[3], const float d[3], const float ref[3], const shmap_cfg_t *cfg, shmap_quad_t *quad, shmap_bits_t *bits) {
    float ex[3], ey[3];
    if (!nv || nv > SHMAP_MAX_VERTS || !shmap_basis(n, ref, ex, ey)) return 0;
    float flat[SHMAP_MAX_VERTS][2];
    float amin = 1.0e9f, amax = -1.0e9f, bmin = 1.0e9f, bmax = -1.0e9f;
    for (unsigned i = 0; i < nv; i++) {
        float p[3];
        if (!shmap_project(pts[i], d, q, n, p)) return 0;
        const float rx = p[0] - q[0], ry = p[1] - q[1], rz = p[2] - q[2];
        const float a = rx * ex[0] + ry * ex[1] + rz * ex[2], c = rx * ey[0] + ry * ey[1] + rz * ey[2];
        flat[i][0] = a; flat[i][1] = c;
        if (a < amin) amin = a;
        if (a > amax) amax = a;
        if (c < bmin) bmin = c;
        if (c > bmax) bmax = c;
    }
    const int gn = cfg->side * cfg->sub;
    const float ma = 0.5f * (amin + amax), mb = 0.5f * (bmin + bmax), half = 0.5f * cfg->quad_wu, grid = (float)gn / cfg->quad_wu;
    for (int a = 0; a < 3; a++) {
        quad->c[a] = q[a] + ex[a] * ma + ey[a] * mb;
        quad->u[a] = ex[a] * half;
        quad->v[a] = ey[a] * half;
    }
    for (unsigned i = 0; i < nv; i++) {
        flat[i][0] = (flat[i][0] - ma) * grid + 0.5f * (float)gn;
        flat[i][1] = (flat[i][1] - mb) * grid + 0.5f * (float)gn;
    }
    shmap_clear(bits);
    for (unsigned t = 0; t < nt; t++) {
        const uint16_t *x = tris + (size_t)t * tri_stride;
        if (x[0] >= nv || x[1] >= nv || x[2] >= nv) continue;
        shmap_tri(bits, gn, flat[x[0]], flat[x[1]], flat[x[2]]);
    }
    return 1;
}

void shmap_slots_update(shmap_slot_t *slot, unsigned nslots, unsigned target, const uint16_t *cand, const float *dist2, unsigned n, float dt) {
    if (n > nslots) n = nslots;
    const float edge2 = n >= target ? dist2[target - 1] * (SHMAP_HOLD * SHMAP_HOLD) : 1.0e30f;
    unsigned held = 0;
    for (unsigned k = 0; k < nslots; k++) {
        shmap_slot_t *sl = &slot[k];
        if (!sl->used) continue;
        sl->target = 0;
        for (unsigned c = 0; c < n; c++)
            if (cand[c] == sl->placement && (c < target || dist2[c] <= edge2)) { sl->target = 1; held++; break; }
    }
    for (unsigned c = 0; c < n && held < target; c++) {
        int has = 0;
        for (unsigned k = 0; k < nslots; k++) has |= slot[k].used && slot[k].placement == cand[c];
        if (has) continue;
        for (unsigned k = 0; k < nslots; k++)
            if (!slot[k].used) { slot[k] = (shmap_slot_t){ .placement = cand[c], .used = 1, .target = 1 }; held++; break; }
    }
    const float step = dt > 0.0f ? dt * (1.0f / SHMAP_RAMP) : 0.0f;
    for (unsigned k = 0; k < nslots; k++) {
        shmap_slot_t *sl = &slot[k];
        if (!sl->used) continue;
        sl->ramp += sl->target ? step : -step;
        if (sl->ramp > 1.0f) sl->ramp = 1.0f;
        if (sl->ramp <= 0.0f && !sl->target) memset(sl, 0, sizeof(*sl));
    }
}

void shmap_update(shmap_state_t *s, const uint16_t *cand, const float *dist2, unsigned n, float dt) {
    shmap_slots_update(s->slot, SHMAP_SLOTS, SHMAP_TARGET, cand, dist2, n, dt);
}
