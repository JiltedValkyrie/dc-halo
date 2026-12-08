#ifndef DCE_MENU_SINK_HUD_H
#define DCE_MENU_SINK_HUD_H
#include <stdint.h>
#include "menu_widgets.h"

/* The menu sink for pictures made of HUD quads (the in-game pause menu over the world, the credits roll): text is hud_text / hud_small_text (the HUD atlas holds
 * LARGE and SMALL at their own size; a width in percent is hud_text's scale, k = scale * 1.5, and SMALL does not scale: the pages ask for it at 100 % only), rects
 * go through the caller's function (level_menu_rect over the world, a flat PVR quad in the roll). Dreamcast only: hud.c. */
typedef void (*menu_hud_rect_fn)(float x, float y, float w, float h, uint32_t argb);
typedef void (*menu_hud_grad_fn)(float x, float y, float w, float h, uint32_t argb_left, uint32_t argb_right);
typedef struct { menu_hud_rect_fn rect; menu_hud_grad_fn grad; } menu_hud_t;

void menu_hud_sink(mw_sink_t *sink, menu_hud_t *state, menu_hud_rect_fn rect);   /* no gradient: sink->grad NULL (the page draws no wash) */
/* the same sink with a gradient quad (level_menu_grad over the world); a NULL grad is menu_hud_sink */
void menu_hud_sink_grad(mw_sink_t *sink, menu_hud_t *state, menu_hud_rect_fn rect, menu_hud_grad_fn grad);
/* The same text at a fractional baseline (sub-pixel scrolling). */
void menu_hud_text_f(mw_font_t font, int x, float baseline, const char *s, uint32_t argb, int pct);
/* F-DOSSIER-SAIRA: dossier_fonts.pak and its two 4 bit atlases, only while a pause page is open (RAM and VRAM back to the byte on close). Refused (no pak, no heap, VRAM under the reserve): -1, the HUD fonts, one serial line. The caller waits for the PVR before close. */
int menu_hud_dossier_open(int paused, const char *pak_path);   /* pak_path: lang_pause_pak() or lang_dossier_pak() */   /* paused 1 (#201): the gate is the atlases + 64 KB (a paused game uploads nothing, the close gives it back); 0 (a match, the game runs): the reserve + the atlases */
void menu_hud_dossier_close(void);
#if SERIAL_VERBOSE
uintptr_t menu_hud_dossier_atlas(int i, uint32_t *bytes);   /* #263 VRAM CHECK: pause atlas i (0..2), 0 none */
#endif
/* Writes the atlases' 16 entries in the palette format in force (nothing when not loaded). Whoever changes PVR_PALETTE_CFG while they are loaded calls it: 4444 entries read as
 * ARGB8888 have alpha 0 (#84: a match holds the pak, the sun ramp switched to 8888 at the first sun on screen and every Saira line went blank to the match's end). */
void menu_hud_dossier_palette(void);

#endif
