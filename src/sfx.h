/* Sound effects for the a10 level: per-area preload plus an LRU cache in the 2 MB AICA RAM.
 * Index and paks come from tools/assets/sfx_areas.py (/cd/a10/sfx/). Sounds are named by their tag index. */
#ifndef HALO_SFX_H
#define HALO_SFX_H

#include <stdint.h>

#define SFX_BUDGET_BYTES (1800 * 1024)   /* AICA RAM left after the driver and the music stream */

int sfx_init(void);                          /* 0 on success */
int sfx_enter_area(const char *bsp_name);    /* pins and loads the area's preload list; returns samples loaded, -1 on error */
int sfx_play(uint32_t tag_index, int volume, int pan);    /* random permutation; loads from the CD on first use; -1 if not playable */
int sfx_play_entry(uint32_t entry, int volume, int pan);  /* by global entry id (debug) */
uint32_t sfx_entry_count(void);
uint32_t sfx_resident_bytes(void);
void sfx_shutdown(void);

#endif
