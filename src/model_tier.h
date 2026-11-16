/* Hero detail tiers (OBJECT DETAIL): the pure rule shared by level.c draw_regions / draw_models and the host test. No SH4ZAM, no KOS.
 * tools/assets/convert_models.py stores, besides lod0 (Performance), more near geometries per permutation:
 * - HALO_LODS, the Chief (user ruling 2026-10-21): Halo's own levels of detail, never machine decimated. Performance low (lod0), Balanced medium,
 *   Fidelity high, Xtreme super high (since 2026-10-22 a hand cut of it, tools/assets/blender_cut_chief.py); lod1 is super low. The far switch is OpenCE's (models.c:1059-1064 render_model: below the near slot's
 *   detail_cutoff_pixels the next lower geometry; render_cameras.c:340-354 the projected diameter; render_objects.c:456-471 a movie star in a
 *   cinematic gets REAL_MAX). Dreamcast departure: OBJECT DETAIL fixes the near slot instead of OpenCE walking all five by pixels (SH4 vertex cost).
 *   In a cinematic at OBJECT DETAIL Balanced and up (user rulings 2026-10-21, capped 2026-10-22) the Chief takes OpenCE's own pick, never above the
 *   setting: the movie star the highest slot the setting allows, any other cinematic Chief the detail_cutoff_pixels ladder (model_tier_cinematic).
 *   Balanced stops at medium, Fidelity at high, only Xtreme reaches super high. Performance keeps lod0 there too.
 * - HERO_TIERS, the first person hands (user ruling 2026-10-20): Balanced 0.8 of the source, Fidelity the whole source (OpenCE
 *   first_person_weapons.c:601-614: 0 pixels over all-zero cutoffs), Performance lod0 (the halved hands). Xtreme takes the last tier, Fidelity.
 *
 * DCMD header @88 tier_off u32, @92 tier_count u32 (both 0 in every blob without tiers): low 16 bits = perms, high 16 bits = geometries per row
 * (0: the two of a hands row), plus MODEL_TIER_LADDER. Rows of 0: per permutation s16 balanced, s16 fidelity. Rows of 3: far_pixels f32, radius
 * f32, with MODEL_TIER_LADDER three more f32 (the detail_cutoff_pixels of the balanced, fidelity, xtreme geometries' slots), then per
 * permutation s16 balanced, fidelity, xtreme. Geometry -1 = none. */
#ifndef MODEL_TIER_H
#define MODEL_TIER_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include <string.h>

#define MODEL_TIER_PERFORMANCE 0
#define MODEL_TIER_BALANCED 1
#define MODEL_TIER_FIDELITY 2
#define MODEL_TIER_XTREME 3
#define MODEL_TIER_LEGACY_WORDS 2   /* geometries per row of a table whose @92 high bits are 0 */
#define MODEL_TIER_MAX_WORDS 3
#define MODEL_TIER_LADDER 0x100u    /* @92 high half: the Halo LOD head also carries the ladder cutoffs */

typedef struct {
    const uint8_t *rows;   /* NULL: no tiers */
    unsigned words;        /* geometries per row */
    float far_pixels;      /* > 0: lod1 below this projected diameter (OpenCE pixels), see model_tier_far */
    float radius;          /* the object's bounding radius for that diameter */
    float ladder[3];       /* > 0: the detail_cutoff_pixels of the balanced, fidelity, xtreme geometries' slots, see model_tier_cinematic */
} model_tier_t;

/* The tier table of a blob of `size` bytes with `perms` permutations; rows NULL when it has none or it does not fit. */
static inline model_tier_t model_tier_table(const uint8_t *d, uint32_t size, unsigned perms) {
    model_tier_t t = { NULL, 0, 0.0f, 0.0f, { 0.0f, 0.0f, 0.0f } };
    uint32_t off = 0, count = 0;
    if (size < 96) return t;
    memcpy(&off, d + 88, 4);
    memcpy(&count, d + 92, 4);
    unsigned rows = count & 0xFFFFu, flags = count >> 16, words = flags & 0xFFu, ladder = (flags & MODEL_TIER_LADDER) != 0;
    unsigned head = words ? (ladder ? 20u : 8u) : 0u;
    if ((flags & ~(0xFFu | MODEL_TIER_LADDER)) || (ladder && !words)) return t;
    if (!words) words = MODEL_TIER_LEGACY_WORDS;
    if (!rows || rows != perms || words > MODEL_TIER_MAX_WORDS || off < 96 || (off & 3) || off > size ||
        (size - off) < head || (size - off - head) / (2u * words) < rows)
        return t;
    if (head) {
        memcpy(&t.far_pixels, d + off, 4);
        memcpy(&t.radius, d + off + 4, 4);
        if (!(t.far_pixels > 0.0f && t.radius > 0.0f)) t.far_pixels = t.radius = 0.0f;
    }
    if (ladder) {
        memcpy(t.ladder, d + off + 8, sizeof(t.ladder));
        if (!(t.radius > 0.0f && t.ladder[0] > 0.0f && t.ladder[0] <= t.ladder[1] && t.ladder[1] <= t.ladder[2]))
            t.ladder[0] = t.ladder[1] = t.ladder[2] = 0.0f;   /* not a usable ladder: model_tier_cinematic keeps the setting */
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
    float z = shz_fabsf(depth);
    if (z < 0.1f) z = 0.1f;
    return focal * 2.0f * t->radius * scale < t->far_pixels * z;
}

/* The same switch with a hold band around the edge (character near floor, docs/PERF_NOTES.md "Character near floor"): a character stays in the state
 * it was in while its view depth is within `hold` wu of the edge depth far_pixels puts it at (focal * 2 * radius * scale / far_pixels), so it does not
 * flip between its near and far mesh as the camera or the actor jitters across the line. Outside the band this is model_tier_far exactly: far past
 * edge + hold, near inside edge - hold (the lead's piece B hysteresis, about 0.5 wu in all, the band is 2 * hold). was_far is last frame's answer. */
static inline int model_tier_far_hold(const model_tier_t *t, float focal, float scale, float depth, int movie_star_in_cinematic, int was_far, float hold) {
    if (!t->rows || t->far_pixels <= 0.0f || movie_star_in_cinematic) return 0;
    float z = shz_fabsf(depth);
    if (z < 0.1f) z = 0.1f;
    const float edge = focal * 2.0f * t->radius * scale / t->far_pixels;
    return z > (was_far ? edge - hold : edge + hold);
}

/* The near tier of the Chief in a cinematic. OBJECT DETAIL Performance (and a table without Halo LODs) keeps `setting`. Else OpenCE's pick,
 * capped at `setting` (user ruling 2026-10-22, Dreamcast vertex cost: Balanced cutscenes use Halo's medium, high is Fidelity's and super high
 * Xtreme's only): render_objects.c:456-467 object_get_level_of_detail_pixels gives a movie star REAL_MAX, so the highest slot (super high);
 * any other object walks models.c:1059-1063 from the highest slot down while the projected diameter is below the slot's detail_cutoff_pixels
 * (the cyborg: super high 400, high 250, medium 120 px), below the medium cutoff Halo's low (lod0); model_tier_far still drops to super low
 * below far_pixels. A table without the ladder (an older pak) keeps `setting` for a non-star. Same diameter as model_tier_far. */
static inline unsigned model_tier_cinematic(const model_tier_t *t, unsigned setting, float focal, float scale, float depth, int movie_star) {
    if (setting < MODEL_TIER_BALANCED || setting > MODEL_TIER_XTREME || !t->rows || t->words != MODEL_TIER_MAX_WORDS) return setting;
    if (movie_star || !(t->ladder[0] > 0.0f)) return setting;   /* the star's REAL_MAX is the highest slot the setting allows */
    float z = shz_fabsf(depth);
    if (z < 0.1f) z = 0.1f;
    const float diameter_z = focal * 2.0f * t->radius * scale;   /* the projected diameter times the depth */
    for (unsigned tier = setting; tier >= MODEL_TIER_BALANCED; tier--)
        if (diameter_z >= t->ladder[tier - 1] * z) return tier;
    return MODEL_TIER_PERFORMANCE;
}

/* The Chief riding a gameplay vehicle or lying dead (user ruling 2026-10-24: "use Low H1 model for vehicles in gameplay ... Warthog/ghost/banshee all
 * other player-driven vehicles and death get low LOD for Chief"; "when he is in in-game cinematic you can bump it up LOD like pelican/drop-ship"):
 * Halo's low (lod0, 653 triangles) at every OBJECT DETAIL; a cinematic keeps `tier` (model_tier_cinematic's pick). Dreamcast departure: OpenCE
 * draws the seated or dead unit at the slot its projected size picks (models.c:1059-1063); here a seated Chief is drawn on top of the vehicle he
 * rides (the a30 Warthog scene's triangle gate, test_vehicle_draw) and a death body under the dead camera, both SH4 vertex cost the player
 * rarely sees up close. */
static inline unsigned model_tier_rider(unsigned tier, int seated_or_dead, int cinematic) {   /* also FIREFIGHT's Chief bots (level.c: placement_t.bot, her rule 2026-10-25: bots are always low) */
    return seated_or_dead && !cinematic ? MODEL_TIER_PERFORMANCE : tier;
}

/* FIREFIGHT's Chief bots (her rule 2026-10-25): drawn at Halo's low near tier (model_tier_rider) and NEVER on the far mesh (the far LOD is OpenCE's switch below far_pixels, models.c:1059-1064; a
 * low projected size is not a reason here: the third person camera is close to them and the far models' arms break up close). The far mesh is allowed, only not up close: see
 * model_tier_far_allowed below. */
#define MODEL_TIER_FAR_MIN_WU 12.2f   /* the marine's near floor: OpenCE's super low cutoff of 30 px of projected diameter (models.c:1059-1063), about 12.2 wu (convert_models.py CHARACTER_FLOOR) */
/* Her refinement (2026-10-25): the far mesh may be used, but never up close: a Chief bot or an enemy takes it only at or past MODEL_TIER_FAR_MIN_WU from the camera (squared distance in,
 * the world distance, not the view depth). The player's own body is not asked. level.c draw_models: lod_far for a bot, floor_near for an enemy without a far head of its own. */
static inline int model_tier_far_allowed(float dist2) { return dist2 >= MODEL_TIER_FAR_MIN_WU * MODEL_TIER_FAR_MIN_WU; }

/* SUPER XFAR (#265, her ruling 2026-11-13: "xxfar when they are <24px ... never appear above 24px"; Halo: DCE DEPARTURE F-SUPER-XFAR, SH-4 vertex
 * cost): a third character geometry (90..110 triangles, Cortana's boxes) past the far mesh. OpenCE models.c:1059-1063 stops at super low, the last
 * slot below detail_cutoff_pixels; this one is below that. The measure is the one render_model walks: render_objects.c:456-471 gives it
 * render_cameras.c:340-354 (projection_world_to_screen.j / max(|view depth|, 0.1) * radius * 2; j is the port's focal, the radius the tier's, as
 * model_tier_far; models.c:1207 is its inverse, a debug label). The hold band lies past the edge only: in at edge + 2 * hold, out at the edge, so it is
 * never drawn above 24 px. */
#define MODEL_TIER_SXFAR_PIXELS 24.0f
static inline int model_tier_sxfar_hold(float radius, float focal, float scale, float depth, int was_sxfar, float hold) {
    if (!(radius > 0.0f)) return 0;
    float z = shz_fabsf(depth);
    if (z < 0.1f) z = 0.1f;
    const float edge = focal * 2.0f * radius * scale * (1.0f / MODEL_TIER_SXFAR_PIXELS);
    return z > (was_sxfar ? edge : edge + 2.0f * hold);
}
/* #265 (her order 2026-11-15, Lead's reading (a): "xxfar beyond 55 wu", at least there): a campaign enemy past MODEL_TIER_SXFAR_ENEMY_WU of the camera is its SUPER
 * XFAR whatever its projected size (the 24 px switch above still takes it nearer). The same hold band past the edge (squared world distance in). Halo: DCE DEPARTURE as
 * F-SUPER-XFAR (OpenCE models.c:1059-1063 stops at super low). */
#define MODEL_TIER_SXFAR_ENEMY_WU 55.0f
static inline int model_tier_sxfar_enemy(float dist2, int was_sxfar, float hold) {
    const float edge = MODEL_TIER_SXFAR_ENEMY_WU + (was_sxfar ? 0.0f : 2.0f * hold);
    return dist2 > edge * edge;
}

/* Character tier side paks (tools/assets/convert_models.py CHARACTER_TIERS, user rulings 2026-10-22): a non-hero character with hand cuts of
 * Halo's low, medium and high slots is three whole blobs without a tier table; models.pak holds the Performance one (the low cut), models_b.pak
 * the Balanced one (the medium cut), models_f.pak the Fidelity and Xtreme one (the high cut, never super high). A side pak is 'DCMT' | count |
 * count x {tag, offset, size, crc32 of the tag's models.pak blob} | blobs. Dreamcast departure: OpenCE models.c:1059-1063 walks every slot by
 * detail_cutoff_pixels each frame (render_objects.c:456-467 the pixels); here each load (level_view) reads one slot's blob for OBJECT DETAIL, so one
 * blob per character is in RAM (16 MB) and the SH4 transforms the hand cut, never super high. */
#define MODEL_TIER_PAK_NONE 0u       /* every model from models.pak */
#define MODEL_TIER_PAK_BALANCED 1u   /* models_b.pak */
#define MODEL_TIER_PAK_FIDELITY 2u   /* models_f.pak: Fidelity and Xtreme */
#define MODEL_TIER_PAK_ARENA 3u      /* models_a.pak: OUTPOST / FIREFIGHT only, the organic props' one geometry, cut to <= 100 triangles or the user's hand cut (near == far; convert_models.py ARENA_FAR_TRIS) */
#define MODEL_TIER_PAK_WORDS 4u      /* u32 per side pak row */

#include <stdio.h>

typedef struct {
    FILE *file;        /* models.pak or the side pak */
    uint32_t offset, size;
    uint32_t crc;      /* side pak row: the models.pak blob's crc32 (the cards' model_crc) */
    unsigned tier;     /* MODEL_TIER_PAK_*: NONE = the models.pak row */
    unsigned slim;     /* MODEL_SLIM_*: a gameplay map loads the sliced blob (model_slim.h: LOW the Chief and the first person hands, TIER every other non-character at OBJECT DETAIL) */
    uint32_t tag;      /* the models.pak route: the model's tag (the MODEL SLIM serial row names it) */
    const uint8_t *mem;   /* AIMED DETAIL: the blob already read into a memalign(32) buffer (file / offset unused); load_model adopts it */
} model_row_t;

/* OBJECT DETAIL (MODEL_TIER_*) -> the side pak its level loads. */
static inline unsigned model_tier_pak_tier(unsigned object_detail) {
    if (object_detail == MODEL_TIER_BALANCED) return MODEL_TIER_PAK_BALANCED;
    if (object_detail == MODEL_TIER_FIDELITY || object_detail == MODEL_TIER_XTREME) return MODEL_TIER_PAK_FIDELITY;
    return MODEL_TIER_PAK_NONE;
}

#define MODEL_TIER_ARENA_PAK "models_a.pak"
static inline const char *model_tier_pak_name(unsigned pak_tier) {
    return pak_tier == MODEL_TIER_PAK_BALANCED ? "models_b.pak" : pak_tier == MODEL_TIER_PAK_FIDELITY ? "models_f.pak" : NULL;
}

/* The row of `tag` in a side pak index of `count` rows, -1 none. */
static inline int model_tier_pak_find(const uint32_t *rows, uint32_t count, uint32_t tag) {
    for (uint32_t i = 0; rows && i < count; i++)
        if (rows[i * MODEL_TIER_PAK_WORDS] == tag) return (int)i;
    return -1;
}

/* SUPER XFAR rows ride in models_x.pak (the far-far props' DCMT side pak, same {tag, offset, size, base crc} row). A character's row is taken only when
 * its crc is the loaded models.pak blob's (a stale bake reads as none) and the heap keeps `margin` past it. The blob is checked after its load:
 * the same node count as the base (it is posed with the base's skin), at most MODEL_SXFAR_MAX_BYTES. Returns the row, -1 none. */
#define MODEL_SXFAR_MAX_BYTES (16u * 1024u)
enum { MODEL_SXFAR_NONE = -1, MODEL_SXFAR_STALE = -2, MODEL_SXFAR_SIZE = -3, MODEL_SXFAR_RAM = -4 };
static inline int model_sxfar_row(const uint32_t *rows, uint32_t count, uint32_t tag, uint32_t base_crc, size_t free_ram, size_t margin) {
    const int k = model_tier_pak_find(rows, count, tag);
    if (k < 0) return MODEL_SXFAR_NONE;
    const uint32_t *r = rows + (uint32_t)k * MODEL_TIER_PAK_WORDS;
    if (r[3] != base_crc) return MODEL_SXFAR_STALE;
    if (!r[2] || r[2] > MODEL_SXFAR_MAX_BYTES) return MODEL_SXFAR_SIZE;
    if (free_ram < (size_t)r[2] + margin) return MODEL_SXFAR_RAM;
    return k;
}

#endif
