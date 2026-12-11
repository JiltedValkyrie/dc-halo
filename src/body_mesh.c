#include "body_mesh.h"

#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define HEADER_BYTES 8
#define BODY_HEADER_BYTES 16
#define REGION_BYTES 12
#define PIECE_BYTES 20

static uint16_t rd16(const uint8_t *p) { uint16_t v; dce_memcpy(&v, p, 2); return v; }
static uint32_t rd32(const uint8_t *p) { uint32_t v; dce_memcpy(&v, p, 4); return v; }

/* The body at byte `off`: its header and table bounds, every piece inside its vertex / triangle arrays, every triangle's corners inside its piece. */
static int parse_body(const uint8_t *data, uint32_t size, uint32_t off, body_mesh_t *b) {
    if (off < HEADER_BYTES || (off & 3u) || off > size || size - off < BODY_HEADER_BYTES) return -1;
    const uint8_t *p = data + off;
    b->coll_tag = rd32(p); b->model_tag = rd32(p + 4);
    dce_memcpy(&b->scale, p + 8, 4);
    b->piece_count = rd16(p + 12); b->region_count = p[14];
    if (!(b->scale > 0.0f && b->scale < 1.0f) || !b->piece_count || !b->region_count || b->region_count > BODY_MESH_MAX_REGIONS) return -1;
    uint32_t tables = BODY_HEADER_BYTES + (uint32_t)b->region_count * REGION_BYTES + (uint32_t)b->piece_count * PIECE_BYTES;
    if (size - off < tables) return -1;
    b->regions = p + BODY_HEADER_BYTES;
    b->pieces = b->regions + b->region_count * REGION_BYTES;
    uint32_t verts = 0, tris = 0;
    for (unsigned i = 0; i < b->piece_count; i++) {   /* the vertex and triangle counts are the ends of the pieces (they are packed in order) */
        const uint8_t *pc = b->pieces + i * PIECE_BYTES;
        uint32_t vend = (uint32_t)rd16(pc + 4) + rd16(pc + 6), tend = (uint32_t)rd16(pc + 8) + rd16(pc + 10);
        if (vend > verts) verts = vend;
        if (tend > tris) tris = tend;
    }
    if (size - off - tables < verts * 6u || size - off - tables - verts * 6u < tris * 4u) return -1;
    b->vertex_count = (uint16_t)verts; b->triangle_count = (uint16_t)tris;
    b->vertices = (const int16_t *)(const void *)(p + tables);   /* tables is a multiple of 4 */
    b->triangles = p + tables + verts * 6u;
    for (unsigned r = 0; r < b->region_count; r++) {
        const uint8_t *rg = b->regions + r * REGION_BYTES;
        if (!rg[1] || rg[1] > BODY_MESH_REGION_PERMS) return -1;
    }
    for (unsigned i = 0; i < b->piece_count; i++) {
        const uint8_t *pc = b->pieces + i * PIECE_BYTES;
        unsigned vcount = rd16(pc + 6), first = rd16(pc + 8), count = rd16(pc + 10);
        if (pc[1] >= b->region_count || pc[2] >= b->regions[pc[1] * REGION_BYTES + 1] || !vcount || vcount > 256) return -1;
        for (unsigned t = first; t < first + count; t++) {
            const uint8_t *tr = b->triangles + t * 4u;
            if (tr[0] >= vcount || tr[1] >= vcount || tr[2] >= vcount) return -1;
        }
    }
    return 0;
}

int body_mesh_load(body_mesh_set_t *set, const uint8_t *data, uint32_t size) {
    dce_memset(set, 0, sizeof(*set));
    if (!data || size < HEADER_BYTES || memcmp(data, "DCBK", 4) || rd16(data + 4) != 1) return -1;
    unsigned count = rd16(data + 6);
    if (size - HEADER_BYTES < count * 4u) return -1;
    for (unsigned i = 0; i < count; i++) {
        uint32_t off = rd32(data + HEADER_BYTES + i * 4u);
        body_mesh_t b;
        if (off && parse_body(data, size, off, &b) < 0) return -1;
    }
    set->data = data; set->size = size; set->body_count = (uint16_t)count;
    return 0;
}

int body_mesh_body(const body_mesh_set_t *set, unsigned index, body_mesh_t *out) {
    if (!set || !set->data || index >= set->body_count) return 0;
    uint32_t off = rd32(set->data + HEADER_BYTES + index * 4u);
    return off && parse_body(set->data, set->size, off, out) == 0;
}

static const uint8_t *body_header(const body_mesh_set_t *set, unsigned index) {
    uint32_t off = rd32(set->data + HEADER_BYTES + index * 4u);
    return off ? set->data + off : NULL;   /* body_mesh_load parsed every body */
}

unsigned body_mesh_shield_swaps(const body_mesh_set_t *set, int index, uint32_t model_tag, uint8_t region[], uint8_t perm[], unsigned max) {
    if (!set || !set->data) return 0;
    const uint8_t *p = NULL;
    if (index >= 0) {
        if ((unsigned)index < set->body_count) p = body_header(set, (unsigned)index);
        if (p && rd32(p + 4) != model_tag) p = NULL;
    } else {
        for (unsigned i = 0; i < set->body_count && !p; i++) {
            const uint8_t *q = body_header(set, i);
            if (q && rd32(q + 4) == model_tag) p = q;
        }
    }
    if (!p) return 0;
    unsigned n = 0;
    for (unsigned r = 0; r < p[14] && n < max; r++) {
        const uint8_t *rg = p + BODY_HEADER_BYTES + r * REGION_BYTES;
        if ((rg[2] & BODY_MESH_SHIELD_SWAP) && rg[1] > 1 && rg[0] != BODY_MESH_NONE && rg[5] != BODY_MESH_NONE) {   /* damage.c:2682-2686 */
            region[n] = rg[0];
            perm[n] = rg[5];
            n++;
        }
    }
    return n;
}

void body_mesh_choose_permutations(const body_mesh_t *b, const uint8_t *render_perm_of_region, int shield_down, uint8_t perm[]) {
    for (unsigned r = 0; r < b->region_count; r++) {
        const uint8_t *rg = b->regions + r * REGION_BYTES;
        uint8_t chosen = 0;
        uint8_t want = rg[0] != BODY_MESH_NONE && render_perm_of_region ? render_perm_of_region[r] : BODY_MESH_NONE;
        for (unsigned k = 0; want != BODY_MESH_NONE && k < rg[1]; k++)
            if (rg[4 + k] == want) { chosen = (uint8_t)k; break; }
        if ((rg[2] & BODY_MESH_SHIELD_SWAP) && shield_down && rg[1] > 1)   /* damage.c:2682-2686: region_permutations = !active */
            chosen = 1;
        perm[r] = chosen;
    }
}

/* origin + t * dir into the node frame of m (columns c0 c1 c2, position c3; a uniform scale s: the inverse of the linear part is its
 * transpose / s^2). t keeps its meaning: the local ray is the image of the same line, parametrised the same way. */
static void ray_to_node(const float m[12], const float o[3], const float d[3], shz_vec3_t *lo, shz_vec3_t *ld) {
    shz_vec3_t c0 = shz_vec3_init(m[0], m[1], m[2]), c1 = shz_vec3_init(m[3], m[4], m[5]), c2 = shz_vec3_init(m[6], m[7], m[8]);
    float s2 = shz_vec3_dot(c0, c0);
    float inv = s2 > 1e-12f ? shz_invf(s2) : 0.0f;
    shz_vec3_t rel = shz_vec3_init(o[0] - m[9], o[1] - m[10], o[2] - m[11]), dir = shz_vec3_init(d[0], d[1], d[2]);
    *lo = shz_vec3_scale(shz_vec3_init(shz_vec3_dot(c0, rel), shz_vec3_dot(c1, rel), shz_vec3_dot(c2, rel)), inv);
    *ld = shz_vec3_scale(shz_vec3_init(shz_vec3_dot(c0, dir), shz_vec3_dot(c1, dir), shz_vec3_dot(c2, dir)), inv);
}

int body_mesh_ray(const body_mesh_t *b, const uint8_t perm[], body_mesh_node_fn node_matrix, void *user,
                  const float origin[3], const float dir[3], float t_max, float *t_hit) {
    int best = -1;
    float best_t = t_max;
    int have_node = -1;
    shz_vec3_t lo = shz_vec3_init(0.0f, 0.0f, 0.0f), ld = lo;
    for (unsigned i = 0; i < b->piece_count; i++) {
        const uint8_t *pc = b->pieces + i * PIECE_BYTES;
        if (pc[2] != perm[pc[1]]) continue;
        if (have_node != pc[0]) {
            float m[12];
            if (!node_matrix(user, pc[0], m)) continue;
            ray_to_node(m, origin, dir, &lo, &ld);
            have_node = pc[0];
        }
        const float s = b->scale;
        {   /* the piece's bounding sphere: |lo + t ld - c|^2 = r^2 has no root -> the ray passes it (ld is not unit: a = ld.ld) */
            int16_t c16[3];
            dce_memcpy(c16, pc + 12, 6);
            float r = rd16(pc + 18) * s;
            shz_vec3_t oc = shz_vec3_sub(lo, shz_vec3_init(c16[0] * s, c16[1] * s, c16[2] * s));
            float a = shz_vec3_dot(ld, ld), bq = shz_vec3_dot(oc, ld), cq = shz_vec3_dot(oc, oc) - r * r;
            if (bq * bq - a * cq < 0.0f) continue;
        }
        const int16_t *v = b->vertices + rd16(pc + 4) * 3u;
        unsigned first = rd16(pc + 8), count = rd16(pc + 10);
        for (unsigned t = first; t < first + count; t++) {
            const uint8_t *tr = b->triangles + t * 4u;
            const int16_t *a = v + tr[0] * 3u, *bb = v + tr[1] * 3u, *c = v + tr[2] * 3u;
            shz_vec3_t va = shz_vec3_init(a[0] * s, a[1] * s, a[2] * s);
            shz_vec3_t e1 = shz_vec3_sub(shz_vec3_init(bb[0] * s, bb[1] * s, bb[2] * s), va);
            shz_vec3_t e2 = shz_vec3_sub(shz_vec3_init(c[0] * s, c[1] * s, c[2] * s), va);
            shz_vec3_t pv = shz_vec3_cross(ld, e2);
            float det = shz_vec3_dot(e1, pv);
            if (det > -1e-12f && det < 1e-12f) continue;   /* parallel (or a zero length ray): no hit, never a division by 0; both faces count */
            float inv = shz_invf(det);
            shz_vec3_t tv = shz_vec3_sub(lo, va);
            float u = shz_vec3_dot(tv, pv) * inv;
            if (u < 0.0f || u > 1.0f) continue;
            shz_vec3_t qv = shz_vec3_cross(tv, e1);
            float w = shz_vec3_dot(ld, qv) * inv;
            if (w < 0.0f || u + w > 1.0f) continue;
            float hit = shz_vec3_dot(e2, qv) * inv;
            if (hit > 0.0f && hit < best_t) { best_t = hit; best = tr[3]; }
        }
    }
    if (best >= 0 && t_hit) *t_hit = best_t;
    return best;
}
