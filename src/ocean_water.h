/* OCEAN GALLERY water (F-OCEAN-GALLERY, a gallery-only side image: halo-dce-v<NN>-b<N>-mp<P>-OCEAN-PARITYTEST.cdi; compiled into the MP ELF only when OCEAN_GALLERY=1, a release
 * or ordinary PARITYTEST image has no object and no hook): the SH4DER-PVR ocean demo's water (third_party/sh4der-core sh4der_water.h + sh4der_sss.h: swell, ripples, Fresnel, sky
 * reflection, crest transmission, sun) as a camera-following grid at the map's sea level. This file is the maths only (host tested, tests/ocean_water_test.c): the caller (level.c)
 * transforms the world-space vertices with the frame's camera and sends them as OP triangle strips under a textured header with the offset colour on (draw_ocean_water).
 * Coordinates: positions in world units (wu, 1 wu = 3.048 m, Halo axes: x, y horizontal, z up); the wave and lighting maths runs in metres in the demo's frame (x, up, z = Halo y). */
#ifndef OCEAN_WATER_H
#define OCEAN_WATER_H

#include <stdint.h>

#ifndef OCEAN_GALLERY
#define OCEAN_GALLERY 0   /* set by mk/mp.mk for an image named ...-OCEAN-PARITYTEST.cdi, never otherwise */
#endif

#define OCEAN_COLS 25                          /* 25 x 20 quads = 1,000 triangles, 546 vertices (her answer 2026-11-18: about 1,000 triangles) */
#define OCEAN_ROWS 20
#define OCEAN_VERTS ((OCEAN_COLS + 1) * (OCEAN_ROWS + 1))
#define OCEAN_TRIS (2 * OCEAN_COLS * OCEAN_ROWS)
#define OCEAN_STRIP_VERTS (2 * (OCEAN_COLS + 1) * OCEAN_ROWS)   /* sent per frame: one strip per row, 2 vertices a column */
#define OCEAN_ENV 256                          /* the sky reflection texture: 256 x 256 RGB565 = 128 KB of VRAM (the demo's 512 x 512 is 512 KB); level.c renders the map's sky dome into it */
/* WATER TRIANGLES (the DEBUG panel of the OCEAN image): 200 to 3,000 in steps of 200, the grid cols x rows nearest 5 : 4 (ocean_grid_size); 1,000 = OCEAN_COLS x OCEAN_ROWS */
#define OCEAN_TRIS_MIN 200
#define OCEAN_TRIS_MAX 3000
#define OCEAN_TRIS_STEP 200
#define OCEAN_MAX_COLS 44
#define OCEAN_MAX_ROWS 36
#define OCEAN_MAX_VERTS ((OCEAN_MAX_COLS + 1) * (OCEAN_MAX_ROWS + 1))
#define OCEAN_WU_M 3.048f                      /* metres in a world unit (10 ft) */

/* One world-space vertex: position in wu (z = sea level + the swell), texture coordinates into the env texture, the PVR's two colours (argb: the texture weight, a grey; oargb: the
 * water body and the transmission, added after the texture). */
typedef struct ocean_vertex {
    float x, y, z, u, v;
    uint32_t argb, oargb;
} ocean_vertex_t;

/* The sky the water reflects and the sun that lights it. Halo axes for the sun (x, y horizontal, z up), unit, toward the sun. */
typedef struct ocean_sky {
    float sun[3];
    float sun_rgb[3];        /* the sun's colour (sky tag light color) */
    float zenith[3], mid[3], horizon[3];   /* the sky's three bands, 0..1: top, the band between, the fog colour at the horizon */
    float sea_z;             /* the sea's world z in wu */
} ocean_sky_t;

/* What the water needs of this frame's camera. */
typedef struct ocean_view {
    float eye[3];            /* camera position, wu */
    float right[2];          /* unit horizontal part of the camera's right axis (x, y); the grid faces along (-right.y, right.x) */
    float pitch_down;        /* radians, positive looking down */
    float tan_half_fov_x;    /* the horizontal half field of view as a tangent (frustum_x) */
    float time;              /* seconds, drives the waves */
} ocean_view_t;

/* What the water mirrors (REFLECT SOURCE): the sky picture (the env texture, mixed with the flat horizon colour by env_mix), the flat horizon colour alone, the sun's glint alone, nothing. */
enum { OCEAN_SRC_SKY, OCEAN_SRC_HORIZON, OCEAN_SRC_SUN, OCEAN_SRC_OFF, OCEAN_SRC_COUNT };

/* The look of the water, live (the DEBUG panel of the OCEAN image; session only). ocean_params_default gives the image's start. */
typedef struct ocean_params {
    unsigned tris;           /* WATER TRIANGLES asked (the grid is the nearest cols x rows, ocean_grid_size) */
    float reflect;           /* REFLECTION STRENGTH: the Fresnel weight x this, clipped at a full mirror (1 = 100 %) */
    float fresnel_power;     /* FRESNEL: the exponent of (1 - n.v); 5 is Schlick's, lower spreads the reflection toward the eye */
    float env_mix;           /* SKY ENV: the share of the sky picture in the reflection, the rest the flat horizon colour */
    int source;              /* REFLECT SOURCE, OCEAN_SRC_* */
    float body_gain;         /* BODY: the water's own colour x this */
    float glint_width;       /* GLINT width: the lobe's exponent (larger = tighter) */
    float glint_strength;    /* GLINT strength */
    float swell;             /* SWELL: the four swells' height x this (on top of the eye height / 2.5 m scaling) */
    float ripple;            /* RIPPLE: the three ripples' height x this */
    float transmission;      /* TRANSMISSION: the crest's light through the water x this */
} ocean_params_t;

void ocean_params_default(ocean_params_t *p);

/* The grid of a triangle count: cols x rows near 5 : 4, 2 x cols x rows triangles (1,000 gives 25 x 20). Clamped to OCEAN_TRIS_MIN..OCEAN_TRIS_MAX. */
void ocean_grid_size(unsigned tris, unsigned *cols, unsigned *rows);

/* Zanzibar's own daylight sky: the hosted bloodgulch sky tag (levels\test\bloodgulch\bloodgulch, sky\mp clear afternoon; OpenCE tag struct sky, scenario/sky_definitions.h; the
 * light block is read from the tag with Invader's sky.json: sun yaw 10 deg, elevation 40 deg, color 0.906 0.894 0.796, power 1.8; outdoor fog color 1.000 0.902 0.769), the zenith
 * and mid bands from the sky dome's own texture rows (sky\planets\threshold clear afternoon, row means), sea level z = -3.0 wu (the bake's water plane). */
void ocean_sky_zanzibar(ocean_sky_t *sky);

/* The sky colour in one direction (Halo axes, unit): what the env texture holds and the host preview draws behind the water. */
void ocean_sky_sample(const ocean_sky_t *sky, const float dir[3], float rgb[3]);

/* The sky reflection texture: a 128 x 128 RGB565 upper-hemisphere paraboloid of sky + sun halo, ordered dither. out: OCEAN_ENV * OCEAN_ENV texels. */
void ocean_env_bake(uint16_t *out, const ocean_sky_t *sky);

/* The grid for this frame: OCEAN_VERTS vertices into out (row-major, OCEAN_COLS + 1 a row, row 0 nearest). Returns the count, 0 when the camera is not over the water. The eye height
 * is read from view->eye[2] against sky->sea_z. The rows follow the demo's law scaled with the eye height (the nearest row at half the eye height out, the far row 1,120 eye heights). */
unsigned ocean_water_build(const ocean_sky_t *sky, const ocean_view_t *view, ocean_vertex_t *out);

/* The same with the look `p`: (cols + 1) x (rows + 1) vertices into out (room for OCEAN_MAX_VERTS), the grid's size in *cols, *rows. Returns the count, 0 as above. */
unsigned ocean_water_build_p(const ocean_sky_t *sky, const ocean_view_t *view, const ocean_params_t *p, ocean_vertex_t *out, unsigned *cols, unsigned *rows);

/* The eye height over the sea in metres of the last build (the serial / DEBUG line). */
float ocean_water_eye_m(void);

#endif
