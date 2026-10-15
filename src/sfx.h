/* Sound effects for the a10 level: selected clips loaded at area boundaries into AICA RAM.
 * Index and paks come from tools/assets/sfx_areas.py (/cd/a10/sfx/). Sounds are named by their tag index. */
#ifndef HALO_SFX_H
#define HALO_SFX_H

#include <stdint.h>

#define SFX_BUDGET_BYTES (1800 * 1024)   /* AICA RAM left after the driver and the music stream */

int sfx_init(void);                          /* 0 on success */
int sfx_enter_area(const char *bsp_name);    /* selects area, no bulk preload; returns 0, -1 on error */
int sfx_preload(uint32_t tag_index);          /* load and pin one needed sound's playable permutations before gameplay */
int sfx_play(uint32_t tag_index, int volume, int pan);    /* resident permutation only; never reads CD. Returns the AICA channel, -1 none */
void sfx_stop(int chan);                                  /* stops a channel sfx_play returned; chan < 0 ignored. Callers stop only clips still running: the channel is reused */
int sfx_play_entry(uint32_t entry, int volume, int pan);  /* resident entry only (debug) */
uint32_t sfx_duration_ms(uint32_t tag_index);             /* length of the tag's first permutation, 0 if unknown */
uint32_t sfx_entry_count(void);
uint32_t sfx_resident_bytes(void);
void sfx_shutdown(void);                     /* stops every channel, then unloads the clips */

#endif
