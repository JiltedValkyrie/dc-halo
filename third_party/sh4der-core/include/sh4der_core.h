/* SH4DER-CORE (an SH4DER-DC effect)

   sh4der_core.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../../sh4der-dc/LICENSE. Dreamcast math: SH4ZAM, Copyright (C) 2025, 2026 Falco Girgis (MIT).
*/

/** \file    sh4der_core.h
    \brief   A light inside a translucent body that follows the body's own breathing.

    A soft ball at one point (a chest marker) lifts the vertex colour around
    it, and the whole body brightens a little as the animation breathes in.
    No clock, no flicker term, no vertex movement: the alpha the table carries
    is constant (the fade), so the fill stays steady.

    The breath comes from the pose the game already skins with: each frame,
    the chest marker's offset from the pelvis along the pelvis's forward axis
    (sh4der_breath_raw). sh4der_breath_push() remembers the last WINDOW frames
    and turns that into 0 (breath out) .. 1 (breath in), scaled by their
    range (at least SPAN) around their middle.

    The core rides the body, so each vertex's weight is taken once, at load,
    from its bind position (sh4der_core_weights: a byte, 0..LEVELS-1). Per
    frame sh4der_core_prepare() fills a LEVELS-entry colour table from the
    breath; per vertex the colour is one table load (sh4der_core_argb). Draw
    the body alpha blended with its texture modulated by that colour.

    The falloff is SH4DOW-DC's column feather, as in SH4DER-DC. The square
    root is SH4ZAM. Define SH4DER_CORE_NO_SH4ZAM to build the same steps in
    plain C.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_CORE_H
#define SH4DER_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifndef SH4DER_CORE_NO_SH4ZAM
#include <sh4zam/shz_sh4zam.h>
#else
#include <math.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define SH4DER_CORE_LEVELS     64      /**< \brief Weight steps (table entries). */

/** \name Shipped tuning: a hologram's chest core (sh4der_core_params_default())
    Lengths in vertex units (the bind model's world units).
    @{ */
#define SH4DER_CORE_BREATH_WINDOW 90   /**< \brief Frames the breath tracker remembers (one 3.0 s idle loop). */
#define SH4DER_CORE_BREATH_SPAN 0.0013f /**< \brief Least chest travel that counts as a full breath. */
#define SH4DER_CORE_GLOW_BASE  0.90f   /**< \brief Body level factor, breath out. */
#define SH4DER_CORE_GLOW_AMP   0.10f   /**< \brief Body level factor added at breath in. */
#define SH4DER_CORE_BASE       0.60f   /**< \brief Core strength, breath out (never off). */
#define SH4DER_CORE_AMP        0.40f   /**< \brief Core strength added at breath in. */
#define SH4DER_CORE_BODY       0.62f   /**< \brief Vertex level away from the core (bake the texture 1 / this brighter). */
#define SH4DER_CORE_ADD        0.40f   /**< \brief Level the core adds at its centre. */
#define SH4DER_CORE_X          -0.00642f /**< \brief Core centre x (bind model space). */
#define SH4DER_CORE_Y          0.0f    /**< \brief Core centre y. */
#define SH4DER_CORE_Z          0.13477f /**< \brief Core centre z. */
#define SH4DER_CORE_INNER      0.010f  /**< \brief Full core within this distance. */
#define SH4DER_CORE_OUTER      0.055f  /**< \brief No core from this distance (> inner). */
/** @} */

/** \name The glint: the original game's lens flare on the same light (sh4der_glint())
    A soft additive quad at the chest marker: half size radius x scale, its
    brightness full within NEAR of the camera and gone past FAR.
    @{ */
#define SH4DER_GLINT_RADIUS    0.025f  /**< \brief Quad radius before the scale. */
#define SH4DER_GLINT_SCALE_X   4.0f    /**< \brief Horizontal scale (half width 0.10). */
#define SH4DER_GLINT_SCALE_Y   6.0f    /**< \brief Vertical scale (half height 0.15). */
#define SH4DER_GLINT_BRIGHTNESS 0.4f   /**< \brief Brightness at full. */
#define SH4DER_GLINT_NEAR      3.0f    /**< \brief Full brightness within this camera depth. */
#define SH4DER_GLINT_FAR       6.5f    /**< \brief No glint from this camera depth. */
#define SH4DER_GLINT_OFFSET    0.0075f /**< \brief Quad moved this far toward the viewer (depth tested there). */
/** @} */

typedef struct sh4der_core_params {
    float glow_base, glow_amp;  /**< \brief Body factor = base + amp x breath (0..1). */
    float core_base, core_amp;  /**< \brief Core strength = base + amp x breath (0..1). */
    float body;                 /**< \brief Level away from the core, 0..1. */
    float add;                  /**< \brief Level the core adds at full weight, 0..1. */
    float center[3];            /**< \brief Core centre, bind model space. */
    float inner, outer;         /**< \brief Core feather (SH4DOW-DC's falloff). */
} sh4der_core_params_t;

/** \brief One instance's frame: sh4der_core_prepare()'s output. */
typedef struct sh4der_core_frame {
    float breath;               /**< \brief 0 (out) .. 1 (in) this frame, as given (clamped). */
    float glow, core;           /**< \brief Body factor and core strength this frame. */
    float fade;                 /**< \brief 0..1, as given: the table's alpha. */
    uint32_t argb[SH4DER_CORE_LEVELS];  /**< \brief Grey level x 255 in r, g, b; fade x 255 in a. */
} sh4der_core_frame_t;

/** \brief One instance's breath tracker. Zero it (or sh4der_breath_reset) before the first push. */
typedef struct sh4der_breath {
    float ring[SH4DER_CORE_BREATH_WINDOW];
    uint16_t head, count;
} sh4der_breath_t;

/** \brief The chest core's tuning (the SH4DER_CORE_* values). */
void sh4der_core_params_default(sh4der_core_params_t *params);

/** \brief Validate params: 1 when sh4der_core_prepare() would accept them. */
int sh4der_core_params_valid(const sh4der_core_params_t *params);

/** \brief Load time: each vertex's core weight 0..SH4DER_CORE_LEVELS-1 from its
    bind position (rounded falloff). Bad params give weight 0 everywhere. */
void sh4der_core_weights(const sh4der_core_params_t *params, const float *xyz, size_t xyz_stride, uint8_t *out, unsigned count);

/** \brief Fill the frame's table for `breath` (0 out .. 1 in, clamped; NaN = 0.5);
    `fade` is clamped to 0..1. Returns 0 and leaves a clear table (every entry 0)
    on bad params. */
int sh4der_core_prepare(sh4der_core_frame_t *frame, const sh4der_core_params_t *params, float breath, float fade);

/** \brief Packed colours of `count` vertices from their weights, out_stride bytes apart. */
void sh4der_core_shade(const sh4der_core_frame_t *frame, const uint8_t *weight, uint32_t *out, size_t out_stride, unsigned count);

/** \brief The breath signal of one pose: (chest - pelvis origin) . pelvis forward
    axis (unit), all in one space (world or model). */
float sh4der_breath_raw(const float chest[3], const float pelvis_origin[3], const float pelvis_forward[3]);

/** \brief Forget every frame (a new placement, a new map). */
void sh4der_breath_reset(sh4der_breath_t *breath);

/** \brief Push this frame's raw signal; returns the breath 0 (out) .. 1 (in).
    A non-finite raw is not remembered and returns 0.5. */
float sh4der_breath_push(sh4der_breath_t *breath, float raw);

/** \brief The glint's brightness 0..BRIGHTNESS at camera depth `depth` (along the
    view axis), times `fade` (clamped). Behind the camera or NaN: 0. */
float sh4der_glint(float depth, float fade);

/** \brief One vertex's packed colour (weights past the table read its last entry). */
static inline uint32_t sh4der_core_argb(const sh4der_core_frame_t *f, uint8_t weight) {
    return f->argb[weight < SH4DER_CORE_LEVELS ? weight : SH4DER_CORE_LEVELS - 1];
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_CORE_H */
