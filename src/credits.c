/* The credits roll's timeline and layout (src/credits.h); the drawing and the music are in credits_play.c (Dreamcast only). */
#include "credits.h"
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

float credits_speed(void) {
    const float travel = (float)(credits_line_count ? credits_line_count - 1u : 0u) * CREDITS_PITCH + (CREDITS_BOTTOM - (CREDITS_TOP - CREDITS_PITCH));
    return shz_divf(travel, CREDITS_TEXT_OUT - CREDITS_TEXT_IN);
}

float credits_line_y(unsigned index, float t) {
    return CREDITS_BOTTOM + (float)index * CREDITS_PITCH - credits_speed() * (t - CREDITS_TEXT_IN);
}

/* 0 before a, 1 after b, linear between */
static float ramp(float t, float a, float b) { return shz_clampf(shz_divf(t - a, b - a), 0.0f, 1.0f); }

void credits_frame(float t, credits_frame_t *f) {
    f->background = ramp(t, 0.0f, 1.5f) * (1.0f - ramp(t, CREDITS_TEXT_OUT - 2.0f, CREDITS_TEXT_OUT + 2.0f));   /* the art fades in, and out as the text ends */
    f->stars = ramp(t, CREDITS_STARS_IN, CREDITS_STARS_IN + 1.0f) * (1.0f - ramp(t, CREDITS_FLASH_IN - 1.0f, CREDITS_FLASH_IN));
    f->flash = ramp(t, CREDITS_FLASH_IN, CREDITS_FLASH_IN + 1.0f) * (1.0f - ramp(t, CREDITS_LOGO_IN - 0.5f, CREDITS_LOGO_IN + 0.5f));
    f->logo = ramp(t, CREDITS_LOGO_IN - 0.5f, CREDITS_LOGO_IN + 0.5f) * (1.0f - ramp(t, CREDITS_FADE_IN, CREDITS_END));
    f->done = t >= CREDITS_END;
}
