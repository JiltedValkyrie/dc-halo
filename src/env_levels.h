/* Chief reflection mesh levels (VIDEO MORE OBJECT DETAIL): the pure policy shared by impostor.c (which preset gets which level), level.c (the env
 * pass) and the host tests. No SH4ZAM, no KOS. docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Chief visor reflection", "Preset mapping".
 *
 * A DEPARTURE FROM OPENCE (AGENTS.md): OpenCE draws every soso with its reflection at full quality (rasterizer_xbox_models.c set_environment_shader_pixel_shader,
 * per pixel mask and cube lookup). The Dreamcast has per vertex uv and mask, so the visor mesh is tessellated offline to follow them and the armor reflection
 * costs one more pass over about 1500 vertices; those are the CPU limits that make a quality knob necessary.
 *   level 1  ENV_LEVEL_VISOR  the visor on its base mesh (104 triangles)                             PERFORMANCE
 *   level 2  ENV_LEVEL_TESS   the visor on its first tessellation (4x triangles)                      BALANCED
 *   level 3  ENV_LEVEL_FULL   the visor on its first tessellation (4x) and the armor reflection        FIDELITY and every cutscene
 * The visor's second tessellation (16x) is never drawn and no longer baked (her order 2026-12-07, F-VISOR-4X-CAP, perf: 1,248 triangles a cutscene Chief). */
#ifndef ENV_LEVELS_H
#define ENV_LEVELS_H

#include <stdint.h>

#define ENV_LEVEL_VISOR 1
#define ENV_LEVEL_TESS 2
#define ENV_LEVEL_FULL 3
#define ENV_LEVELS 3
/* An env record with this minimum level never gets the reflection pass (env_level_draws is false at every level): it is an enemy's soso cube
 * reflection, drawn only as the chrome matcap pass on the near mesh (tools/assets/env_reflect.py SHEEN_ENV_SPEC, level.c draw_matcap_part). */
#define ENV_LEVEL_SHEEN 4
/* Ring water sheen (tools/assets/ring_sheen.py, docs/archive/graphics/SPACE_RENDERING.md "Ring water sheen"): records with their own pass, drawn whatever the quality
 * levels (env_level_draws is false for both). ENV_LEVEL_RING: the x10 ring's reflection through its per pixel mask (level.c draw_ring_part);
 * ENV_LEVEL_SKY_RING: a sky ring's invented sheen (level.c gsky_load). ext bits 8..31 name the mask bitmap, at bitmaps.pak data index
 * ENV_MASK_DATA_INDEX of that tag. */
#define ENV_LEVEL_RING 5
#define ENV_LEVEL_SKY_RING 6
#define ENV_MASK_DATA_INDEX 0xF0
/* Glass (tools/assets/env_reflect.py glass_env_source, docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Glass"): a shader_transparent_glass, or a transparent generic
 * whose first map is a reflection cube, on a model (any shader kind). Its own passes, whatever the levels (env_level_draws is false): the tint
 * multiply (flags ENV_FLAG_GLASS_TINT, rgb888 in ext bits 8..31) and the reflection (glass_refl_mode). The vertex pad byte is not a mask here. */
#define ENV_LEVEL_GLASS 7
#define ENV_FLAG_GLASS_TINT 2

static inline uint32_t env_record_mask_tag(uint32_t ext) { return ext >> 8; }
static inline uint32_t env_record_glass_tint(uint32_t ext) { return ext >> 8; }   /* 0xBBGGRR */

/* The glass reflection a REFLECTIONS value draws (CE fidelity plan Phase D1, the user's ruling 2026-10-21: glass is never bare). value / full: the
 * option's value and its FULL value (WALL REFLECTIONS for the level's glass and object glass, VEHICLE REFLECTIONS for a vehicle's); sphere: the baked
 * sphere map is in the pak. GLASS_REFL_SPHERE: OpenCE's cube reflection as a sphere map (Fidelity, Xtreme); GLASS_REFL_MATCAP: the shared chrome
 * picture tinted by the map's mean (MEDIUM); GLASS_REFL_NONE: the tint pass only (OFF, BASIC: Performance, Balanced; user ruling 2026-10-21). */
#define GLASS_REFL_NONE 0     /* OFF, BASIC: no reflection pass, the tint only (user ruling 2026-10-21: the chrome glass cost Performance frames even at OFF) */
#define GLASS_REFL_MATCAP 1
#define GLASS_REFL_SPHERE 2
static inline int glass_refl_mode(int value, int full, int sphere) {
    if (value >= full && sphere) return GLASS_REFL_SPHERE;
    return value >= full - 1 ? GLASS_REFL_MATCAP : GLASS_REFL_NONE;   /* MEDIUM (and FULL without a sphere map): the chrome glass */
}

/* DCMD env record word @52 (ENV_ENTRY "ext", tools/assets/env_reflect.py): bits 0..7 = the lowest level that draws this shader's reflection (0 in every
 * pak built before the armor: the visor, level 1). */
static inline unsigned env_record_min_level(uint32_t ext) {
    unsigned l = (unsigned)(ext & 255u);
    return l ? l : ENV_LEVEL_VISOR;
}

/* 1 when a shader with this minimum level is drawn at `level`. */
static inline int env_level_draws(unsigned level, unsigned min_level) {
    return level >= min_level && min_level >= ENV_LEVEL_VISOR && min_level <= ENV_LEVELS;
}

/* DCMD part record bytes 32..35 (the old pad): the alternative, tessellated parts of a part that has a reflection: u16 index + 1 of the first tessellation
 * (4x triangles, level 2) at 32 and of the second (16x) at 34; 0: none. The alternatives are parts at the END of the part table that no geometry
 * lists, with the same shader, so they are only reachable from here. -> the mesh to draw: 0 the part itself, 1 the 4x alternative. The 16x one is never
 * drawn (F-VISOR-4X-CAP; an older pak still holds it, a new bake writes 0): level 2 and 3 both take the 4x; no 4x, the part itself. */
static inline unsigned env_mesh_for_level(unsigned level, unsigned alt1) {
    return level >= ENV_LEVEL_TESS && alt1 ? 1 : 0;
}

/* Gameplay never shows the Chief's armor reflection on a seated driver (the a30 Warthog): dropping to the visor tessellation there keeps the object
 * vertex share (src/level.c OBJECT_VERTEX_BUDGET); cutscenes always use the full level. */
static inline unsigned env_level_for(unsigned preset_level, int cinematic, int seated) {
    if (cinematic)
        return ENV_LEVEL_FULL;
    if (preset_level < ENV_LEVEL_VISOR)
        return ENV_LEVEL_VISOR;
    if (preset_level > ENV_LEVELS)
        preset_level = ENV_LEVELS;
    return seated && preset_level > ENV_LEVEL_TESS ? ENV_LEVEL_TESS : preset_level;
}

#endif
