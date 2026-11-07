/* Controller VMU LCDs while a level plays: each shows one of the SETTINGS / VMU SCREENS screens (menu.h VMU_SCREEN_*). */
#ifndef VMU_H
#define VMU_H

#include <stdint.h>
#include "menu.h"
#include "vmu_loadout.h"   /* F-VMU-LOADOUT: vmu_loadout_t, the screen's picture */

/* Optional MP-only synchronous renderer; no retained match pointers. */
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
void vmu_match_leaderboard(uint8_t *bitmap, uint32_t now_ms) __attribute__((weak));
#endif

#define VMU_ANIM_MS 100   /* level.c ticks vmu_screens_animate this often; a drawn world frame is needed too, so the real gap is longer (vmu_cortana.h CORTANA_TICK_WORST_MS) */

typedef struct {
    float fps;
    uint32_t tris, verts, peak_tris;   /* submitted world, model and particle geometry this frame; the level's peak triangles */
    float frame_ms;                    /* frame time (frame_profile window mean) */
    unsigned worst_ms, cpu, gpu;       /* worst frame, CPU and GPU busy % (the SIMPLE overlay's numbers) */
    unsigned ram, vram;                /* used %, sys_usage */
    float x, y, z, yaw;                /* camera, world units and radians */
} vmu_stats_t;

/* Draws the screen vmu_screen_effective gives VMU 1 and 2 (screens NULL: vmu_screens_defaults) on the first two LCDs in Maple enumeration order, nothing (dark)
 * on any LCD past VMU_SLOTS; no VMU = no-op. stats NULL = zeros. Static pictures (dark, an unchanged LOADOUT) are written only when that LCD was not already
 * showing them, the live screens on every call: call sparingly, maple traffic is slow. */
void vmu_screens_show(const int *screens, const vmu_stats_t *stats);
int vmu_screens_loadout(const int *screens);   /* a VMU shows LOADOUT */
void vmu_loadout_tick(const int *screens, const vmu_loadout_t *loadout);   /* every VMU_LOADOUT_MS: writes the LOADOUT LCDs whose picture changed */
void vmu_logo_all(void);   /* the Halo logo on every LCD (title, loading, INSERT DISC); written only where it is not up already */
/* CORTANA animates faster than the stats refresh: vmu_screens_animated says whether any VMU shows her, vmu_screens_animate (call every VMU_ANIM_MS) writes
 * only the LCDs showing her whose picture changed, and only after vmu_screens_show has drawn once. */
int vmu_screens_animated(const int *screens);
void vmu_screens_animate(const int *screens);
void vmu_screens_clear(void);   /* blank every LCD (level exit) */
/* DREAMCAST MAGIC: centred text lines (the 3x5 font's letters) on the first VMU, the Halo screen on every other, then the screens they replaced put back. */
void vmu_gallery_show(const char *const *lines, int count);
void vmu_text_restore(void);
/* DREAMCAST MAGIC's bio scroller (vmu_bio.h): the text VMU (VMU 1) shows a word wrapped, vertically scrolling text ending with PUSH <button> TO TOGGLE HUD. set starts
 * it from the top; tick (every frame of the viewer, never during a load) writes the LCD when a new line comes into view; stop ends it (vmu_text_restore then gives the screen back). */
void vmu_bio_set_button(const char *button);   /* the hint's button (controls_hint_text of SWITCH WEAPON on the viewer's map), before vmu_bio_set; NULL / empty: Y */
void vmu_bio_set(const char *text, uint64_t now_ms);
void vmu_bio_tick(uint64_t now_ms);
void vmu_bio_stop(void);
/* The front VMUs' own buttons (KOS vmu_set_buttons_enabled): begin turns the poll on, end puts the driver's setting back; pressed returns the
 * VMU_* bits (dc/maple/vmu.h) that went down since the last call. A VMU docked in a standard pad has its buttons under the shell. */
void vmu_buttons_begin(void);
void vmu_buttons_end(void);
unsigned vmu_buttons_pressed(void);

#endif
