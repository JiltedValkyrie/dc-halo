/* The cutscene-only 512 px base maps of every character. Portable (no KOS), host tested by tests/hero512_test.c; level.c hero512_* holds the textures.
 *
 * User rulings 2026-10-22: "512 VQ is allowed for CHIEF and Cortana EXCEPTION for their base textures in cutscenes ONLY"; "Performance yeah keep it low"; "Balanced+ can
 * receive the 512vq". It reverses the 2026-10-20 ruling "no 512x512 anything" (texcap.h TEXCAP_MAX_SIDE) for those maps and nothing else.
 * Her widening 2026-10-25: "It's only for cutscenes that the better textures happen"; "Give marines, crewman, pilot and enemies their 512x512 too in cutscenes. Everyone gets
 * 512 in cutscenes now because we have the space"; "We will lower the scenes with 512x512 selectively as we need to, if we have to and the buffer does not catch it": the
 * default is the better map for EVERY character of EVERY cutscene (no distance rule any more), and only a scene whose pool does not hold them all is lowered, the way the
 * OUTPOST voices are (outpost_voice.c ov_prepare): a priority-ordered list, each map loaded only if it fits the free pool, one serial line
 * "CUTSCENE 512: N of M at 512, X KB free". The Halo 2 Chief stays at 256 (his campaign row carries no such map: chief2_tex256).
 *
 * OpenCE: rasterizer_xbox.c rasterizer_set_texture binds a shader's base map at its authored size and the model pass samples it with the mip chain, so this moves
 * toward OpenCE. DREAMCAST ADAPTATION: the pool is ~1.8 MB at 640x480, so the better map is a SECOND bitmaps.pak entry (HERO512_DATA_INDEX of the same tag, its own VQ
 * codebook; convert_bitmaps.py cutscene_twin_entry, apply_preferred_models.py for Cortana's H2 map). Never upscaled: the entry's square side is the largest power of two whose
 * square does not hold more pixels than the original (512x512 -> 512, 512x256 and 256x512 -> 256), 512 at most (hero512_twin_side), and it is only made when it is larger than the
 * gameplay map. The gameplay entries are byte for byte what they were: the twin is selected only by level.c hero512_pick in a cutscene (cinema_mode or cinematic_on) and not in
 * the Performance preset (the texture cap, texcap.h, stays on there). It is read from the pak straight into the pool when the cutscene starts (a baked one while it loads) and freed
 * when it ends: no RAM copy is kept, so a scene costs its twins in VRAM and one twin's size in RAM for the length of one read.
 * Everything else, every other texture and every gameplay path, never reaches this code. */
#ifndef DCE_HERO512_H
#define DCE_HERO512_H

#include <stddef.h>
#include <sh4zam/shz_sh4zam.h>
#include <stdint.h>

#define HERO512_DATA_INDEX 0xB0   /* bitmaps.pak data index of the derived entry (convert_bitmaps.py HERO512_DATA_INDEX; 0x80+ composites, 0x90 ripple, 0xA0 self-illum, 0xF0 sheen) */
#define HERO512_SIDE 512          /* the largest side of a twin */
#define HERO512_RESERVE_CINEMA (32u * 1024u)    /* VRAM that must stay free after an upload in a baked cutscene: it loads no weapon */
#define HERO512_RESERVE_LEVEL (192u * 1024u)    /* in an in-level cutscene: the slack weapons picked up later need (level.c FIT_SLACK) */
#define HERO512_LADDER_TIGHT 1    /* hero_base_tex_size: the RAM ladder's step from which a map is tight (the ladder's "Chief / Cortana 256 on tight maps") */

/* Which character a map belongs to, for hero_base_tex_size. HERO_LEAD: Keyes and Johnson (level.c shadow_hero). */
enum { HERO_CHIEF1, HERO_CHIEF2, HERO_CORTANA, HERO_OTHER, HERO_LEAD };

/* THE switch. The side (pixels) a character's cutscene base map may take: HERO512_SIDE, or 0 for "the gameplay map only".
 * character: HERO_*; texcap_on: the Performance preset (or the 768x480 pool), where the texture cap stays on; ladder_step: the RAM ladder's step for this map (0 = roomy).
 * The Halo 2 Chief is never above his 256 map; a tight map (ladder_step >= HERO512_LADDER_TIGHT) and the Performance preset keep the gameplay maps.
 * SETTINGS DIET (her order 2026-11-15 via Lead): only the main characters (the Chief, Cortana, Keyes, Johnson) take a 512 map; every other character keeps its
 * gameplay map (256 px at most): no twin in VRAM, no read buffer at the scene's load. */
static inline unsigned hero_base_tex_size(int character, int texcap_on, int ladder_step) {
    if (character == HERO_CHIEF2 || character == HERO_OTHER) return 0;
    if (texcap_on || ladder_step >= HERO512_LADDER_TIGHT) return 0;
    return HERO512_SIDE;
}

/* The 512 maps exist only in a cutscene, and not in the Performance preset. */
static inline int hero512_scope(int performance, int in_cutscene) { return in_cutscene && !performance; }

/* The twin's square side for an original of w x h pixels: the largest power of two (at most HERO512_SIDE) whose square holds no more pixels than the original; 0 when under 16. */
static inline unsigned hero512_twin_side(unsigned w, unsigned h) {
    const uint64_t area = (uint64_t)w * h;
    unsigned side = 0;
    for (unsigned s = 16; s <= HERO512_SIDE; s <<= 1)
        if ((uint64_t)s * s <= area) side = s;
    return side;
}

/* The bytes of a VQ map of that side with its whole mip chain (codebook 2048 B, one index byte per 2x2 block, the chain down to 1x1): 89430 for 512, 23894 for 256, 7510 for 128. */
static inline uint32_t hero512_twin_bytes(unsigned side) {
    uint32_t total = 2048;
    for (unsigned s = side; s >= 1; s >>= 1) total += s >= 2 ? (s / 2) * (s / 2) : 1;
    return total;
}

/* The free pool and what one scene asked of it (the same shape as outpost_voice.c: fits, then load, then one line). */
typedef struct { size_t free_vram, reserve; unsigned wanted, loaded; } hero512_budget_t;

/* Whether a map of `bytes` still fits after this scene's earlier maps, keeping the reserve. */
static inline int hero512_fits(const hero512_budget_t *b, size_t bytes) { return b->free_vram >= bytes + b->reserve; }

/* The map is taken: the pool has `bytes` less. */
static inline void hero512_admit(hero512_budget_t *b, size_t bytes) { b->free_vram -= bytes; b->loaded++; }

/* The order of the list, smaller first: tier 0 the Chief and Cortana, 1 the other featured heroes (Keyes, Johnson), 2 everyone else; inside a tier the larger bounding radius
 * (the bigger on screen) first. */
static inline uint32_t hero512_rank_key(unsigned tier, float radius) {
    const float r = shz_clampf(radius, 0.0f, 60.0f);
    return ((uint32_t)tier << 16) | (65535u - (uint32_t)(r * 1000.0f));
}

#endif
