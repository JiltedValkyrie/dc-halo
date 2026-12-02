/*
   ███████╗██╗   ██╗██████╗
   ██╔════╝██║   ██║██╔══██╗
   █████╗  ██║   ██║██████╔╝
   ██╔══╝  ██║   ██║██╔══██╗
   ██║     ╚██████╔╝██║  ██║
   ╚═╝      ╚═════╝ ╚═╝  ╚═╝

   SH4DER-PVR: fur (shell fur on a mesh)

   sh4der_fur.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: the grey (sh4der_fur_grey) is made from the light and the normals once a frame; keep it while both stand

   RECOMMENDED (nothing here is measured on a console; wiki/limits/header-recommended.md)
   Start with: sh4der_fur_init's values, 16 shells of 0.25 m with a sway of 0.05 and an ambient of 0.3. The look is from the
               prototype this was ported from; `root` 1 (no darkening at the skin) is its look, a lower root is ADVISED
   Cost:       NOT MEASURED. ESTIMATE, a vertex a shell: three multiply-adds for the strand and one multiply, a shift and a
               multiply for the colour; the transform and the divide are the caller's (shz_dce_pvr_project). A shell is one
               translucent strip pass over the whole mesh, so the PVR's fill grows with the shells and the mesh's screen area
   Status:     PROTOTYPE: host tested (test/fur_test.c); NOT RUN on a console
   Do:         light the vertices once a frame (sh4der_fur_grey), not once a shell; put the droop in the matrix
               (sh4der_fur_droop is one translation a shell); draw the skin as an opaque pass and the shells after it
   Do not:     draw the skin shell with the fur texture and no opaque base (the ball is see-through between the hairs); turn
               the shell count up without timing the PVR (wiki/effects/fur.md)
   See:        wiki/effects/fur.md (settings, human guide), README.md "The fur effect"
*/

/** \file    sh4der_fur.h
    \brief   Shell fur: the same mesh drawn once for the skin and again for each shell, every shell pushed a little
             further out along the vertex normals, fainter, and nudged by gravity; a noisy texture full of holes makes
             the stacked shells read as hairs.

    The maths is per shell, not per vertex wherever it can be:
      - sh4der_fur_shell gives a shell's constants (how far out, how far gravity has pulled it, its alpha and its
        brightness) from its number.
      - sh4der_fur_droop is the gravity pull of a whole shell: the same nudge for every vertex, so it is one translation
        the caller multiplies into its matrix, and costs nothing per vertex.
      - sh4der_fur_grey lights a vertex once a frame (ambient plus the light's dot with the normal, clamped). Every shell
        shares it; sh4der_fur_argb puts a shell's alpha and its root darkening on that one grey.
      - sh4der_fur_strand is a vertex's place on a shell: position plus normal x puff.
      - sh4der_fur_texel / sh4der_fur_texture make the hair texture (ARGB4444 noise) from an integer hash, with no libc
        random and the same bytes on every machine.

    The caller draws. The order that looks right: the skin (shell 0) as an opaque, untextured pass in the shell's grey, then
    shells 1 .. shells - 1 on the translucent list with the hair texture, MODULATEALPHA, no culling, every shell sharing
    the vertices' texture coordinates (so the hairs stack into strands). The vertices' positions are the shell's strand
    through the frame's matrix; a vertex colour is sh4der_fur_argb.

    Units: the mesh's own; `length` is in them. The normals must be unit length and the light unit length (surface to
    light). Gravity is a vector in the mesh's space: `sway` x gravity x layer^3 is the tip's pull.

    STATIC LIGHT: the grey of a vertex depends on the light and the normal alone. With a light that never moves and a mesh
    that never turns, make it once and keep it; a moving light or a turning mesh makes it again every frame, a vertex a
    frame. See wiki/methods/static-lights.md.

    No allocation, no globals. SH4ZAM through sh4der_core.h (saturate, lerp, divide, fused multiply-add, vectors). By hand:
    the integer hash and the colour byte packing, which SH4ZAM has no call for.

    Version and maturity: wiki/status/maturity.md
    The effect: a furry look on a mesh from stacked, fading, textured copies of it.
    Typical use: an animal, a plush toy, a moss ball, a carpet.
    Use it for: anything soft and hairy that is small on screen; the cost is the PVR's fill, a pass a shell.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_FUR_H
#define SH4DER_FUR_H

#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Limits
    @{ */
#define SH4DER_FUR_SHELLS_MAX 64u    /**< \brief Most shells (the skin counts as one). */
#define SH4DER_FUR_DARK_ONE   256u   /**< \brief A shell's `dark` for full brightness (a 1.0 in 8 fractional bits). */
/** @} */

/** \brief What the fur looks like. Filled by sh4der_fur_init, then changed by the caller. */
typedef struct {
    float    length;    /**< \brief Distance from the skin in mesh units at layer 1; the last shell sits at (shells - 1) / shells of it (>= 0). */
    float    sway;      /**< \brief How hard gravity pulls the tips: the pull is sway x gravity x layer^3 (>= 0). */
    float    ambient;   /**< \brief Light a vertex has facing away from the lamp, 0..1. */
    float    root;      /**< \brief Brightness at the skin against the tips, 0..1: 1 is flat, lower darkens the roots (hair shades itself). */
    uint32_t shells;    /**< \brief Layers drawn, the skin included, 1 .. SH4DER_FUR_SHELLS_MAX. */
} sh4der_fur_params_t;

/** \brief One shell's constants, from sh4der_fur_shell. */
typedef struct {
    float    puff;      /**< \brief How far out along the normals (mesh units). */
    float    droop;     /**< \brief Gravity's share for this shell: multiply the gravity vector by it for the translation. */
    uint32_t alpha;     /**< \brief The shell's alpha, already in bits 24..31 of an ARGB word (255 at the skin, near 0 at the last shell). */
    uint32_t dark;      /**< \brief Brightness multiplier in 1/256 (SH4DER_FUR_DARK_ONE is full): the root darkening. */
} sh4der_fur_shell_t;

/** \brief The prototype's look: 16 shells, 0.25 length, 0.05 sway, 0.3 ambient, no root darkening. */
static inline void sh4der_fur_init(sh4der_fur_params_t *p) {
    if (!p) return;
    p->length  = 0.25f;
    p->sway    = 0.05f;
    p->ambient = 0.3f;
    p->root    = 1.0f;
    p->shells  = 16u;
}

/** \brief 1 when every field is in range (NaN is out of range), else 0. */
static inline int sh4der_fur_ok(const sh4der_fur_params_t *p) {
    return p && p->shells >= 1u && p->shells <= SH4DER_FUR_SHELLS_MAX
        && p->length  >= 0.0f && p->length <= 1.0e6f
        && p->sway    >= 0.0f && p->sway   <= 1.0e6f
        && p->ambient >= 0.0f && p->ambient <= 1.0f
        && p->root    >= 0.0f && p->root    <= 1.0f;
}

/** \brief Shell i (0 is the skin, shells - 1 the outermost) of `p`: its layer is i / shells, so the last shell never
    reaches 1 (a shell at 1 would have alpha 0 and draw nothing). Returns 0 and writes nothing for a bad `p`, a null `out`
    or i >= shells. Alpha is rounded to the nearest byte. */
static inline int sh4der_fur_shell(sh4der_fur_shell_t *out, const sh4der_fur_params_t *p, uint32_t i) {
    float layer, l3;

    if (!out || !sh4der_fur_ok(p) || i >= p->shells) return 0;
    layer = sh4der_div_((float)i, (float)p->shells);
    l3    = layer * layer * layer;
    out->puff  = p->length * layer;
    out->droop = p->sway * l3;
    out->alpha = (uint32_t)(sh4der_fma_(1.0f - layer, 255.0f, 0.5f)) << 24;
    out->dark  = (uint32_t)(sh4der_fma_(sh4der_lerp_(p->root, 1.0f, layer), (float)SH4DER_FUR_DARK_ONE, 0.5f));
    if (out->dark > SH4DER_FUR_DARK_ONE) out->dark = SH4DER_FUR_DARK_ONE;
    return 1;
}

/** \brief A vertex's place on a shell: position + normal x puff. */
static inline shz_vec3_t sh4der_fur_strand(shz_vec3_t pos, shz_vec3_t normal, float puff) {
    return shz_vec3_add(pos, shz_vec3_scale(normal, puff));
}

/** \brief The translation that is gravity's pull on a whole shell: gravity x s->droop. Fold it into the matrix
    (shz_xmtrx_translate): every vertex of the shell moves the same, so it needs no per-vertex work. Both in the mesh's space. */
static inline shz_vec3_t sh4der_fur_droop(const sh4der_fur_shell_t *s, shz_vec3_t gravity) {
    return shz_vec3_scale(gravity, s->droop);
}

/** \brief A vertex's grey 0..255: `ambient` plus the light's dot with the normal (never below 0), at most 1. `light` is the
    unit direction from the surface to the lamp, `normal` unit, both in the same space. Once a frame a vertex, for every shell. */
static inline uint32_t sh4der_fur_grey(shz_vec3_t light, shz_vec3_t normal, float ambient) {
    return (uint32_t)(sh4der_sat_(ambient + shz_fmaxf(shz_vec3_dot(light, normal), 0.0f)) * 255.0f);
}

/** \brief The vertex colour for one shell: its alpha over `grey` scaled by its root darkening, grey in all three channels. */
static inline uint32_t sh4der_fur_argb(const sh4der_fur_shell_t *s, uint32_t grey) {
    return s->alpha | (((grey * s->dark) >> 8) * 0x010101u);
}

/** rief As sh4der_fur_argb with a coloured fur: `rgb` is 0xRRGGBB, the fur's own colour; the grey (light) and the shell's
    root darkening scale it, so a patch of orange fur has darker roots and lighter tips the way a grey one does. */
static inline uint32_t sh4der_fur_argb_rgb(const sh4der_fur_shell_t *s, uint32_t grey, uint32_t rgb) {
    const uint32_t k = grey * s->dark;                       /* at most 255 x 256 */
    const uint32_t r = (((rgb >> 16) & 0xFFu) * k) >> 16, g = (((rgb >> 8) & 0xFFu) * k) >> 16, b = ((rgb & 0xFFu) * k) >> 16;
    return s->alpha | (r << 16) | (g << 8) | b;
}

/** \brief hand: a 32-bit integer hash (a finaliser), the same on every machine. */
static inline uint32_t sh4der_fur_hash_(uint32_t x) {
    x ^= x >> 16;
    x *= 0x85EBCA6Bu;
    x ^= x >> 13;
    x *= 0xC2B2AE35u;
    x ^= x >> 16;
    return x;
}

/** \brief One texel of the hair texture, ARGB4444, for texel number `index` and a `seed`. `cover` is the share of texels that
    are hairs, 0..100 (35 is the prototype's). A hair has alpha 8..15 of 15, a hole alpha 0; all texels carry a grey of 10..15
    of 15. There is no layout in it: the noise is the same whether the array is read plain or twiddled. Returns 0 for a cover
    above 100. */
static inline uint16_t sh4der_fur_texel(uint32_t index, uint32_t seed, uint32_t cover) {
    const uint32_t h = sh4der_fur_hash_(index * 0x9E3779B1u + seed);
    const uint32_t hair  = ((((h      ) & 0xFFu) * 100u) >> 8) < cover;
    const uint32_t alpha = hair ? 8u + ((h >> 8) & 7u) : 0u;
    const uint32_t grey  = 10u + (((h >> 16) & 0xFFu) * 6u >> 8);

    if (cover > 100u) return 0;
    return (uint16_t)((alpha << 12) | (grey << 8) | (grey << 4) | grey);
}

/** \brief Fills `count` texels with sh4der_fur_texel. Nothing is written for a null array or a cover above 100. */
static inline void sh4der_fur_texture(uint16_t *texels, uint32_t count, uint32_t seed, uint32_t cover) {
    uint32_t i;

    if (!texels || cover > 100u) return;
    for (i = 0; i < count; i++) texels[i] = sh4der_fur_texel(i, seed, cover);
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_FUR_H */
