/* Hero detail tiers (OBJECT DETAIL): the pure rule shared by level.c draw_regions and the host test. No SH4ZAM, no KOS.
 * tools/assets/convert_models.py HERO_TIERS stores, for the Chief and his first person hands, two more near geometries: BALANCED (the Chief at 1600
 * triangles, the hands at 0.8 of the source) and FIDELITY (the whole Xbox source). User ruling 2026-10-20: "better looking Chief", the budget broken
 * on purpose. Fidelity is OpenCE (models.c:1046-1051 render_model picks the highest geometry, no triangle budget; first_person_weapons.c:583-596 the
 * hands with 0 pixels over all-zero cutoffs: super high). PERFORMANCE keeps lod0 (the 1200 budget / the halved hands), the Dreamcast departure
 * for the SH4's vertex cost (docs/PERF_NOTES.md character LOD).
 *
 * DCMD header @88 tier_off u32, @92 tier_count u32 (= perms; both 0 in every blob without tiers): per permutation s16 balanced, s16 fidelity
 * geometry, -1 none. */
#ifndef MODEL_TIER_H
#define MODEL_TIER_H

#include <stdint.h>
#include <string.h>

#define MODEL_TIER_PERFORMANCE 0
#define MODEL_TIER_BALANCED 1
#define MODEL_TIER_FIDELITY 2
#define MODEL_TIER_ENTRY 4

/* The tier table of a blob of `size` bytes with `perms` permutations, or NULL (none, or one that does not fit). */
static inline const uint8_t *model_tier_table(const uint8_t *d, uint32_t size, unsigned perms) {
    uint32_t off = 0, count = 0;
    if (size < 96) return NULL;
    memcpy(&off, d + 88, 4);
    memcpy(&count, d + 92, 4);
    if (!count || count != perms || off < 96 || (off & 3) || off > size || (size - off) / MODEL_TIER_ENTRY < count)
        return NULL;
    return d + off;
}

/* The near geometry to draw for permutation `perm` at `tier` (MODEL_TIER_*): the tier's geometry when the table has a valid one, else `base` (lod0). */
static inline int model_tier_geom(const uint8_t *table, unsigned perm, unsigned tier, int base, unsigned geoms) {
    if (!table || tier == MODEL_TIER_PERFORMANCE || tier > MODEL_TIER_FIDELITY) return base;
    int16_t g;
    memcpy(&g, table + perm * MODEL_TIER_ENTRY + (tier - 1) * 2, 2);
    return g >= 0 && (unsigned)g < geoms ? g : base;
}

#endif
