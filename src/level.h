/* Free-fly viewer for converted a10 BSP sections (DCBS) with PVR textures from bitmaps.pak. */
#ifndef HALO_LEVEL_H
#define HALO_LEVEL_H

#include "menu.h"

/* Loads /cd/a10/bsp/<name>.dcb and runs a fly-through until START is pressed. Returns 1 when paused with START (call again with resume = 1 to continue from the same spot),
 * 0 on any other exit, -1 if the assets are missing. */
int level_view(const char *name, const controls_t *controls, const video_t *video, int resume);
/* action: 1 new campaign, 2 resume, 3 restart checkpoint, 4 abandon.
 * Returns 1 paused, 0 complete/quit, -1 required asset/runtime failure. */
int level_campaign(int action, unsigned difficulty, const controls_t *controls, const video_t *video, int music_volume);
int level_campaign_active(void);
const char *level_campaign_error(void);

#endif
