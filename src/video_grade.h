/* VIDEO BRIGHTNESS and CONTRAST (player request 2026-11-12; Halo: DCE DEPARTURE, an addition: OpenCE has only the D3D device's gamma index, main/d3d_private.h m_GammaCurrentIndex, no picture options).
 * Pure (host-testable) steps: each setting is stored as a step from neutral, -10 .. 10 (0 = neutral, so a zeroed video_t is the plain picture), shown as 0 .. 100 with 50 = normal.
 * BRIGHTNESS is the grade's exposure (a gain, 0.60 .. 1.40: one layer either way, MULTIPLY below 1, BOOST above) and CONTRAST its contrast about middle grey (0.70 .. 1.30: below 1 a
 * MULTIPLY and an ADD, above 1 a BOOST and the subtract of SH4DER-CORE's sh4der_look_solve). Neutral solves to no layer at all, so the plain picture is byte-identical (level.c video_grade_draw). */
#ifndef DCE_VIDEO_GRADE_H
#define DCE_VIDEO_GRADE_H

#define VIDEO_GRADE_RANGE 10   /* steps each way from neutral */

static inline int video_grade_clamp(int step) { return step < -VIDEO_GRADE_RANGE ? -VIDEO_GRADE_RANGE : step > VIDEO_GRADE_RANGE ? VIDEO_GRADE_RANGE : step; }
static inline float video_grade_exposure(int step) { return 1.0f + 0.04f * (float)video_grade_clamp(step); }
static inline float video_grade_contrast(int step) { return 1.0f + 0.03f * (float)video_grade_clamp(step); }
static inline int video_grade_shown(int step) { return (video_grade_clamp(step) + VIDEO_GRADE_RANGE) * 5; }   /* 0 .. 100, 50 = normal */

#endif
