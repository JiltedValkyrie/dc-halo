/* Object lighting from the lightmap under the object: OpenCE's lights_prepare_for_object_static, answered from the BSP's precomputed object light grid
 * (bsp/<name>.dcl, tools/assets/export_object_lights.py, docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Object lighting grid").  Portable C (no KOS / PVR), host
 * tested by tests/objlight_test.c against the numpy oracle in tools/assets/export_object_lights.py; the vector maths is SH4ZAM (shz_vec3_*),
 * scalar lines only where SH4ZAM has no equivalent (the per channel colour arithmetic).
 *
 * OpenCE (source/objects/object_lights.c):
 *   lights_prepare_for_object_static :2574-2693   centre of the object's bounding sphere + 4 points (centre +- 0.7071 radius on x and y, same z),
 *                                                 each through lights_distant_lighting_at_point; the successful samples are averaged (directions
 *                                                 renormalized); no success: the default lighting
 *   lights_distant_lighting_at_point :2388-2572   ray (0, 0, -10) world units onto the structure, lightmap / diffuse / normals at the hit
 *   build_distant_lights :2323-2386               ambient = lightmap * 0.4 + 0.03; light 0 = lightmap colour along -radiosity normal; light 1 = diffuse *
 *                                                 brightness along the surface normal; reflection tint alpha = clamp(1.5 brightness + 0.25), rgb =
 *                                                 clamp(3 diffuse + 0.5) * clamp(2 lightmap + 0.25)
 *   render_objects.c:977-1048                     the object's lighting moves toward the new sample by at most 0.03 per component per refresh
 * Dreamcast departure: the ray is precomputed per grid column (a vertical line through every grid point) and the 4 neighbouring columns are blended;
 * OpenCE's ray hits at the object's exact x, y.  Without a file every call returns default_object_lighting (object_lights.c:471-484), as OpenCE
 * does for a ray that misses and a BSP without default lighting. */
#ifndef OBJLIGHT_H
#define OBJLIGHT_H

#include <stddef.h>
#include <stdint.h>

#define OBJLIGHT_VERSION 1
#define OBJLIGHT_HEADER_BYTES 144
#define OBJLIGHT_LAYER_BYTES 12
#define OBJLIGHT_RAY 10.0f             /* lightmap_sample_raycast_down (0, 0, -10), object_lights.c:488 */
#define OBJLIGHT_CORNER 0.70710678f    /* lights_prepare_for_object_static :2616-2626 */
#define OBJLIGHT_MAX_DELTA 0.03f       /* OBJECT_LIGHTING_MAXIMUM_COLOR_DELTA, render_objects.c:152 */
#define OBJLIGHT_SHADOW_DELTA 0.012f   /* OBJECT_LIGHTING_MAXIMUM_SHADOW_VECTOR_DELTA, render_objects.c:153 */
#define OBJLIGHT_STEP_Z 0.5f           /* a neighbouring column joins the blend only within this of the nearest column's layer (port) */
#define OBJLIGHT_Z_EPS (1.0f / 64.0f)  /* the layer z grid; a layer this far above the object still counts as under it (port) */
#define OBJLIGHT_BRIGHTEN 1u           /* _distant_lighting_brighten_bit (_object_artificially_bright_bit) */

/* OpenCE struct render_lighting, the parts the port uses.  reflection_tint is { alpha, red, green, blue } as reflection_tint_color. */
typedef struct {
    float ambient[3];
    float light0_color[3], light0_dir[3];    /* dir: the direction as OpenCE stores it (light 0 is along -radiosity normal) */
    float light1_color[3], light1_dir[3];
    float reflection_tint[4];
    /* build_distant_lights :2354-2375: the direction the object's shadow is cast (light 0's, at least 45 degrees below the horizon) and the colour
     * the receiving surface is multiplied toward (render_object_shadow_begin, rasterizer_xbox_shadows.c dst *= 1 - src). */
    float shadow_dir[3], shadow_color[3];
} objlight_lighting_t;

/* The model vertex colour OpenCE's vertex program forms from the lighting (rasterizer_set_model_lighting, rasterizer_xbox.c:2911): ambient plus each
 * distant light's colour by max(0, n . -direction). The directions are the way the light travels (light 0 = -radiosity normal, which points up off a
 * lit floor in every a10 and a30 grid; light 1 = the floor's normal, the bounce from below), hence the minus.  The vertex program itself is NV2A
 * microcode, not readable source: the formula is the standard Xbox fixed light model the constants feed (HYPOTHESIS, docs/archive/campaign/CAMPAIGN_PRESENTATION.md).
 * n: unit normal in the space of the directions. */
void objlight_vertex_colour(const objlight_lighting_t *l, const float n[3], float rgb[3]);

typedef struct {
    uint8_t *owned;                  /* the malloc'd file when loaded by objlight_load, else NULL */
    const uint8_t *rows;             /* (ny + 1) x u32 */
    const uint8_t *cols;             /* nx * ny x u16 */
    const uint8_t *layers;           /* layers x 12 bytes */
    uint32_t nx, ny, layer_count;
    float cell, inv_cell, x0, y0, z0;
    float bounds[6];
    int has_default;                 /* the file carries the BSP's default lighting block (its ambient red was not zero) */
    objlight_lighting_t dflt;
} objlight_grid_t;

typedef struct {
    objlight_lighting_t lighting;
    int primed;
} objlight_state_t;

/* default_object_lighting (object_lights.c:471-484) */
void objlight_default_object(objlight_lighting_t *out);

/* Validate and map a DCOL file already in memory (the grid points into `data`, which must outlive it).  0 on success; any damage (magic, version,
 * sizes, indexes out of range or not monotonic, non finite floats) returns a negative code and leaves *g zeroed (every query then gives the default). */
int objlight_parse(objlight_grid_t *g, const uint8_t *data, size_t size);
/* Read a file and parse it; the grid owns the buffer.  Negative when the file is missing or damaged (*g zeroed): old assets keep working. */
int objlight_load(objlight_grid_t *g, const char *path);
void objlight_free(objlight_grid_t *g);

/* The BSP's default lighting (structure_bsp->default_lighting when its ambient red was nonzero, else default_object_lighting).  g may be NULL. */
void objlight_default(const objlight_grid_t *g, objlight_lighting_t *out);

/* lights_distant_lighting_at_point for the down ray: 1 and the lighting at world point p (OpenCE world units, z up); 0 and the default lighting when
 * the ray finds no floor within 10 units.  g may be NULL (0, default). flags: OBJLIGHT_BRIGHTEN. */
int objlight_point(const objlight_grid_t *g, const float p[3], unsigned flags, objlight_lighting_t *out);

/* lights_prepare_for_object_static: the 5 point average for an object whose bounding sphere is (center, radius).  radius <= 0 samples the centre only. */
void objlight_object(const objlight_grid_t *g, const float center[3], float radius, unsigned flags, objlight_lighting_t *out);

/* Just the reflection tint { alpha, red, green, blue } for the Chief visor / armor reflection (env_reflect.h multiplies the reflection by
 * alpha * rgb: rasterizer_xbox_models.c:1748-1800).  Default lighting tint when there is no grid. */
void objlight_reflection_tint(const objlight_grid_t *g, const float center[3], float radius, float out[4]);

/* render_objects.c:1011-1048 interpolate_real_rgb_color / interpolate_real_argb_color / interpolate_normal: the stored lighting moves toward `desired` by
 * at most OBJLIGHT_MAX_DELTA * steps per component (steps = refreshes since the last call, >= 1), directions renormalized.  The first call (not
 * primed) takes `desired` whole (render_objects.c "rebuild"). */
void objlight_state_update(objlight_state_t *s, const objlight_lighting_t *desired, unsigned steps);
/* objlight_object + objlight_state_update; returns the smoothed lighting. */
const objlight_lighting_t *objlight_track(objlight_state_t *s, const objlight_grid_t *g, const float center[3], float radius, unsigned flags, unsigned steps);

#endif
