/* #102 F-MONITOR-EYE (her c10 report "Spark is hard to see"; Lead GO 2026-11-08): 343 Guilty Spark's eye as the Xbox shows it, over the #102 vertex glow. Pure part (colour, the
 * lens flare's numbers, the sprite size), host tested (tests/monitor_eye_test.c); the carrier is src/level.c (monitor_eye_capture in draw_models, monitor_eyes_draw in the FX pass).
 * Xbox (c10 tags, Cortana 2026-11-08; Parity re-read): bipd characters\monitor\monitor attaches ligh "monitor eye light" at marker "glow eye" (primary scale "b out"; the bipd's
 * function "talking" is 'one' scaled by "b in", and the unit's "b in" is "mouth aperture": CONFIRMED); that light (radius 1.5, colour bounds A,R,G,B lower 1 .0863 .1255 .3059 /
 * upper 1 .1216 .0235 1.0) carries lens "monitor eye lense flare": bitmap flares_generic2, flags 0, horizontal / vertical scale 1.0 (corona_radius_scale), ONE reflection at
 * offset 0 (on the eye), reflection flags 0 (radius scaled by distance: world units), radius 0.25 -> 0.05 wu (radius scaled by none), brightness 1.0 -> 0.3 (brightness scaled by
 * none: scale function 1.0), rotation offset 30, tint 0 (= the light's colour), occlusion radius 0.0075 wu toward viewer, no near / far fade.
 * OpenCE: units.c:1124 / :1159-1160 the "mouth aperture" function = unit->unit.mouth_aperture, :1206 its incoming function value; object_lights.c:1061 that value is the light's
 * intensity, :1068 the colour = lower -> upper by it (alpha 1: unscaled, bitmap_utilities.c:2753-2790), :1255-1260 the flare gets that colour and the intensity as light_scale;
 * rasterizer_lights.c:1034 light_scale, :1045-1051 brightness = lo + (hi - lo) x light_scale x scale_functions[none = 1] x light_brightness, :1060-1062 radius = lo + (hi - lo) x
 * light_scale (world units: widget_draw_sprite3d, :1188; :1159 radius x depth only with radius_not_scaled_by_distance, not set here), :1068-1074 tint 0 = the light's colour,
 * :1002 light_brightness x= occlusion_fraction (the 0.0075 wu probe: the whole flare on or off); :939 the flare widget has no z test (flags 0, rasterizer_xbox_widgets.c:455-495);
 * render.c:341-418 draws the lens flares in every window with no cinematic gate (only a bink movie stops them). So a silent Spark (aperture 0) shows the 0.25 wu dark-blue halo at
 * brightness 1.0; talking pushes it toward 0.05 wu, 0.3, violet-blue.
 * Halo: DCE DEPARTURES: (1) the resident flash sprite (FX_SHEET_FLASH, VRAM 0) for flares_generic2 (per map, not resident; c10 VRAM slack 6 KB), so the round sprite has no
 * corona rotation (offset 30 unused); (2) no occlusion query: the stand-in for occlusion_fraction is a facing fade (monitor_eye_facing: the eye's outward direction from his
 * centre against the view ray; front 1, side-on and away 0, so his shell never leaves a ring), plus the PVR depth test at MONITOR_EYE_LIFT in front of the shell, so walls still
 * hide it (OpenCE's flare has no z test, its probe does that); (3) the eye is captured in the pass that draws his mesh: a Spark drawn as a card (or dropped) shows no eye;
 * (4) ADDITION (her ask, no Xbox source): the eye sprite, a steady white core (Gouache b9: no cyan, no pulse; the flare keeps the light's violet-blue). */
#ifndef DCE_MONITOR_EYE_H
#define DCE_MONITOR_EYE_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#define MONITOR_EYE_MODEL "characters\\monitor\\monitor"   /* c10 / c20 / c40 / d40 (convert_bitmaps.py ENV_MAP_KEEPS); no a10 model of that name */
#define MONITOR_EYE_MARKER "glow eye"   /* node 0, (0.088, -0.0002, 0.0084) wu in both permutations (c10 models.pak) */
#define MONITOR_EYES_MAX 2              /* PORT: eyes captured a frame (c10 has one Spark; a cutscene twin fits) */
#define MONITOR_EYE_HALF_WU 0.035f      /* PORT: the sprite's half size (wu): about 14 px at 1.1 wu (focal 457 at 640 wide), the c10 Library close framing */
#define MONITOR_EYE_MIN_PX 4.0f         /* PORT: never under 4 px (640 wide), so a far Spark keeps a visible eye */
#define MONITOR_EYE_MAX_PX 28.0f        /* PORT: never over 28 px, a close camera does not blow it up */
#define MONITOR_EYE_LIFT 0.1f           /* PORT: wu toward the viewer: in front of his shell (radius about 0.09 wu), so the body never cuts the quads; walls still do */
#define MONITOR_EYE_FACING_K 3.0f       /* PORT: the facing fade's slope (monitor_eye_facing): full while the eye is within 70 degrees of the camera, 0 side-on */
#define MONITOR_FLARE_RADIUS_LO 0.25f   /* lens reflection 0 radius bounds (wu) */
#define MONITOR_FLARE_RADIUS_HI 0.05f
#define MONITOR_FLARE_BRIGHT_LO 1.0f    /* lens reflection 0 brightness bounds */
#define MONITOR_FLARE_BRIGHT_HI 0.3f
#define MONITOR_FLARE_MIN_PX 2.0f       /* PORT: as LENS_FLARE_MIN_PX */

static const float monitor_eye_white[3] = { 1.0f, 1.0f, 1.0f };
static const float monitor_light_lo[3] = { 0.0863f, 0.1255f, 0.3059f };   /* ligh "monitor eye light" colour lower bound (R G B) */
static const float monitor_light_hi[3] = { 0.1216f, 0.0235f, 1.0f };     /* ... upper bound */

typedef struct { float radius, brightness, rgb[3]; } monitor_flare_t;

/* the eye sprite's colour: a steady white core (Gouache b9; the #102 glow vertices never change per frame either) */
static inline void monitor_eye_rgb(float out[3]) {
    for (int a = 0; a < 3; a++) out[a] = monitor_eye_white[a];
}

/* the lens flare's reflection 0 at light scale s = his mouth aperture (units.c:1159-1160; object_lights.c:1068-1074 colour, rasterizer_lights.c:1045-1062 brightness and radius) */
static inline void monitor_flare_eval(float s, monitor_flare_t *f) {
    s = shz_saturatef(s);
    f->radius = shz_lerpf(MONITOR_FLARE_RADIUS_LO, MONITOR_FLARE_RADIUS_HI, s);
    f->brightness = shz_lerpf(MONITOR_FLARE_BRIGHT_LO, MONITOR_FLARE_BRIGHT_HI, s);
    for (int a = 0; a < 3; a++) f->rgb[a] = shz_lerpf(monitor_light_lo[a], monitor_light_hi[a], s);
}

/* the stand-in for OpenCE's occlusion_fraction (rasterizer_lights.c:1002): d = the eye's outward direction from his centre, c = the eye, both in view space (the camera at 0);
 * saturate(K x cos(d, -c)): 1 facing the camera, 0 side-on or away, so the whole eye goes as the Xbox probe does when his shell hides it */
static inline float monitor_eye_facing(const float d[3], const float c[3]) {
    const float dd = shz_mag_sqr3f(d[0], d[1], d[2]) * shz_mag_sqr3f(c[0], c[1], c[2]);
    if (!(dd > 1e-12f)) return 0.0f;
    return shz_saturatef(MONITOR_EYE_FACING_K * -shz_dot6f(d[0], d[1], d[2], c[0], c[1], c[2]) * shz_inv_sqrtf(dd));
}

/* a world half size `half` at view depth 1 / inv on screen (output px, rscale the output scale), clamped to [lo, hi] x rscale */
static inline float monitor_eye_px(float half, float focal, float inv, float rscale, float lo, float hi) {
    return shz_clampf(half * focal * inv * rscale, lo * rscale, hi * rscale);
}

/* ARGB for an additive sprite: rgb x level, each channel saturated */
static inline uint32_t monitor_eye_argb(const float rgb[3], float level) {
    return 0xff000000u | (uint32_t)(shz_saturatef(rgb[0] * level) * 255.0f) << 16 | (uint32_t)(shz_saturatef(rgb[1] * level) * 255.0f) << 8 |
           (uint32_t)(shz_saturatef(rgb[2] * level) * 255.0f);
}

#endif
