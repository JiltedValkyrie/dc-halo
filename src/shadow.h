/* Object shadows: OpenCE's shadow fade and colour, drawn as one multiplied quad per object. Portable C (no KOS), host tested by tests/shadow_test.c.
 *
 * OpenCE (source/):
 *   render/render.c:339-413 render_window           order: objects, BSP lightmap pass, render_object_shadows, ... diffuse texture multiply: the shadow
 *                                                   darkens the BSP's light, and only the BSP receives it (objects were drawn before it).
 *   render/render_objects.c:1117-1157 render_object no shadow for the first person camera object, a shadowless object (object tag flag
 *                                                   _object_does_not_cast_shadow_bit) or an invisible one without children. Intensity = size x darkness:
 *                                                   size = clamp((lod pixels - 30) / 15), lod pixels the projected bounding sphere DIAMETER
 *                                                   (render_frustum_sphere_diameter_in_pixels, :454-469; a movie star in a cinematic counts as huge);
 *                                                   darkness = clamp((1 - brightness(shadow colour) - 0.19) / 0.11), brightness 0.299 r + 0.587 g + 0.114 b.
 *   render_objects.c:759-803 render_object_shadow_begin   the shadow colour lerps to white by 1 - intensity (and active camouflage scales intensity).
 *   rasterizer/xbox/rasterizer_xbox_shadows.c 208-334, 558-840   a 128 x 128 orthographic view along the shadow vector, then the BSP triangles in a box
 *                                                   from 0.5 r above to 4 r below the centre along it (r: bounding radius), drawn with ZFUNC EQUAL and
 *                                                   SRCBLEND ZERO / DESTBLEND INVSRCCOLOR: dst *= 1 - src. A corner fade texture (scales 1 / 4r, 1 / 0.5r)
 *                                                   fades it along the projection (its curve is a bitmap: HYPOTHESIS, linear here).
 * Dreamcast (render to texture was measured slower and removed, docs/plans/PERF_PLAN.md): no silhouette map. The object's footprint (its model box
 * at the centre's height, along its own x and y axes) is projected along the shadow vector onto the BSP plane a ray along that vector hits, and a
 * soft disc texture is drawn on it with the same blend and colour: dst x (1 - disc x (1 - shadow colour) x intensity), the lerp toward the shadow
 * colour OpenCE's white lerp gives. */
#ifndef DCE_SHADOW_H
#define DCE_SHADOW_H

#include <stdint.h>

#define SHADOW_MIN_PIXELS 30.0f          /* OBJECT_SHADOW_MINIMUM_PIXELS, render_objects.c:149 */
#define SHADOW_MIN_DARKNESS 0.19f        /* OBJECT_SHADOW_MINIMUM_DARKNESS, :150 */
#define SHADOW_REACH 4.0f                /* receivers down to 4 r along the shadow vector (render_object_shadow_end) */
#define SHADOW_FULL 1.5f                 /* port: full strength down to 1.5 r along the vector (a biped under a 45 degree light: 1.41 r), then linear to 4 r */
#define SHADOW_LIFT 0.012f               /* off the hit plane, as the scorch decals (level.c draw_decals) */
#define SHADOW_MIN_FACING 0.25f          /* port: a surface the shadow vector grazes (a wall) gets no quad */
#define SHADOW_TEXTURE 32                /* the disc texture's side */

/* render_object's intensity: diameter_px the projected bounding sphere diameter, camo 0..1 active camouflage. */
float shadow_intensity(float diameter_px, const float shadow_color[3], float camo);

/* The vertex colour (packed ARGB, alpha 255) that makes the PVR's dst x (1 - texel x colour) equal OpenCE's lerp toward the shadow colour:
 * (1 - shadow colour) x intensity x fade. */
uint32_t shadow_argb(const float shadow_color[3], float intensity);

/* The disc texture: RGB565, side x side, row major (non twiddled), white in the middle falling smoothly to black at the edge. */
void shadow_disc_texture(uint16_t *out, unsigned side);

/* The vehicle shadow texture (user ruling 2026-10-21: "a feathered box shadow that roughly is their size on the ground"): a rounded box, full
 * inside SHADOW_BOX_CORE of the half side, feathered to black at the edge (superellipse, exponent 4). RGB565, side x side, row major. */
#define SHADOW_BOX_CORE 0.55f
void shadow_box_texture(uint16_t *out, unsigned side);

typedef struct {
    float centre[3];      /* the object's bounding sphere centre */
    float radius;         /* its bounding radius */
    float axis_x[3], axis_y[3];   /* world directions of the model's x and y axes, times the footprint's half extents */
    float dir[3];         /* the shadow vector (unit, travelling down) */
} shadow_caster_t;

/* The ray a caster's shadow is placed with: from the centre along dir for SHADOW_REACH x radius. */
void shadow_ray(const shadow_caster_t *c, float end[3]);

/* The quad (TL, TR, BL, BR as the decal quads) for a caster whose ray hit plane (point, normal facing the caster) at `fraction` of the ray.
 * Returns the fade along the projection (1 down to SHADOW_FULL radii from the centre, 0 at SHADOW_REACH radii), 0 when no quad (grazed surface). */
float shadow_quad(const shadow_caster_t *c, const float point[3], const float normal[3], float fraction, float quad[4][3]);

#endif
