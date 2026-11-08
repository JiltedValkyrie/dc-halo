#include <sh4zam/shz_sh4zam.h>
/* MULTIPLAYER XFAR Spartan (tracker F15.f, her b3 note: far players draw the full body): pure rule, no state. Included only in the MP ELF
 * (level.c under DCE_MULTIPLAYER). DEPARTURE (Dreamcast vertex budget, 7 bots): OpenCE has no third mesh; models.c:1059-1064 render_model
 * switches near -> super low (lod1) at detail_cutoff_pixels, and the port adds one coarser step for a match player under MP_XFAR_PIXELS:
 * Cortana's hand cut of the cyborg (84 tris, 64 positions, same 19 nodes and skin; tools/assets/mp_xfar.py into models_x.pak). */
#ifndef MP_XFAR_H
#define MP_XFAR_H

/* Her pick after the look: 24 (cyborg about 16 wu at the default focal) or 16 (about 24 wu). One constant. */
#define MP_XFAR_PIXELS 24.0f

/* 1 when the projected diameter focal * 2 * radius * scale / depth is under `pixels`: model_tier_far's measure (render_frustum_sphere_diameter_in_pixels),
 * depth its absolute value clamped to 0.1. A sniper zoom raises focal, so a zoomed far player gets the full body back. */
static inline int mp_xfar_small(float focal, float radius, float scale, float depth, float pixels) {
    float z = shz_fabsf(depth);
    if (z < 0.1f) z = 0.1f;
    return focal * 2.0f * radius * scale < pixels * z;
}

#endif
