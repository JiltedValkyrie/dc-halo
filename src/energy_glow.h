/* The shared energy shot (Halo: DCE; level.c draw_energy_shot / draw_energy_trail / draw_plasma_floor; host tests tests/energy_glow_test.c, run by
 * tests/test_energy_glow.py). ONE path for the needler's needle (src/needle_shape.h) and the plasma pistol and rifle bolts: the colour is the only
 * difference between them (the needle ENERGY_NEEDLER_RGB, a bolt its projectile's own exported light colour).
 *
 * OpenCE: the needle is its model weapons\needler\projectile, 0.18 wu long, oriented along its velocity (items/projectiles.c:1018-1031), with its contrail:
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
        out |= (uint32_t)(c + (255.0f - c) * ENERGY_CORE_WHITE + 0.5f) << sh;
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
static inline float energy_halo_px(float core_px) { return energy_clamp_px(core_px * ENERGY_HALO_K, ENERGY_HALO_MIN_PX); }

/* end-on: the projected axis (dx, dy in output pixels) is shorter than ENERGY_END_ON_PX */
static inline int energy_end_on(float dx, float dy) { return shz_sqrtf(dx * dx + dy * dy) < ENERGY_END_ON_PX; }

/* the gates: the core while more than ENERGY_CORE_VERTS are left, the halo, tip and contrail while more than ENERGY_HALO_VERTS */
static inline int energy_core_wanted(uint32_t verts_left) { return verts_left > ENERGY_CORE_VERTS; }
static inline int energy_halo_wanted(uint32_t verts_left) { return verts_left > ENERGY_HALO_VERTS; }

/* list vertices of one shot: each drawn quad is four */
static inline uint32_t energy_shot_cost(int core, int halo, int tip) { return ENERGY_QUAD_VERTS * (uint32_t)((core ? 1 : 0) + (halo ? 1 : 0) + (tip ? 1 : 0)); }

/* the contrail's full width (wu) at age ticks behind the head: a linear taper from CE's 0.040 at the head to 0.008 at ENERGY_TRAIL_SPAN_TICKS */
static inline float energy_trail_width_wu(float age) {
    return shz_lerpf(ENERGY_TRAIL_HEAD_WU, ENERGY_TRAIL_TAIL_WU, age / (float)ENERGY_TRAIL_SPAN_TICKS);
}

/* a history point is due: ENERGY_TRAIL_TICKS ticks since the last one (unsigned, so a wrapped tick counter still works) */
static inline int energy_trail_due(uint32_t tick, uint32_t last) { return (uint32_t)(tick - last) >= ENERGY_TRAIL_TICKS; }

/* One history step, called once a frame for each flying needle (level.c draw_energy_trail). When ENERGY_TRAIL_TICKS ticks have passed since the last sample,
 * the samples move one place older and pt[0] becomes the head as it is now. A gap of ENERGY_TRAIL_SPAN_TICKS or more (the slot was not drawn: a cinema, a
 * menu) refills the history with the head, so an old point never stretches the trail. Returns 1 when a sample was taken. */
static inline int energy_trail_sample(float pt[ENERGY_TRAIL_SAMPLES][3], uint32_t *last, uint32_t tick, const float head[3]) {
    if (!energy_trail_due(tick, *last)) return 0;
    const int refill = (uint32_t)(tick - *last) >= ENERGY_TRAIL_SPAN_TICKS;
    *last = tick;
    for (int k = ENERGY_TRAIL_SAMPLES - 1; k > 0; k--) for (int c = 0; c < 3; c++) pt[k][c] = refill ? head[c] : pt[k - 1][c];
    for (int c = 0; c < 3; c++) pt[0][c] = head[c];
    return 1;
}

/* The weight of the far end between history points SEGS-1 and SEGS. Their ages are since + (SEGS-1) * TICKS and since + SEGS * TICKS, and the far end is
 * ENERGY_TRAIL_SPAN_TICKS old: with since 0 (a sample taken this frame) it is the oldest point itself, with since 5 one sixth of the way from SEGS-1. */
static inline float energy_trail_far_frac(uint32_t since) {
    return (float)((int)ENERGY_TRAIL_SPAN_TICKS - (int)(ENERGY_TRAIL_SEGS - 1) * (int)ENERGY_TRAIL_TICKS - (int)since) / (float)ENERGY_TRAIL_TICKS;
}

/* The drawn trail, head first: out[0] the head (age 0), out[k] history point k (age since + k * TICKS) for k below SEGS, and out[SEGS] the far end at age
 * SPAN, lerped between the last two history points. since = ticks since the newest sample (0 .. TICKS-1). age[] = each vertex's age in ticks, so the
 * width taper follows the real length of the trail. The vertices are real past head positions: the trail is 18 ticks long whatever the phase. */
static inline void energy_trail_polyline(const float head[3], const float pt[ENERGY_TRAIL_SAMPLES][3], uint32_t since,
                                         float out[ENERGY_TRAIL_SEGS + 1][3], float age[ENERGY_TRAIL_SEGS + 1]) {
    const float f = energy_trail_far_frac(since);
    for (int c = 0; c < 3; c++) out[0][c] = head[c];
    age[0] = 0.0f;
    for (int k = 1; k < ENERGY_TRAIL_SEGS; k++) {
        for (int c = 0; c < 3; c++) out[k][c] = pt[k][c];
        age[k] = (float)(since + (uint32_t)k * ENERGY_TRAIL_TICKS);
    }
    for (int c = 0; c < 3; c++) out[ENERGY_TRAIL_SEGS][c] = shz_lerpf(pt[ENERGY_TRAIL_SEGS - 1][c], pt[ENERGY_TRAIL_SEGS][c], f);
    age[ENERGY_TRAIL_SEGS] = (float)ENERGY_TRAIL_SPAN_TICKS;
}

#endif
