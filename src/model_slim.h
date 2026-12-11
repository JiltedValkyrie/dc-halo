/* Gameplay-only model blobs (FEATURE_GAPS F85, 2026-10-31: "we don't use any other tiers for him in a30a or any gameplay in-game / corpse anymore", and the first person
 * hands at lod0 in every preset; their tag has one geometry, lod0 is our own cut, convert_models.py HAND_PART_CUTS). No SH4ZAM, no KOS: the pure rule shared by level.c load_model and the host test.
 *
 * A DCMD blob holds every detail tier of a hero model inside one file (convert_models.py HALO_LODS: the Chief's low, super low, medium, high, super high and the visor's tessellated
 * alternatives, 246,234 B; HERO_TIERS: the first person hands' lod0, balanced and fidelity cuts, 116,932 B). A gameplay map only ever draws each perm's lod0 and lod1 geometry
 * (the permutation's two s16 at +32, level.c draw_regions), so every other geometry is dead weight in main RAM. model_slim_plan reads the header and tables and names the parts
 * those two geometries use (plus the visor alternatives their parts name); model_slim_build lays the blob out again from just those parts' vertex and index ranges, in the same order
 * and the same units, so a part keeps its index, its shader and its first_vertex / first_index meaning: only the dropped parts are emptied (counts 0), the dropped geometries get 0
 * parts, and the tier table's rows are set to -1 (model_tier_geom then answers the base geometry for every tier: nothing can pick a geometry that is not there).
 *
 * Tier-aware slice (#35 b40_a heap, Lead GO 2026-11-07): every other gameplay model that is not a character (vehicles, weapons, scenery: their draw tier is hero_tier, play_tier at or
 * below it) keeps, besides lod0 / lod1, the geometry its tier row names at the OBJECT DETAIL it loads at (tier > 0); only the row words that name a dropped geometry become -1, so a raise of
 * OBJECT DETAIL mid level draws the base geometry until the next load (Lead accepted). tier 0 is the Chief and hands rule above (every row -1).
 * Version 2 and version 3 blobs (the texanim section: warthog, pelican, scorpion; 128 B header, the texanim offset @96 moves with the tail) whose sections follow the documented order
 * are sliced; a device-driven model (version 3 layers, the a10 command displays, F78 / F82 frozen) and anything else returns -1 and loads whole, as before.
 * The tail (detail, env, tier and texanim sections) is copied byte for byte and its header offsets move with it. The blob crc of the whole file is NOT preserved (the slice is a
 * different file): the caller sets the model's crc to 0 so a motion card baked from the whole blob is rejected, never trusted. Layout reference: tools/assets/convert_models.py
 * (the DCMD header and its section table); the offsets below are the bytes the loader reads. */
#ifndef MODEL_SLIM_H
#define MODEL_SLIM_H

#include <stdint.h>
#include <string.h>
#include "model_tier.h"
#include "dce_mem.h"

#define MODEL_SLIM_HEAD 8192u            /* the leading bytes the loader reads to plan (header + tables are about 2-3 KB) */
#define MODEL_SLIM_MAX_PARTS 64u
#define MODEL_SLIM_MAX_GEOMS 32u
#define MODEL_SLIM_MAX_PERMS 256u
#define MODEL_SLIM_MAX_TAIL (64u * 1024u)
#define MODEL_SLIM_ALIGN 32u             /* section alignment of the DCMD vertex, index and tail blocks */

/* DCMD header bytes (convert_models.py): magic, then 8 u16 (permutations at [3], geometries [5], parts [6], version [7]), the vertex count, nine section offsets, the tail offsets. */
#define MODEL_SLIM_H_COUNTS 4            /* 8 x u16 */
#define MODEL_SLIM_H_VERTEX_COUNT 20     /* u32 */
#define MODEL_SLIM_H_INDEX_COUNT 24      /* u32, u16 indices */
#define MODEL_SLIM_H_SECTIONS 36         /* 9 x u32: [2] permutation table, [5] geometry table, [6] part table, [7] vertices, [8] indices (the first part of the tail starts after them) */
#define MODEL_SLIM_H_DETAIL_OFF 72       /* u32: the detail table offset = where the copied tail starts */
#define MODEL_SLIM_H_ENV_OFF 80          /* u32, with the count at +4 */
#define MODEL_SLIM_H_TIER_OFF 88         /* u32, with the count word at +4 */
#define MODEL_SLIM_H_SIZE 96u            /* header bytes this reader needs (version 2) */
#define MODEL_SLIM_H_TEXANIM_OFF 96      /* version 3: u32 texanim offset, record count at +4 */
#define MODEL_SLIM_H_LAYERS_OFF 104      /* version 3: u32 layers offset, count at +4 (a device-driven model: never sliced) */
#define MODEL_SLIM_H3_SIZE 128u          /* version 3 header bytes */
#define MODEL_SLIM_TIER_BYTES (20u + MODEL_SLIM_MAX_PERMS * MODEL_TIER_MAX_WORDS * 2u)   /* the largest tier section head + rows the plan reads */
#define MODEL_SLIM_SECTIONS 9
/* Records: permutation 48 B (its lod0 / lod1 geometry s16 pair at +32), geometry 8 B (first part u16, part count u16), part 40 B (first vertex +4, vertex count +8, first index +12, index
 * count +16, the visor's two tessellated alternatives u16 at +32, index + 1), vertex 24 B, index u16. */
#define MODEL_SLIM_PERM_BYTES 48u
#define MODEL_SLIM_PERM_LODS 32u
#define MODEL_SLIM_GEOM_BYTES 8u
#define MODEL_SLIM_PART_BYTES 40u
#define MODEL_SLIM_PART_ALTS 32u
#define MODEL_SLIM_VERTEX_BYTES 24u

typedef struct {
    uint32_t full_size, new_size;
    uint32_t vcount, kept_vertices, kept_indices;   /* vertices and u16 indices of the kept parts */
    uint32_t index_off, tail_off;                   /* where the sliced blob's index block and tail start */
    uint32_t old_tail_off;                          /* the whole blob's detail table offset: the tail starts there */
    uint32_t env_off, tier_off, tier_count;         /* the tail sections' header words as the whole blob has them (the build moves the offsets with the tail) */
    uint32_t texanim_off;                           /* version 3: the texanim section (in the tail), else 0 */
    uint32_t parts, geoms, tier;                    /* tier: the OBJECT DETAIL whose tier geometry is kept (0: none, every row -1) */
    uint32_t first_vertex[MODEL_SLIM_MAX_PARTS], first_index[MODEL_SLIM_MAX_PARTS];   /* the kept parts' new ranges */
    uint8_t keep[MODEL_SLIM_MAX_PARTS], geom_keep[MODEL_SLIM_MAX_GEOMS];
} model_slim_t;

static inline uint32_t model_slim_u32(const uint8_t *d, uint32_t at) { uint32_t v; dce_memcpy(&v, d + at, 4); return v; }
static inline uint32_t model_slim_align(uint32_t n) { return (n + MODEL_SLIM_ALIGN - 1u) & ~(MODEL_SLIM_ALIGN - 1u); }

/* Reads `n` bytes of the whole blob at byte `offset` into `dst`; 1 ok. */
typedef int (*model_slim_read_fn)(const void *ctx, uint32_t offset, void *dst, uint32_t n);

/* The plan for a blob of `full_size` bytes whose first `head_size` bytes are `d`. 0 ok, -1 load it whole. keep_alts: keep the visor's tessellated alternatives of the kept parts too (a gameplay
 * Chief draws the plain visor mesh only, F83: the loader passes 0). tier: 0 the Chief and hands rule (lod0 / lod1 only), else the OBJECT DETAIL (MODEL_TIER_*) whose tier geometry stays
 * too; its rows sit in the tail, past the head, so the plan reads them through `rd` (NULL with tier 0). The word a tier reads is model_tier_geom's: tier t word t - 1, past the row the last. */
static inline int model_slim_plan(const uint8_t *d, uint32_t head_size, uint32_t full_size, model_slim_t *p, int keep_alts, uint32_t tier, model_slim_read_fn rd, const void *ctx) {
    dce_memset(p, 0, sizeof(*p));
    if (head_size < MODEL_SLIM_H_SIZE || full_size < MODEL_SLIM_H_SIZE || memcmp(d, "DCMD", 4) || tier > MODEL_TIER_XTREME || (tier && !rd)) return -1;
    uint16_t h[8];
    dce_memcpy(h, d + MODEL_SLIM_H_COUNTS, sizeof(h));
    const uint32_t perms = h[3], geoms = h[5], parts = h[6];
    uint32_t texanim_off = 0;
    if (h[7] == 3) {   /* texanim: the 128 B header; a device-driven model (layers) loads whole */
        if (head_size < MODEL_SLIM_H3_SIZE || full_size < MODEL_SLIM_H3_SIZE || model_slim_u32(d, MODEL_SLIM_H_LAYERS_OFF) || model_slim_u32(d, MODEL_SLIM_H_LAYERS_OFF + 4)) return -1;
        texanim_off = model_slim_u32(d, MODEL_SLIM_H_TEXANIM_OFF);
    }
    if ((h[7] != 2 && h[7] != 3) || !perms || perms > MODEL_SLIM_MAX_PERMS || !geoms || geoms > MODEL_SLIM_MAX_GEOMS || !parts || parts > MODEL_SLIM_MAX_PARTS) return -1;
    uint32_t off[MODEL_SLIM_SECTIONS];
    dce_memcpy(off, d + MODEL_SLIM_H_SECTIONS, sizeof(off));
    const uint32_t vcount = model_slim_u32(d, MODEL_SLIM_H_VERTEX_COUNT), detail = model_slim_u32(d, MODEL_SLIM_H_DETAIL_OFF);
    const uint32_t env_off = model_slim_u32(d, MODEL_SLIM_H_ENV_OFF), env_count = model_slim_u32(d, MODEL_SLIM_H_ENV_OFF + 4);
    const uint32_t tier_off = model_slim_u32(d, MODEL_SLIM_H_TIER_OFF), tier_count = model_slim_u32(d, MODEL_SLIM_H_TIER_OFF + 4);
    if (off[2] + perms * MODEL_SLIM_PERM_BYTES > head_size || off[5] + geoms * MODEL_SLIM_GEOM_BYTES > head_size ||
        off[6] + parts * MODEL_SLIM_PART_BYTES > head_size || off[7] > head_size) return -1;
    if (off[6] + parts * MODEL_SLIM_PART_BYTES > off[7] || off[7] > off[8] || off[8] > detail || detail > full_size || (off[7] & (MODEL_SLIM_ALIGN - 1u)) || (detail & (MODEL_SLIM_ALIGN - 1u))) return -1;
    if ((env_off && env_off < detail) || (tier_off && tier_off < detail) || (texanim_off && (texanim_off < detail || texanim_off > full_size))) return -1;   /* the build rebases them as `off - detail + tail`: below the tail that would wrap (F85 review) */
    if (vcount > (off[8] - off[7]) / MODEL_SLIM_VERTEX_BYTES) return -1;
    const uint32_t index_units = (detail - off[8]) / 2u;
    if (full_size - detail > MODEL_SLIM_MAX_TAIL) return -1;
    uint8_t trows[MODEL_SLIM_TIER_BYTES];
    uint32_t twords = 0, thead = 0;
    if (tier && tier_off && (tier_count & 0xFFFFu)) {   /* the tier table as model_tier_table reads it; one it would refuse draws the base geometry anyway */
        const uint32_t rows = tier_count & 0xFFFFu, flags = tier_count >> 16, words = (flags & 0xFFu) ? (flags & 0xFFu) : MODEL_TIER_LEGACY_WORDS;
        thead = (flags & 0xFFu) ? ((flags & MODEL_TIER_LADDER) ? 20u : 8u) : 0u;
        if (!(flags & ~(0xFFu | MODEL_TIER_LADDER)) && !((flags & MODEL_TIER_LADDER) && !(flags & 0xFFu)) && rows == perms && words <= MODEL_TIER_MAX_WORDS && !(tier_off & 3u) &&
            tier_off <= full_size && full_size - tier_off >= thead + rows * words * 2u) {
            if (!rd(ctx, tier_off + thead, trows, rows * words * 2u)) return -1;
            twords = words;
        }
    }
    for (uint32_t q = 0; q < perms; q++) {   /* the geometries a gameplay draw can pick: each permutation's lod0 and lod1, and its tier geometry at `tier` */
        int16_t g[3] = { -1, -1, -1 };
        dce_memcpy(g, d + off[2] + q * MODEL_SLIM_PERM_BYTES + MODEL_SLIM_PERM_LODS, 4);
        if (twords) dce_memcpy(&g[2], trows + (q * twords + (tier - 1u < twords ? tier - 1u : twords - 1u)) * 2u, 2);
        for (int i = 0; i < 3; i++) {
            if (g[i] >= (int)geoms) { if (i < 2) return -1; continue; }   /* a tier word past the table: model_tier_geom answers the base */
            if (g[i] >= 0) p->geom_keep[g[i]] = 1;
        }
    }
    for (uint32_t g = 0; g < geoms; g++) {
        if (!p->geom_keep[g]) continue;
        uint16_t first, count;
        dce_memcpy(&first, d + off[5] + g * MODEL_SLIM_GEOM_BYTES, 2);
        dce_memcpy(&count, d + off[5] + g * MODEL_SLIM_GEOM_BYTES + 2, 2);
        if ((uint32_t)first + count > parts) return -1;
        for (uint32_t k = first; k < (uint32_t)first + count; k++) p->keep[k] = 1;
    }
    if (keep_alts && env_off && env_count) {   /* the visor's tessellated alternatives hang off its base part (record bytes 32..35, index + 1): they are not in any geometry */
        uint8_t base_keep[MODEL_SLIM_MAX_PARTS];
        dce_memcpy(base_keep, p->keep, sizeof(base_keep));
        for (uint32_t k = 0; k < parts; k++) {
            if (!base_keep[k]) continue;
            uint16_t alt[2];
            dce_memcpy(alt, d + off[6] + k * MODEL_SLIM_PART_BYTES + MODEL_SLIM_PART_ALTS,
                sizeof(alt));
            for (int i = 0; i < 2; i++) {
                if (alt[i] > parts) return -1;
                if (alt[i]) p->keep[alt[i] - 1u] = 1;
            }
        }
    }
    uint32_t nv = 0, ni = 0;
    for (uint32_t k = 0; k < parts; k++) {
        if (!p->keep[k]) continue;
        const uint8_t *r = d + off[6] + k * MODEL_SLIM_PART_BYTES;
        const uint32_t fv = model_slim_u32(r, 4), vc = model_slim_u32(r, 8), fi = model_slim_u32(r, 12), ic = model_slim_u32(r, 16);
        if (fv > vcount || vc > vcount - fv || fi > index_units || ic > index_units - fi) return -1;
        p->first_vertex[k] = nv;
        p->first_index[k] = ni;
        nv += vc;
        ni += ic;
    }
    if (!nv || !ni) return -1;
    p->full_size = full_size; p->vcount = vcount; p->kept_vertices = nv; p->kept_indices = ni; p->old_tail_off = detail; p->parts = parts; p->geoms = geoms;
    p->env_off = env_off; p->tier_off = tier_off; p->tier_count = tier_count; p->texanim_off = texanim_off; p->tier = tier;
    p->index_off = model_slim_align(off[7] + nv * MODEL_SLIM_VERTEX_BYTES);
    p->tail_off = model_slim_align(p->index_off + ni * 2u);
    p->new_size = p->tail_off + (full_size - detail);
    return p->new_size < full_size ? 0 : -1;   /* nothing to drop: whole */
}

/* One range per run of consecutive kept parts (the Chief and the hands are one run each of vertices and indices). */
static inline int model_slim_ranges(const model_slim_t *p, const uint8_t *d, model_slim_read_fn rd, const void *ctx, uint8_t *dst, int indices) {
    uint32_t off[MODEL_SLIM_SECTIONS];
    dce_memcpy(off, d + MODEL_SLIM_H_SECTIONS, sizeof(off));
    const uint32_t unit = indices ? 2u : MODEL_SLIM_VERTEX_BYTES, src0 = indices ? off[8] : off[7], dst0 = indices ? p->index_off : off[7];
    uint32_t run_from = 0, run_to = 0, run_len = 0;
    for (uint32_t k = 0; k < p->parts; k++) {
        if (!p->keep[k]) continue;
        const uint8_t *r = d + off[6] + k * MODEL_SLIM_PART_BYTES;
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
static inline int model_slim_build(const model_slim_t *p, const uint8_t *d, uint32_t head_size, model_slim_read_fn rd, const void *ctx, uint8_t *dst) {
    uint32_t off[MODEL_SLIM_SECTIONS];
    dce_memcpy(off, d + MODEL_SLIM_H_SECTIONS, sizeof(off));
    if (off[7] > head_size) return -1;
    dce_memset(dst, 0, p->new_size);
    dce_memcpy(dst, d, off[7]);
    dce_memcpy(dst + MODEL_SLIM_H_VERTEX_COUNT, &p->kept_vertices, 4);
    dce_memcpy(dst + MODEL_SLIM_H_INDEX_COUNT, &p->kept_indices, 4);
    dce_memcpy(dst + MODEL_SLIM_H_SECTIONS + 8u * 4u, &p->index_off, 4);   /* section [8], the index block: it moved up with the dropped vertices (F89 / F91: left stale, draw_part read indices past the slice) */
    const uint32_t detail = p->old_tail_off;
    uint32_t moved = p->tail_off;   /* the detail table is the first thing of the tail */
    dce_memcpy(dst + MODEL_SLIM_H_DETAIL_OFF, &moved, 4);
    if (p->env_off) { moved = p->env_off - detail + p->tail_off; dce_memcpy(dst + MODEL_SLIM_H_ENV_OFF, &moved, 4); }
    if (p->tier_off) { moved = p->tier_off - detail + p->tail_off; dce_memcpy(dst + MODEL_SLIM_H_TIER_OFF, &moved, 4); }
    if (p->texanim_off) { moved = p->texanim_off - detail + p->tail_off; dce_memcpy(dst + MODEL_SLIM_H_TEXANIM_OFF, &moved, 4); }
    for (uint32_t k = 0; k < p->parts; k++) {   /* the part table: kept parts get their new ranges, the rest are emptied */
        uint8_t *r = dst + off[6] + k * MODEL_SLIM_PART_BYTES;
        if (p->keep[k]) {
            dce_memcpy(r + 4, &p->first_vertex[k], 4);
            dce_memcpy(r + 12, &p->first_index[k], 4);
        } else
            dce_memset(r + 4, 0, 16);   /* first_vertex, vertex_count, first_index, index_count */
    }
    for (uint32_t g = 0; g < p->geoms; g++)
        if (!p->geom_keep[g]) dce_memset(dst + off[5] + g * MODEL_SLIM_GEOM_BYTES, 0, 4);   /* first_part, part_count */
    if (!model_slim_ranges(p, d, rd, ctx, dst, 0) || !model_slim_ranges(p, d, rd, ctx, dst, 1)) return -1;
    if (p->full_size > detail && !rd(ctx, detail, dst + p->tail_off, p->full_size - detail)) return -1;
    if (p->tier_off && (p->tier_count & 0xFFFFu)) {   /* tier 0: every tier row answers "none"; else only the words that name a dropped geometry. model_tier_geom then falls back to the base (lod0) */
        const uint32_t rows = p->tier_count & 0xFFFFu, flags = p->tier_count >> 16, words = (flags & 0xFFu) ? (flags & 0xFFu) : MODEL_TIER_LEGACY_WORDS;
        const uint32_t head = (flags & 0xFFu) ? ((flags & MODEL_TIER_LADDER) ? 20u : 8u) : 0u;
        const uint32_t at = p->tier_off - detail + p->tail_off + head, bytes = rows * words * 2u;
        if (at + bytes <= p->new_size) {
            if (!p->tier) dce_memset(dst + at, 0xFF, bytes);   /* s16 -1 */
            else
                for (uint32_t w = 0; w < rows * words; w++) {
                    int16_t g;
                    dce_memcpy(&g, dst + at + w * 2u, 2);
                    if (g >= 0 && ((uint32_t)g >= p->geoms || !p->geom_keep[g])) { g = -1; dce_memcpy(dst + at + w * 2u, &g, 2); }
                }
        }
    }
    return 0;
}

/* Where a gameplay map loads the sliced blob (level.c model_row): MODEL_SLIM_LOW the Chief (every tier is inside his blob) and the first person hands (HERO_TIERS), MODEL_SLIM_TIER every
 * other models.pak model that is not a character (its draw tier is OBJECT DETAIL's). Never in a baked cutscene (cinema_mode: its scene actor Chief keeps the High / Super high cut, a camera
 * inside a hull its top tier) or the viewer / gallery (every tier is what it shows). */
#define MODEL_SLIM_NONE 0
#define MODEL_SLIM_LOW 1
#define MODEL_SLIM_TIER 2
static inline int model_slim_wanted(int cinema, int gallery, int kind) { return cinema || gallery ? MODEL_SLIM_NONE : kind; }

#endif
