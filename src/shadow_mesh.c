/* Mesh shadow volumes (src/shadow_mesh.h for the trace and the adaptation). */
#include "shadow_mesh.h"

#include <string.h>

#include <sh4zam/shz_sh4zam.h>

#include "shadow.h"

static shz_vec3_t v3(const float p[3]) { return shz_vec3_init(p[0], p[1], p[2]); }
static void put(float out[3], shz_vec3_t v) { out[0] = v.x; out[1] = v.y; out[2] = v.z; }

void sm_begin(sm_t *s) {
    sm_begin_cell(s, 0.0f);
}

void sm_begin_cell(sm_t *s, float cell) {
    s->nv = s->nt = s->nlit = s->ne = 0;
    s->nvol = s->full = 0;
    s->cell = cell > 0.0f ? cell : 0.0f;
    memset(s->weld, 0xFF, sizeof(s->weld));   /* -1: empty */
    if (s->cell > 0.0f) memset(s->tslot, 0xFF, sizeof(s->tslot));
}

float sm_cell_size(unsigned level, float unit) {
    static const float frac[SM_CELL_LEVELS] = { 0.0f, 0.16f, 0.25f, 0.35f, 0.5f, 0.7f, 1.0f, 1.4f };   /* x the largest node sphere: Keyes' 0.09 wu gives 1.4 to 13 cm, the cells measured to fit his 317 triangles at 3 to 4.5 cm */
    return level < SM_CELL_LEVELS && unit > 0.0f ? frac[level] * unit : 0.0f;
}

void sm_cell_key(float cell, unsigned node, const float p[3], float key[3]) {
    if (!(cell > 0.0f)) { memcpy(key, p, 12); return; }
    const float inv = shz_invf(cell);
    for (int a = 0; a < 3; a++) {
        const float x = p[a] * inv;
        key[a] = shz_floorf(x < -4000.0f ? -4000.0f : x > 4000.0f ? 4000.0f : x);   /* clamped before the floor: a wild position must not overflow it */
    }
    key[2] += (float)(node & 63u) * 8192.0f;   /* a node owns its own cells: a limb never merges into the body it touches */
}

static unsigned weld_hash(const float key[3]) {
    uint32_t b[3];
    memcpy(b, key, sizeof(b));
    return (b[0] * 73856093u ^ b[1] * 19349663u ^ b[2] * 83492791u) & (SM_WELD_SLOTS - 1);
}

int sm_vertex(sm_t *s, const float key[3], const float view[3]) {
    unsigned h = weld_hash(key);
    for (unsigned probe = 0; probe < SM_WELD_SLOTS; probe++, h = (h + 1) & (SM_WELD_SLOTS - 1)) {
        const int id = s->weld[h];
        if (id < 0) {
            if (s->nv >= SM_MAX_VERTS) { s->full = 1; return -1; }
            memcpy(s->key[s->nv], key, 12);
            memcpy(s->v[s->nv], view, 12);
            s->cnt[s->nv] = 1;
            s->weld[h] = (int16_t)s->nv;
            return s->nv++;
        }
        if (memcmp(s->key[id], key, 12) == 0) {
            if (s->cell > 0.0f && s->cnt[id] < 255) {   /* a cluster stands at the mean of its members */
                const float w = shz_invf((float)(s->cnt[id] + 1u));
                for (int a = 0; a < 3; a++) s->v[id][a] += (view[a] - s->v[id][a]) * w;
                s->cnt[id]++;
            }
            return id;
        }
    }
    s->full = 1;
    return -1;
}

int sm_triangle(sm_t *s, unsigned a, unsigned b, unsigned c, unsigned group) {
    if (s->cell > 0.0f) {   /* clustered: a flat triangle goes, and so does a repeat of one (the same corners in the same winding: it would cancel its twin in the volume's crossing count) */
        if (a == b || b == c || a == c) return 1;
        while (a > b || a > c) { const unsigned t = a; a = b; b = c; c = t; }   /* the smallest corner first, the winding kept */
        unsigned h = (a * 73856093u ^ b * 19349663u ^ c * 83492791u) & (SM_TRI_SLOTS - 1);
        for (int id; (id = s->tslot[h]) >= 0; h = (h + 1) & (SM_TRI_SLOTS - 1))
            if (s->tri[id][0] == a && s->tri[id][1] == b && s->tri[id][2] == c) return 1;
        if (s->nt < SM_MAX_TRIS) s->tslot[h] = (int16_t)s->nt;
    }
    if (s->nt >= SM_MAX_TRIS) { s->full = 1; return 0; }
    s->tri[s->nt][0] = (uint16_t)a; s->tri[s->nt][1] = (uint16_t)b; s->tri[s->nt][2] = (uint16_t)c;
    s->group[s->nt++] = (uint8_t)group;
    return 1;
}

static struct { uint16_t a, b; uint8_t group, n; } edge_slot[SM_EDGE_SLOTS];

/* The slot of the edge (a, b) of `group` (a < b), inserting it at count 0 when new. */
static unsigned edge_find(unsigned a, unsigned b, unsigned group) {
    unsigned h = (a * 73856093u ^ b * 19349663u ^ group * 83492791u) & (SM_EDGE_SLOTS - 1);
    while (edge_slot[h].n && !(edge_slot[h].a == a && edge_slot[h].b == b && edge_slot[h].group == group))
        h = (h + 1) & (SM_EDGE_SLOTS - 1);
    edge_slot[h].a = (uint16_t)a; edge_slot[h].b = (uint16_t)b; edge_slot[h].group = (uint8_t)group;
    return h;
}

unsigned sm_light(sm_t *s, const float dir[3]) {
    s->nlit = s->ne = s->nvol = 0;
    if (s->full) return 0;
    const shz_vec3_t d = v3(dir);
    /* the lit triangles: (b - a) x (c - a) points away from a viewer the triangle faces (level.c back_facing), so a light's front is where it runs WITH the vector */
    uint16_t order[SM_MAX_LIT];
    unsigned count[256] = { 0 };
    unsigned nlit = 0;
    for (unsigned t = 0; t < s->nt; t++) {
        const shz_vec3_t a = v3(s->v[s->tri[t][0]]), b = v3(s->v[s->tri[t][1]]), c = v3(s->v[s->tri[t][2]]);
        const shz_vec3_t n = shz_vec3_cross(shz_vec3_sub(b, a), shz_vec3_sub(c, a));
        if (!(shz_vec3_dot(n, d) > 1e-9f)) continue;
        if (nlit >= SM_MAX_LIT) { s->full = 1; return 0; }
        order[nlit++] = (uint16_t)t;
        count[s->group[t]]++;
    }
    if (!nlit) return 0;
    unsigned start[256], groups = 0;
    for (unsigned g = 0, at = 0; g < 256; g++) {
        start[g] = at;
        at += count[g];
        groups += count[g] != 0;
    }
    if (groups > SM_MAX_VOLUMES) { s->full = 1; return 0; }
    for (unsigned i = 0; i < nlit; i++) {   /* stable by group */
        const unsigned t = order[i];
        memcpy(s->lit[start[s->group[t]]++], s->tri[t], 6);
    }
    s->nlit = (uint16_t)nlit;
    /* the walls: an edge of the lit triangles of one group that only one of them uses (its neighbour is unlit, in another group, or missing) */
    memset(edge_slot, 0, sizeof(edge_slot));
    unsigned first = 0, v = 0;
    for (unsigned g = 0; g < 256; g++) {   /* lit[] is grouped: walk it by group */
        if (!count[g]) continue;
        for (unsigned i = first; i < first + count[g]; i++)
            for (int k = 0; k < 3; k++) {
                unsigned a = s->lit[i][k], b = s->lit[i][(k + 1) % 3];
                if (a > b) { unsigned x = a; a = b; b = x; }
                const unsigned slot = edge_find(a, b, g);
                if (edge_slot[slot].n < 255) edge_slot[slot].n++;
            }
        s->vol[v].group = (uint8_t)g;
        s->vol[v].lit0 = (uint16_t)first;
        s->vol[v].lit_n = (uint16_t)count[g];
        s->vol[v].edge0 = s->ne;
        for (unsigned i = first; i < first + count[g]; i++)
            for (int k = 0; k < 3; k++) {
                const unsigned ea = s->lit[i][k], eb = s->lit[i][(k + 1) % 3];
                unsigned a = ea, b = eb;
                if (a > b) { unsigned x = a; a = b; b = x; }
                const unsigned slot = edge_find(a, b, g);
                if (edge_slot[slot].n != 1) continue;
                if (s->ne >= SM_MAX_EDGES) { s->full = 1; s->nlit = s->ne = 0; return 0; }
                s->edge[s->ne][0] = (uint16_t)ea;   /* in the lit triangle's own direction: extrude winds the wall to match */
                s->edge[s->ne][1] = (uint16_t)eb;
                s->ne++;
            }
        s->vol[v].edge_n = (uint16_t)(s->ne - s->vol[v].edge0);
        first += count[g];
        v++;
    }
    s->nvol = (uint8_t)v;
    return v;
}

unsigned sm_volume_tris(const sm_t *s, unsigned vol) {
    return vol < s->nvol ? 2u * (s->vol[vol].lit_n + s->vol[vol].edge_n) : 0u;
}

unsigned sm_extrude(const sm_t *s, unsigned vol, const float dir[3], const float point[3], const float normal[3], float (*out)[3][3]) {
    if (vol >= s->nvol) return 0;
    const shz_vec3_t d = v3(dir), p = v3(point), n = v3(normal);
    const float facing = -shz_vec3_dot(d, n);
    if (!(facing > SHADOW_MIN_FACING)) return 0;
    const float inv = shz_invf(facing);
    float top[SM_MAX_VERTS][3], drop[SM_MAX_VERTS][3];   /* per vertex, made on first use (NaN-free: marked by a flag) */
    uint8_t made[SM_MAX_VERTS];
    memset(made, 0, s->nv);
    #define MAKE(id) do { if (!made[id]) { \
        const shz_vec3_t vv = v3(s->v[id]); \
        float t = shz_vec3_dot(shz_vec3_sub(p, vv), n) * -inv;   /* the vertex to the plane along dir */ \
        if (t < SM_BIAS) t = SM_BIAS; \
        put(top[id], shz_vec3_add(vv, shz_vec3_scale(d, SM_BIAS))); \
        put(drop[id], shz_vec3_add(vv, shz_vec3_scale(d, t + SM_MARGIN * inv))); \
        made[id] = 1; } } while (0)
    unsigned n_out = 0;
    const unsigned l0 = s->vol[vol].lit0, ln = s->vol[vol].lit_n, e0 = s->vol[vol].edge0, en = s->vol[vol].edge_n;
    for (unsigned i = l0; i < l0 + ln; i++) {
        const unsigned a = s->lit[i][0], b = s->lit[i][1], c = s->lit[i][2];
        MAKE(a); MAKE(b); MAKE(c);
        memcpy(out[n_out][0], top[a], 12); memcpy(out[n_out][1], top[b], 12); memcpy(out[n_out][2], top[c], 12); n_out++;
        memcpy(out[n_out][0], drop[a], 12); memcpy(out[n_out][1], drop[c], 12); memcpy(out[n_out][2], drop[b], 12); n_out++;
    }
    for (unsigned i = e0; i < e0 + en; i++) {
        const unsigned a = s->edge[i][0], b = s->edge[i][1];
        MAKE(a); MAKE(b);
        memcpy(out[n_out][0], top[b], 12); memcpy(out[n_out][1], top[a], 12); memcpy(out[n_out][2], drop[a], 12); n_out++;
        memcpy(out[n_out][0], top[b], 12); memcpy(out[n_out][1], drop[a], 12); memcpy(out[n_out][2], drop[b], 12); n_out++;
    }
    #undef MAKE
    return n_out;
}

unsigned sm_prisms(const sm_t *s, unsigned vol, const float dir[3], const float point[3], const float normal[3], int flat, float (*out)[3][3]) {
    if (vol >= s->nvol) return 0;
    const shz_vec3_t d = v3(dir), p = v3(point), n = v3(normal);
    const float facing = -shz_vec3_dot(d, n);
    if (!(facing > SHADOW_MIN_FACING)) return 0;
    const float inv = shz_invf(facing);
    const shz_vec3_t up = shz_vec3_scale(n, SM_FLAT_TOP), down = shz_vec3_scale(n, -SM_MARGIN);
    float top[SM_MAX_VERTS][3], drop[SM_MAX_VERTS][3];
    uint8_t made[SM_MAX_VERTS];
    memset(made, 0, s->nv);
    #define MAKE(id) do { if (!made[id]) { \
        const shz_vec3_t vv = v3(s->v[id]); \
        float t = shz_vec3_dot(shz_vec3_sub(p, vv), n) * -inv;   /* the vertex to the plane along dir */ \
        if (flat) { \
            const shz_vec3_t on = shz_vec3_add(vv, shz_vec3_scale(d, t)); \
            put(top[id], shz_vec3_add(on, up)); \
            put(drop[id], shz_vec3_add(on, down)); \
        } else { \
            if (t < SM_BIAS) t = SM_BIAS; \
            put(top[id], shz_vec3_add(vv, shz_vec3_scale(d, SM_BIAS))); \
            put(drop[id], shz_vec3_add(vv, shz_vec3_scale(d, t + SM_MARGIN * inv))); \
        } \
        made[id] = 1; } } while (0)
    #define TRI(o, x, y, z) do { memcpy(out[o][0], x, 12); memcpy(out[o][1], y, 12); memcpy(out[o][2], z, 12); } while (0)
    unsigned n_out = 0;
    const unsigned l0 = s->vol[vol].lit0, ln = s->vol[vol].lit_n;
    for (unsigned i = l0; i < l0 + ln; i++) {
        const unsigned a = s->lit[i][0], b = s->lit[i][1], c = s->lit[i][2];
        MAKE(a); MAKE(b); MAKE(c);
        TRI(n_out, top[a], top[b], top[c]); n_out++;
        TRI(n_out, drop[a], drop[c], drop[b]); n_out++;
        const unsigned ring[4] = { a, b, c, a };
        for (int k = 0; k < 3; k++) {   /* the three walls: edge (u, w) from the top cap down to the bottom one */
            const unsigned u = ring[k], w = ring[k + 1];
            TRI(n_out, top[w], top[u], drop[u]); n_out++;
            TRI(n_out, top[w], drop[u], drop[w]); n_out++;
        }
    }
    #undef TRI
    #undef MAKE
    return n_out;
}

unsigned sm_flatten(const sm_t *s, unsigned vol, const float dir[3], const float point[3], const float normal[3], float (*out)[3][3]) {
    if (vol >= s->nvol) return 0;
    const shz_vec3_t d = v3(dir), p = v3(point), n = v3(normal);
    const float facing = -shz_vec3_dot(d, n);
    if (!(facing > SHADOW_MIN_FACING)) return 0;
    const float inv = shz_invf(facing);
    const shz_vec3_t up = shz_vec3_scale(n, SM_FLAT_TOP), down = shz_vec3_scale(n, -SM_MARGIN);
    float top[SM_MAX_VERTS][3], drop[SM_MAX_VERTS][3];
    uint8_t made[SM_MAX_VERTS];
    memset(made, 0, s->nv);
    #define MAKE(id) do { if (!made[id]) { \
        const shz_vec3_t vv = v3(s->v[id]); \
        const float t = shz_vec3_dot(shz_vec3_sub(p, vv), n) * -inv;   /* the vertex to the plane along dir (negative: it stands under it) */ \
        const shz_vec3_t on = shz_vec3_add(vv, shz_vec3_scale(d, t)); \
        put(top[id], shz_vec3_add(on, up)); \
        put(drop[id], shz_vec3_add(on, down)); \
        made[id] = 1; } } while (0)
    unsigned n_out = 0;
    const unsigned l0 = s->vol[vol].lit0, ln = s->vol[vol].lit_n, e0 = s->vol[vol].edge0, en = s->vol[vol].edge_n;
    for (unsigned i = l0; i < l0 + ln; i++) {
        const unsigned a = s->lit[i][0], b = s->lit[i][1], c = s->lit[i][2];
        MAKE(a); MAKE(b); MAKE(c);
        memcpy(out[n_out][0], top[a], 12); memcpy(out[n_out][1], top[b], 12); memcpy(out[n_out][2], top[c], 12); n_out++;
        memcpy(out[n_out][0], drop[a], 12); memcpy(out[n_out][1], drop[c], 12); memcpy(out[n_out][2], drop[b], 12); n_out++;
    }
    for (unsigned i = e0; i < e0 + en; i++) {
        const unsigned a = s->edge[i][0], b = s->edge[i][1];
        MAKE(a); MAKE(b);
        memcpy(out[n_out][0], top[b], 12); memcpy(out[n_out][1], top[a], 12); memcpy(out[n_out][2], drop[a], 12); n_out++;
        memcpy(out[n_out][0], top[b], 12); memcpy(out[n_out][1], drop[a], 12); memcpy(out[n_out][2], drop[b], 12); n_out++;
    }
    #undef MAKE
    return n_out;
}
