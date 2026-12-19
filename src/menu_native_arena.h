/* MP-only phase loan of the difficulty-icon pixels. The menu never displays
 * difficulty badges while a native connection owns this storage. Close/join
 * all worker and socket users before release; release restores exact icons.
 * OpenCE has no such loan: this is a Dreamcast RAM lifetime adaptation. */
#ifndef DCE_MENU_NATIVE_ARENA_H
#define DCE_MENU_NATIVE_ARENA_H
#include <stddef.h>
#include <stdint.h>
#include "menu_icons.h"
#define MENU_NATIVE_ARENA_BYTES (MENU_ICONS_BYTES - MENU_ICONS_HEAD)
/* The loan that holds either the icon pixels or the native lobby. A 32-row lobby
 * (9,536 B on the SH-4) is larger than the pixels, so the loan grows by 640 B. */
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
#define MENU_NATIVE_LOAN_BYTES 9600u
#else
#define MENU_NATIVE_LOAN_BYTES MENU_NATIVE_ARENA_BYTES
#endif
/* Fresh nonzero generation for every loan, never reused on wrap. */
void *menu_native_arena_acquire(size_t bytes, uint32_t *generation);
void menu_native_arena_release(void *arena);
#endif
