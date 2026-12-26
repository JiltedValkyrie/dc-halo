#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "vehcoll.h"
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

#define VEHCOLL_SURF_SLOTS 16   /* the parts of a few ships: half the scenery cache (BIPMOVE_OBJECT_SURF_SLOTS) */
#define VEHCOLL_LEAF_SLOTS 8

void vehcoll_free(vehcoll_t *vc) {
    if (!vc) return;
    if (vc->bsps) for (uint32_t i = 0; i < vc->part_count; i++) bipmove_free(&vc->bsps[i]);
    free(vc->bsps); free(vc->models); bipmove_cache_free(vc->cache); free(vc->pak); free(vc->feat); free(vc->box); free(vc->reach);
    dce_memset(vc, 0, sizeof(*vc));
}

int vehcoll_init(vehcoll_t *vc, uint8_t *pak, size_t pak_size, uint8_t *feat, size_t feat_size, uint32_t type_count) {
    dce_memset(vc, 0, sizeof(*vc));
    vc->pak = pak; vc->feat = feat;
    uint32_t h[4] = { 0, 0, 0, 0 }, f[4] = { 0, 0, 0, 0 };
    int ok = pak && feat && pak_size >= 16 && feat_size >= 16;
    if (ok) { dce_memcpy(h, pak, 16); dce_memcpy(f, feat, 16); }
    ok = ok && !memcmp(pak, "DCVC", 4) && h[1] == 1 && h[2] == type_count && 16 + (size_t)type_count * 8 <= pak_size;
    uint32_t parts = 0;
    const vehcoll_type_t *types = ok ? (const vehcoll_type_t *)(pak + 16) : NULL;
    for (uint32_t i = 0; ok && i < type_count; i++) {   /* rows of one coll tag share parts: the part count is the furthest end */
        ok = types[i].part_count <= 64 && types[i].first_part <= 4096;
        if (ok && types[i].first_part + types[i].part_count > parts) parts = types[i].first_part + types[i].part_count;
    }
    const size_t table = 16 + (size_t)type_count * 8;
    ok = ok && table + (size_t)parts * sizeof(vehcoll_part_t) <= pak_size;
    ok = ok && !memcmp(feat, "DCOF", 4) && f[1] == 1 && f[2] == parts && 16 + (size_t)parts * 8 <= feat_size;
    const vehcoll_part_t *rows = ok ? (const vehcoll_part_t *)(pak + table) : NULL;
    for (uint32_t i = 0; ok && i < parts; i++) ok = rows[i].offset % 16 == 0 && rows[i].offset <= pak_size && rows[i].size <= pak_size - rows[i].offset;
    vc->bsps = ok && parts ? calloc(parts, sizeof(*vc->bsps)) : NULL;
    vc->models = ok && parts ? calloc(parts, sizeof(*vc->models)) : NULL;
    vc->cache = ok && parts ? bipmove_cache_new(VEHCOLL_SURF_SLOTS, VEHCOLL_LEAF_SLOTS) : NULL;
    if (ok && parts && (!vc->bsps || !vc->cache || !vc->models)) ok = 0;
    uint32_t done = 0;
    for (; ok && done < parts; done++) {
        uint32_t row[2];
        dce_memcpy(row, feat + 16 + 8 * done, 8);
        ok = row[0] % 4 == 0 && row[0] <= feat_size && row[1] <= feat_size - row[0] &&
             bipmove_part_init(&vc->bsps[done], pak + rows[done].offset, rows[done].size, feat + row[0], row[1], vc->cache, done * 3u + 1u) == 0;
        if (ok && coll_model_parse(pak + rows[done].offset, rows[done].size, &vc->models[done])) dce_memset(&vc->models[done], 0, sizeof(vc->models[done]));   /* no tree: vehcoll_trace skips it */
    }
    vc->part_count = done;
    vc->box = ok ? calloc(type_count ? type_count : 1, sizeof(*vc->box)) : NULL;
    vc->reach = ok ? calloc(type_count ? type_count : 1, sizeof(*vc->reach)) : NULL;
    if (!vc->box || !vc->reach) ok = 0;
    if (!ok) { vehcoll_free(vc); return -1; }
    vc->types = types; vc->parts = rows; vc->type_count = type_count; vc->part_count = parts;
    for (uint32_t t = 0; t < type_count; t++) {
        float *b = vc->box[t];
        for (uint32_t j = 0; j < types[t].part_count; j++) {
            const vehcoll_part_t *p = &rows[types[t].first_part + j];
            for (int k = 0; k < 3; k++) {
                if (!j || p->lo[k] < b[k]) b[k] = p->lo[k];
                if (!j || p->hi[k] > b[3 + k]) b[3 + k] = p->hi[k];
            }
        }
        const shz_vec3_t far = shz_vec3_init(shz_fmaxf(shz_fabsf(b[0]), shz_fabsf(b[3])), shz_fmaxf(shz_fabsf(b[1]), shz_fabsf(b[4])), shz_fmaxf(shz_fabsf(b[2]), shz_fabsf(b[5])));
        vc->reach[t] = shz_vec3_magnitude(far);
    }
    return 0;
}

static uint8_t *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = n >= 16 ? memalign(32, (size_t)n) : NULL;
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
    fclose(f);
    *size = buf ? (size_t)n : 0;
    return buf;
}

int vehcoll_load(vehcoll_t *vc, const char *pak_path, const char *feat_path, uint32_t type_count) {
    size_t ps = 0, fs = 0;
    uint8_t *pak = read_file(pak_path, &ps), *feat = read_file(feat_path, &fs);
    return vehcoll_init(vc, pak, ps, feat, fs, type_count);
}

size_t vehcoll_bytes(const vehcoll_t *vc) {
    if (!vc || !vc->pak) return 0;
    uint32_t pak_end = 16 + vc->type_count * 8 + vc->part_count * (uint32_t)sizeof(vehcoll_part_t), feat_end = 16 + vc->part_count * 8;
    for (uint32_t i = 0; i < vc->part_count; i++) {
        uint32_t row[2];
        dce_memcpy(row, vc->feat + 16 + 8 * i, 8);
        if (vc->parts[i].offset + vc->parts[i].size > pak_end) pak_end = vc->parts[i].offset + vc->parts[i].size;
        if (row[0] + row[1] > feat_end) feat_end = row[0] + row[1];
    }
    return (size_t)pak_end + feat_end + vc->part_count * sizeof(bipmove_bsp_t) + (vc->part_count ? bipmove_cache_bytes(VEHCOLL_SURF_SLOTS, VEHCOLL_LEAF_SLOTS) : 0);
}

/* The parts of one solid vehicle that a sphere reaches, posed (vehcoll_gather's body). */
static int gather_one(const vehcoll_t *vc, const vehicle_t *v, const vehicle_defs_t *defs, shz_vec3_t c, float radius, bipmove_object_t *out, int count, int cap) {
    if (!v->created || v->parent || vehicle_outside_bsp(v) || !vehicle_collideable(v) || v->type >= vc->type_count || v->type >= defs->type_count) return count;
    const vehcoll_type_t *t = &vc->types[v->type];
    if (!t->part_count) return count;
    {
        float w[12];   /* model -> world */
        vehicle_model_matrix(defs, v, w);
        const shz_vec3_t origin = shz_vec3_init(w[3], w[7], w[11]);
        const float reach = vc->reach[v->type] + radius;
        if (shz_vec3_distance_sqr(c, origin) > reach * reach) return count;
        shz_mat3x3_t R;
        for (int k = 0; k < 3; k++) R.col[k] = shz_vec3_init(w[k], w[4 + k], w[8 + k]);
        const shz_vec3_t local = shz_mat3x3_transform_vec3_transpose(&R, shz_vec3_sub(c, origin));   /* the sphere centre in the model frame */
        for (uint32_t j = 0; j < t->part_count && count < cap; j++) {
            const uint32_t pi = t->first_part + j;
            const vehcoll_part_t *p = &vc->parts[pi];
            if (local.x + radius < p->lo[0] || local.x - radius > p->hi[0] || local.y + radius < p->lo[1] || local.y - radius > p->hi[1] ||
                local.z + radius < p->lo[2] || local.z - radius > p->hi[2]) continue;
            bipmove_object_t *o = &out[count++];
            /* world -> node = P (R^T (x - origin)): the rows of A = P3 R^T are R . (row r of P3); the translation P.t - A . origin */
            float a[3][3];
            for (int r = 0; r < 3; r++) {
                shz_vec3_t row = shz_mat3x3_transform_vec3(&R, shz_vec3_init(p->to_node[r * 4], p->to_node[r * 4 + 1], p->to_node[r * 4 + 2]));
                a[r][0] = row.x; a[r][1] = row.y; a[r][2] = row.z;
                o->to_node[r * 4] = row.x; o->to_node[r * 4 + 1] = row.y; o->to_node[r * 4 + 2] = row.z;
                o->to_node[r * 4 + 3] = p->to_node[r * 4 + 3] - shz_vec3_dot(row, origin);
            }
            for (int r = 0; r < 3; r++) {   /* its rigid inverse */
                o->to_world[r * 4] = a[0][r]; o->to_world[r * 4 + 1] = a[1][r]; o->to_world[r * 4 + 2] = a[2][r];
                o->to_world[r * 4 + 3] = -shz_vec3_dot(shz_vec3_init(a[0][r], a[1][r], a[2][r]), shz_vec3_init(o->to_node[3], o->to_node[7], o->to_node[11]));
            }
            o->part = &vc->bsps[pi];
            o->scale = 1.0f;
        }
    }
    return count;
}

int vehcoll_gather(const vehcoll_t *vc, const vehicles_t *vs, const vehicle_defs_t *defs, const float center[3], float radius, int ignore,
                   bipmove_object_t *out, int count, int cap) {
    if (!vc || !vc->part_count || !vs || !defs) return count;
    const shz_vec3_t c = shz_vec3_init(center[0], center[1], center[2]);
    for (int vi = 0; vi < VEHICLE_MAX && count < cap; vi++)
        if (ignore != VEHCOLL_IGNORE_BASE + vi) count = gather_one(vc, &vs->v[vi], defs, c, radius, out, count, cap);
    return count;
}

int vehcoll_trace(const vehcoll_t *vc, const vehicles_t *vs, const vehicle_defs_t *defs, const float a[3], const float b[3], float radius, int ignore, uint64_t skip,
                  coll_trace_t *t) {
    t->fraction = 1.0f;
    t->normal[0] = t->normal[1] = t->normal[2] = 0.0f;
    t->push[0] = t->push[1] = 0.0f;
    t->material = COLL_MATERIAL_NONE;
    if (!vc || !vc->part_count || !vc->models || !vs || !defs) return 0;
    const shz_vec3_t pa = shz_vec3_init(a[0], a[1], a[2]), pb = shz_vec3_init(b[0], b[1], b[2]);
    const shz_vec3_t mid = shz_vec3_scale(shz_vec3_add(pa, pb), 0.5f);
    const float half = 0.5f * shz_sqrtf(shz_vec3_distance_sqr(pa, pb));
    for (int vi = 0; vi < VEHICLE_MAX; vi++) {
        const vehicle_t *v = &vs->v[vi];
        if (ignore == VEHCOLL_IGNORE_BASE + vi || ((skip >> vi) & 1u) || !v->created || v->parent || vehicle_outside_bsp(v) || !vehicle_collideable(v) || v->type >= vc->type_count || v->type >= defs->type_count) continue;
        const vehcoll_type_t *ty = &vc->types[v->type];
        if (!ty->part_count) continue;
        float w[12];   /* model -> world (gather_one) */
        vehicle_model_matrix(defs, v, w);
        const shz_vec3_t origin = shz_vec3_init(w[3], w[7], w[11]);
        const float reach = vc->reach[v->type] + radius + half;
        if (shz_vec3_distance_sqr(mid, origin) > reach * reach) continue;
        shz_mat3x3_t R;
        for (int k = 0; k < 3; k++) R.col[k] = shz_vec3_init(w[k], w[4 + k], w[8 + k]);
        const shz_vec3_t la = shz_mat3x3_transform_vec3_transpose(&R, shz_vec3_sub(pa, origin)), lb = shz_mat3x3_transform_vec3_transpose(&R, shz_vec3_sub(pb, origin));
        for (uint32_t j = 0; j < ty->part_count; j++) {
            const uint32_t pi = ty->first_part + j;
            const vehcoll_part_t *p = &vc->parts[pi];
            if (!vc->models[pi].nodes) continue;
            if (shz_fminf(la.x, lb.x) - radius > p->hi[0] || shz_fmaxf(la.x, lb.x) + radius < p->lo[0] || shz_fminf(la.y, lb.y) - radius > p->hi[1] ||
                shz_fmaxf(la.y, lb.y) + radius < p->lo[1] || shz_fminf(la.z, lb.z) - radius > p->hi[2] || shz_fmaxf(la.z, lb.z) + radius < p->lo[2]) continue;
            float na[3], nb[3];
            for (int r = 0; r < 3; r++) {   /* model -> node: row r of to_node . (x y z 1) */
                const shz_vec3_t row = shz_vec3_init(p->to_node[r * 4], p->to_node[r * 4 + 1], p->to_node[r * 4 + 2]);
                na[r] = shz_vec3_dot(row, la) + p->to_node[r * 4 + 3];
                nb[r] = shz_vec3_dot(row, lb) + p->to_node[r * 4 + 3];
            }
            coll_trace_t h;
            if (!coll_model_trace(&vc->models[pi], na, nb, radius, &h) || h.fraction >= t->fraction) continue;
            const shz_vec3_t nn = shz_vec3_init(h.normal[0], h.normal[1], h.normal[2]);
            /* node -> model: to_node's rotation transposed; model -> world: R */
            const shz_vec3_t mn = shz_vec3_init(shz_vec3_dot(shz_vec3_init(p->to_node[0], p->to_node[4], p->to_node[8]), nn),
                                                shz_vec3_dot(shz_vec3_init(p->to_node[1], p->to_node[5], p->to_node[9]), nn),
                                                shz_vec3_dot(shz_vec3_init(p->to_node[2], p->to_node[6], p->to_node[10]), nn));
            const shz_vec3_t wn = shz_mat3x3_transform_vec3(&R, mn);
            t->fraction = h.fraction;
            t->normal[0] = wn.x; t->normal[1] = wn.y; t->normal[2] = wn.z;
        }
    }
    return t->fraction < 1.0f;
}

int vehcoll_pill_inside(const vehcoll_t *vc, const vehicles_t *vs, const vehicle_defs_t *defs, int vi, const float base[3], float height, float radius) {
    if (!vc || !vc->part_count || !vs || !defs || vi < 0 || vi >= VEHICLE_MAX) return 0;
    bipmove_object_t o[BIPMOVE_MAX_OBJECT_PARTS];
    const int n = gather_one(vc, &vs->v[vi], defs, shz_vec3_init(base[0], base[1], base[2] + height * 0.5f), height * 0.5f + radius + 0.1f, o, 0, BIPMOVE_MAX_OBJECT_PARTS);
    bipmove_hit_t deep;
    return n > 0 && bipmove_parts_test_point(o, n, base, height, radius, &deep) && deep.t > 0.001f;
}

int vehcoll_point_inside(const vehcoll_t *vc, const vehicles_t *vs, const vehicle_defs_t *defs, int vi, const float point[3]) {
    if (!vc || !vc->part_count || !vs || !defs || vi < 0 || vi >= VEHICLE_MAX) return 0;
    bipmove_object_t o[8];
    const int n = gather_one(vc, &vs->v[vi], defs, shz_vec3_init(point[0], point[1], point[2]), 0.001f, o, 0, 8);
    for (int i = 0; i < n; i++) {
        float p[3];
        for (int r = 0; r < 3; r++)
            p[r] = shz_vec3_dot(shz_vec3_init(o[i].to_node[r * 4], o[i].to_node[r * 4 + 1], o[i].to_node[r * 4 + 2]), shz_vec3_init(point[0], point[1], point[2])) + o[i].to_node[r * 4 + 3];
        if (bipmove_point_solid(o[i].part, p)) return 1;
    }
    return 0;
}
