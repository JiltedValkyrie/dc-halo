#ifndef LOADING_H
#define LOADING_H
#include <stdint.h>
#include <stdio.h>
/* Call between scenes, with PVR initialized, before blocking asset I/O. */
void loading_show(const char *stage, const char *asset);
/* The last loading_show stage and asset (a failure report names the step it stopped in). */
const char *loading_last_stage(void);
const char *loading_last_asset(void);
/* A line under the status on every loading screen until cleared (NULL): the Alpha map warning (docs/archive/campaign/MAPS.md). */
void loading_set_banner(const char *text);
/* Keep streaming audio fed while a shot boundary loads assets. */
void loading_set_tick(void (*tick)(void));
/* Called by loading_show when the STAGE text changes (not for every asset of one stage): the level prints the free RAM of that moment (LOADRAM rows). NULL clears. */
void loading_set_stage_hook(void (*hook)(const char *stage, const char *asset));
/* F121: hold the 32 row text sheet's VRAM (32 KB) across the level's texture fill and release it before the fit pass; forget it (no free) when the PVR is shut down. */
void loading_hold_text_sheet(void);
void loading_release_text_sheet(void);
void loading_forget_text_sheet(void);
/* Microseconds spent drawing loading screens since boot (LOADTIME rows separate it from disc time). */
uint64_t loading_screen_us(void);
/* Reads one asset/range, reporting actual bytes. Never call inside a scene. */
int loading_read(FILE *file, long offset, void *data, size_t bytes);
#endif
