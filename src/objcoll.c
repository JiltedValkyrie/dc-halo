#include <malloc.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "objcoll.h"
#include "bipmove.h"
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif
#if SERIAL_VERBOSE   /* F-FRAMETIME-CATCHUP phase 2: PARITYTEST images only; a release image compiles none of it (the macro is empty) */
static int last_hit_inst = -1;
#define OBJCOLL_NOTE_HIT(o) (last_hit_inst = (int)((o) - inst))
int objcoll_last_hit(void) { const int i = last_hit_inst; last_hit_inst = -1; return i; }   /* the instance the last objcoll_trace shortened its ray on, -1 none; read once */
#else
#define OBJCOLL_NOTE_HIT(o) ((void)0)
#endif

#define GRID_MAX_CELLS 65536u   /* cell edge doubles past this (a map's object spread is ~1000 wu, a10 less) */

static uint8_t *pak;
static objcoll_model_t *model_rows;   /* a v2 pak's 36 byte rows widened to the 40 byte row (alt_first = none); NULL for a v3 pak, whose rows are read in place */
static const objcoll_model_t *models;
static int mover_hulls;               /* objcoll_set_mover_hulls: the movers read a model's alt parts (convex hulls) instead of its real ones */
static const objcoll_part_t *parts;
static const objcoll_script_t *scripted;
static coll_model_t *part_models;
static uint32_t model_count, part_count, script_count;
/* the part features (objfeat.pak): one bipmove part per objcoll part, sharing ONE decode cache */
static uint8_t *feat_pak;
static bipmove_bsp_t *feat_parts;
static bipmove_cache_t *feat_cache;
static size_t feat_bytes;

static objcoll_instance_t *inst;
static uint32_t inst_count, inst_cap;

/* XY grid: instance indices per cell (CSR), one visit stamp per instance so a box over several cells is swept once. */
static uint32_t *cell_start, *cell_items, *stamps, stamp;
static uint32_t grid_w, grid_h;
static uint32_t gather_dropped;   /* objects whose parts a gather could not take (BIPMOVE_MAX_OBJECT_PARTS reached) since the last objcoll_clear */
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
    gather_dropped = 0;
}

static void features_free(void) {
    bipmove_set_objects(NULL, NULL);
    if (feat_parts)
        for (uint32_t i = 0; i < part_count; i++) bipmove_free(&feat_parts[i]);
    free(feat_parts); bipmove_cache_free(feat_cache); free(feat_pak);
    feat_parts = NULL; feat_cache = NULL; feat_pak = NULL; feat_bytes = 0;
}

int objcoll_features_loaded(void) { return feat_parts != NULL; }
size_t objcoll_features_bytes(void) { return feat_bytes; }
int objcoll_part_count(void) { return (int)part_count; }

int objcoll_load_features(const char *path) {
    features_free();
    if (!pak || !part_count) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = n >= 16 ? memalign(32, (size_t)n) : NULL;
    int ok = buf && fread(buf, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    uint32_t h[4] = { 0, 0, 0, 0 };
    if (ok) dce_memcpy(h, buf, sizeof(h));
    ok = ok && !memcmp(buf, "DCOF", 4) && h[1] == 1 && h[2] == part_count && (size_t)n >= 16 + (size_t)part_count * 8;
    bipmove_bsp_t *bsps = ok ? calloc(part_count, sizeof(*bsps)) : NULL;
    bipmove_cache_t *cache = ok ? bipmove_cache_new(BIPMOVE_OBJECT_SURF_SLOTS, BIPMOVE_OBJECT_LEAF_SLOTS) : NULL;
    if (ok && (!bsps || !cache)) ok = 0;
    uint32_t done = 0;
    for (; ok && done < part_count; done++) {
        uint32_t row[2];
        dce_memcpy(row, buf + 16 + 8 * done, 8);
        ok = row[0] % 4 == 0 && row[0] <= (uint32_t)n && row[1] <= (uint32_t)n - row[0] &&
             bipmove_part_init(&bsps[done], pak + parts[done].offset, parts[done].size, buf + row[0], row[1], cache, done * 5u) == 0;
    }
    if (!ok) {
        for (uint32_t i = 0; i < done; i++) bipmove_free(&bsps[i]);
        free(bsps); bipmove_cache_free(cache); free(buf);
        return -1;
    }
    for (uint32_t m = 0; m < model_count; m++) {   /* the Mover page's per-type rows name a part by its model tag (the alt parts count under the same tag) */
        for (uint32_t j = 0; j < models[m].part_count && models[m].first_part + j < part_count; j++) bsps[models[m].first_part + j].tag = models[m].tag;
        if (models[m].alt_first != OBJCOLL_NO_ALT)
            for (uint32_t j = 0; j < models[m].part_count && models[m].alt_first + j < part_count; j++) bsps[models[m].alt_first + j].tag = models[m].tag;
    }
    feat_pak = buf; feat_parts = bsps; feat_cache = cache;
    feat_bytes = (size_t)n + (size_t)part_count * sizeof(*bsps) + bipmove_cache_bytes(BIPMOVE_OBJECT_SURF_SLOTS, BIPMOVE_OBJECT_LEAF_SLOTS);
    bipmove_set_objects(objcoll_gather, NULL);
    return 0;
}

void objcoll_free(void) {
    features_free();
    objcoll_clear();
    free(part_models); free(model_rows); free(pak);
    pak = NULL; models = NULL; model_rows = NULL; parts = NULL; scripted = NULL; part_models = NULL;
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
    if (ok) dce_memcpy(h, buf, sizeof(h));
    /* v2: 36 byte model rows (no alt parts); v3: 40 byte rows with alt_first (the convex hull parts the movers use when objcoll_set_mover_hulls is on) */
    const size_t row = ok && h[1] == 3 ? sizeof(objcoll_model_t) : 36;
    ok = ok && !memcmp(buf, "DCOC", 4) && (h[1] == 2 || h[1] == 3) && h[2] <= ((size_t)n - 16) / row &&
         h[3] <= ((size_t)n - 16 - (size_t)h[2] * row) / sizeof(objcoll_script_t);
    size_t size = (size_t)n, scripts_at = 16 + (size_t)(ok ? h[2] : 0) * row;
    size_t parts_at = scripts_at + (size_t)(ok ? h[3] : 0) * sizeof(objcoll_script_t);
    uint32_t count = 0;
    objcoll_model_t *widened = NULL;
    const objcoll_model_t *m = (const objcoll_model_t *)(buf + 16);
    if (ok && h[1] == 2) {
        widened = h[2] ? malloc(h[2] * sizeof(objcoll_model_t)) : NULL;
        if (h[2] && !widened) ok = 0;
        for (uint32_t i = 0; ok && i < h[2]; i++) { dce_memcpy(&widened[i], buf + 16 + 36 * (size_t)i, 36); widened[i].alt_first = OBJCOLL_NO_ALT; }
        m = widened;
    }
    for (uint32_t i = 0; ok && i < h[2]; i++) {   /* parts follow the models; their count is the highest first + count (alt parts included) */
        const size_t room = (size - parts_at) / sizeof(objcoll_part_t);
        if (m[i].first_part > room || m[i].part_count > room - m[i].first_part) ok = 0;
        else if (m[i].first_part + m[i].part_count > count) count = m[i].first_part + m[i].part_count;
        if (ok && m[i].alt_first != OBJCOLL_NO_ALT) {
            if (m[i].alt_first > room || m[i].part_count > room - m[i].alt_first) ok = 0;
            else if (m[i].alt_first + m[i].part_count > count) count = m[i].alt_first + m[i].part_count;
        }
    }
    coll_model_t *cm = ok && count ? malloc(count * sizeof(coll_model_t)) : NULL;
    if (ok && count && !cm) ok = 0;
    const objcoll_part_t *p = (const objcoll_part_t *)(buf + parts_at);
    for (uint32_t i = 0; ok && i < count; i++)
        ok = p[i].offset >= parts_at + (size_t)count * sizeof(objcoll_part_t) && p[i].offset <= size &&
             p[i].size <= size - p[i].offset && coll_model_parse(buf + p[i].offset, p[i].size, &cm[i]) == 0;
    if (!ok) { free(cm); free(widened); free(buf); return -1; }
    pak = buf; model_rows = widened; models = m; parts = p; part_models = cm;
    scripted = (const objcoll_script_t *)(buf + scripts_at);
    model_count = h[2]; part_count = count; script_count = h[3];
    return 0;
}

void objcoll_set_mover_hulls(int on) { mover_hulls = on != 0; }
int objcoll_mover_hulls(void) { return mover_hulls; }
unsigned objcoll_hull_models(void) {
    unsigned n = 0;
    for (uint32_t i = 0; i < model_count; i++) n += models[i].alt_first != OBJCOLL_NO_ALT && models[i].part_count;
    return n;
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
    dce_memcpy(o->pos, pos, sizeof(o->pos));
    for (int k = 0; k < 3; k++)
        for (int j = 0; j < 3; j++) o->rt[k * 3 + j] = r[j * 3 + k];
    o->inv_scale = shz_invf(scale);
    o->scale = scale;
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
        for (int k = 0; k < 2; k++) { lo[k] = shz_fminf(lo[k], inst[i].lo[k]); hi[k] = shz_fmaxf(hi[k], inst[i].hi[k]); }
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

int objcoll_set_entry(int instance, int entry) {
    if (instance < 0 || (uint32_t)instance >= inst_count || entry < 0 || (uint32_t)entry >= model_count) return -1;
    inst[instance].entry = (uint32_t)entry;
    return 0;
}

uint32_t objcoll_gather_dropped(void) { return gather_dropped; }

/* The parts of the instances a sphere reaches, for bipmove.c (collision_get_features_in_sphere's object pass). Per part, with A = to_node's 3x3 (a rotation: the inverse of the node's bind
 * rotation), b its translation, rt the placement's world -> model rotation, C = A rt:   node = (inv_scale C) (w - pos) + b      w = pos + scale C^T (node - b)
 * i.e. the node matrix OpenCE keeps for the object (its placement matrix times the node's bind matrix) and its inverse, both with the placement's scale. */

int objcoll_gather(void *user, const float center[3], float radius, int ignore, struct bipmove_object *out, int cap) {
    (void)user;
    int count = 0;
    if (!built || !inst_count || !feat_parts || cap <= 0) return 0;
    float lo[3], hi[3];
    for (int k = 0; k < 3; k++) { lo[k] = center[k] - radius; hi[k] = center[k] + radius; }
    if (hi[0] < grid_x || hi[1] < grid_y || lo[0] > grid_end_x || lo[1] > grid_end_y) return 0;
    if (++stamp == 0) { dce_memset(stamps, 0, inst_count * sizeof(uint32_t)); stamp = 1; }
    uint32_t x0 = cell_x(lo[0]), x1 = cell_x(hi[0]), y0 = cell_y(lo[1]), y1 = cell_y(hi[1]);
    for (uint32_t y = y0; y <= y1; y++)
        for (uint32_t x = x0; x <= x1; x++) {
            uint32_t c = y * grid_w + x;
            for (uint32_t k = cell_start[c]; k < cell_start[c + 1]; k++) {
                uint32_t i = cell_items[k];
                if (stamps[i] == stamp) continue;
                stamps[i] = stamp;
                const objcoll_instance_t *o = &inst[i];
                if (o->hidden || (int)i == ignore) continue;
                if (lo[0] > o->hi[0] || hi[0] < o->lo[0] || lo[1] > o->hi[1] || hi[1] < o->lo[1] || lo[2] > o->hi[2] || hi[2] < o->lo[2]) continue;
                const objcoll_model_t *m = &models[o->entry];
                const uint32_t first = mover_hulls && m->alt_first != OBJCOLL_NO_ALT ? m->alt_first : m->first_part;   /* the hull parts for the movers when asked and baked; shots read the real ones */
                uint32_t j = 0;
                for (; j < m->part_count && count < cap; j++) {
                    uint32_t pi = first + j;
                    const float *tn = parts[pi].to_node;
                    bipmove_object_t *r = &out[count++];
                    float cm[9];   /* C = A rt */
                    for (int a = 0; a < 3; a++) {
                        shz_vec3_t arow = shz_vec3_init(tn[a * 4], tn[a * 4 + 1], tn[a * 4 + 2]);
                        for (int b = 0; b < 3; b++)
                            cm[a * 3 + b] = shz_vec3_dot(arow, shz_vec3_init(o->rt[b], o->rt[3 + b], o->rt[6 + b]));
                    }
                    shz_vec3_t pos = shz_vec3_init(o->pos[0], o->pos[1], o->pos[2]), bt = shz_vec3_init(tn[3], tn[7], tn[11]);
                    for (int a = 0; a < 3; a++) {
                        shz_vec3_t row = shz_vec3_init(cm[a * 3], cm[a * 3 + 1], cm[a * 3 + 2]);   /* world -> node */
                        r->to_node[a * 4] = row.x * o->inv_scale; r->to_node[a * 4 + 1] = row.y * o->inv_scale; r->to_node[a * 4 + 2] = row.z * o->inv_scale;
                        r->to_node[a * 4 + 3] = tn[a * 4 + 3] - shz_vec3_dot(shz_vec3_init(r->to_node[a * 4], r->to_node[a * 4 + 1], r->to_node[a * 4 + 2]), pos);
                        shz_vec3_t col = shz_vec3_init(cm[a], cm[3 + a], cm[6 + a]);               /* node -> world: row a of s C^T is column a of C */
                        r->to_world[a * 4] = col.x * o->scale; r->to_world[a * 4 + 1] = col.y * o->scale; r->to_world[a * 4 + 2] = col.z * o->scale;
                        r->to_world[a * 4 + 3] = o->pos[a] - shz_vec3_dot(shz_vec3_init(r->to_world[a * 4], r->to_world[a * 4 + 1], r->to_world[a * 4 + 2]), bt);
                    }
                    r->part = &feat_parts[pi];
                    r->scale = o->scale;
                }
                if (j < m->part_count && gather_dropped++ == 0)   /* the cap silently dropped parts (OpenCE has none): say so once on the serial log; measured max 11 parts (a50) of 16 */
                    printf("objcoll: a query met more than %d parts, the rest are not collision features (BIPMOVE_MAX_OBJECT_PARTS)\n", cap);
            }
        }
    return count;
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
        OBJCOLL_NOTE_HIT(o);
        for (int k = 0; k < 3; k++)
            best->normal[k] = shz_vec3_dot(shz_vec3_init(o->rt[k], o->rt[3 + k], o->rt[6 + k]), model_n);
    }
}

float objcoll_trace_entry(int instance, int entry, const float a[3], const float b[3], float radius) {
    if (instance < 0 || (uint32_t)instance >= inst_count || entry < 0 || (uint32_t)entry >= model_count) return 1.0f;
    objcoll_instance_t *o = &inst[instance];
    const uint32_t kept = o->entry;   /* the instance itself (OBJCOLL_NOTE_HIT names it by address), its own entry put back */
    coll_trace_t t;
    t.fraction = 1.0f;
    t.normal[0] = t.normal[1] = t.normal[2] = 0;
    o->entry = (uint32_t)entry;
    trace_instance(o, a, b, radius, &t);
    o->entry = kept;
    return t.fraction;
}

int objcoll_trace(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    t->fraction = 1.0f;
    t->normal[0] = t->normal[1] = t->normal[2] = 0;
    t->push[0] = t->push[1] = 0;   /* model space push directions are not carried over */
    if (!built || !inst_count) return 0;
    float lo[3], hi[3];
    for (int k = 0; k < 3; k++) { lo[k] = shz_fminf(a[k], b[k]) - radius; hi[k] = shz_fmaxf(a[k], b[k]) + radius; }
    if (hi[0] < grid_x || hi[1] < grid_y || lo[0] > grid_end_x || lo[1] > grid_end_y) return 0;
    if (++stamp == 0) { dce_memset(stamps, 0, inst_count * sizeof(uint32_t)); stamp = 1; }
    float dx = b[0] - a[0], dy = b[1] - a[1];
    uint32_t y0 = cell_y(lo[1]), y1 = cell_y(hi[1]);
    for (uint32_t y = y0; y <= y1; y++) {
        /* the part of the move whose sphere can reach this row; its x span picks the columns (cells touched, not the whole box) */
        float t0 = 0, t1 = 1;
        if (shz_fabsf(dy) > 1e-6f) {
            float inv = shz_invf(dy);
            float ya = (grid_y + y * cell - radius - a[1]) * inv, yb = (grid_y + (y + 1) * cell + radius - a[1]) * inv;
            t0 = shz_fmaxf(0.0f, shz_fminf(ya, yb)); t1 = shz_fminf(1.0f, shz_fmaxf(ya, yb));   /* every instance lies inside its rows' span */
            if (t0 > t1) continue;
        }
        float xa = a[0] + dx * t0, xb = a[0] + dx * t1;
        uint32_t x0 = cell_x(shz_fminf(xa, xb) - radius), x1 = cell_x(shz_fmaxf(xa, xb) + radius);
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
