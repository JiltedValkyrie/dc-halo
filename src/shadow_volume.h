/* Shadow volumes: closed prisms for the PVR's opaque modifier list (cheap shadow). Portable C (no KOS), host tested by tests/shadow_volume_test.c.
 * level.c draw_shadow_volumes sends them; docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Shadow volumes" has the whole trace and the boot checks.
 *
 * OpenCE (source/), CONFIRMED:
 *   render/render_objects.c:819-892 render_object_shadow_end   the shadow is applied inside a BOX along the shadow vector (shadow_matrix.up): from
 *                                                   0.5 r above the centre to 4 r below it, r wide on the two other axes (r: the shadow bounding
 *                                                   radius), handed to structure_render_shadow: only the BSP receives (objects are never drawn into it).
 *   render/render_objects.c:642-655                 the shadow pass draws the model at 0.3 x its level of detail pixels (a lower LOD).
 *   devices/devices.c:268                           devices are shadowless.
 * Dreamcast adaptation (the user's ruling 2 of docs/archive/graphics/CE_FIDELITY_PLAN.md, 2026-10-21, overriding docs/archive/graphics/DC_VISUAL_WINS_PLAN.md "shadow volumes
 * deferred"): no silhouette texture (render to texture was measured slower and removed). The PVR's cheap shadow darkens every opaque pixel that a
 * closed modifier volume encloses by ONE global factor (KOS pvr_set_shadow_scale). Two kinds of volume:
 *   - a caster prism (OBJECT SHADOWS 16 VOLUME): OpenCE's box, cross-section the object's footprint (shadow.h) instead of r x r, from the centre
 *     along the shadow vector to just past the BSP plane the vector hits (sv_caster). Hard edged, no fade along the projection (cut where
 *     shadow.h's fade drops under one half).
 *   - hero limb prisms (16 CAST and 16 VOLUME): Sonic Adventure 2's method (sa2b-render-fix: small closed prims per limb, one global intensity),
 *     one six-sided prism per node sphere (model_bounds.h) from under the sphere along the shadow vector to past the floor plane (sv_limb), at most
 *     SV_HERO_NODES nodes, the largest spheres (sv_pick_nodes).
 * Every prism is convex; near-plane clipping (sv_clip_near) cuts its triangles and closes the cut with a cover polygon on the near plane, so the
 * volume stays closed in front of the camera (a camera inside a volume would otherwise invert it). */
#ifndef DCE_SHADOW_VOLUME_H
#define DCE_SHADOW_VOLUME_H

#include <stdint.h>

#include "shadow.h"

#define SV_MAX_SIDES 8
#define SV_MAX_VERTS (2 * SV_MAX_SIDES)
#define SV_MAX_TRIS (4 * SV_MAX_SIDES - 4)
#define SV_CLIP_MAX_TRIS (2 * SV_MAX_TRIS + SV_MAX_VERTS)   /* each triangle clips to at most two, plus the cover fan */
#define SV_CASTER_SIDES 8        /* an octagon, 28 triangles: ROUND like the disc (user 2026-10-21: the 12 triangle box read as a square) */
#define SV_LIMB_SIDES 6          /* 20 triangles a limb: 14 limbs = 280 triangles a hero */
#define SV_HERO_NODES 14         /* node spheres per hero (the captain has 34 nodes: the largest 14) */
#define SV_LIMB_MIN_RADIUS 0.02f /* wu: smaller node spheres (finger joints) cast nothing */
#define SV_LIMB_WIDTH 0.6f       /* HYPOTHESIS (tune at boot): half width of a limb prism over its node sphere radius (a long limb's sphere is wider than the limb) */
#define SV_MARGIN 0.15f          /* wu a prism reaches past the floor plane (a step or a bump inside the footprint is still inside) */
#define SV_FADE_CUT 0.5f         /* a caster prism is drawn while shadow.h's fade along the projection is at least this */
#define SV_SCALE_MIN 0.4f        /* DREAMCAST ADAPTATION: the darkest global cheap-shadow factor (a hard edge at OpenCE's near-black shadow colour reads as a hole) */
#define SV_SCALE_RATE 0.15f      /* per frame toward the target factor (the one global factor follows the nearest caster, without popping) */

typedef struct {
    float v[SV_MAX_VERTS][3];
    uint8_t tri[SV_MAX_TRIS][3];
    uint8_t nv, nt;
} sv_mesh_t;

/* A closed prism: the cap polygon top + ax cos(a) + ay sin(a) (sides corners; 4 sides: the box corners top +- ax +- ay), swept along dir for length.
 * Triangles wound so the signed volume is positive (outward faces counter-clockwise from outside). Returns the triangle count, 0 when degenerate. */
int sv_prism(sv_mesh_t *out, const float top[3], const float dir[3], float length, const float ax[3], const float ay[3], unsigned sides);

/* Item 6: the caster prism for a caster whose shadow ray (shadow_ray) hit plane (point, normal facing the caster) at `fraction`. Returns shadow.h's
 * fade at the hit (0: no prism: a grazed surface, or the fade under SV_FADE_CUT). */
float sv_caster(sv_mesh_t *out, const shadow_caster_t *c, const float point[3], const float normal[3], float fraction);

/* Item 7a: one limb prism under the node sphere (centre, r) along dir down to past the plane (point, normal facing up toward the hero), when the
 * sphere centre is within reach of the plane along dir. Returns the triangle count, 0 when none. */
int sv_limb(sv_mesh_t *out, const float centre[3], float r, const float dir[3], const float point[3], const float normal[3], float reach);

/* The hero's limbs: up to cap nodes with radius >= SV_LIMB_MIN_RADIUS, the largest first (ties: the lower node), returned in node order. */
unsigned sv_pick_nodes(const float *radius, unsigned nodes, unsigned cap, uint8_t *out);

/* Near-plane clip of a camera space mesh (x right, y up, z depth): keeps z >= near_z, closes the cut with a cover fan on z = near_z. out: triangles as
 * three camera space points, wound as the mesh. Returns the count (0: wholly behind the plane). */
int sv_clip_near(const sv_mesh_t *m, float near_z, float out[SV_CLIP_MAX_TRIS][3][3]);

/* The global cheap-shadow factor for a caster of this shadow colour and OpenCE intensity (shadow_intensity x fade): 1 - darkness x intensity, the
 * luminance form of shadow_argb's per channel lerp, floored at SV_SCALE_MIN. */
float sv_shadow_scale(const float shadow_color[3], float intensity);
/* One frame's step of the global factor toward the target (SV_SCALE_RATE). */
float sv_scale_step(float current, float target);

/* Vertex buffer units (32 B) a list of volumes takes: a modifier triangle is 64 B, each volume two 32 B headers (other / last polygon). */
static inline uint32_t sv_vertex_units(uint32_t tris, uint32_t volumes) { return 2u * tris + 2u * volumes; }

#endif
