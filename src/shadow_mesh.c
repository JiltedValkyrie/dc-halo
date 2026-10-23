/* Mesh shadow volumes (src/shadow_mesh.h for the trace, the Brooks derivation and the adaptation). */
#include "shadow_mesh.h"

#include <string.h>

#include <sh4zam/shz_sh4zam.h>

void sm_begin(sm_t *s) {
    s->nv = s->nt = s->ne = 0;
    s->nvol = s->full = 0;
    memset(s->weld, 0xFF, sizeof(s->weld));   /* -1: empty */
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
            s->weld[h] = (int16_t)s->nv;
            return s->nv++;
        }
        if (memcmp(s->key[id], key, 12) == 0)
            return id;
    }
    s->full = 1;
    return -1;
}

int sm_triangle(sm_t *s, unsigned a, unsigned b, unsigned c, unsigned group) {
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

unsigned sm_volumes(sm_t *s) {
    s->ne = s->nvol = 0;
    if (s->full || !s->nt) return 0;
    unsigned count[256] = { 0 };
    for (unsigned t = 0; t < s->nt; t++) count[s->group[t]]++;
    unsigned start[256], groups = 0;
    for (unsigned g = 0, at = 0; g < 256; g++) {
        start[g] = at;
        at += count[g];
        groups += count[g] != 0;
    }
    if (groups > SM_MAX_VOLUMES) { s->full = 1; return 0; }
    for (unsigned t = 0; t < s->nt; t++)   /* stable by group */
        memcpy(s->vtri[start[s->group[t]]++], s->tri[t], 6);
    /* a node's inner edge carries two sides to the same apex that cancel in the volume's crossing count: only the edges its triangles use an odd number of
     * times (the node's boundary, a seam to another node or a hole) get one */
    memset(edge_slot, 0, sizeof(edge_slot));
    unsigned first = 0, v = 0;
    for (unsigned g = 0; g < 256; g++) {
        if (!count[g]) continue;
        for (unsigned i = first; i < first + count[g]; i++)
            for (int k = 0; k < 3; k++) {
                unsigned a = s->vtri[i][k], b = s->vtri[i][(k + 1) % 3];
                if (a > b) { unsigned x = a; a = b; b = x; }
                const unsigned slot = edge_find(a, b, g);
                if (edge_slot[slot].n < 253) edge_slot[slot].n++;
            }
        s->vol[v].group = (uint8_t)g;
        s->vol[v].tri0 = (uint16_t)first;
        s->vol[v].tri_n = (uint16_t)count[g];
        s->vol[v].edge0 = s->ne;
        for (unsigned i = first; i < first + count[g]; i++)
            for (int k = 0; k < 3; k++) {
                const unsigned ea = s->vtri[i][k], eb = s->vtri[i][(k + 1) % 3];
                unsigned a = ea, b = eb;
                if (a > b) { unsigned x = a; a = b; b = x; }
                const unsigned slot = edge_find(a, b, g);
                if (!(edge_slot[slot].n & 1)) continue;
                edge_slot[slot].n = 254;   /* one side for the edge, even if three triangles share it (even and non-zero: the slot stays taken) */
                if (s->ne >= SM_MAX_EDGES) { s->full = 1; s->ne = 0; return 0; }
                s->edge[s->ne][0] = (uint16_t)ea;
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
    return vol < s->nvol ? (unsigned)s->vol[vol].tri_n + s->vol[vol].edge_n : 0u;
}

unsigned sm_screen_volume(const sm_t *s, unsigned vol, const float (*scr)[3], const float apex[3], float (*out)[3][3]) {
    if (vol >= s->nvol) return 0;
    unsigned n = 0;
    const unsigned t0 = s->vol[vol].tri0, tn = s->vol[vol].tri_n, e0 = s->vol[vol].edge0, en = s->vol[vol].edge_n;
    for (unsigned i = t0; i < t0 + tn; i++, n++)
        for (int k = 0; k < 3; k++) memcpy(out[n][k], scr[s->vtri[i][k]], 12);
    for (unsigned i = e0; i < e0 + en; i++, n++) {   /* Ren_ShadowStrips' (edge, fShadowX / fShadowY / fShadowZ) triangle */
        memcpy(out[n][0], scr[s->edge[i][0]], 12);
        memcpy(out[n][1], scr[s->edge[i][1]], 12);
        memcpy(out[n][2], apex, 12);
    }
    return n;
}

void sm_apex(const float from[2], float dx, float dy, float ref_inv_w, float apex[3]) {
    const float len2 = dx * dx + dy * dy;
    if (!(len2 > 1e-6f)) { dx = 0.0f; dy = 1.0f; }   /* the light along the view axis: straight down the screen, as Brooks always does */
    else { const float inv = shz_inv_sqrtf(len2); dx *= inv; dy *= inv; }
    apex[0] = from[0] + dx * SM_APEX_REACH;
    apex[1] = from[1] + dy * SM_APEX_REACH;
    apex[2] = ref_inv_w;
}
