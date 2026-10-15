/* Free-fly viewer for converted a10 BSP sections (DCBS) with PVR textures from bitmaps.pak. */
#ifndef HALO_LEVEL_H
#define HALO_LEVEL_H

#include "menu.h"

/* Loaded gameplay remains resident while the bound frontend pause menu is open.
 * Standalone viewers without a menu binding retain legacy START exit (return 1).
 * Negative return indicates missing assets; campaign transitions use internal statuses. */
int level_view(const char *name, const controls_t *controls, const video_t *video, int resume);
/* action: 1 new campaign, 2 resume, 3 restart checkpoint, 4 abandon.
 * Returns 1 paused, 0 complete/quit, -1 required asset/runtime failure. */
int level_campaign(int action, unsigned difficulty, const controls_t *controls, const video_t *video, int music_volume);
void level_set_debug_info(int enabled);
/* Shared menu state and resident overlay renderer; callback runs in translucent list. */
void level_set_pause_menu(menu_t *menu, void (*draw)(const menu_t *, int, uint64_t));
void level_menu_rect(float x, float y, float w, float h, uint32_t color);
int level_campaign_active(void);
const char *level_campaign_error(void);

#endif
