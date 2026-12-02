/*
   ██████╗ ██╗███████╗████████╗███████╗ █████╗ ██████╗ ███████╗
   ██╔══██╗██║██╔════╝╚══██╔══╝██╔════╝██╔══██╗██╔══██╗██╔════╝
   ██║  ██║██║███████╗   ██║   █████╗  ███████║██║  ██║█████╗
   ██║  ██║██║╚════██║   ██║   ██╔══╝  ██╔══██║██║  ██║██╔══╝
   ██████╔╝██║███████║   ██║   ██║     ██║  ██║██████╔╝███████╗
   ╚═════╝ ╚═╝╚══════╝   ╚═╝   ╚═╝     ╚═╝  ╚═╝╚═════╝ ╚══════╝

   SH4DER-PVR: a layer faded out by its distance from the eye, with the cells past the fade left out

   sh4der_distfade.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   RECOMMENDED (nothing here is measured as this code; wiki/limits/header-recommended.md)
   Start with: SH4DER_DISTFADE_FEATHER 5 m (the owner's: full strength to the reach less 5 m, nothing at the reach); the
               reach the shadow fade test picks (demo/psm, build.py --fade); the advised 40 to 50 m is chosen, not
               measured (wiki/limits/frame-budget.md)
   Cost:       NOT MEASURED. ESTIMATE, a vertex: two subtracts, two multiplies, an add and two compares; one FSRRA square
               root, a multiply and a saturate only for a vertex in the feather. sh4der_distfade_make once a frame (one
               reciprocal). The PVR's saving is the cells left out: every cell whose corners are all past the reach
   Status:     ADVISED: host tested (test/distfade_test.c); the fade header (sh4der_distfade_cxt) NOT RUN on a console
   Do:         make the fade once a frame at the eye; give the layer's vertices their byte, send the cell only when
               sh4der_distfade_quad says 1, and draw the layer with the fade header
   Do not:     use it on a shadow that shades itself (route B's map: a cell past the reach would lose its self-shadow
               too); fade a layer whose texture has its own alpha (the fade header reads the vertex's alpha only)
   Maturity:   PROTOTYPE v0.1
*/

/** \file    sh4der_distfade.h
    \brief   How much of a layer a point keeps by its distance from a centre on the ground: 1 out to the reach less the
             feather, 0 at the reach and past it, a straight ramp between.

    A shadow drawn by the PVR as a layer over the ground (screen x the shadow's picture: blend DESTCOLOR, ZERO) costs the
    PVR every pixel of ground it covers, out to the far wall. Far away the shadow is a few pixels and nobody sees it go.
    This fades the layer out with distance from the eye and leaves out every cell that would draw nothing.

    - MAKE (sh4der_distfade_make): the centre (the eye; only its x and z count: the distance is along the ground), the
      reach and the feather. A reach that is not above 0 turns the fade off: every point keeps all of the layer.
    - A POINT (sh4der_distfade_k, _byte; sh4der_distfade_bytes for a mesh): 0 .. 1, or 0 .. 255 for the vertex.
    - A CELL (sh4der_distfade_quad, _tri): 1 when any corner keeps some of the layer. The PVR interpolates the vertex
      colour across a triangle, so a cell whose corners are all 0 draws nothing at all: leaving it out is exact.
    - THE HEADER (sh4der_distfade_cxt, Dreamcast): a multiply layer cannot fade by its vertex colour (the colour only
      darkens), so its fade form blends by the vertex's alpha: texture x colour with the alpha from the colour (an RGB565
      texture has none of its own), source DESTCOLOR, destination INVSRCALPHA. With the vertex colour k in all four
      channels (sh4der_distfade_argb) the screen becomes k x texture x screen + (1 - k) x screen: the multiply layer at
      k = 1, nothing at k = 0, the straight mix between.

    Limits. Per vertex: the PVR interpolates between vertices, so on cells larger than the feather the ramp follows the
    cells, not a circle. A shadow faded this way loses its far shadows on purpose; route A's shadow (the PVR draws the map
    from the casters) has no self-shadow, so a fade cannot open a hole or a leak in it.

    No allocation, no globals. This header needs SH4ZAM, through sh4der_core.h (the square root is FSRRA's, the ramp is
    sh4der_ramp.h's). The Dreamcast part (sh4der_distfade_cxt) is under
    _arch_dreamcast. Host test: test/distfade_test.c, on SH4ZAM's software backend.

    Version and maturity: wiki/status/maturity.md
    The effect: a shadow layer that thins out to nothing over the last few metres of a reach round the eye.
    Developed for: route A's ground shadow in the shadow demo (demo/psm), and the shadow fade test that picks its reach.
    Use it for: any multiply layer over a ground (a shadow, a light map, a dirt or wet layer) whose far part costs fill
      and shows little.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_DISTFADE_H
#define SH4DER_DISTFADE_H

#include <stddef.h>
#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_ramp.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Default tuning
    @{ */
#define SH4DER_DISTFADE_FEATHER 5.0f   /**< \brief Metres over which the layer goes from full to nothing, ending at the reach (the owner's). */
/** @} */

/** \brief A fade round a centre on the ground. All zero is off (every point keeps the whole layer). */
typedef struct sh4der_distfade {
    float cx, cz;           /**< \brief The centre on the ground: world x and z. */
    float in2, out2;        /**< \brief (reach - feather)^2: full inside it; reach^2: nothing outside it. out2 <= 0: off. */
    sh4der_ramp_t edge;     /**< \brief 1 at the reach less the feather, 0 at the reach (sh4der_ramp_down). */
} sh4der_distfade_t;

/** \brief Make the fade: once a frame, at the eye. `reach` metres from the centre the layer is gone; `feather` metres
    before it the fade starts (0 or less: a step at the reach; more than the reach: the whole reach). Returns 1 when the
    fade is on; 0 (and the fade off) for a NULL fade or centre, or a reach that is not a number above 0. One reciprocal. */
static inline int sh4der_distfade_make(sh4der_distfade_t *f, const float centre[3], float reach, float feather) {
    float in;

    if (!f) return 0;
    f->cx = f->cz = f->in2 = f->out2 = 0.0f;
    sh4der_ramp_make(&f->edge, 0.0f, 0.0f);
    if (!centre || !sh4der_finite_(reach) || !(reach > 0.0f) || !sh4der_finite_(centre[0]) || !sh4der_finite_(centre[2])) return 0;
    if (!sh4der_finite_(feather) || !(feather > 0.0f)) feather = 0.0f;
    if (feather > reach) feather = reach;
    in = reach - feather;
    f->cx = centre[0]; f->cz = centre[2];
    f->in2 = in * in; f->out2 = reach * reach;
    sh4der_ramp_make(&f->edge, in, reach);
    return 1;
}

/** \brief 1 when the fade is on. */
static inline int sh4der_distfade_on(const sh4der_distfade_t *f) { return f && f->out2 > 0.0f; }

/** \brief How much of the layer point p keeps: 1 .. 0 by its distance from the centre along the ground (x and z). 1 with
    the fade off; 0 for a point that is not a number. A square root only inside the feather. */
static inline float sh4der_distfade_k(const sh4der_distfade_t *f, const float p[3]) {
    float dx, dz, d2;

    if (!sh4der_distfade_on(f)) return 1.0f;
    dx = p[0] - f->cx; dz = p[2] - f->cz;
    d2 = sh4der_len2_(dx, dz);
    if (!(d2 < f->out2)) return 0.0f;                     /* at or past the reach, or not a number */
    if (d2 <= f->in2) return 1.0f;
    return sh4der_ramp_down(&f->edge, sh4der_sqrt_(d2));  /* d2 > in2 >= 0 here */
}

/** \brief The same as a byte for the vertex: 255 .. 0. */
static inline uint8_t sh4der_distfade_byte(const sh4der_distfade_t *f, const float p[3]) {
    return (uint8_t)(sh4der_distfade_k(f, p) * 255.0f + 0.5f);
}

/** \brief A mesh: `n` world points at `stride` bytes -> one byte each at `out_stride` bytes. With the fade off every byte is
    255. Returns how many points keep some of the layer (a byte above 0). */
static inline unsigned sh4der_distfade_bytes(const sh4der_distfade_t *f, const float *pos, size_t stride, unsigned n,
                                             uint8_t *out, size_t out_stride) {
    unsigned i, kept = 0u;

    for (i = 0; i < n; i++) {
        const uint8_t b = sh4der_distfade_byte(f, (const float *)((const char *)pos + (size_t)i * stride));

        out[(size_t)i * out_stride] = b;
        kept += b != 0u;
    }
    return kept;
}

/** \brief The vertex colour of the fade header: k in alpha, red, green and blue (the texture x k, mixed by k). */
static inline uint32_t sh4der_distfade_argb(uint8_t k) {
    const uint32_t v = k;

    return (v << 24) | (v << 16) | (v << 8) | v;
}

/** \brief The layer's vertex colour as the client sends it: white with the fade off (the plain multiply layer), else
    sh4der_distfade_argb(k). */
static inline uint32_t sh4der_distfade_argb_at(const sh4der_distfade_t *f, uint8_t k) {
    return sh4der_distfade_on(f) ? sh4der_distfade_argb(k) : 0xffffffffu;
}

/** \brief A cell of four corners is sent: 1 when any corner keeps some of the layer. */
static inline int sh4der_distfade_quad(uint8_t a, uint8_t b, uint8_t c, uint8_t d) { return (a | b | c | d) != 0u; }

/** \brief A triangle is sent: 1 when any corner keeps some of the layer. */
static inline int sh4der_distfade_tri(uint8_t a, uint8_t b, uint8_t c) { return (a | b | c) != 0u; }

#ifdef _arch_dreamcast
#include <dc/pvr.h>

/** \brief Turn a multiply layer's context (screen x texture: DESTCOLOR, ZERO, MODULATE) into its fade form: the colour's
    alpha used, the texture's ignored, texture x colour, blend DESTCOLOR, INVSRCALPHA. Compile it beside the plain layer's
    header and draw the faded layer with it. NOT RUN on a console. */
static inline void sh4der_distfade_cxt(pvr_poly_cxt_t *c) {
    c->gen.alpha = PVR_ALPHA_ENABLE;
    c->txr.alpha = PVR_TXRALPHA_DISABLE;
    c->txr.env = PVR_TXRENV_MODULATEALPHA;
    c->blend.src = PVR_BLEND_DESTCOLOR;
    c->blend.dst = PVR_BLEND_INVSRCALPHA;
}
#endif

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_DISTFADE_H */
