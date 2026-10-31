/* JET GLOW: the Pelican / dropship / fighterbomber engine plumes and the light glows drawn as a procedural additive strip (docs/archive/graphics/JET_GLOW.md).
 * No texture, no extra pass: the caller submits the built vertices as one triangle strip under sh4der_header (additive, depth tested, no depth write), in
 * the translucent FX group after draw_vehicle_lights. The maths is SH4DER-CORE's (third_party/sh4der-core: sh4der_core.h helpers, the ramp as in
 * sh4der_blade_argb_ramp), so the same file builds for the host tests (tests/jet_glow_test.c).
 * Look (parity, Xbox crop 2026-10-30): the nozzle is the LARGER end of the authored plume; the far end is 0.57-0.65 of the nozzle radius and fades out
 * (it does not taper to a point); the edge is a low-saturation lavender, the core near white with a pink tint. The faint vertical streak is OFF by default
 * (her ruling 2026-10-30: a tuner she can try). */
#ifndef JET_GLOW_H
#define JET_GLOW_H

#include <stdint.h>

#define JET_GLOW_SIDES 12           /* the ring's vertices round the plume (a streak needs more than 8; streak is coarse at this count) */
#define JET_GLOW_RINGS 2            /* the nozzle ring and the far ring */
#define JET_GLOW_VERTS (JET_GLOW_SIDES * JET_GLOW_RINGS)   /* 24 vertices per glow */
#define JET_GLOW_MAX_VERTS 60       /* the cap a caller may charge against verts_left (graphics' budget, docs/archive/graphics/JET_GLOW.md section 5) */

/* The tuners (the GALLERY JETS / LIGHTS tabs; the game's DEBUG INFO tuners read the same knobs). Every value is clamped by jet_glow_clamp. */
typedef struct jet_glow_tune {
    float opacity;              /* 0..1: the texture-less alpha of the whole glow */
    float key_gain;             /* 0.25..4: pushes (above 1) or crushes (below 1) the key level before the ramp */
    float key_gamma;            /* 0.5..3: >1 crushes the mids dark, <1 lifts them */
    float tint[3];              /* 0..2 per channel: colour multiplier on the ramp */
    float length;               /* 0.25..4: scale of the plume's length */
    float softness;             /* 0.5..4: the falloff exponent along the plume (higher = softer far end) */
    float core;                 /* 0..1: how far the core pushes toward white */
    float streak;               /* 0..1: faint vertical streak across the plume; 0 = off (the default) */
    float speed;                /* 0..4: scale of the shimmer clock (0 holds still) */
    float size;                 /* 0.25..4: scale of the plume's radius */
    int on;                     /* 0 = this glow is not drawn */
} jet_glow_tune_t;

/* One built vertex: position in world units, packed ARGB for the PVR (alpha first). */
typedef struct jet_glow_vtx {
    float xyz[3];
    uint32_t argb;
} jet_glow_vtx_t;

/* The shipped look (parity's signed-off defaults). */
void jet_glow_defaults(jet_glow_tune_t *t);

/* The gallery's knobs (gallery_ui.h GH_JG_ON .. GH_JG_SPEED, in that order): k[0] on (> 0.5), k[1] opacity, k[2] core, k[3] size, k[4] length,
 * k[5] softness, k[6..8] tint r g b, k[9] key gain, k[10] key gamma, k[11] streak, k[12] shimmer speed. Clamped after the copy. */
#define JET_GLOW_KNOBS 13
void jet_glow_from_knobs(jet_glow_tune_t *t, const float k[JET_GLOW_KNOBS]);

/* Pull every field into its range (NaN becomes the default's value). Returns 1 when nothing had to change. */
int jet_glow_clamp(jet_glow_tune_t *t);

/* Build one glow's triangle-strip vertices from the nozzle `origin`, unit `axis` (away from the nozzle, into the plume), the plume's `length` and
 * nozzle `radius` (world units, the LARGER end of the authored plume), and `level` 0..1 (the thrust / hover / light gain). `tick` is seconds (the
 * shimmer clock). Writes JET_GLOW_VERTS vertices in strip order (ring 0 side 0, ring 0 side 1, ring 1 side 0, ...) and returns that count, or 0 when
 * the glow is off or has no level. out must hold JET_GLOW_VERTS entries. */
int jet_glow_build(const jet_glow_tune_t *t, const float origin[3], const float axis[3], float length, float radius, float level, float tick,
                   jet_glow_vtx_t out[JET_GLOW_VERTS]);

/* The on-screen cap: the radius that keeps a glow at `depth` no wider than max_px (px_per_wu = the projection scale at that depth). A glow
 * filling the screen costs about one screen of additive fill (graphics: PVR fill budget), so the caller clamps with this (160 px as LIFT_DISC_MAX_PX). */
float jet_glow_radius_cap(float radius, float px_per_wu, float max_px);

#endif /* JET_GLOW_H */
