#ifndef LOADING_H
#define LOADING_H
#include <stdint.h>
#include <stdio.h>
/* Call between scenes, with PVR initialized, before blocking asset I/O. The screen is redrawn at most every 500 ms (loading.c LOADING_DRAW_MS; the stream tick runs on every call). */
void loading_show(const char *stage, const char *asset);
/* The same, drawn at once: a message nothing follows (a prompt waiting for the player, a note read during a sleep). */
void loading_show_now(const char *stage, const char *asset);
/* The last loading_show stage and asset (a failure report names the step it stopped in). */
const char *loading_last_stage(void);
const char *loading_last_asset(void);
/* G7: the screen's one line (draw only). loading_title_level: the level being played, its CE title (map_current, follows a map change: the campaign, the cutscene
 * replays); loading_title: this text (a FIREFIGHT arena, an OUTPOST contract's place; the pointer must stay valid), NULL: LOADING (boot, ONI DATABASE, credits). */
void loading_title_level(void);
void loading_title(const char *text);
/* A note at note size under the bar until cleared (NULL): on a plain load alone (the Alpha map warning, a save from another build dropped), on a message
 * (loading_show_now) under its lines (the INSERT DISC prompt's B: BACK TO MENU). Needs the 128 row sheet. */
void loading_set_banner(const char *text);
/* A BSP swap inside a scene (OpenCE player_effects.c:432/448: the fade's colour stays through switch_bsp): on, the screen is this colour alone, no text or bar. */
void loading_set_hold_fill(int on, uint32_t argb);
/* Keep streaming audio fed while a shot boundary loads assets. In the MP ELF,
 * networking is serviced alongside it; changing/clearing audio does not remove
 * the network pump. Callbacks must not reenter loading or the session driver. */
void loading_set_tick(void (*tick)(void));
/* Called by loading_show when the STAGE text changes (not for every asset of one stage): the level prints the free RAM of that moment (LOADRAM rows). NULL clears. */
void loading_set_stage_hook(void (*hook)(const char *stage, const char *asset));
/* F121: hold the 32 row text sheet's VRAM (32 KB) across the level's texture fill and release it before the fit pass; forget it (no free) when the PVR is shut down. */
void loading_hold_text_sheet(void);
void loading_release_text_sheet(void);
void loading_forget_text_sheet(void);
#if SERIAL_VERBOSE
void loading_set_crumb(int on);   /* #436: PARITYTEST / dev images: a BSP swap's hold screen shows every stage and asset line (loading_show_now) instead of the plain fade colour; loading_set_hold_fill(0, 0) ends it */
uintptr_t loading_held_sheet(uint32_t *bytes);   /* #263 VRAM CHECK: the held text sheet's VRAM, 0 none */
#endif
/* Microseconds spent drawing loading screens since boot (LOADTIME rows separate it from disc time). */
uint64_t loading_screen_us(void);
/* Its split since boot (LOADTIME screen row): stream tick, vsync waits, the rest of the drawn screens, screens drawn and skipped. */
typedef struct { uint64_t tick_us, wait_us, draw_us; unsigned drawn, skipped; } loading_split_t;
void loading_screen_split(loading_split_t *s);
/* Reads one asset/range, reporting actual bytes. Never call inside a scene. */
int loading_read(FILE *file, long offset, void *data, size_t bytes);
#endif
