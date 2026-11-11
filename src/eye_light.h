#ifndef EYE_LIGHT_H
#define EYE_LIGHT_H
/* #217 LIGHT HALOS and #218 EYE ADAPT (her ideas 2026-11-09; Gouache's picks on sheet_halos / sheet_exposure; Lead GO b7, campaign only). Halo: DCE DEPARTURES, campaign look
 * only, compiled out of the MULTIPLAYER image (her MP rule: nothing that changes what a human sees in a match):
 * #217: OpenCE gives every lens flare but the sun's (13-14 reflections) one corona (rasterizer_lights.c reflection 0); the port adds a weak halo (LH_HALO_K) to the placed lamps'
 *   flares (level.c draw_lens_flares), Guilty Spark's eye flare (monitor_eyes_draw) and the Warthog's front lamps: a thin ring (LH_RING_SCALE x the corona, the code-made ring
 *   texture below) and a soft disc (LH_DISC_SCALE x, the resident flash sprite). No ghost toward the screen centre (#181 rule). The sun keeps its 14, the nebula its #152 halo, the
 *   a30 beam its #194c flare. The headlights: OpenCE fades the flare out by 6 wu and has no view term (#177 adds one, 0 below a dot of 0.2); the halo never fades with the facing
 *   (LH_HEAD_FLOOR of its level turned away: the soft disc only, no ring) and fades over LH_HEAD_NEAR_WU .. LH_HEAD_FAR_WU, and dead into the lamp the core turns white-hot.
 * #218: the eye adapts to a bright core in view: the world under the HUD x (1 - d), d = EXPO_K x the sum of (core brightness x visibility x on-screen share) of the frame's bright
 *   cores, capped at EXPO_CAP, eased down in EXPO_DOWN_S and back in EXPO_BACK_S (time constants); each core is drawn again over the dark, so it reads brighter.
 * Pure maths, host tested (tests/eye_light_test.c). SH4ZAM first. */
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#define LH_HALO_K 0.18f        /* Gouache: WEAK, every source */
#define LH_RING_SCALE 2.2f     /* the ring's half size x the corona's */
#define LH_RING_K 1.1f         /* the ring's level x LH_HALO_K */
#define LH_DISC_SCALE 3.5f     /* the soft disc's half size x the corona's */
#define LH_DISC_K 0.35f        /* the soft disc's level x LH_HALO_K */
#define LH_RING_TEX 32         /* the ring texture's side: 32 x 32 RGB565, 2 KB of VRAM, made at first use */
#define LH_RING_R 0.78f        /* the ring's radius, a share of the half side */
#define LH_RING_W 0.09f        /* its gaussian width, the same unit */
#define LH_HEAD_FLOOR 0.5f     /* her rule: a headlight's halo never under half, turned away too */
#define LH_HEAD_RING_GAIN 0.5f /* Gouache: the ring only when the #177 view gain is past this; turned away = the soft disc */
#define LH_HEAD_WHITE_LO 0.90f /* the lamp's forward . to the eye: white-hot from here ... */
#define LH_HEAD_WHITE_HI 0.98f /* ... full here (dead on) */
#define LH_HEAD_NEAR_WU 4.0f   /* the halo at full to this depth (the pools' VBEAM_NEAR) */
#define LH_HEAD_FAR_WU 60.0f   /* and gone here (the lamps' LENS_FLARE_REACH) */

#define EXPO_CAP 0.25f         /* Gouache: the darkening's top */
#define EXPO_K 0.30f           /* d per unit of drive: the sun at full in view = 0.30 -> the cap */
#define EXPO_DOWN_S 0.67f      /* the time constant toward darker: ~95 % in 2 s (her ask 2026-11-10: 0.3 s was far too fast, an eye takes seconds) */
#define EXPO_BACK_S 1.33f      /* toward normal, the eye waking up after the sun: ~95 % in 4 s (was 1.5 s) */
#define EXPO_REF_PX 48.0f      /* a core of this radius (640 pixels) has an on-screen share of 1 */
#define EXPO_CORES 8           /* cores drawn again over the dark a frame */
#define EXPO_CORE_SUN 1.0f     /* the core brightnesses */
#define EXPO_CORE_BEAM 0.85f   /* the a30 beam's hotspot (its light tag's 0.85) */
#define EXPO_CORE_EYE 0.6f     /* Guilty Spark's eye */
#define EXPO_CORE_LAMP 0.5f    /* a placed lamp's flare, x its brightness */
#define EXPO_CORE_HEAD 0.6f    /* a headlight dead on, x its white */

/* The ring texel at (x, y) of a side x side texture: a grey gaussian band at LH_RING_R of the half side, RGB565. */
static inline uint16_t lh_ring_texel(unsigned x, unsigned y, unsigned side) {
    const float h = 0.5f * (float)side, dx = ((float)x + 0.5f - h) / h, dy = ((float)y + 0.5f - h) / h;
    const float r = shz_vec2_magnitude(shz_vec2_init(dx, dy)), t = (r - LH_RING_R) * (1.0f / LH_RING_W);
    const float g = r >= 1.0f ? 0.0f : shz_expf(-t * t);
    const unsigned v5 = (unsigned)(g * 31.0f + 0.5f), v6 = (unsigned)(g * 63.0f + 0.5f);
    return (uint16_t)(v5 << 11 | v6 << 5 | v5);
}

/* A headlight's halo level from the #177 view gain (0..1): never under LH_HEAD_FLOOR. */
static inline float lh_head_level(float gain) { return shz_fmaxf(shz_clampf(gain, 0.0f, 1.0f), LH_HEAD_FLOOR); }
/* The white-hot share of the core from the lamp's forward . to the eye. */
static inline float lh_head_white(float dot) { return shz_clampf((dot - LH_HEAD_WHITE_LO) * (1.0f / (LH_HEAD_WHITE_HI - LH_HEAD_WHITE_LO)), 0.0f, 1.0f); }
/* The halo's distance fade at depth (full to LH_HEAD_NEAR_WU, 0 at LH_HEAD_FAR_WU). */
static inline float lh_head_depth(float depth) { return shz_clampf((LH_HEAD_FAR_WU - depth) * (1.0f / (LH_HEAD_FAR_WU - LH_HEAD_NEAR_WU)), 0.0f, 1.0f); }

/* One core's drive: brightness x visibility x on-screen share (radius r_px over ref_px, at most 1). */
static inline float expo_drive(float core, float vis, float r_px, float ref_px) {
    return shz_clampf(core, 0.0f, 1.0f) * shz_clampf(vis, 0.0f, 1.0f) * shz_clampf(r_px * shz_invf(ref_px), 0.0f, 1.0f);
}
static inline float expo_target(float drive) { return shz_clampf(EXPO_K * drive, 0.0f, EXPO_CAP); }
/* d eased toward target over dt seconds. */
static inline float expo_ease(float d, float target, float dt) {
    if (!(dt > 0.0f)) return d;
    /* k = dt / (tau + dt), the first-order step (1 - e^-x to O(x^2) at a frame's x of 0.01 .. 0.04). Not 1 - shz_expf(-x): its fast exp reads 0.960 at x = 0.015 where
     * e^-x is 0.985 (host run 2026-11-10), so a frame's step came out about 2.6x too large and the ease ran that much faster than its time constants. */
    const float tau = target > d ? EXPO_DOWN_S : EXPO_BACK_S;
    const float k = dt * shz_invf(tau + dt);
    return shz_clampf(shz_lerpf(d, target, k), 0.0f, EXPO_CAP);
}
/* The darkening layer's grey (the frame x it) and each core's white again over it (d / (1 - d): the core x 1 / (1 - d)). */
static inline uint32_t expo_argb(float d) {
    const unsigned g = (unsigned)((1.0f - shz_clampf(d, 0.0f, EXPO_CAP)) * 255.0f + 0.5f);
    return 0xff000000u | g << 16 | g << 8 | g;
}
static inline float expo_core_boost(float d) { const float c = shz_clampf(d, 0.0f, EXPO_CAP); return c * shz_invf(1.0f - c); }

#endif
