/* Gameplay-only model blobs (FEATURE_GAPS F85, her ruling 2026-10-31: "we don't use any other tiers for him in a30a or any gameplay in-game / corpse anymore", and the first person
 * hands at Halo's low in every preset). No SH4ZAM, no KOS: the pure rule shared by level.c load_model and the host test.
 *
 * A DCMD blob holds every detail tier of a hero model inside one file (convert_models.py HALO_LODS: the Chief's low, super low, medium, high, super high and the visor's tessellated
 * alternatives, 246,234 B; HERO_TIERS: the first person hands' lod0, balanced and fidelity cuts, 115,236 B). A gameplay map only ever draws each perm's lod0 and lod1 geometry
 * (the permutation's two s16 at +32, level.c draw_regions), so every other geometry is dead weight in main RAM. model_slim_plan reads the header and tables and names the parts
 * those two geometries use (plus the visor alternatives their parts name); model_slim_build lays the blob out again from just those parts' vertex and index ranges, in the same order
 * and the same units, so a part keeps its index, its shader and its first_vertex / first_index meaning: only the dropped parts are emptied (counts 0), the dropped geometries get 0
 * parts, and the tier table's rows are set to -1 (model_tier_geom then answers the base geometry for every tier: nothing can pick a geometry that is not there).
 *
 * Only version 2 blobs (no texanim section; the hands, the Chief) whose sections follow the documented order are sliced; anything else returns -1 and loads whole, as before.
 * The tail (detail, env and tier sections) is copied byte for byte and its three header offsets move with it. The blob crc of the whole file is NOT preserved (the slice is a
 * different file): the caller sets the model's crc to 0 so a motion card baked from the whole blob is rejected, never trusted. Layout reference: tools/assets/convert_models.py. */
#ifndef MODEL_SLIM_H
#define MODEL_SLIM_H

#include <stdint.h>
#include <string.h>
#include "model_tier.h"

#define MODEL_SLIM_HEAD 8192u            /* the leading bytes the loader reads to plan (header + tables are about 2-3 KB) */
#define MODEL_SLIM_MAX_PARTS 64u
#define MODEL_SLIM_MAX_GEOMS 32u
#define MODEL_SLIM_MAX_TAIL (64u * 1024u)

typedef struct {
    uint32_t full_size, new_size;
    uint32_t vcount, kept_vertices, kept_indices;   /* vertices (24 B) and u16 indices of the kept parts */
    uint32_t index_off, tail_off;                   /* where the sliced blob's index block and tail start */
    uint32_t old_tail_off;                          /* the whole blob's detail table offset (header @72): the tail starts there */
    uint32_t parts, geoms;
    uint32_t first_vertex[MODEL_SLIM_MAX_PARTS], first_index[MODEL_SLIM_MAX_PARTS];   /* the kept parts' new ranges */
    uint8_t keep[MODEL_SLIM_MAX_PARTS], geom_keep[MODEL_SLIM_MAX_GEOMS];
} model_slim_t;

static inline uint32_t model_slim_u32(const uint8_t *d, uint32_t at) { uint32_t v; memcpy(&v, d + at, 4); return v; }
static inline uint32_t model_slim_align(uint32_t n) { return (n + 31u) & ~31u; }

/* The plan for a blob of `full_size` bytes whose first `head_size` bytes are `d`. 0 ok, -1 load it whole. keep_alts: keep the visor's tessellated alternatives of the kept parts too (a gameplay
 * Chief draws the plain visor mesh only, F83: the loader passes 0). */
static inline int model_slim_plan(const uint8_t *d, uint32_t head_size, uint32_t full_size, model_slim_t *p, int keep_alts) {
    memset(p, 0, sizeof(*p));
    if (head_size < 96 || full_size < 96 || memcmp(d, "DCMD", 4)) return -1;
    uint16_t h[8];
    memcpy(h, d + 4, sizeof(h));
    const uint32_t perms = h[3], geoms = h[5], parts = h[6];
    if (h[7] != 2 || !perms || perms > 256 || !geoms || geoms > MODEL_SLIM_MAX_GEOMS || !parts || parts > MODEL_SLIM_MAX_PARTS) return -1;
    uint32_t off[9];
    memcpy(off, d + 36, sizeof(off));
    const uint32_t vcount = model_slim_u32(d, 20), detail = model_slim_u32(d, 72), env_off = model_slim_u32(d, 80), env_count = model_slim_u32(d, 84);
    if (off[2] + perms * 48u > head_size || off[5] + geoms * 8u > head_size || off[6] + parts * 40u > head_size || off[7] > head_size) return -1;
    if (off[6] + parts * 40u > off[7] || off[7] > off[8] || off[8] > detail || detail > full_size || (off[7] & 31u) || (detail & 31u)) return -1;
    if (vcount > (off[8] - off[7]) / 24u) return -1;
    const uint32_t index_units = (detail - off[8]) / 2u;
    if (full_size - detail > MODEL_SLIM_MAX_TAIL) return -1;
    for (uint32_t q = 0; q < perms; q++) {   /* the geometries a gameplay draw can pick: each permutation's lod0 and lod1 */
        int16_t g[2];
        memcpy(g, d + off[2] + q * 48u + 32u, sizeof(g));
        for (int i = 0; i < 2; i++) {
            if (g[i] >= (int)geoms) return -1;
            if (g[i] >= 0) p->geom_keep[g[i]] = 1;
        }
    }
    for (uint32_t g = 0; g < geoms; g++) {
        if (!p->geom_keep[g]) continue;
        uint16_t first, count;
        memcpy(&first, d + off[5] + g * 8u, 2);
        memcpy(&count, d + off[5] + g * 8u + 2, 2);
        if ((uint32_t)first + count > parts) return -1;
        for (uint32_t k = first; k < (uint32_t)first + count; k++) p->keep[k] = 1;
    }
    if (keep_alts && env_off && env_count) {   /* the visor's tessellated alternatives hang off its base part (record bytes 32..35, index + 1): they are not in any geometry */
        uint8_t base_keep[MODEL_SLIM_MAX_PARTS];
        memcpy(base_keep, p->keep, sizeof(base_keep));
        for (uint32_t k = 0; k < parts; k++) {
            if (!base_keep[k]) continue;
            uint16_t alt[2];
            memcpy(alt, d + off[6] + k * 40u + 32u, sizeof(alt));
            for (int i = 0; i < 2; i++) {
                if (alt[i] > parts) return -1;
                if (alt[i]) p->keep[alt[i] - 1u] = 1;
            }
        }
    }
    uint32_t nv = 0, ni = 0;
    for (uint32_t k = 0; k < parts; k++) {
        if (!p->keep[k]) continue;
        const uint8_t *r = d + off[6] + k * 40u;
        const uint32_t fv = model_slim_u32(r, 4), vc = model_slim_u32(r, 8), fi = model_slim_u32(r, 12), ic = model_slim_u32(r, 16);
        if (fv > vcount || vc > vcount - fv || fi > index_units || ic > index_units - fi) return -1;
        p->first_vertex[k] = nv;
        p->first_index[k] = ni;
        nv += vc;
        ni += ic;
    }
    if (!nv || !ni) return -1;
    p->full_size = full_size; p->vcount = vcount; p->kept_vertices = nv; p->kept_indices = ni; p->old_tail_off = detail; p->parts = parts; p->geoms = geoms;
    p->index_off = model_slim_align(off[7] + nv * 24u);
    p->tail_off = model_slim_align(p->index_off + ni * 2u);
    p->new_size = p->tail_off + (full_size - detail);
    return p->new_size < full_size ? 0 : -1;   /* nothing to drop: whole */
}

/* Reads `n` bytes of the whole blob at byte `offset` into `dst`; 1 ok. */
typedef int (*model_slim_read_fn)(void *ctx, uint32_t offset, void *dst, uint32_t n);

/* One range per run of consecutive kept parts (the Chief and the hands are one run each of vertices and indices). */
static inline int model_slim_ranges(const model_slim_t *p, const uint8_t *d, model_slim_read_fn rd, void *ctx, uint8_t *dst, int indices) {
    uint32_t off[9];
    memcpy(off, d + 36, sizeof(off));
    const uint32_t unit = indices ? 2u : 24u, src0 = indices ? off[8] : off[7], dst0 = indices ? p->index_off : off[7];
    uint32_t run_from = 0, run_to = 0, run_len = 0;
    for (uint32_t k = 0; k < p->parts; k++) {
        if (!p->keep[k]) continue;
        const uint8_t *r = d + off[6] + k * 40u;
        const uint32_t from = model_slim_u32(r, indices ? 12 : 4), len = model_slim_u32(r, indices ? 16 : 8), to = indices ? p->first_index[k] : p->first_vertex[k];
        if (!len) continue;
        if (run_len && from == run_from + run_len && to == run_to + run_len) { run_len += len; continue; }
        if (run_len && !rd(ctx, src0 + run_from * unit, dst + dst0 + run_to * unit, run_len * unit)) return 0;
        run_from = from; run_to = to; run_len = len;
    }
    return !run_len || rd(ctx, src0 + run_from * unit, dst + dst0 + run_to * unit, run_len * unit);
}

/* Lays the sliced blob out in `dst` (plan->new_size bytes, the caller's allocation): the header and tables with the dropped parts emptied, the kept vertices and indices, the tail.
 * `d` is the whole blob's leading head_size bytes. 0 ok, -1 a read failed (the caller frees and loads whole). */
static inline int model_slim_build(const model_slim_t *p, const uint8_t *d, uint32_t head_size, model_slim_read_fn rd, void *ctx, uint8_t *dst) {
    uint32_t off[9];
    memcpy(off, d + 36, sizeof(off));
    if (off[7] > head_size) return -1;
    memset(dst, 0, p->new_size);
    memcpy(dst, d, off[7]);
    memcpy(dst + 20, &p->kept_vertices, 4);
    const uint32_t env_off = model_slim_u32(d, 80), tier_off = model_slim_u32(d, 88), tier_count = model_slim_u32(d, 92);
    const uint32_t detail = p->old_tail_off;
    uint32_t moved = p->tail_off + (model_slim_u32(d, 72) - detail);
    memcpy(dst + 72, &moved, 4);
    if (env_off) { moved = env_off - detail + p->tail_off; memcpy(dst + 80, &moved, 4); }
    if (tier_off) { moved = tier_off - detail + p->tail_off; memcpy(dst + 88, &moved, 4); }
    for (uint32_t k = 0; k < p->parts; k++) {   /* the part table: kept parts get their new ranges, the rest are emptied */
        uint8_t *r = dst + off[6] + k * 40u;
        if (p->keep[k]) {
            memcpy(r + 4, &p->first_vertex[k], 4);
            memcpy(r + 12, &p->first_index[k], 4);
        } else
            memset(r + 4, 0, 16);   /* first_vertex, vertex_count, first_index, index_count */
    }
    for (uint32_t g = 0; g < p->geoms; g++)
        if (!p->geom_keep[g]) memset(dst + off[5] + g * 8u, 0, 4);   /* first_part, part_count */
    if (!model_slim_ranges(p, d, rd, ctx, dst, 0) || !model_slim_ranges(p, d, rd, ctx, dst, 1)) return -1;
    if (p->full_size > detail && !rd(ctx, detail, dst + p->tail_off, p->full_size - detail)) return -1;
    if (tier_off && (tier_count & 0xFFFFu)) {   /* every tier row answers "none": model_tier_geom falls back to the base geometry (lod0) */
        const uint32_t rows = tier_count & 0xFFFFu, flags = tier_count >> 16, words = (flags & 0xFFu) ? (flags & 0xFFu) : MODEL_TIER_LEGACY_WORDS;
        const uint32_t head = (flags & 0xFFu) ? ((flags & MODEL_TIER_LADDER) ? 20u : 8u) : 0u;
        const uint32_t at = tier_off - detail + p->tail_off + head, bytes = rows * words * 2u;
        if (at + bytes <= p->new_size) memset(dst + at, 0xFF, bytes);   /* s16 -1 */
    }
    return 0;
}

/* Where a gameplay map loads the sliced blob (level.c model_row): the Chief (every tier is inside his blob) and the first person hands (HERO_TIERS). Never in a baked cutscene
 * (cinema_mode: its scene actor Chief keeps the High / Super high cut) or the viewer / gallery (every tier is what it shows). */
static inline int model_slim_wanted(int cinema, int gallery, int chief_or_hands) { return chief_or_hands && !cinema && !gallery; }

#endif
