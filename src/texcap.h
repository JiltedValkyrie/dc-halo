#ifndef TEXCAP_H
#define TEXCAP_H
#include <stdint.h>

/* PERFORMANCE preset texture cap (Dreamcast departure, docs/ASSETS.md "Performance texture cap"). VRAM and fill-rate limit: the user
 * ordered that the performance preset never uploads a 256 px texture for an actor or for the landscape. Skies, sky objects, space
 * backdrops, vehicles, weapons, scenery, effects and the HUD keep their baked size.
 * Method: drop the top mip before upload. convert_bitmaps.py stores a chain smallest first, so the top level is the LAST bytes:
 * VQ  = (side/2)^2 index bytes (one byte per 2x2 block, the 2 KB codebook is shared by every level and stays),
 * raw = side^2 * 2 texel bytes (the 6 byte pad sits ahead of the 1x1 level). What remains is a valid chain of half the side at the same
 * offset. A texture without a mip chain, or a rectangle (sky clouds), cannot be halved this way and is left as baked.
 * The drop is reversible: `dropped` counts the levels removed (pak_texture.pad[0]) so a later upload with the cap off restores the baked
 * geometry from the entry itself, no second copy of the table. */
#define TEXCAP_SIDE 128

enum { TEXCAP_SCOPE_NONE = 0, TEXCAP_SCOPE_ACTOR, TEXCAP_SCOPE_LANDSCAPE };

/* The one policy: the cap is on only in the performance preset, and only for actors and landscape. */
static inline int texcap_wanted(int performance, int scope) {
    return performance && (scope == TEXCAP_SCOPE_ACTOR || scope == TEXCAP_SCOPE_LANDSCAPE);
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

#endif
