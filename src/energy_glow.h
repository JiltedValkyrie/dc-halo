/* The shared energy shot (Halo: DCE; level.c draw_energy_shot / draw_energy_trail / draw_plasma_floor; host tests tests/energy_glow_test.c, run by
 * tests/test_energy_glow.py). ONE path for the needler's needle (src/needle_shape.h) and the plasma pistol and rifle bolts: the colour is the only
 * difference between them (the needle ENERGY_NEEDLER_RGB, a bolt its projectile's own exported light colour).
 *
 * OpenCE: the needle is its model weapons\needler\projectile, 0.18 wu long, oriented along its velocity (items/projectiles.c:1021-1034), with its contrail:
 * full width 0.040 wu at the head fading to 0.008 wu (OpenCE halves it: render/render_contrails.c:185-231, half width at :264; 30 points a second,
 * effects/contrails.c:760-773). A bolt is a streak of its tag's size (level.c draw_projectiles). Neither has a halo or a tip.
 * DEPARTURE (Dreamcast, no shaders, 480p): the energy shot is drawn as a CORE quad (the CE width, at least ENERGY_CORE_MIN_PX half width, near white),
 * an additive HALO quad on the same axis (ENERGY_HALO_K x the core, at least ENERGY_HALO_MIN_PX half width, the base colour) and a TIP glow at the
 * head (the halo's size). Cost: core + halo = 8 list vertices a shot, the tip 4 more; a flying needle's contrail 12 more (three quads): 24 a flying needle, 64 = 1536.
 * End-on (the projected axis shorter than ENERGY_END_ON_PX: the shot flies at the camera) the core and halo are round glows at the middle of the
 * axis instead of a stick (the old fallback forced a vertical width normal: a 3 px stick).
 * Gates (verts_left, the frame's list): the core while more than ENERGY_CORE_VERTS (the frame's own 12); the halo, the tip and the contrail while more
 * than ENERGY_HALO_VERTS (400). They go first when the list fills; the core keeps its gate.
 * Contrail (flying needles only): the head and ENERGY_TRAIL_SEGS history points, sampled every ENERGY_TRAIL_TICKS (0.2 s at 30 ticks/s), make
 * ENERGY_TRAIL_SEGS tapered additive quads: width ENERGY_TRAIL_HEAD_WU at the head to ENERGY_TRAIL_TAIL_WU at the far end (CE's 0.040 -> 0.008, full
 * widths), 0.6 s of trail = 2.4 wu at the needle's 4 wu/s (CE 0.5-0.65 s).
 * All the math is SH4ZAM (AGENTS.md: SH4ZAM first). */
#ifndef DCE_ENERGY_GLOW_H
#define DCE_ENERGY_GLOW_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#define ENERGY_NEEDLER_RGB 0xffc060b8u   /* the needler's pink (ff_sprites.h, the needle's pickup colour): the needle's shot colour, the floor light */
#define ENERGY_CORE_MIN_PX 2.0f          /* DEPARTURE: the core's least half width on the screen (4 px across) */
#define ENERGY_HALO_K 2.5f               /* the halo's half width / the core's */
#define ENERGY_HALO_MIN_PX 4.5f          /* DEPARTURE: the halo's least half width (9 px across), also the tip glow's half side */
#define ENERGY_END_ON_PX 0.5f            /* a projected axis shorter than this is end-on: round glows, not a stick */
#define ENERGY_CORE_VERTS 12u            /* the core is drawn while more than this many vertices are left (the frame's gate) */
#define ENERGY_HALO_VERTS 400u           /* the halo, the tip and the contrail are drawn while more than this many are left (they drop first) */
#define ENERGY_QUAD_VERTS 4u             /* vertices of one quad */
#define ENERGY_CORE_WHITE 0.6f           /* the core's colour: the shot's colour mixed this far toward white */
#define ENERGY_TRAIL_SEGS 3              /* contrail: the head and 3 history points, so 3 quads (4 points) */
#define ENERGY_TRAIL_TICKS 6             /* a history point every 6 ticks (the trail's vertices sit 6 and 12 ticks behind the newest one) */
#define ENERGY_TRAIL_SPAN_TICKS 18       /* the drawn trail is exactly 18 ticks = 0.6 s long at every phase of the sampling (CE's contrail life 0.5-0.65 s) */
#define ENERGY_TRAIL_SAMPLES 4           /* history points kept: ENERGY_TRAIL_SEGS + 1 (the oldest one only sets the far end, see energy_trail_polyline) */
#define ENERGY_TRAIL_VERTS (ENERGY_QUAD_VERTS * ENERGY_TRAIL_SEGS)   /* list vertices of a flying needle's contrail: 12 */
_Static_assert(ENERGY_TRAIL_SPAN_TICKS == ENERGY_TRAIL_SEGS * ENERGY_TRAIL_TICKS, "the trail is SEGS sample steps long");
_Static_assert(ENERGY_TRAIL_SAMPLES == ENERGY_TRAIL_SEGS + 1, "one history point more than segments");
#define ENERGY_TRAIL_HEAD_WU 0.040f      /* CE contrail full width at the head (render_contrails.c:185-231 halves it) */
#define ENERGY_TRAIL_TAIL_WU 0.008f      /* CE contrail full width at its far end */
#define ENERGY_TRAIL_DIM 0.6f            /* the contrail's colour: the shot's colour times this (additive) */

/* a 0xRRGGBB colour's channel scaled by s (0..1), rounded; alpha of rgb is ignored */
static inline uint32_t energy_scale_rgb(uint32_t rgb, float s) {
    const float k = shz_saturatef(s);
    const uint32_t r = (uint32_t)((float)((rgb >> 16) & 255u) * k + 0.5f);
    const uint32_t g = (uint32_t)((float)((rgb >> 8) & 255u) * k + 0.5f);
    const uint32_t b = (uint32_t)((float)(rgb & 255u) * k + 0.5f);
    return r << 16 | g << 8 | b;
}

/* the core's colour: the shot's colour mixed toward white by ENERGY_CORE_WHITE */
static inline uint32_t energy_core_rgb(uint32_t rgb) {
    uint32_t out = 0;
    for (int sh = 16; sh >= 0; sh -= 8) {
        const float c = (float)((rgb >> sh) & 255u);
        out |= (uint32_t)(shz_lerpf(c, 255.0f, ENERGY_CORE_WHITE) + 0.5f) << sh;
    }
    return out;
}

/* a 16-bit RGB565 light colour (the exported projectile light) scaled by s: the bolts' colour, as rgb565_to_rgb in level.c */
static inline uint32_t energy_rgb565(uint16_t c, float s) {
    const float k = shz_saturatef(s);
    const float r = shz_saturatef((float)(c >> 11) * (1.0f / 31.0f) * k), g = shz_saturatef((float)(c >> 5 & 63u) * (1.0f / 63.0f) * k),
                b = shz_saturatef((float)(c & 31u) * (1.0f / 31.0f) * k);
    return (uint32_t)(r * 255.0f + 0.5f) << 16 | (uint32_t)(g * 255.0f + 0.5f) << 8 | (uint32_t)(b * 255.0f + 0.5f);
}

/* a bolt whose tag exports no light colour (light_rgb565 0) takes this one: the colour projectile_impact_fx uses for the same tag (level.c). Black would
 * draw an invisible shot, and the 0.6 white mix of black is a grey core. */
#define ENERGY_BOLT_FALLBACK_RGB565 0x3d9fu
/* the colour of one energy shot, one path for every weapon: the needle's pink, or a bolt's own light colour (the fallback when it has none); scaled by s */
static inline uint32_t energy_shot_rgb(int needle, uint16_t light_rgb565, float s) {
    return needle ? energy_scale_rgb(ENERGY_NEEDLER_RGB, s) : energy_rgb565(light_rgb565 ? light_rgb565 : ENERGY_BOLT_FALLBACK_RGB565, s);
}

/* a half width in output pixels: half_wu at a depth whose 1/z is inv (px_per_wu = focal x rscale) */
static inline float energy_px(float half_wu, float px_per_wu, float inv) { return half_wu * px_per_wu * inv; }

/* at least min_px */
static inline float energy_clamp_px(float px, float min_px) { return px < min_px ? min_px : px; }

/* the halo's half width for a core of core_px (both ends of the quad use it with their own core width) */
static inline float energy_halo_px_min(float core_px, float min_px) { return energy_clamp_px(core_px * ENERGY_HALO_K, min_px); }
static inline float energy_halo_px(float core_px) { return energy_halo_px_min(core_px, ENERGY_HALO_MIN_PX); }

/* end-on: the projected axis (dx, dy in output pixels) is shorter than ENERGY_END_ON_PX */
static inline int energy_end_on(float dx, float dy) { return shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy))) < ENERGY_END_ON_PX; }

/* the gates: the core while more than ENERGY_CORE_VERTS are left, the halo, tip and contrail while more than ENERGY_HALO_VERTS */
static inline int energy_core_wanted(uint32_t verts_left) { return verts_left > ENERGY_CORE_VERTS; }
static inline int energy_halo_wanted(uint32_t verts_left) { return verts_left > ENERGY_HALO_VERTS; }

/* list vertices of one shot: each drawn quad is four */
static inline uint32_t energy_shot_cost(int core, int halo, int tip) { return ENERGY_QUAD_VERTS * (uint32_t)((core ? 1 : 0) + (halo ? 1 : 0) + (tip ? 1 : 0)); }

/* One trail form (her order 2026-11-04: the fuel rod ball and the Banshee wingtips use the needle's trail module with their own numbers). segs quads, a history point every
 * step ticks, the drawn trail exactly span = segs * step ticks long; full width head_wu at the head to tail_wu at the far end; dim the colour scale (additive). */
typedef struct { uint8_t segs, step, span; float head_wu, tail_wu, dim, min_px; } energy_trail_spec_t;   /* min_px: the least half width on the screen, 0: the frame's streak floor */
#define ENERGY_TRAIL_MAX_SEGS 8          /* the longest form (the wingtip ribbon): history arrays hold ENERGY_TRAIL_MAX_SEGS + 1 points */
static const energy_trail_spec_t ENERGY_SPEC_NEEDLE = { ENERGY_TRAIL_SEGS, ENERGY_TRAIL_TICKS, ENERGY_TRAIL_SPAN_TICKS, ENERGY_TRAIL_HEAD_WU, ENERGY_TRAIL_TAIL_WU, ENERGY_TRAIL_DIM, 0.0f };
/* The fuel rod ball (Hunter, spec-ops grunt): OpenCE `weapons\fuel rod gun\tail` is a 60 point a second additive ribbon, 2 s long. DEPARTURE: 3 quads (12 vertices), a point every 12 ticks, 1.2 s. */
#define ENERGY_FUEL_BALL_K 2.5f          /* her order 2026-11-04: the ball is drawn 2.5 x the CE size (drawn sprite only, the hit sphere is untouched) */
#define ENERGY_FUEL_CORE_MIN_PX 5.0f     /* the core floor x 2.5 (4 px across becomes 10) */
#define ENERGY_FUEL_HALO_MIN_PX 11.0f    /* the halo floor x 2.5 (9 px across becomes 22) */
#define ENERGY_FUEL_TRAIL_MIN_PX 2.0f    /* the CE widths are hairlines past 20 wu (0.05 wu = under 1 px at 30 wu): a 4 px wide ribbon at least, it stays a tail behind the 10 px core */
static const energy_trail_spec_t ENERGY_SPEC_FUEL = { 3, 12, 36, 0.050f, 0.0125f, 0.6f, ENERGY_FUEL_TRAIL_MIN_PX };
/* The Banshee wingtip ribbon: OpenCE `vehicles\banshee\banshee wingtip contrail` is smoke, 0.08 -> 0.175 wu, alpha <= 0.4, 2-3.4 s, driven by function C. 8 quads a wing (32 vertices), a point every 8 ticks, 2.1 s. */
#define ENERGY_WING_MIN_PX 2.0f          /* same: 0.08 wu is under 1 px at 40 wu */
static const energy_trail_spec_t ENERGY_SPEC_WING = { ENERGY_TRAIL_MAX_SEGS, 8, 64, 0.080f, 0.175f, 0.3f, ENERGY_WING_MIN_PX };

/* the contrail's full width (wu) at age ticks behind the head: a linear taper from the form's head width to its far end */
static inline float energy_trail_spec_width_wu(const energy_trail_spec_t *s, float age) { return shz_lerpf(s->head_wu, s->tail_wu, age / (float)s->span); }
static inline float energy_trail_width_wu(float age) { return energy_trail_spec_width_wu(&ENERGY_SPEC_NEEDLE, age); }

/* a history point is due: step ticks since the last one (unsigned, so a wrapped tick counter still works) */
static inline int energy_trail_due_step(uint32_t tick, uint32_t last, uint32_t step) { return (uint32_t)(tick - last) >= step; }
static inline int energy_trail_due(uint32_t tick, uint32_t last) { return energy_trail_due_step(tick, last, ENERGY_TRAIL_TICKS); }

/* One history step, called once a frame for each flying shot (level.c). When the form's step ticks have passed since the last sample, the samples move one place older and
 * pt[0] becomes the head as it is now. A gap of span ticks or more (the slot was not drawn: a cinema, a menu) refills the history with the head, so an old point never
 * stretches the trail. pt holds segs + 1 points. Returns 1 when a sample was taken. */
static inline int energy_trail_sample_spec(const energy_trail_spec_t *s, float (*pt)[3], uint32_t *last, uint32_t tick, const float head[3]) {
    if (!energy_trail_due_step(tick, *last, s->step)) return 0;
    const int refill = (uint32_t)(tick - *last) >= s->span;
    *last = tick;
    for (int k = s->segs; k > 0; k--) for (int c = 0; c < 3; c++) pt[k][c] = refill ? head[c] : pt[k - 1][c];
    for (int c = 0; c < 3; c++) pt[0][c] = head[c];
    return 1;
}
static inline int energy_trail_sample(float pt[ENERGY_TRAIL_SAMPLES][3], uint32_t *last, uint32_t tick, const float head[3]) {
    return energy_trail_sample_spec(&ENERGY_SPEC_NEEDLE, pt, last, tick, head);
}

/* The weight of the far end between history points segs-1 and segs. Their ages are since + (segs-1) * step and since + segs * step, and the far end is span old: with since 0
 * (a sample taken this frame) it is the oldest point itself, with since step-1 nearly the one before. */
static inline float energy_trail_far_frac_spec(const energy_trail_spec_t *s, uint32_t since) {
    return (float)((int)s->span - ((int)s->segs - 1) * (int)s->step - (int)since) / (float)s->step;
}
static inline float energy_trail_far_frac(uint32_t since) { return energy_trail_far_frac_spec(&ENERGY_SPEC_NEEDLE, since); }

/* The drawn trail, head first: out[0] the head (age 0), out[k] history point k (age since + k * step) for k below segs, and out[segs] the far end at age span, lerped between
 * the last two history points. since = ticks since the newest sample (0 .. step-1). age[] = each vertex's age in ticks, so the width taper follows the real length. */
static inline void energy_trail_polyline_spec(const energy_trail_spec_t *s, const float head[3], const float (*pt)[3], uint32_t since, float (*out)[3], float *age) {
    const float f = energy_trail_far_frac_spec(s, since);
    for (int c = 0; c < 3; c++) out[0][c] = head[c];
    age[0] = 0.0f;
    for (int k = 1; k < s->segs; k++) {
        for (int c = 0; c < 3; c++) out[k][c] = pt[k][c];
        age[k] = (float)(since + (uint32_t)k * s->step);
    }
    for (int c = 0; c < 3; c++) out[s->segs][c] = shz_lerpf(pt[s->segs - 1][c], pt[s->segs][c], f);
    age[s->segs] = (float)s->span;
}
static inline void energy_trail_polyline(const float head[3], const float pt[ENERGY_TRAIL_SAMPLES][3], uint32_t since,
                                         float out[ENERGY_TRAIL_SEGS + 1][3], float age[ENERGY_TRAIL_SEGS + 1]) {
    energy_trail_polyline_spec(&ENERGY_SPEC_NEEDLE, head, pt, since, out, age);
}

/* The Hunter's charge glow (her order 2026-11-04: visible from far away). OpenCE shows the charge as the model's illumination only. DEPARTURE: two additive glows (a halo and a
 * core, 8 vertices) at the cannon's muzzle while the trigger is held, drawn out to ENERGY_CHARGE_CULL_WU. charge 0..1 is the held ticks over the trigger's charging ticks. */
#define ENERGY_CHARGE_CULL_WU 150.0f     /* Lead's call: not drawn farther than this from the camera */
#define ENERGY_CHARGE_VERTS 8u           /* two quads */
#define ENERGY_CHARGE_PX_MIN 3.0f        /* the core's half width at charge 0, on the screen */
#define ENERGY_CHARGE_PX_GAIN 11.0f      /* added at full charge (14 px at 1) */
#define ENERGY_CHARGE_WU_MIN 0.06f       /* the core's half width in the world at charge 0 */
#define ENERGY_CHARGE_WU_GAIN 0.10f      /* added at full charge */
#define ENERGY_CHARGE_HALO_K 2.2f        /* halo half width / core */
static inline float energy_charge_frac(unsigned held, unsigned charge_ticks) { return charge_ticks ? shz_saturatef((float)held / (float)charge_ticks) : 0.0f; }
/* the core's half width in pixels: the larger of the world size and the screen floor that grows with the charge; px_per_wu = focal x rscale x 1/z of the muzzle */
static inline float energy_charge_core_px(float charge, float px_per_wu) {
    return energy_clamp_px((ENERGY_CHARGE_WU_MIN + ENERGY_CHARGE_WU_GAIN * charge) * px_per_wu, ENERGY_CHARGE_PX_MIN + ENERGY_CHARGE_PX_GAIN * charge);
}
static inline float energy_charge_core_k(float charge) { return 0.35f + 0.65f * charge; }   /* the core's colour scale */
static inline float energy_charge_halo_k(float charge) { return 0.25f + 0.60f * charge; }   /* the halo's colour scale */
static inline int energy_charge_near(float dx, float dy, float dz) { return shz_mag_sqr3f(dx, dy, dz) <= ENERGY_CHARGE_CULL_WU * ENERGY_CHARGE_CULL_WU; }

#endif
