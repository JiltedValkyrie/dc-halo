/* VIDEO BRIGHTNESS and CONTRAST (player request 2026-11-12; Halo: DCE DEPARTURE, an addition: OpenCE has only the D3D device's gamma index, main/d3d_private.h m_GammaCurrentIndex, no picture options).
 * Pure (host-testable) steps: each setting is stored as a step from neutral, -10 .. 10 (0 = neutral, so a zeroed video_t is the plain picture), shown as 0 .. 100 with 50 = normal.
 * BRIGHTNESS is the grade's exposure (a gain, 0.60 .. 1.40: one layer either way, MULTIPLY below 1, BOOST above) and CONTRAST its contrast about middle grey (0.70 .. 1.30: below 1 a
 * MULTIPLY and an ADD, above 1 a BOOST and the subtract of SH4DER-CORE's sh4der_look_solve). Neutral solves to no layer at all, so the plain picture is byte-identical (level.c video_grade_draw).
 * Her defaults (2026-11-13, second ruling; were 30 / 70): 50 / 60, steps 0 / +2; they solve to 4 full-screen layers (INVERT, ADD, INVERT, BOOST: the contrast's subtract, then its gain),
 * none folds, 4 drawn every frame. Neutral (50 / 50) stays a choice and still draws nothing. */
#ifndef DCE_VIDEO_GRADE_H
#define DCE_VIDEO_GRADE_H

#define VIDEO_GRADE_RANGE 10   /* steps each way from neutral */
#define VIDEO_GRADE_BRIGHTNESS_DEFAULT 0   /* shown 50: her default, 2026-11-13 (30 the same day before) */
#define VIDEO_GRADE_CONTRAST_DEFAULT 2     /* shown 60 (70 before) */

static inline int video_grade_clamp(int step) { return step < -VIDEO_GRADE_RANGE ? -VIDEO_GRADE_RANGE : step > VIDEO_GRADE_RANGE ? VIDEO_GRADE_RANGE : step; }
static inline float video_grade_exposure(int step) { return 1.0f + 0.04f * (float)video_grade_clamp(step); }
static inline float video_grade_contrast(int step) { return 1.0f + 0.03f * (float)video_grade_clamp(step); }
static inline int video_grade_shown(int step) { return (video_grade_clamp(step) + VIDEO_GRADE_RANGE) * 5; }   /* 0 .. 100, 50 = normal */

#ifdef SH4DER_LOOK_H
/* A MULTIPLY right after the white INVERT of sh4der_look_solve's subtract folds into that INVERT's colour: c x (1 - x) is the INVERT's own blend (src INVDESTCOLOR,
 * dst ZERO), and white x (1 - x) is exact in 8 bits, so the frame is byte-identical with one quad less (every brightness under 50 with contrast over 50: 30 / 70
 * draws 3, not 4; the 50 / 60 default ends in a BOOST and draws its 4). Two layers cannot give 30 / 70 (clamp(0.9408 x - 0.06)): a negative offset needs two INVERTs and an ADD between them. Returns the new count. */
static inline int video_grade_fold(sh4der_look_layer_t *l, int n) {
    if (n < 2 || l[n - 1].kind != SH4DER_LOOK_MULTIPLY || l[n - 2].kind != SH4DER_LOOK_INVERT) return n;
    for (int c = 0; c < 3; c++) l[n - 2].rgb[c] = l[n - 1].rgb[c];
    return n - 1;
}
#endif

#endif
