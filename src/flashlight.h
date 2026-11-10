/* The Chief's flashlight: power ramp, automatic switch, beam term and ambient floor.  Portable (no KOS / PVR), host tested by
 * tests/flashlight_test.c.  level.c owns the one instance and adds flashlight_term() to vertex colours (flashlight_add).
 * See docs/archive/campaign/CAMPAIGN_RUNTIME.md "Flashlight" for the OpenCE trace and the Dreamcast departures. */
#ifndef FLASHLIGHT_H
#define FLASHLIGHT_H
#include <sh4zam/shz_sh4zam.h>

/* Constants read from tag characters\cyborg\flashlight_cyborg (tools/assets/halotags.py dump ligh): radius 6.0, falloff angle
 * 0.349066 rad (20 degrees, full strength), cutoff angle 0.785398 rad (45 degrees, light ends), colour white, flags 25
 * (dynamic, supersize in first person, is first person flashlight; "dont light own object" is NOT set). */
#define FLASHLIGHT_RADIUS 6.0f           /* world units (~18 m) */
#define FLASHLIGHT_COS2_OUTER 0.50f      /* cos^2 45 degrees */
#define FLASHLIGHT_COS2_INNER 0.883f     /* cos^2 20 degrees */
/* Dreamcast choices (no OpenCE source): */
#define FLASHLIGHT_STRENGTH 0.425f       /* peak added to the red channel (a vertex-colour beam, not N.L diffuse); her order 2026-11-10: half of the 0.85 before */
/* Halo: DCE DEPARTURE (her order 2026-11-10: "a little more amber, only just"): the tag's colour is white; green and blue take this share of the beam. */
#define FLASHLIGHT_TINT_G 0.96f
#define FLASHLIGHT_TINT_B 0.88f
#define FLASHLIGHT_FLOOR 0.10f           /* ambient: the brightest channel of a lit vertex is at least this; OFF by default (level.c AMBIENT_FLOOR_ON, F-AMBIENT-FLOOR: OpenCE has none) */
#define FLASHLIGHT_NEAR 3.0f             /* world units: the baked light measured for the auto switch */
/* The auto switch at sensitivity 1.0 (100 %): on below 0.12, off above 0.22. flashlight_update_scaled multiplies BOTH by the sensitivity (user 2026-10-29: it came on too late,
 * the FLASHLIGHT SENSITIVITY row sets it (default 100 % = 0.12 / 0.22, her word 2026-11-10; 125 % before), so the band between them, the hysteresis that stops it flickering, keeps its ratio. The Warthog's
 * headlights (level.c draw_vehicle_lights) read the same `flash` switch, so they get it too. */
#define FLASHLIGHT_ON_BELOW 0.12f
#define FLASHLIGHT_OFF_ABOVE 0.22f
#define FLASHLIGHT_SENS_DEFAULT 1.0f     /* the menu default (100 %, her word 2026-11-10; 125 % before) */
#define FLASHLIGHT_MIN_SAMPLES 8u        /* near vertices needed in a frame before the auto switch looks at them */
#define FLASHLIGHT_SMOOTH_RATE 3.0f      /* low-pass of the measured luminance, per second (about 0.33 s time constant) */

typedef struct {
    float power;            /* integrated_light_power, 0..1 */
    int wanted;             /* the (automatic) switch */
    float lum_sum;          /* baked luminance of the near vertices drawn this frame */
    unsigned lum_count;
    float lum_avg;          /* low-passed frame mean */
    int lum_seeded;
} flashlight_t;

void flashlight_reset(flashlight_t *f);

/* A vertex at view-space (x, y, z) with baked luminance lum: counted when it is within FLASHLIGHT_NEAR of the eye and in front. */
static inline void flashlight_sample(flashlight_t *f, float x, float y, float z, float lum) {
    if (z > 0.0f && shz_mag_sqr3f(x, y, z) < FLASHLIGHT_NEAR * FLASHLIGHT_NEAR) {
        f->lum_sum += lum;
        f->lum_count++;
    }
}

/* Once a frame after the world is drawn.  active = campaign walk mode, alive, not a cinematic.  Inactive (or dt 0 while paused)
 * resets the switch; active ramps power like units.c:6274 does per 30 Hz tick (+1/6 while on, -1/24 while off). */
void flashlight_update(flashlight_t *f, float dt, int active);   /* sensitivity 1.0 */
void flashlight_update_scaled(flashlight_t *f, float dt, int active, float sensitivity);   /* thresholds x sensitivity (clamped to 0.25 .. 4; NaN or infinite reads as 1.0) */

/* Light added to every channel at a view-space point (z forward); 0 when off, behind the eye, past the radius or outside the cone. */
static inline float flashlight_term(const flashlight_t *f, float x, float y, float z) {
    if (z <= 0.0f || f->power <= 0.0f) return 0.0f;
    float d2 = shz_mag_sqr3f(x, y, z);
    float atten = 1.0f - d2 * (1.0f / (FLASHLIGHT_RADIUS * FLASHLIGHT_RADIUS));
    if (atten <= 0.0f) return 0.0f;
    float spot = (shz_divf_fsrra(z * z, d2) - FLASHLIGHT_COS2_OUTER) * (1.0f / (FLASHLIGHT_COS2_INNER - FLASHLIGHT_COS2_OUTER));
    if (spot <= 0.0f) return 0.0f;
    if (spot > 1.0f) spot = 1.0f;
    return shz_smoothstepf(spot, 0.0f, 1.0f) * atten * f->power * FLASHLIGHT_STRENGTH;
}

/* The beam term f (flashlight_term) added to a vertex colour, in the beam's colour. */
static inline void flashlight_add(float f, float *r, float *g, float *b) {
    *r += f;
    *g = shz_fmaf(f, FLASHLIGHT_TINT_G, *g);
    *b = shz_fmaf(f, FLASHLIGHT_TINT_B, *b);
}

/* Scale a colour up to the ambient floor keeping its hue (pure black becomes a dim grey, gain capped at 6). */
static inline void flashlight_floor(float *r, float *g, float *b) {
    float m = *r > *g ? (*r > *b ? *r : *b) : (*g > *b ? *g : *b);
    if (m >= FLASHLIGHT_FLOOR) return;
    if (m < 0.01f) { *r = *g = *b = FLASHLIGHT_FLOOR * 0.5f; return; }
    float k = FLASHLIGHT_FLOOR / m;
    if (k > 6.0f) k = 6.0f;
    *r *= k; *g *= k; *b *= k;
}

/* The HUD meter condition: OpenCE hud_unit.c:893 sets the aux flag when integrated_light_power == 1.0. */
static inline int flashlight_meter(const flashlight_t *f) { return f->power >= 1.0f; }

#endif
