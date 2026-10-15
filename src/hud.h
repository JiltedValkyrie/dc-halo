#ifndef DCE_HUD_H
#define DCE_HUD_H
#include <stdint.h>
int hud_init(void);
void hud_shutdown(void);
void hud_set_aspect(float squeeze);
/* Call inside the translucent PVR list. ASCII, wraps at max_columns. */
void hud_text(float x, float y, const char *text, float scale, unsigned max_columns, uint32_t color);
void hud_small_text(float x, float y, const char *text, uint32_t color);
#endif
