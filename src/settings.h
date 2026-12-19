/* Persistent settings: packed into a small blob and kept in a VMU file ("HALOCFG") so they survive a power cycle. */
#ifndef HALO_SETTINGS_H
#define HALO_SETTINGS_H

#include <stddef.h>
#include <stdint.h>
#include "menu.h"

#define SETTINGS_SIZE 371   /* 128 B VMU header + 371 = 499 of 512: one block. byte 363 bit 0x40
                             * (SETTINGS_FX_HACC): BLOOM and GRAIN bits are stored. byte 370:
                             * TEXTURE FILTER (SETTINGS_SIZE_TEXFILTER). bytes 366-369: FISHING ROD
                             * (EXP) (SETTINGS_SIZE_ROD). byte 365: SUBTITLES (SETTINGS_SIZE_SUBS).
                             * byte 364: the LANGUAGE (SETTINGS_SIZE_LANG). byte 363: the SH4DER
                             * subset's On / Off rows (SETTINGS_SIZE_FX). bytes 361-362: VIDEO
                             * BRIGHTNESS / CONTRAST (SETTINGS_SIZE_GRADE). bytes 345..360: #276 the
                             * FLASHLIGHT action's two bindings per scheme, 16 bit ids (optional, no
                             * version step; a shorter save takes the scheme's reload button,
                             * KEYBOARD + MOUSE Q). Before: byte 344: #173 WEAPON SHAKE, bit 0 set =
                             * OFF (no version step; a shorter save reads ON). byte 343: FILTER
                             * (#155, the picture's screen look: menu.h VIDEO_CRT_*; optional, no
                             * version step; a shorter save, or a byte past the last value: OFF).
                             * bytes 335..342: UI-09 MULTIPLAYER CUSTOMISE NAME (menu_t mp_name, 8
                             * characters, a 0 ends it; optional, no version step; a shorter save:
                             * empty = SPARTAN). 463 -> 471 of 512 B. byte 334: UI-09 MULTIPLAYER
                             * CUSTOMISE ARMOUR (menu_t mp_armour: 0 not set, 1 + the
                             * profile_color_table row; optional, no version step; a shorter save:
                             * not set; both ELFs keep it). bytes 330-333: RECORDINGS, the scenes
                             * seen, u32 little endian (optional, no version step; a shorter save:
                             * none seen). Bytes 328, 329: the test image's GRASS, SNOW (v42), 0 in
                             * a release. 128 B VMU header + 345 = 473 of 512: one block */
#define SETTINGS_SIZE_RECORDINGS 334
#define SETTINGS_SIZE_OPTIONAL_SHAKE 344   /* #173: the byte index, the save's length must be past it. Bit 6: RETIRED (#276 AUTO FLASHLIGHT, removed: written 0, ignored on read). Bit 7: HEARTBEAT = OFF (F-RUMBLE-HEARTBEAT, inverted) */
#define SETTINGS_SIZE_ROD 366   /* FISHING ROD (EXP): byte 366 bit 0 ON, bit 1 LEVEL ROD pressed, bits 2-3 SECOND STICK (#442: 0 AUTO, 1 ON, 2 OFF; 3 reads AUTO); 367-369 the level X, Y, Z (int8 counts). Optional, no version step; a shorter save: OFF,
                                * the automatic level. 128 B VMU header + 370 = 498 of 512: still one block */
#define SETTINGS_SIZE_TEXFILTER 370   /* TEXTURE FILTER (2026-11-27): bit 7 = written, bits 0-1 VIDEO_TF_* (0 OFF, 1 FAKE AF, 2 BILINEAR; 3 reads FAKE AF). Optional, no version step; a shorter save, or no bit 7: byte 327 bit 3 (the old
                                       * MIP BIAS 1.00) reads BILINEAR, else FAKE AF. 128 B VMU header + 371 = 499 of 512: still one block */
#define SETTINGS_SIZE_SUBS 365   /* F-LANG-TABLE SUBTITLES: 0 follows the language (ON past English), 1 OFF, 2 ON; optional, no version step; a shorter save: 0.
                                 * RESTORE ALL DEFAULTS sets 0 */
#define SETTINGS_SIZE_LANG 364   /* F-LANG-TABLE (2026-11-13): lang.h lang_t, one byte, optional, no version step; a shorter save or a value past LANG_COUNT: English.
                                 * RESTORE DEFAULTS and RESTORE ALL DEFAULTS keep it (a language is who reads, not a setting to reset) */
/* The effect rows' On / Off bits, one byte (optional, no version step). A shorter save, no
 * WRITTEN bit or no HACC bit: BLOOM and FILM GRAIN ON, GODRAYS, DIFFRACTION and NORMAL MAPS
 * OFF. VIGNETTE (bit 2) is written 0 and ignored. A build without the effects writes 0 and
 * ignores it. */
#define SETTINGS_SIZE_FX 363
#define SETTINGS_FX_BLOOM 0x01u
#define SETTINGS_FX_RAYS 0x02u
#define SETTINGS_FX_GRAIN 0x08u
#define SETTINGS_FX_NORMAL 0x10u
#define SETTINGS_FX_DIFFRACTION 0x20u
#define SETTINGS_FX_HACC 0x40u
#define SETTINGS_FX_WRITTEN 0x80u
#define SETTINGS_SIZE_GRADE 361   /* VIDEO BRIGHTNESS / CONTRAST (video_grade.h): bytes 361 and 362 = step + 10 (0 .. 20), optional, no version step; a shorter save, or a byte past 20: the default 50 / 60 (10 / 12); a save holding 10 / 10 keeps 50 / 50, 6 / 14 keeps 30 / 70. 128 B VMU header + 363 = 491 of 512: one block */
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

/* #283 (2026-11-11: "Next build ignore old user settings from previous versions. We will incrementally decide which old version to ignore so bits don't flip
 * for values on desired defaults."): the settings GENERATION. Byte 325 (retired by #276, written 2 before) holds SETTINGS_GEN_MARK | the generation of the build that
 * wrote it; a save from before #283 never has bit 7 there (its byte was a FLASHLIGHT SENSITIVITY index or 2), so it reads generation 0. settings_load applies a blob
 * whose generation is at least SETTINGS_MIN_GENERATION; an older one gives only what is not a setting (settings_apply_saved: the MASTER CHIEF unlock, the
 * RECORDINGS seen, the MULTIPLAYER name and armour) and the rest stays at menu_init's defaults, so the first-start questions (controls, look, TV filter) come again.
 * Lead bumps SETTINGS_GENERATION and SETTINGS_MIN_GENERATION together when she says which saves to drop next. Not in HALOCFG, never touched: HALOPROF / HALOPRF2
 * (achievements, skulls), the level saves, HALOPOST, the FIREFIGHT table, HALONETK / HALONETR. */
#define SETTINGS_GEN_BYTE 325
#define SETTINGS_GEN_MARK 0x80u
#define SETTINGS_GENERATION 4       /* this build writes it (2026-11-30, the shadow row: the fourth; 2026-11-20 with VERSION 44 the third, 2026-11-15 the second, b6 2026-11-11 the first) */
#define SETTINGS_MIN_GENERATION 4   /* the oldest it applies: 4 = 2026-11-30 drop of every save before this build (generation 3 and older: the video options and every other setting are the defaults; the unlocks, RECORDINGS and the MULTIPLAYER name are kept) */
int settings_generation(const uint8_t *data, size_t size);   /* 0 for a save from before #283 (or no byte 325) */
/* settings_unpack for a save of SETTINGS_MIN_GENERATION or later; an older one keeps only its non-settings (above), sets m->dirty so the new generation is written at
 * the next save, and returns 1. -1 for a blob settings_unpack refuses (m untouched). */
int settings_apply_saved(menu_t *m, const uint8_t *data, size_t size);

#ifdef _arch_dreamcast
/* VMU storage. load returns 0 when a valid save was applied; save returns 0 on success, -1 with no VMU / card full. */
int settings_load(menu_t *m);
int settings_save(const menu_t *m);
#endif

#endif
