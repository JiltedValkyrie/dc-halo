/* The Chief's flashlight: power ramp, automatic switch, beam term and ambient floor.  Portable (no KOS / PVR), host tested by
 * tests/flashlight_test.c.  level.c owns the one instance and adds flashlight_term() to vertex colours (flashlight_add).
 * See docs/archive/campaign/CAMPAIGN_RUNTIME.md "Flashlight" for the OpenCE trace and the Dreamcast departures.
 * #275 TORCH (her approval 2026-11-10, the demo disc): the beam term is SH4DER-CORE's near add (sh4der_torch_near_at), lit by distance only; the cone's
 * shape is the screen carve and boost in level.c (torch_draw). DEPARTURE: OpenCE's flashlight is a per-pixel projected light, the Dreamcast lights per
 * vertex, so the port lights the near world by distance and shapes the beam on screen (F-TORCH-275).
 * OpenCE (Parity's read): the light sits at the first-person weapon's `flashlight` marker pulled back 0.5 wu along its forward, aimed along the marker
 * (first_person_weapons.c:707-741 first_person_weapon_center_flashlight, called from objects/object_lights.c:1184-1186 for is_first_person_flashlight lights);
 * attenuation 1 - (d / r)^2 (object_lights.c:1697); the ligh tag characters\cyborg\flashlight_cyborg: radius 6.0 wu, falloff 20 / 45 degrees; the on / off
 * ramp units.c:6196-6299 (unchanged here). Leftovers: the beam is centred on the VIEW axis (OpenCE's is on the weapon marker: low right of the view, a small
 * parallax), so the screen circle is exact for the view axis only; lit behind and beside the eye within the reach; reach 7 wu against the tag's 6; no gel;
 * in dark places the carve also darkens other lights outside the circle. */
#ifndef FLASHLIGHT_H
#define FLASHLIGHT_H
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_torch.h"   /* #275: the near add (SH4DER-CORE) */
#include "flashlight_tune.h"

/* The tag characters\cyborg\flashlight_cyborg (tools/assets/halotags.py dump ligh): radius 6.0, falloff angle 0.349066 rad (20 degrees, full
 * strength), cutoff angle 0.785398 rad (45 degrees, light ends), colour white, flags 25 (dynamic, supersize in first person, is first person
 * flashlight; "dont light own object" is NOT set).
 * Halo: DCE DEPARTURE (her pick 2026-11-10, SPOT A: "a spotlight", the tag's 90 degree cone read as a tall wash): full strength to 14 degrees, the
 * light ends at 30, reach 7 wu (#275; 5 before). The tag's cone is the XBOX step of the DEBUG > RENDER FLASHLIGHT BEAM row (flashlight_tune.h, dev images). */
/* The six look values are #ifndef only so tests/test_bsp_stream.py's pre-merge pin can build with the pre-look ones (-D); the game never sets them. */
#ifndef FLASHLIGHT_RADIUS
#define FLASHLIGHT_RADIUS 6.0f           /* world units (~18 m), the near add's reach; the tag: 6.0. SPOT C of 2026-11-11, back on 2026-11-30: the 5.0 of 2026-11-20 (#455) came bundled with the b40 bump, not her own pick */
#endif
/* #275: the aim-spot blob's ray (level.c aim_fwd) keeps the old 5 wu: the blob is unchanged by the torch. */
#define FLASHLIGHT_SPOT_REACH 5.0f
#ifndef FLASHLIGHT_COS2_OUTER
#define FLASHLIGHT_COS2_OUTER 0.859670f  /* cos^2 22 degrees (SPOT C of 2026-11-11, back on 2026-11-30: the 31 degrees (0.734736) of 2026-11-20, #455, came bundled with the b40 bump, not her own pick); the tag: 45 degrees (0.50) */
#endif
#ifndef FLASHLIGHT_COS2_INNER
#define FLASHLIGHT_COS2_INNER 0.941474f  /* cos^2 14 degrees (SPOT C of 2026-11-11, back on 2026-11-30; the 20 degrees (0.883022) of 2026-11-20 came bundled with the b40 bump); the tag's own core: 20 */
#endif
/* Dreamcast choices (no OpenCE source): */
#ifndef FLASHLIGHT_STRENGTH
#define FLASHLIGHT_STRENGTH 0.85f        /* peak added to the red channel (a vertex-colour beam, not N.L diffuse); SPOT C: 200 % of the 0.425 of 2026-11-10 */
#endif
/* Halo: DCE DEPARTURE (her order 2026-11-10: "a little more amber, only just"): the tag's colour is white; green and blue take this share of the beam. */
#ifndef FLASHLIGHT_TINT_G
#define FLASHLIGHT_TINT_G 0.94f
#endif
#ifndef FLASHLIGHT_TINT_B
#define FLASHLIGHT_TINT_B 0.82f
#endif
#define FLASHLIGHT_FLOOR 0.10f           /* ambient: the brightest channel of a lit vertex is at least this; OFF by default (level.c AMBIENT_FLOOR_ON, F-AMBIENT-FLOOR: OpenCE has none) */
#define FLASHLIGHT_NEAR 3.0f             /* world units: the baked light measured for the auto switch */
/* The luminance switch at sensitivity 1.0: on below 0.12, off above 0.22 (the band between them is the hysteresis that stops it flickering). flashlight_update_scaled
 * multiplies BOTH by a sensitivity; the game calls flashlight_update (1.0) since the AUTO FLASHLIGHT row went (#276, 2026-11-11). Only the Warthog's headlights
 * (level.c draw_vehicle_lights) still switch by it; the Chief's light is flashlight_unit_tick. */
#define FLASHLIGHT_ON_BELOW 0.12f
#define FLASHLIGHT_OFF_ABOVE 0.22f
#define FLASHLIGHT_SENS_DEFAULT 1.0f     /* flashlight_update's sensitivity (100 %, her word 2026-11-10; 125 % before) */
#define FLASHLIGHT_MIN_SAMPLES 8u        /* near vertices needed in a frame before the auto switch looks at them */
#define FLASHLIGHT_SMOOTH_RATE 3.0f      /* low-pass of the measured luminance, per second (about 0.33 s time constant) */

/* The beam's look, read by flashlight_term and flashlight_add. The values above are its defaults (flashlight.c) and what a release image always draws;
 * a dev image's DEBUG > RENDER rows change it for the session (F-FLASH-TUNE, flashlight_tune.h; level.c video_apply_options). */
typedef struct {
    float radius, inv_r2;           /* the reach and 1 / reach^2 */
    float cos2_outer, inv_cos2;     /* cos^2 of the edge angle; 1 / (cos^2 core - cos^2 edge) */
    float strength, tint_g, tint_b;
} flashlight_look_t;
extern flashlight_look_t flashlight_look;
void flashlight_look_reset(void);   /* the defaults above */
/* The rows' values: degrees off the aim (the edge is kept at least 2 degrees outside the core), world units, % of the release tint, % of FLASHLIGHT_STRENGTH. */
void flashlight_look_set(float core_deg, float edge_deg, float reach, float amber_pct, float power_pct);
void flashlight_look_steps(const int8_t step[FLT_ROWS]);   /* the rows' stored steps (NULL: the defaults) */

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

/* The beam's term at a view-space point: the near add (sh4der_torch_near_at), by distance only: 0 when off or past the reach, lit behind
 * the eye too. No cone here: level.c's torch_draw carves the beam's edge on screen (#275). */
static inline float flashlight_term(const flashlight_t *f, float x, float y, float z) {
    return sh4der_torch_near_at(shz_mag_sqr3f(x, y, z), f->power, flashlight_look.strength, flashlight_look.inv_r2);
}

/* The beam term f (flashlight_term) added to a vertex colour, in the beam's colour. */
static inline void flashlight_add(float f, float *r, float *g, float *b) {
    *r += f;
    *g = shz_fmaf(f, flashlight_look.tint_g, *g);
    *b = shz_fmaf(f, flashlight_look.tint_b, *b);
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

/* #276 The Chief's integrated light as OpenCE runs it (units.c:6196-6299, one call a 30 Hz tick): a press toggles it (player_control.c:1479-1482 sets
 * _unit_control_integrated_light_bit; the toggle_effect click plays), the power ramps +1/6 a tick on and -1/24 off, the battery drains 1 / (2 x TICKS_PER_MINUTE) a
 * tick on (2 minutes) and refills 1/900 a tick off (30 s); the battery at 0 switches it off, switching on needs more than 0.2; a seat (parent object) or death turns it
 * off and a seated unit cannot switch it. The cyborg's unit tag has no `lasts forever` flag. Night vision (:6222-6250) is not here: no campaign unit has it. */
#define FLASHLIGHT_BATTERY_DRAIN (1.0f / (2.0f * 1800.0f))   /* 2 x TICKS_PER_MINUTE (30 x 60) */
#define FLASHLIGHT_BATTERY_FILL (1.0f / 900.0f)
#define FLASHLIGHT_BATTERY_MIN_ON 0.2f
typedef struct {
    uint8_t on;             /* _unit_integrated_light_on_bit */
    float power;            /* integrated_light_power, 0..1 */
    float battery;          /* integrated_light_battery, 1 full */
} flashlight_unit_t;
static inline void flashlight_unit_reset(flashlight_unit_t *u) { u->on = 0; u->power = 0.0f; u->battery = 1.0f; }
/* One tick. toggle = the control bit (a press), seated = parent object, dead = the dead bit. Returns 1 when the light switched (the click plays: units.c:6257). */
static inline int flashlight_unit_tick(flashlight_unit_t *u, int toggle, int seated, int dead) {
    int clicked = 0;
    if ((toggle || u->battery <= 0.0f) && (u->on || u->battery > FLASHLIGHT_BATTERY_MIN_ON) && !seated) { u->on ^= 1u; clicked = 1; }
    if (u->on) {
        u->battery -= FLASHLIGHT_BATTERY_DRAIN;
        if (seated || dead) u->on = 0;
        if (u->power != 1.0f) { u->power += 1.0f / 6.0f; if (u->power > 1.0f) u->power = 1.0f; }
    } else {
        if (u->battery < 1.0f) u->battery += FLASHLIGHT_BATTERY_FILL;
        if (u->power != 0.0f) { u->power -= 1.0f / 24.0f; if (u->power < 0.0f) u->power = 0.0f; }
    }
    return clicked;
}

/* The HUD meter condition: OpenCE hud_unit.c:893 sets the aux flag when integrated_light_power == 1.0. */
static inline int flashlight_meter(const flashlight_t *f) { return f->power >= 1.0f; }

#endif
