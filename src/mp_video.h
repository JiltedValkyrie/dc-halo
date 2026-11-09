/* MULTIPLAYER fixed graphics profile (docs/archive/multiplayer/MP_PORT_PLAN.md section 6 "CPU, fixed graphics profile", Lead call 2026-11-02; tracker F15). Halo: DCE
 * DEPARTURE (OpenCE has no quality settings): every player of a match plays the same picture, so no setting buys an edge. MP ELF only; in memory, never saved.
 *
 * The QUALITY knobs are Balanced (video_apply_preset VIDEO_PRESET_DEFAULT: gameplay characters already draw at the LOW tier there, level.c play_tier, so the
 * other players' and the bots' models are LOW); FRAME RATE 30 (OpenCE's rate). The player's own picture stays: RESOLUTION (output mode), SCREEN SHAPE, HUD margin,
 * flashlight sensitivity, FILTER (#155), AGE, the session-only shader rows and the debug rows. The caller puts the saved set back on the way out (as level_firefight does). */
#ifndef MP_VIDEO_H
#define MP_VIDEO_H

#include "menu.h"

static inline void video_mp_profile(const video_t *saved, video_t *out) {
    const video_t keep = *saved;
    *out = keep;
    video_apply_preset(out, VIDEO_PRESET_DEFAULT);
    out->res_index = keep.res_index;   /* the output mode is the TV's, not a quality knob */
    out->frame_rate = VIDEO_FPS_CAP30;
}

#endif
