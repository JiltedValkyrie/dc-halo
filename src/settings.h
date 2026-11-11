/* Persistent settings: packed into a small blob and kept in a VMU file ("HALOCFG") so they survive a power cycle. */
#ifndef HALO_SETTINGS_H
#define HALO_SETTINGS_H

#include <stddef.h>
#include <stdint.h>
#include "menu.h"

#define SETTINGS_SIZE 361   /* bytes 345..360: #276 the FLASHLIGHT action's two bindings per scheme, 16 bit ids (optional, no version step; a shorter save takes the scheme's reload button, KEYBOARD + MOUSE Q). 128 B VMU header + 361 = 489 of 512: one block. Before: byte 344: #173 WEAPON SHAKE, bit 0 set = OFF (no version step; a shorter save reads ON). byte 343: FILTER (#155, the picture's screen look: menu.h VIDEO_CRT_*; optional, no version step; a shorter save, or a byte past the last value: OFF). bytes 335..342: UI-09 MULTIPLAYER CUSTOMISE NAME (menu_t mp_name, 8 characters, a 0 ends it; optional, no version step; a shorter save: empty = SPARTAN). 463 -> 471 of 512 B. byte 334: UI-09 MULTIPLAYER CUSTOMISE ARMOUR (menu_t mp_armour: 0 not set, 1 + the profile_color_table row; optional, no version step; a shorter save: not set; both ELFs keep it). bytes 330-333: RECORDINGS, the scenes seen, u32 little endian (optional, no version step; a shorter save: none seen). Bytes 328, 329: the test image's GRASS, SNOW (v42), 0 in a release. 128 B VMU header + 345 = 473 of 512: one block */
#define SETTINGS_SIZE_RECORDINGS 334
#define SETTINGS_SIZE_OPTIONAL_SHAKE 344   /* #173: the byte index, the save's length must be past it. Bit 6 (#276): AUTO FLASHLIGHT on (a shorter save, or the bit clear: OFF, the light is switched by hand) */
#define SETTINGS_SIZE_FLASH_KEYS 345   /* #276: the FLASHLIGHT bindings start here, 4 schemes x 2 slots x 2 B */
#define SETTINGS_SIZE_TEST 330   /* a test image's save before RECORDINGS: GRASS and SNOW are in it */
/* byte 327: theme, asked bit (v42); byte 326: WATER RIPPLES (v41; a shorter save: OFF); */
#define SETTINGS_SIZE_V42 328
#define SETTINGS_SIZE_V40 326   /* byte 325: FLASHLIGHT SENSITIVITY index (optional, 2026-10-29, no version step; a shorter save: the default 125 %); byte 324: campaign FOV degrees (optional, 2026-10-28); bytes 322-323 (2026-10-27, no version step, as byte 321): the dev images' DEBUG / COMPARE / TOOLS rows; a shorter save reads them OFF. versions 2 to 37: 320 bytes (3 adds the video options at byte 304); version 38 adds byte 320 (AGE), then byte 321 (the unlocks, 2026-10-23,
                             * no version step: a 321 byte v38 save reads no unlocks, an older build reads a 322 byte save and ignores the byte); version 1 saves were the first 16 bytes */
#define SETTINGS_SIZE_V39 322   /* the save before the DEBUG bytes */
#define SETTINGS_SIZE_V38 321   /* the unlocks and flags in bits 0-4 and RUMBLE STRENGTH + 1 in bits 5-7 (2026-10-25, no version step) */
#define SETTINGS_SIZE_V35 320

/* Pure (host-testable) serialisation. unpack returns 0 and fills the persistent fields of *m, or -1 and leaves *m alone
 * when the blob is the wrong size, magic or version. Values are clamped with menu_sanitize(). */
void settings_pack(const menu_t *m, uint8_t out[SETTINGS_SIZE]);
int settings_unpack(menu_t *m, const uint8_t *data, size_t size);

#ifdef _arch_dreamcast
/* VMU storage. load returns 0 when a valid save was applied; save returns 0 on success, -1 with no VMU / card full. */
int settings_load(menu_t *m);
int settings_save(const menu_t *m);
#endif

#endif
