/* Sun corona (not OpenCE's lens-flare chain). OpenCE render_sky.c aims a sky light by Euler yaw/pitch
 * (real_math.c vector3d_from_euler_angles2d: x = cos(yaw) cos(pitch), y = sin(yaw) cos(pitch), z = sin(pitch))
 * and draws the lens tag when the view is inside its cutoff. The port keeps that direction and the 20 degree
 * cutoff, and draws one soft additive quad. Falloff in the tags is 0, so the glow fades from the centre of
 * the view out to the cutoff. A sky with no lens flare still gets the corona when its light is a small disc
 * (diameter under about 1 degree); a fill light (wide, no flare) does not. Indoor clusters have no sky index.
 * Host tested by tests/sun_glow_test.c. */
#ifndef DCE_SUN_GLOW_H
#define DCE_SUN_GLOW_H

#define SUN_GLOW_TEX 32
#define SUN_GLOW_CUTOFF 0.3490658504f   /* 20 degrees, the sun lens tags' cutoff angle */
#define SUN_GLOW_HALF 0.2125565617f     /* tan(12 degrees): the card's half size at unit view depth */
#define SUN_GLOW_DEPTH 1e-10f           /* in front of the sky mesh (~1e-12), behind planets (1e-9) and the world */

/* 1 when this map and cluster sky index have a corona. */
int sun_glow_has(unsigned map, int sky);

/* World direction of that light. 0 when sun_glow_has is 0. */
int sun_glow_direction(unsigned map, int sky, float out[3]);

/* Facing fade times saturate(power). 0 at the cutoff and behind the eye. `facing` is dot(view forward, sun). */
float sun_glow_strength(float facing, float power);

/* View-space card (xyz, uv) on the light, camera-facing, half-extent SUN_GLOW_HALF. rgb is the light colour.
 * alpha is sun_glow_strength. 0 when the light is missing or outside the cutoff (nothing written). */
int sun_glow_eval(unsigned map, int sky, const float right[3], const float up[3], const float fwd[3],
                  float corner[4][5], float rgb[3], float *alpha);

/* ARGB4444 white disc, alpha 15 at the centre and 0 at the rim. `side` is the width (SUN_GLOW_TEX at runtime). */
void sun_glow_texture(unsigned short *out, unsigned side);

#endif
