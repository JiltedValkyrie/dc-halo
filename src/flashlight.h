/* The Chief's flashlight: power ramp, automatic switch, beam term and ambient floor.  Portable (no KOS / PVR), host tested by
 * tests/flashlight_test.c.  level.c owns the one instance and adds flashlight_term() to vertex colours.
 * See docs/CAMPAIGN_RUNTIME.md "Flashlight" for the OpenCE trace and the Dreamcast departures. */
#ifndef FLASHLIGHT_H
#define FLASHLIGHT_H

/* Constants read from tag characters\cyborg\flashlight_cyborg (tools/assets/halotags.py dump ligh): radius 6.0, falloff angle
 * 0.349066 rad (20 degrees, full strength), cutoff angle 0.785398 rad (45 degrees, light ends), colour white, flags 25
 * (dynamic, supersize in first person, is first person flashlight; "dont light own object" is NOT set). */
#define FLASHLIGHT_RADIUS 6.0f           /* world units (~18 m) */
#define FLASHLIGHT_COS2_OUTER 0.50f      /* cos^2 45 degrees */
#define FLASHLIGHT_COS2_INNER 0.883f     /* cos^2 20 degrees */
/* Dreamcast choices (no OpenCE source): */
#define FLASHLIGHT_STRENGTH 0.85f        /* peak added to each channel (a vertex-colour beam, not N.L diffuse) */
#define FLASHLIGHT_FLOOR 0.10f           /* ambient: the brightest channel of a lit vertex is at least this */
#define FLASHLIGHT_NEAR 3.0f             /* world units: the baked light measured for the auto switch */
#define FLASHLIGHT_ON_BELOW 0.12f
#define FLASHLIGHT_OFF_ABOVE 0.22f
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
void flashlight_sample(flashlight_t *f, float x, float y, float z, float lum);

/* Once a frame after the world is drawn.  active = campaign walk mode, alive, not a cinematic.  Inactive (or dt 0 while paused)
 * resets the switch; active ramps power like units.c:6238 does per 30 Hz tick (+1/6 while on, -1/24 while off). */
void flashlight_update(flashlight_t *f, float dt, int active);

/* Light added to every channel at a view-space point (z forward); 0 when off, behind the eye, past the radius or outside the cone. */
float flashlight_term(const flashlight_t *f, float x, float y, float z);

/* Scale a colour up to the ambient floor keeping its hue (pure black becomes a dim grey, gain capped at 6). */
void flashlight_floor(float *r, float *g, float *b);

/* The HUD meter condition: OpenCE hud_unit.c:879 sets the aux flag when integrated_light_power == 1.0. */
static inline int flashlight_meter(const flashlight_t *f) { return f->power >= 1.0f; }

#endif
