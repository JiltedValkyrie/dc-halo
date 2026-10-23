/* The depth the sky is submitted at (level.c space_emit / space_quad): 1/w values the real PVR keeps, behind the world.
 *
 * The sky is drawn at the camera with z = inv * depth, inv = 1 / (view z of the vertex), so the TA/ISP still interpolates the texture
 * perspective correct while every sky pixel stays behind every world pixel. The depths the callers pass ("legacy": 1e-12 per sky part,
 * 2e-12 / 3e-12 the space star and galaxy layers, 1e-10 the sun glow, 1e-9 the planets) put the 1/w at 1e-12 .. 1e-9.
 *
 * Real hardware (user's tester, 2026-10-23): the sky never shows. KOS pvr_misc.c pvr_begin_queued_render writes pvr_state.zclip (default 0.0001,
 * pvr_buffers.c) to PVR_BGPLANE_Z, the depth of the background plane, and the background polygon's own vertices are FLT_EPSILON (1.2e-7). The
 * background plane is in the ISP depth buffer before the first polygon, so a pixel with 1/w below it fails the depth compare (GREATER). The
 * sky's 1e-12 .. 1e-9 is below both: the PVR draws only the background colour (pvr_set_bg_color: the sky's fog colour, black in a10). An emulator
 * that clears its depth buffer to 0 and does not honour the background depth shows the sky anyway (Demul does).
 *
 * The fix keeps the order (a larger multiple is in front, same inv) and moves the whole band up between the two: SKY_ZCLIP below, the world's
 * smallest 1/w (1 / frame_far_z, 8192 wu in the a10 exterior cinematic = 1.2e-4) above. inv of a clipped sky vertex stays under about 2.5
 * (the sky is a unit sphere seen through the frustum). Pure functions here so tests/sky_depth_test.c checks the numbers on the host. */
#ifndef SKY_DEPTH_H
#define SKY_DEPTH_H

#define SKY_ZCLIP_SAFE 1e-9f       /* pvr_set_zclip: the background plane's depth, far below the sky band */
#define SKY_ZCLIP_LEGACY 0.0001f   /* KOS default (pvr_buffers.c) */
#define SKY_Z_UNIT 2e-7f           /* one legacy 1e-12 step: above FLT_EPSILON (the background polygon's vertex z) */
#define SKY_Z_SUN (100.0f * SKY_Z_UNIT)       /* the sun glow: in front of the sky parts (48 at most) */
#define SKY_Z_PLANET (200.0f * SKY_Z_UNIT)    /* the planet cards: in front of the glow */
#define SKY_INV_MAX 2.5f           /* the largest 1 / view z of a sky vertex inside the frustum */

/* depth: what the caller passes (k x 1e-12; k = 1 .. 48 sky parts, 100 the sun glow, 1000 the planets). legacy: 1 = the old values. */
static inline float sky_depth(float depth, int legacy) {
    if (legacy) return depth;
    const float k = depth * 1e12f;
    if (k >= 999.0f) return SKY_Z_PLANET;
    if (k >= 99.0f) return SKY_Z_SUN;
    return k * SKY_Z_UNIT;
}

static inline float sky_zclip(int legacy) { return legacy ? SKY_ZCLIP_LEGACY : SKY_ZCLIP_SAFE; }

#endif
