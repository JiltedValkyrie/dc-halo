/* Atmospheric fog: OpenCE's sky fog, on the PVR's per-pixel fog table. Portable C (no KOS), host tested by tests/atmofog_test.c (tests/test_depth_cues.py).
 *
 * OpenCE (source/):
 *   scenario/sky_definitions.h:25-41            sky tag: outdoor_fog and indoor_fog, each { color, maximum_density, start_distance, opaque_distance }
 *   scenario/scenario.c:1409-1575               scenario_get_atmospheric_fog: a cluster with a sky uses that sky's outdoor fog; a cluster without one
 *     (scenario_get_atmospheric_fog)            uses the indoor fog of the scenario's sky 0. When the camera moved under 15 world units since the last
 *                                               frame (and both the stored and the new opaque distance are nonzero) the stored values move toward the
 *                                               new ones by at most the distance moved (start, opaque) and 0.05 x it (density, colour); otherwise they
 *                                               are taken whole. The maximum distance is max(start + 0.0001, opaque), or 0 when opaque is 0.
 *   rasterizer/xbox/rasterizer_xbox.c:873-997   _rasterizer_window_set_fog: maximum density <= 0 means 1; maximum distance 0 means no fog;
 *     (_rasterizer_window_set_fog)              fog = clamp((view depth - start) / (maximum - start)) x maximum density, view depth along the camera's
 *                                               forward axis, colour the atmospheric colour (D3DRS_FOGCOLOR).
 *   rasterizer_xbox_models.c ~1381-1460         models: the same linear term, one value per object at its centre.
 *   rasterizer_xbox_environment_fog.c 573-738   the BSP: a pass over the visible triangles; the density goes through a ramp bitmap whose curve is
 *                                               not in readable source (the port uses the linear term of the model path).
 * Dreamcast: the PVR fog table is per pixel and costs no vertex work. Each table entry stands for a 1/w (the vertex z the port already sends is
 * 1 / view depth); entry i covers scaled 1/w s_i = 2^(i >> 4) x ((i & 15) + 16) / 16 (Simon Fenney, KOS pvr_fog.c), the scale register set to
 * the maximum distance, so entry 0 is the maximum distance (and everything past it) and entry 128 is 1/256 of it. Models get the per-pixel value
 * instead of OpenCE's one value per object (finer than OpenCE, at no cost). */
#ifndef DCE_ATMOFOG_H
#define DCE_ATMOFOG_H

#define ATMOFOG_TABLE 129                 /* KOS pvr_fog_table_custom: entry 0 farthest */
#define ATMOFOG_INTERPOLATE_DISTANCE 15.0f   /* scenario.c: camera moves shorter than this blend */

typedef struct {
    float color[3];
    float max_density, start, opaque;   /* the tag values */
} atmofog_params_t;

typedef struct {
    atmofog_params_t cur;
    float camera[3];
    int valid;
} atmofog_state_t;

/* The fog for a frame: OpenCE's selection given the camera cluster's sky index (-1: no sky) and the scenario's skies. `outdoor`/`indoor` hold
 * sky_count entries. Returns 0 and a zeroed *out when there is no sky at all (OpenCE: no fog). */
int atmofog_select(int sky_index, unsigned sky_count, const atmofog_params_t *outdoor, const atmofog_params_t *indoor, atmofog_params_t *out);

/* scenario_get_atmospheric_fog's per frame state update toward `target` for a camera at `camera`. */
void atmofog_update(atmofog_state_t *s, const atmofog_params_t *target, const float camera[3]);

/* The fog actually drawn (_rasterizer_window_set_fog): 0 when there is none (no opaque distance), else 1 with the density, start and maximum
 * distance the linear term uses. */
int atmofog_resolve(const atmofog_params_t *p, float *density, float *start, float *maximum);

/* The fog density at view depth `depth` (0..1). */
float atmofog_density_at(const atmofog_params_t *p, float depth);

/* The PVR fog table for p: table[0..128] (0 farthest) and the far depth for pvr_fog_far_depth. 0 (table untouched) when there is no fog. */
int atmofog_table(const atmofog_params_t *p, float table[ATMOFOG_TABLE], float *far_depth);

/* Dreamcast departure, not OpenCE: the port cuts the BSP at the far clip (nearer under 100% VIDEO draw distance, the gameplay far clip at
 * 100%), and OpenCE's fog does not reach full density there (a30 and b30 outdoors stop at 0.5), so the cut showed as a hard edge. With clip > 0 a second layer of the same fog colour
 * rises from 0 at (ATMOFOG_CLIP_OPAQUE - ATMOFOG_CLIP_FADE) x clip to 1 at ATMOFOG_CLIP_OPAQUE x clip: density = f + (1 - f) x ramp, f the
 * OpenCE term. Opaque short of the clip, so geometry drawing in at the clip is already solid fog (user boot 2026-10-21: at 100% of the clip
 * the draw-in still showed). The far depth is then at least the clip. clip 0 (cutscenes, and 100% where OpenCE's own fog is already solid within the far clip) is atmofog_table exactly. A fog with no
 * opaque distance (atmofog_resolve 0) still gets the ramp alone when clip > 0 (density 0 under it); level.c update_fog passes clip > 0 there
 * only when the fog colour is not black (the real no-fog tags carry (0,0,0): the ramp would fade rooms to black). */
#define ATMOFOG_CLIP_OPAQUE 0.9f
#define ATMOFOG_CLIP_FADE 0.3f
int atmofog_table_clipped(const atmofog_params_t *p, float clip, float table[ATMOFOG_TABLE], float *far_depth);
float atmofog_density_clipped(const atmofog_params_t *p, float clip, float depth);

/* #312 Dreamcast departure (her ruling 2026-11-12, VOID): in a cluster with no sky the PVR background is black, and the clip ramp above drove the indoor fog COLOUR to full
 * strength at the clip (c20: OpenCE's fog is 10 % blue, the ramp made it solid blue, with black holes behind the cut). There the ramp fades to BLACK and OpenCE's haze stays
 * on top: the colour sent is the tag colour times this scale, OpenCE's own density where the ramp turns solid (ATMOFOG_CLIP_OPAQUE x clip). c20 0.10 (black to the eye), a
 * fog OpenCE has nearly solid inside the clip keeps nearly its colour (c10 0.85, d40 0.60), no OpenCE fog 0. clip 0 (cutscenes): 1, the tag colour. The PVR has one fog
 * colour for the table, so OpenCE's haze before the ramp is darker by the same scale (the leftover difference). */
float atmofog_void_scale(const atmofog_params_t *p, float clip);

/* The view depth table entry i stands for, for a far depth D: D / s_i. */
float atmofog_entry_depth(unsigned i, float far_depth);

#endif
