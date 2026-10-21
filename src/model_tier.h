/* Hero detail tiers (OBJECT DETAIL): the pure rule shared by level.c draw_regions / draw_models and the host test. No SH4ZAM, no KOS.
 * tools/assets/convert_models.py stores, besides lod0 (Performance), more near geometries per permutation:
 * - HALO_LODS, the Chief (user ruling 2026-10-21): Halo's own levels of detail, never decimated. Performance low (lod0), Balanced medium,
 *   Fidelity high, Xtreme super high; lod1 is super low. The far switch is OpenCE's (models.c:1046-1051 render_model: below the near slot's
 *   detail_cutoff_pixels the next lower geometry; render_cameras.c:340-354 the projected diameter; render_objects.c:454-469 a movie star in a
 *   cinematic gets REAL_MAX). Dreamcast departure: OBJECT DETAIL fixes the near slot instead of OpenCE walking all five by pixels (SH4 vertex cost).
 * - HERO_TIERS, the first person hands (user ruling 2026-10-20): Balanced 0.8 of the source, Fidelity the whole source (OpenCE
 *   first_person_weapons.c:583-596: 0 pixels over all-zero cutoffs), Performance lod0 (the halved hands). Xtreme takes the last tier, Fidelity.
 *
 * DCMD header @88 tier_off u32, @92 tier_count u32 (both 0 in every blob without tiers): low 16 bits = perms, high 16 bits = geometries per row
 * (0: the two of a hands row). Rows of 0: per permutation s16 balanced, s16 fidelity. Rows of 3: far_pixels f32, radius f32, then per
 * permutation s16 balanced, fidelity, xtreme. Geometry -1 = none. */
#ifndef MODEL_TIER_H
#define MODEL_TIER_H

#include <stdint.h>
#include <string.h>

#define MODEL_TIER_PERFORMANCE 0
#define MODEL_TIER_BALANCED 1
#define MODEL_TIER_FIDELITY 2
#define MODEL_TIER_XTREME 3
#define MODEL_TIER_LEGACY_WORDS 2   /* geometries per row of a table whose @92 high bits are 0 */
#define MODEL_TIER_MAX_WORDS 3

typedef struct {
    const uint8_t *rows;   /* NULL: no tiers */
    unsigned words;        /* geometries per row */
    float far_pixels;      /* > 0: lod1 below this projected diameter (OpenCE pixels), see model_tier_far */
    float radius;          /* the object's bounding radius for that diameter */
} model_tier_t;

/* The tier table of a blob of `size` bytes with `perms` permutations; rows NULL when it has none or it does not fit. */
static inline model_tier_t model_tier_table(const uint8_t *d, uint32_t size, unsigned perms) {
    model_tier_t t = { NULL, 0, 0.0f, 0.0f };
    uint32_t off = 0, count = 0;
    if (size < 96) return t;
    memcpy(&off, d + 88, 4);
    memcpy(&count, d + 92, 4);
    unsigned rows = count & 0xFFFFu, words = count >> 16;
    unsigned head = words ? 8u : 0u;
    if (!words) words = MODEL_TIER_LEGACY_WORDS;
    if (!rows || rows != perms || words > MODEL_TIER_MAX_WORDS || off < 96 || (off & 3) || off > size ||
        (size - off) < head || (size - off - head) / (2u * words) < rows)
        return t;
    if (head) {
        memcpy(&t.far_pixels, d + off, 4);
        memcpy(&t.radius, d + off + 4, 4);
        if (!(t.far_pixels > 0.0f && t.radius > 0.0f)) t.far_pixels = t.radius = 0.0f;
    }
    t.rows = d + off + head;
    t.words = words;
    return t;
}

/* The near geometry to draw for permutation `perm` at `tier` (MODEL_TIER_*): the tier's geometry when the table has a valid one (a tier past the
 * row takes its last geometry), else `base` (lod0). */
static inline int model_tier_geom(const model_tier_t *t, unsigned perm, unsigned tier, int base, unsigned geoms) {
    if (!t->rows || tier == MODEL_TIER_PERFORMANCE || tier > MODEL_TIER_XTREME) return base;
    unsigned word = tier - 1 < t->words ? tier - 1 : t->words - 1;
    int16_t g;
    memcpy(&g, t->rows + (perm * t->words + word) * 2, 2);
    return g >= 0 && (unsigned)g < geoms ? g : base;
}

/* OpenCE's far switch (render_model's cutoff of the near slot): 1 when the projected diameter focal * 2 * radius * scale / depth is below
 * far_pixels. depth is the view depth of the object, its absolute value clamped to 0.1 (render_frustum_sphere_diameter_in_pixels). A movie star
 * in a cinematic never switches (REAL_MAX pixels). */
static inline int model_tier_far(const model_tier_t *t, float focal, float scale, float depth, int movie_star_in_cinematic) {
    if (!t->rows || t->far_pixels <= 0.0f || movie_star_in_cinematic) return 0;
    float z = depth < 0.0f ? -depth : depth;
    if (z < 0.1f) z = 0.1f;
    return focal * 2.0f * t->radius * scale < t->far_pixels * z;
}

#endif
