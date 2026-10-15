#ifndef DCE_HUD_H
#define DCE_HUD_H
#include <stdint.h>
int hud_init(void);
void hud_shutdown(void);
void hud_set_aspect(float squeeze);
/* Call inside the translucent PVR list. ASCII, wraps at max_columns. */
void hud_text(float x, float y, const char *text, float scale, unsigned max_columns, uint32_t color);
void hud_small_text(float x, float y, const char *text, uint32_t color);
/* Advance of a line of hud_text at `scale`, and the height of a line, in 640x480 pixels (before the widescreen squeeze). */
float hud_text_width(const char *text, float scale);
float hud_text_height(float scale);
#endif
