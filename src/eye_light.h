#ifndef EYE_LIGHT_H
#define EYE_LIGHT_H
/* #217 LIGHT HALOS (her idea 2026-11-09; Gouache's picks on sheet_halos / sheet_exposure; Lead GO b7, campaign only). Halo: DCE DEPARTURES, campaign look
 * only, compiled out of the MULTIPLAYER image (her MP rule: nothing that changes what a human sees in a match):
 * (#218 EYE ADAPT's darkening and its maths removed 2026-12-02, removal (B): its row had left the menu 2026-11-20, nothing turned it on.)
 * #217: OpenCE gives every lens flare but the sun's (13-14 reflections) one corona (rasterizer_lights.c reflection 0); the port adds a weak halo (LH_HALO_K) to the placed lamps'
 *   flares (level.c draw_lens_flares), Guilty Spark's eye flare (monitor_eyes_draw) and the Warthog's front lamps: a thin ring (LH_RING_SCALE x the corona, the code-made ring
 *   texture below) and a soft disc (LH_DISC_SCALE x, the resident flash sprite). No ghost toward the screen centre (#181 rule). The sun keeps its 14, the nebula its #152 halo, the
 *   a30 beam its #194c flare. The headlights: OpenCE fades the flare out by 6 wu and has no view term (#177 adds one, 0 below a dot of 0.2); the halo never fades with the facing
 *   (LH_HEAD_FLOOR of its level turned away: the soft disc only, no ring) and fades over LH_HEAD_NEAR_WU .. LH_HEAD_FAR_WU, and dead into the lamp the core turns white-hot.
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


#endif
