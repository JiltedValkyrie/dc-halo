#ifndef TEXCAP_H
#define TEXCAP_H
#include <stdint.h>

/* PERFORMANCE preset texture cap (Dreamcast departure, docs/archive/reference/ASSETS.md "Performance texture cap"). VRAM and fill-rate limit: the user
 * ordered that the performance preset never uploads a 256 px texture for an actor or for the landscape. Skies, sky objects, space
 * backdrops, vehicles, weapons, scenery, effects and the HUD keep their baked size.
 * Method: drop the top mip before upload. convert_bitmaps.py stores a chain smallest first, so the top level is the LAST bytes:
 * VQ  = (side/2)^2 index bytes (one byte per 2x2 block, the 2 KB codebook is shared by every level and stays),
 * raw = side^2 * 2 texel bytes (the 6 byte pad sits ahead of the 1x1 level). What remains is a valid chain of half the side at the same
 * offset. A texture without a mip chain, or a rectangle (sky clouds), cannot be halved this way and is left as baked.
 * The drop is reversible: `dropped` counts the levels removed (pak_texture.pad[0]) so a later upload with the cap off restores the baked
 * geometry from the entry itself, no second copy of the table. */
#define TEXCAP_SIDE 128

/* No upload is ever wider than this, whatever the preset or what it is for (the user's ruling 2026-10-20: no 512x512 anything; the pool is
 * ~1.8 MB at 640x480). Applies to every mipped square map: skies, vehicles, hands, weapons, scenery, effects. A rectangle or a map without a
 * mip chain (the 1024x128 panel strip, the 512x256 sky horizons and threshold, the 512x128 galaxy, the 512x64 clouds) cannot be halved here.
 * One exception since the user's ruling 2026-10-22: the Chief's and Cortana's base maps have a second, 512 px pak entry for cutscenes (hero512.h). It never goes
 * through texcap_limit or texture_for_scope, so this limit and the performance cap above stay exactly as they were for every texture and every gameplay frame. */
#define TEXCAP_MAX_SIDE 256

/* Her quality picks of 2026-10-29 (convert_bitmaps.py HIRES512_BITMAPS: the a10 command display, Keyes' Flood form): a pak entry baked over
 * TEXCAP_MAX_SIDE carries this flag (bit 3 of pak_texture.flags, unused by the PVR header) and keeps up to TEXCAP_KEEP512_SIDE. The Performance
 * actor / landscape cap still wins; the load's FIT shrink still drops it under VRAM pressure. Every other texture is unchanged. */
#define TEXCAP_F_KEEP512 8
#define TEXCAP_KEEP512_SIDE 512

enum { TEXCAP_SCOPE_NONE = 0, TEXCAP_SCOPE_ACTOR, TEXCAP_SCOPE_LANDSCAPE };

/* The one policy: the cap is on only in the performance preset, and only for actors and landscape. */
static inline int texcap_wanted(int performance, int scope) {
    return performance && (scope == TEXCAP_SCOPE_ACTOR || scope == TEXCAP_SCOPE_LANDSCAPE);
}

/* The side an upload is dropped to: the performance cap for actors and landscape, else the global maximum. */
static inline unsigned texcap_limit(int performance, int scope) {
    return texcap_wanted(performance, scope) ? TEXCAP_SIDE : TEXCAP_MAX_SIDE;
}

/* Bytes of the top level of a mip-chained texture of this side (flags bit 1 = VQ). */
static inline uint32_t texcap_top_bytes(uint16_t side, uint8_t flags) {
    return (flags & 2) ? (uint32_t)(side / 2) * (side / 2) : (uint32_t)side * side * 2u;
}

/* Drops top mips until side <= limit. Returns the levels dropped by this call. flags: 1 twiddled, 2 VQ, 4 mipmapped. */
static inline unsigned texcap_drop(uint32_t *size, uint16_t *side, uint8_t *mips, uint8_t *dropped, uint8_t flags, uint16_t height,
                                   unsigned limit) {
    unsigned n = 0;
    if (height || !(flags & 4))
        return 0;
    while (*side > limit && *mips > 1) {
        uint32_t top = texcap_top_bytes(*side, flags);
        if (top >= *size)
            break;
        *size -= top;
        *side = (uint16_t)(*side / 2);
        (*mips)--;
        (*dropped)++;
        n++;
    }
    return n;
}

/* Puts back every dropped level (the inverse of texcap_drop). */
static inline void texcap_restore(uint32_t *size, uint16_t *side, uint8_t *mips, uint8_t *dropped, uint8_t flags) {
    while (*dropped) {
        *side = (uint16_t)(*side * 2);
        *size += texcap_top_bytes(*side, flags);
        (*mips)++;
        (*dropped)--;
    }
}

/* Called once, before a texture's first upload: leaves the entry capped when wanted, at its baked size otherwise. */
static inline void texcap_prepare(uint32_t *size, uint16_t *side, uint8_t *mips, uint8_t *dropped, uint8_t flags, uint16_t height,
                                  int wanted) {
    if (!wanted)
        texcap_restore(size, side, mips, dropped, flags);
    else
        texcap_drop(size, side, mips, dropped, flags, height, TEXCAP_SIDE);
}

/* texcap_prepare with the limit chosen by texcap_limit: puts back anything an earlier preset dropped, then drops to limit. */
static inline void texcap_prepare_limit(uint32_t *size, uint16_t *side, uint8_t *mips, uint8_t *dropped, uint8_t flags, uint16_t height,
                                        unsigned limit) {
    if ((flags & TEXCAP_F_KEEP512) && limit == TEXCAP_MAX_SIDE)
        limit = TEXCAP_KEEP512_SIDE;
    texcap_restore(size, side, mips, dropped, flags);
    texcap_drop(size, side, mips, dropped, flags, height, limit);
}

#endif
