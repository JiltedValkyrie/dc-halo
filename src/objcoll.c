#include <malloc.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "objcoll.h"

#define GRID_MAX_CELLS 65536u   /* cell edge doubles past this (a map's object spread is ~1000 wu, a10 less) */

static uint8_t *pak;
static const objcoll_model_t *models;
static const objcoll_part_t *parts;
static const objcoll_script_t *scripted;
static coll_model_t *part_models;
static uint32_t model_count, part_count, script_count;

static objcoll_instance_t *inst;
static uint32_t inst_count, inst_cap;

/* XY grid: instance indices per cell (CSR), one visit stamp per instance so a box over several cells is swept once. */
static uint32_t *cell_start, *cell_items, *stamps, stamp;
static uint32_t grid_w, grid_h;
/* float copies of the grid size, set with it: an unsigned to float conversion switches the FPU to double mode under -m4-single, and these
 * run in every trace */
static float grid_wm1, grid_hm1, grid_end_x, grid_end_y;
static float grid_x, grid_y, cell, inv_cell;
static int built;

int objcoll_loaded(void) { return pak != NULL; }

static void drop_grid(void) {
    free(cell_start); free(cell_items); free(stamps);
    cell_start = cell_items = stamps = NULL;
    grid_w = grid_h = 0; stamp = 0; built = 0;
}

void objcoll_clear(void) {
    drop_grid();
    free(inst);
    inst = NULL; inst_count = inst_cap = 0;
}

void objcoll_free(void) {
    objcoll_clear();
    free(part_models); free(pak);
    pak = NULL; models = NULL; parts = NULL; scripted = NULL; part_models = NULL;
    model_count = part_count = script_count = 0;
}

int objcoll_load(const char *path) {
    objcoll_free();
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = n >= 16 ? memalign(32, (size_t)n) : NULL;
    int ok = buf && fread(buf, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    uint32_t h[4];
    if (ok) memcpy(h, buf, sizeof(h));
    ok = ok && !memcmp(buf, "DCOC", 4) && h[1] == 2 && h[2] <= ((size_t)n - 16) / sizeof(objcoll_model_t) &&
         h[3] <= ((size_t)n - 16 - (size_t)h[2] * sizeof(objcoll_model_t)) / sizeof(objcoll_script_t);
    size_t size = (size_t)n, scripts_at = 16 + (size_t)(ok ? h[2] : 0) * sizeof(objcoll_model_t);
    size_t parts_at = scripts_at + (size_t)(ok ? h[3] : 0) * sizeof(objcoll_script_t);
    uint32_t count = 0;
    const objcoll_model_t *m = (const objcoll_model_t *)(buf + 16);
    for (uint32_t i = 0; ok && i < h[2]; i++) {   /* parts follow the models; their count is the highest first + count */
        if (m[i].first_part > ((size - parts_at) / sizeof(objcoll_part_t)) ||
            m[i].part_count > ((size - parts_at) / sizeof(objcoll_part_t)) - m[i].first_part) ok = 0;
        else if (m[i].first_part + m[i].part_count > count) count = m[i].first_part + m[i].part_count;
    }
    coll_model_t *cm = ok && count ? malloc(count * sizeof(coll_model_t)) : NULL;
    if (ok && count && !cm) ok = 0;
    const objcoll_part_t *p = (const objcoll_part_t *)(buf + parts_at);
    for (uint32_t i = 0; ok && i < count; i++)
        ok = p[i].offset >= parts_at + (size_t)count * sizeof(objcoll_part_t) && p[i].offset <= size &&
             p[i].size <= size - p[i].offset && coll_model_parse(buf + p[i].offset, p[i].size, &cm[i]) == 0;
    if (!ok) { free(cm); free(buf); return -1; }
    pak = buf; models = m; parts = p; part_models = cm;
    scripted = (const objcoll_script_t *)(buf + scripts_at);
    model_count = h[2]; part_count = count; script_count = h[3];
    return 0;
}

int objcoll_find_model(uint32_t tag) {
    for (uint32_t i = 0; i < model_count; i++)
        if (models[i].tag == tag && models[i].part_count) return (int)i;
    return -1;
}

int objcoll_script_created(uint32_t tag, const float pos[3]) {
    for (uint32_t i = 0; i < script_count; i++) {
        if (scripted[i].tag != tag) continue;
        shz_vec3_t d = shz_vec3_init(scripted[i].pos[0] - pos[0], scripted[i].pos[1] - pos[1], scripted[i].pos[2] - pos[2]);
        if (shz_vec3_dot(d, d) <= .001f) return 1;   /* the same scenario float, .pl and pak; tolerance as the door match */
    }
    return 0;
}

int objcoll_add(int entry, const float pos[3], const float r[9], float scale, int placement) {
    if (entry < 0 || (uint32_t)entry >= model_count || !(scale > 0)) return -1;
    if (inst_count == inst_cap) {
        uint32_t cap = inst_cap ? inst_cap * 2 : 64;
        objcoll_instance_t *grown = realloc(inst, cap * sizeof(*inst));
        if (!grown) return -1;
        inst = grown; inst_cap = cap;
    }
    objcoll_instance_t *o = &inst[inst_count];
    const objcoll_model_t *m = &models[entry];
    memcpy(o->pos, pos, sizeof(o->pos));
    for (int k = 0; k < 3; k++)
        for (int j = 0; j < 3; j++) o->rt[k * 3 + j] = r[j * 3 + k];
    o->inv_scale = shz_invf(scale);
    /* world box of the model box: centre r*c*s + pos, half extent |r|*e*s */
    shz_vec3_t c = shz_vec3_init((m->lo[0] + m->hi[0]) * .5f, (m->lo[1] + m->hi[1]) * .5f, (m->lo[2] + m->hi[2]) * .5f);
    shz_vec3_t e = shz_vec3_init((m->hi[0] - m->lo[0]) * .5f, (m->hi[1] - m->lo[1]) * .5f, (m->hi[2] - m->lo[2]) * .5f);
    for (int k = 0; k < 3; k++) {
        shz_vec3_t row = shz_vec3_init(r[k * 3], r[k * 3 + 1], r[k * 3 + 2]);
        float centre = pos[k] + shz_vec3_dot(row, c) * scale, half = shz_vec3_dot(shz_vec3_abs(row), e) * scale + .01f;
        o->lo[k] = centre - half; o->hi[k] = centre + half;
    }
    o->entry = (uint32_t)entry; o->placement = placement; o->hidden = 0;
    built = 0;
    return (int)inst_count++;
}

static uint32_t cell_x(float x) {
    float c = shz_floorf((x - grid_x) * inv_cell);
    return c <= 0 ? 0 : c >= grid_wm1 ? grid_w - 1 : (uint32_t)c;
}
static uint32_t cell_y(float y) {
    float c = shz_floorf((y - grid_y) * inv_cell);
    return c <= 0 ? 0 : c >= grid_hm1 ? grid_h - 1 : (uint32_t)c;
}

int objcoll_build(void) {
    drop_grid();
    if (!inst_count) { built = 1; return 0; }
    float lo[2] = { inst[0].lo[0], inst[0].lo[1] }, hi[2] = { inst[0].hi[0], inst[0].hi[1] };
    for (uint32_t i = 1; i < inst_count; i++)
        for (int k = 0; k < 2; k++) { lo[k] = fminf(lo[k], inst[i].lo[k]); hi[k] = fmaxf(hi[k], inst[i].hi[k]); }
    cell = OBJCOLL_CELL;
    for (;;) {
        grid_w = (uint32_t)((hi[0] - lo[0]) / cell) + 1; grid_h = (uint32_t)((hi[1] - lo[1]) / cell) + 1;
        if ((uint64_t)grid_w * grid_h <= GRID_MAX_CELLS) break;
        cell *= 2;
    }
    grid_x = lo[0]; grid_y = lo[1]; inv_cell = shz_invf(cell);
    grid_wm1 = (float)(grid_w - 1); grid_hm1 = (float)(grid_h - 1);
    grid_end_x = grid_x + grid_w * cell; grid_end_y = grid_y + grid_h * cell;
    uint32_t cells = grid_w * grid_h, total = 0;
    cell_start = calloc(cells + 1, sizeof(uint32_t));
    stamps = calloc(inst_count, sizeof(uint32_t));
    if (!cell_start || !stamps) { drop_grid(); return -1; }
    for (int pass = 0; pass < 2; pass++) {   /* count, then fill behind the prefix sums */
        for (uint32_t i = 0; i < inst_count; i++) {
            uint32_t x0 = cell_x(inst[i].lo[0]), x1 = cell_x(inst[i].hi[0]), y0 = cell_y(inst[i].lo[1]), y1 = cell_y(inst[i].hi[1]);
            for (uint32_t y = y0; y <= y1; y++)
                for (uint32_t x = x0; x <= x1; x++) {
                    uint32_t c = y * grid_w + x;
                    if (pass) cell_items[cell_start[c]++] = i;
                    else cell_start[c + 1]++;
                }
        }
        if (pass) break;
        for (uint32_t c = 0; c < cells; c++) cell_start[c + 1] += cell_start[c];
        total = cell_start[cells];
        cell_items = malloc((total ? total : 1) * sizeof(uint32_t));
        if (!cell_items) { drop_grid(); return -1; }
    }
    for (uint32_t c = cells; c > 0; c--) cell_start[c] = cell_start[c - 1];   /* the fill advanced each start to the next */
    cell_start[0] = 0;
    built = 1;
    return 0;
}

unsigned objcoll_count(void) { return inst_count; }
const objcoll_instance_t *objcoll_instance(unsigned index) { return index < inst_count ? &inst[index] : NULL; }

int objcoll_find_instance(int placement) {
    for (uint32_t i = 0; i < inst_count; i++)
        if (inst[i].placement == placement) return (int)i;
    return -1;
}

void objcoll_set_hidden_by_placement(int placement, int hidden) {
    for (uint32_t i = 0; i < inst_count; i++)
        if (inst[i].placement == placement) inst[i].hidden = hidden != 0;
}

void objcoll_set_hidden(int instance, int hidden) {
    if (instance >= 0 && (uint32_t)instance < inst_count) inst[instance].hidden = hidden != 0;
}

/* One instance: world -> model (rt, 1/scale) -> each part's node (to_node), the node's own tree, then the normal back
 * through to_node^T and rt^T (both rotations). Fractions carry over: every step is affine. */
static void trace_instance(const objcoll_instance_t *o, const float a[3], const float b[3], float radius, coll_trace_t *best) {
    shz_vec3_t da = shz_vec3_init(a[0] - o->pos[0], a[1] - o->pos[1], a[2] - o->pos[2]);
    shz_vec3_t db = shz_vec3_init(b[0] - o->pos[0], b[1] - o->pos[1], b[2] - o->pos[2]);
    float ma[3], mb[3];
    for (int k = 0; k < 3; k++) {
        shz_vec3_t row = shz_vec3_init(o->rt[k * 3], o->rt[k * 3 + 1], o->rt[k * 3 + 2]);
        ma[k] = shz_vec3_dot(row, da) * o->inv_scale;
        mb[k] = shz_vec3_dot(row, db) * o->inv_scale;
    }
    const objcoll_model_t *m = &models[o->entry];
    shz_vec4_t from = shz_vec4_init(ma[0], ma[1], ma[2], 1.0f), to = shz_vec4_init(mb[0], mb[1], mb[2], 1.0f);
    for (uint32_t j = 0; j < m->part_count; j++) {
        uint32_t pi = m->first_part + j;
        const float *tn = parts[pi].to_node;
        float na[3], nb[3];
        for (int r = 0; r < 3; r++) {   /* row r of the 3x4 . (x y z 1): one FIPR each */
            shz_vec4_t row = shz_vec4_init(tn[r * 4], tn[r * 4 + 1], tn[r * 4 + 2], tn[r * 4 + 3]);
            na[r] = shz_vec4_dot(row, from);
            nb[r] = shz_vec4_dot(row, to);
        }
        coll_trace_t t;
        if (!coll_model_trace(&part_models[pi], na, nb, radius * o->inv_scale, &t) || t.fraction >= best->fraction)
            continue;
        shz_vec3_t node_n = shz_vec3_init(t.normal[0], t.normal[1], t.normal[2]);
        float mn[3];
        for (int k = 0; k < 3; k++) mn[k] = shz_vec3_dot(shz_vec3_init(tn[k], tn[4 + k], tn[8 + k]), node_n);
        shz_vec3_t model_n = shz_vec3_init(mn[0], mn[1], mn[2]);
        best->fraction = t.fraction;
        for (int k = 0; k < 3; k++)
            best->normal[k] = shz_vec3_dot(shz_vec3_init(o->rt[k], o->rt[3 + k], o->rt[6 + k]), model_n);
    }
}

int objcoll_trace(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    t->fraction = 1.0f;
    t->normal[0] = t->normal[1] = t->normal[2] = 0;
    t->push[0] = t->push[1] = 0;   /* model space push directions are not carried over */
    if (!built || !inst_count) return 0;
    float lo[3], hi[3];
    for (int k = 0; k < 3; k++) { lo[k] = fminf(a[k], b[k]) - radius; hi[k] = fmaxf(a[k], b[k]) + radius; }
    if (hi[0] < grid_x || hi[1] < grid_y || lo[0] > grid_end_x || lo[1] > grid_end_y) return 0;
    if (++stamp == 0) { memset(stamps, 0, inst_count * sizeof(uint32_t)); stamp = 1; }
    float dx = b[0] - a[0], dy = b[1] - a[1];
    uint32_t y0 = cell_y(lo[1]), y1 = cell_y(hi[1]);
    for (uint32_t y = y0; y <= y1; y++) {
        /* the part of the move whose sphere can reach this row; its x span picks the columns (cells touched, not the whole box) */
        float t0 = 0, t1 = 1;
        if (fabsf(dy) > 1e-6f) {
            float inv = shz_invf(dy);
            float ya = (grid_y + y * cell - radius - a[1]) * inv, yb = (grid_y + (y + 1) * cell + radius - a[1]) * inv;
            t0 = fmaxf(0.0f, fminf(ya, yb)); t1 = fminf(1.0f, fmaxf(ya, yb));   /* every instance lies inside its rows' span */
            if (t0 > t1) continue;
        }
        float xa = a[0] + dx * t0, xb = a[0] + dx * t1;
        uint32_t x0 = cell_x(fminf(xa, xb) - radius), x1 = cell_x(fmaxf(xa, xb) + radius);
        for (uint32_t x = x0; x <= x1; x++) {
            uint32_t c = y * grid_w + x;
            for (uint32_t k = cell_start[c]; k < cell_start[c + 1]; k++) {
                uint32_t i = cell_items[k];
                if (stamps[i] == stamp) continue;
                stamps[i] = stamp;
                const objcoll_instance_t *o = &inst[i];
                if (o->hidden) continue;
                if (lo[0] > o->hi[0] || hi[0] < o->lo[0] || lo[1] > o->hi[1] || hi[1] < o->lo[1] ||
                    lo[2] > o->hi[2] || hi[2] < o->lo[2]) continue;
                trace_instance(o, a, b, radius, t);
            }
        }
    }
    return t->fraction < 1.0f;
}
