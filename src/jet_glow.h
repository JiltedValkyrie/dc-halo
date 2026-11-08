/* JET GLOW: the Pelican's engine plumes drawn as a procedural additive strip (docs/archive/graphics/JET_GLOW.md; level.c jet_nozzles_of keeps only nozzles at a thruster marker).
 * No texture, no extra pass: the caller submits the built vertices as one wrapped triangle strip a band under sh4der_header (additive, depth tested, no depth write), in
 * the translucent FX group after draw_vehicle_lights. The maths is SH4DER-CORE's (third_party/sh4der-core: sh4der_core.h helpers, the ramp as in
 * sh4der_blade_argb_ramp), so the same file builds for the host tests (tests/jet_glow_test.c).
 * Look (parity, Xbox crop 2026-10-30): the nozzle is the LARGER end of the authored plume (DATA 2026-11-08: on all 8 Pelican pods the thruster marker sits at that end); the far end is 0.57-0.65 of the nozzle radius and fades out
 * (it does not taper to a point); the edge is a low-saturation lavender, the core near white with a pink tint. The faint vertical streak is OFF by default
 * (her ruling 2026-10-30: a tuner she can try). */
#ifndef JET_GLOW_H
#define JET_GLOW_H

#include <stdint.h>

#define JET_GLOW_SIDES 12           /* the ring's vertices round the plume (a streak needs more than 8; streak is coarse at this count) */
#define JET_GLOW_RINGS 3            /* the nozzle ring (ax 0), the middle ring (ax 0.5: the falloff curve) and the far ring (ax 1) */
#define JET_GLOW_VERTS (JET_GLOW_SIDES * JET_GLOW_RINGS)   /* 36 vertices built per glow */
#define JET_GLOW_STRIP_VERTS (2 * (JET_GLOW_SIDES + 1))   /* one band (two rings) as one wrapped strip: 26 vertices, the first pair repeated to close it */
#define JET_GLOW_SUBMIT_VERTS (JET_GLOW_STRIP_VERTS * (JET_GLOW_RINGS - 1))   /* 52 vertices sent per glow */
#define JET_GLOW_MAX_VERTS 60       /* the cap a caller may charge against verts_left (graphics' budget, docs/archive/graphics/JET_GLOW.md section 5) */
#define JET_GLOW_DISC 0.75f         /* the nozzle ring's level: Gouache 2026-11-08, the pod disc 20-30 % dimmer than full, the plume carries the accent */

/* The tuners (the GALLERY JETS / LIGHTS tabs; the game's DEBUG INFO tuners read the same knobs). Every value is clamped by jet_glow_clamp. */
typedef struct jet_glow_tune {
    float opacity;              /* 0..1: the texture-less alpha of the whole glow */
    float key_gain;             /* 0.25..4: pushes (above 1) or crushes (below 1) the key level before the ramp */
    float key_gamma;            /* 0.5..3: >1 crushes the mids dark, <1 lifts them */
    float tint[3];              /* 0..2 per channel: colour multiplier on the ramp */
    float length;               /* 0.25..4: scale of the plume's length */
    float softness;             /* 0.5..4: the falloff exponent along the plume, level (1 - ax)^softness (higher = the fade starts nearer the nozzle) */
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

/* Build one glow's ring vertices from the nozzle `origin`, unit `axis` (away from the nozzle, into the plume), the plume's `length` and
 * nozzle `radius` (world units, the LARGER end of the authored plume), and `level` 0..1 (the thrust / hover / light gain). `tick` is seconds (the
 * shimmer clock). `eye` (same space, NULL none) gives the facing fade: each vertex x |cos| between its ring normal and the view ray, so a wall seen
 * edge on (the silhouette, or the whole plume seen end on) fades to nothing (Gouache 2026-11-08; the textured plume's fade when parallel). Writes
 * JET_GLOW_VERTS vertices ring by ring (ring 0 side 0 .. side 11, ring 1 side 0, ...) and returns that count, or 0 when the glow is off or has no
 * level. out must hold JET_GLOW_VERTS entries. jet_glow_strip_index gives the submit order. */
int jet_glow_build(const jet_glow_tune_t *t, const float origin[3], const float axis[3], float length, float radius, float level, float tick,
                   const float eye[3], jet_glow_vtx_t out[JET_GLOW_VERTS]);

/* The built vertex for submit position q (0 .. JET_GLOW_STRIP_VERTS - 1) of band b (0 .. JET_GLOW_RINGS - 2): the strip zigzags ring b, ring b + 1
 * round the plume and ends on its first pair again (side JET_GLOW_SIDES is side 0). */
static inline unsigned jet_glow_strip_index(unsigned b, unsigned q) {
    return (b + (q & 1u)) * JET_GLOW_SIDES + (q >> 1) % JET_GLOW_SIDES;
}

/* One nozzle (level.c jet_nozzles_of caches these a model): MODEL space at bind pose, the space of the part's vertices. `origin` the centre of the nozzle
 * end, `axis` the unit line from it to the other end's centre (Senior: the end-cluster line, not a box side), `length` that distance, `radius` the nozzle
 * end's mean distance from the box axis, `node` the vertex node (one pod), `fade_src` 1..4 = A..D out. */
typedef struct { float origin[3], axis[3], length, radius; uint8_t node, fade_src; } jet_nozzle_t;

#define JET_GLOW_PART_NODES 8       /* the most vertex nodes (pods) one plume part may split into */
#define JET_GLOW_MARKER_NEAR 0.35f  /* wu: a nozzle needs a thruster marker this near its nozzle end (DATA 2026-11-08: the Pelican's 8 sit 0.09-0.20 from one) */
#define JET_GLOW_HOVER_LENGTH 0.85f /* the hover (A out, belly) plumes' length x: Gouache 2026-11-08, variant E, belly a touch shorter (1.14 -> 0.97 wu, the jets 0.64-0.70) */

/* One plume part's nozzles: its `count` vertices (DCMD 24 B records: xyz at 0, the node byte at 20), one nozzle per distinct vertex node, the nozzle end
 * the end with the larger cross section (its quarter of the box's longest side). Each is kept only when one of `marks` (bind pose points of the thruster
 * marker for this fade source) lies within JET_GLOW_MARKER_NEAR of its nozzle end. All or nothing: returns the count written to out (<= room), or -1
 * (the caller keeps its count; out may hold a partial write) when any pod fails or has under 4 vertices or there are more than JET_GLOW_PART_NODES pods, -2 when there are more pods than room, so a part either loses its
 * textured plume to the glow on every pod or keeps it on every pod. */
int jet_glow_part_nozzles(const uint8_t *vb, uint32_t count, const float (*marks)[3], unsigned marks_n, uint8_t fade_src, jet_nozzle_t *out, unsigned room);

/* The on-screen cap: the radius that keeps a glow at `depth` no wider than max_px (px_per_wu = the projection scale at that depth). A glow
 * filling the screen costs about one screen of additive fill (graphics: PVR fill budget), so the caller clamps with this (160 px as LIFT_DISC_MAX_PX). */
float jet_glow_radius_cap(float radius, float px_per_wu, float max_px);

#endif /* JET_GLOW_H */
