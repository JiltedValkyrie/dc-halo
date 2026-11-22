/* Sun corona (not OpenCE's lens-flare chain). OpenCE render_sky.c aims a sky light by Euler yaw/pitch
 * (real_math.c vector3d_from_euler_angles2d: x = cos(yaw) cos(pitch), y = sin(yaw) cos(pitch), z = sin(pitch))
 * and draws the lens tag when the view is inside its cutoff. The port keeps that direction and the 20 degree
 * cutoff, and draws one soft additive quad. Falloff in the tags is 0, so the glow fades from the centre of
 * the view out to the cutoff. Indoor clusters have no sky index.
 * Lead's call 2026-11-01: a sky with no OpenCE lens has no corona (SUN_GLOW_UNFLARED_ROWS). Host tested by tests/sun_glow_test.c. */
#ifndef DCE_SUN_GLOW_H
#define DCE_SUN_GLOW_H

#define SUN_GLOW_TEX 32
#define SUN_GLOW_CUTOFF 0.3490658504f   /* 20 degrees, the sun lens tags' cutoff angle */
#define SUN_GLOW_HALF 0.2125565617f     /* tan(12 degrees): the card's half size at unit view depth */
#define SUN_GLOW_DEPTH 1e-10f           /* in front of the sky mesh (~1e-12), behind planets (1e-9) and the world */

/* 1 restores the corona on the 7 sky rows OpenCE gives no lens flare (a50 x2, b40, c40, d20, d40a, d40b). */
#define SUN_GLOW_UNFLARED_ROWS 0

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

/* Palette banks, the one map (PAL8 bank n = entries 256n..256n+255; PAL4 bank n = 16n..16n+15). Level, format ARGB8888: PAL8 bank 0 the torch normal maps' Q palette (F-TORCH-C, level.c torch_c_list; the identity ramp on b40; the a10 planet note was stale: no map has an fmt 4 picture on bank 0), bank 3 (768..1023) the one pak texture of fmt 4 a map may hold (#405, level.c TEX_PAL8_BANK: b40 / c40's volume light), and the P palette of every other listed map, bank 1 free (entries 256..511 hold the pause DOSSIER's 4 bit bank 30, entries 480..495, menu_sink_hud.c), bank 2 (512..767) the disc's alpha ramp. ARGB8888 is global: a new in-level palette texture needs a bank clear of 0, 480..495 and this format, or a re-set.
 * Title and menus, ARGB4444 (scene.c sets it at load): PAL8 banks 3, 2; PAL4 banks 63, 61, 31. */
#define SUN_GLOW_PAL_BANK 2   /* not 1: the pause DOSSIER writes 4 bit entries 480..495, inside PAL8 bank 1 (her a10/a30/b30/d40 sun would lose ramp entries 224..239 after a pause) */
/* Twiddled PAL8 white disc: each byte is the alpha, 255 at the centre and 0 at the rim; 256 levels, the 16 of ARGB4444 showed as rings on the 6x stretched card. `side` is the width, a power of 2 (SUN_GLOW_TEX at runtime). */
void sun_glow_texture(unsigned char *out, unsigned side);

/* The sun's lens flare chain, each sky light's own tag (a30 quoted here) (F-LENSFLARE; lens tags sky\sky_a30\skydusk0\sun, sky\dusk\sun; rasterizer_lights.c:928-1197), bitmap flares_generic. */
#define SUN_FLARE_ROWS 14
#define SUN_FLARE_BITMAPS 7
/* flares_generic in each map's bitmaps.json; tests/test_sun_glow.py pins them to the name */
#define SUN_FLARE_TAG_A10 13u
#define SUN_FLARE_TAG_A30 24u
#define SUN_FLARE_TAG_B30 23u
#define SUN_FLARE_TAG_D40 20u
/* The tag on a map OpenCE gives the flare (occlusion radius 50, the lens tags), else 0. */
unsigned sun_flare_tag(unsigned map);
typedef struct {
    unsigned char bitmap;
    float x, y, half;   /* view direction (x / z, y / z), half size at unit depth */
    float r, g, b, alpha;
} sun_flare_row_t;
/* Row i for a sun at view (x, y) / z, `facing` = dot(view forward, sun), `fraction` = occlusion 0-1. 0: nothing to draw. Reflection 0's brightness multiplies the later ones; the
 * point mirrors through the screen centre, only the last row fades by facing. Colour is the tint, white when the tag has none; the widget combiners' white-hot centre (T^6,
 * rasterizer_xbox_widgets.c:525-570) is not drawn (DEPARTURE: the PVR has no such combiner). Corona rotation is not applied (DEPARTURE: under 1.6 degrees on the Xbox too). */
/* The space lens's reflection 0 has a white-hot centre the PVR cannot combine (rasterizer_xbox_widgets.c:525-570, tint * T + tint alpha * (1 - tint) * T^6). Fake: a second additive quad of bitmap 0, colour 1 - tint (tint alpha 1 on this row), 0.3 x the radius. 0: this lens has no such term (tint white). */
int sun_flare_hot(unsigned map, int sky, float x, float y, float fraction, sun_flare_row_t *out);
int sun_flare_row(unsigned map, int sky, int i, float x, float y, float facing, float fraction, sun_flare_row_t *out);

/* Occlusion, gameplay on the flare maps (F-SUN-OCCLUSION). OpenCE counts visible pixels in a box about the flare (rasterizer_xbox_widgets.c:944); the PVR has no query.
 * Rays: 12 points over the flare's occlusion radius (50 wu at 1023.875 wu, render_sky.c:235), two a frame: the BSP, scenery with a coll tag, doors.
 * Frame probe: the last finished frame's pixels on a small core disc drawn at full strength whatever the fraction, which catches limbs and leaves with no collision.
 * A frame that never shows the core proves nothing and the rays stand alone. */
#define SUN_PROBE_CORE 0            /* Lead 11-02, parity: no core disc, no frame read, rays only (limbs and leaves do not dim the sun) */
#define SUN_OCC_POINTS 12
#define SUN_OCC_RAY_LEN 1023.875f
#define SUN_OCC_SPREAD 0.0488f      /* 50 / 1023.875 */
#define SUN_CORE_HALF 0.0525f       /* about 24 px half width at 640 and 70 degrees: bright to about a third of that, the texture falls off */
#define SUN_PROBE_SPREAD 0.0175f    /* about 8 px: a third of the OpenCE box (half 23 px), the core is only saturated that far (DEPARTURE) */
#define SUN_PROBE_STILL_PX 4.0f     /* the frame may be older than one frame (pvr_wait_ready returns when the render starts): read it only while the core stays this near... */
#define SUN_PROBE_STILL_FRAMES 3    /* ...for this many frames */
#define SUN_PROBE_DARK_READS 2      /* reads with no lit sample before the frame's word counts: a torn read must not zero the sun */
#define SUN_PROBE_UNPROVEN 300u     /* frames in the open with no lit sample before the once-only log */

typedef struct {
    unsigned short clear;   /* one bit a ray point */
    unsigned char next, visibility;   /* the next ray; OpenCE's occlusion byte, 0-255 */
    unsigned char proven;   /* a sample has shown the core: this frame buffer can be read */
    unsigned char dark, still;   /* reads in a row with no lit sample; frames the core stayed near (anchor_x, anchor_y) */
    unsigned char lens, centre;   /* #457, the lens chain's own fraction 0-255 and the pin point (ray 0) as read THIS frame: the corona and the rays never read them */
    float anchor_x, anchor_y;
} sun_occl_t;

void sun_occl_reset(sun_occl_t *s);   /* off screen: nothing seen, visibility 0 (rasterizer_lights.c:668-676: no pixels, zero at once), the rays start again; `proven` kept */
/* Share of OpenCE's box (half SUN_OCC_SPREAD) inside a view half extent, x and y as x / z, y / z, 0-1: the fraction fades over the screen edge. 0: wholly off. */
float sun_box_share(float x, float y, float frustum_x, float frustum_y);
/* Unit offset of point i (x, y) over the disc: the centre, an inner ring of 5, an outer of 6. */
void sun_occl_offset(int i, float *x, float *y);
void sun_occl_ray(sun_occl_t *s, int i, int clear);
/* 1 when a ray's hit is the sky: the BSP's axis aligned outer box, no material (a30: x / y / z walls at 280-400 wu). */
int sun_ray_hit_is_sky(unsigned material, const float normal[3]);
/* Where the core landed this frame. 1 when it stayed near for long enough to trust the frame buffer. */
int sun_core_still(sun_occl_t *s, float x, float y);
/* 1 when an RGB565 pixel is near white: the additive core on the sky. */
int sun_probe_lit(unsigned short rgb565);
/* Latest visibility 0-255: the rays, and once proven the lower of the rays and lit / samples. samples 0: no frame this time. */
int sun_occl_latest(sun_occl_t *s, int lit, int samples);
/* rasterizer_lights.c:673-705: 0 at once; up a quarter, down a half per 30 Hz tick, at least a step a frame. t / (t + 3) and t / (t + 1) stand in for pow: exact at one tick. */
unsigned char sun_occl_smooth(unsigned char previous, int latest, float frame_ticks);
/* #457 the lens chain (her 2026-11-20: the corona and the god rays are right as they are). Target: the pin point (ray 0, read every frame: `centre`) covered = 0, else the share of the
 * other 11 points clear (their bits of `clear`, two a frame as before). DEPARTURE from OpenCE's pixel count (rasterizer_xbox_widgets.c:944), which keeps about half the chain with the
 * centre just behind a straight edge. */
int sun_lens_latest(const sun_occl_t *s);
#define SUN_LENS_FALL 85.0f   /* a 30 Hz tick of fall, 255 / 3 ticks: the lens chain is out in about 100 ms, no cut */
/* Up as sun_occl_smooth (a quarter a tick); down in a line over about 100 ms, also to 0 (no cut), at least a step a frame. */
unsigned char sun_lens_smooth(unsigned char previous, int latest, float frame_ticks);
/* Core alpha 0-1 from sun_glow_strength: full except the last quarter of the fade, so it does not pop at the cutoff. */
float sun_core_alpha(float strength);
/* Frame buffer pixel of a view direction (x / z, y / z). fsaa_x: the tile space over the buffer, which stays the mode's width. */
void sun_frame_xy(float vx, float vy, float mid, float focal, float xsq, float rscale_x, float rscale, float fsaa_x, float *x, float *y);
/* Sample i about a centre, in the frame or 0. rx, ry: SUN_PROBE_SPREAD in frame pixels. */
int sun_probe_xy(float cx, float cy, float rx, float ry, int i, int w, int h, int *x, int *y);

#endif
