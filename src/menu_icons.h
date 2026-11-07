#ifndef DCE_MENU_ICONS_H
#define DCE_MENU_ICONS_H
#include <stddef.h>
#include <stdint.h>

/* The difficulty icons of Halo CE's difficulty select (ui\shell\main_menu\difficulty_select\difficulty_options: EASY the empty shield, NORMAL one blade, HEROIC two
 * blades, LEGENDARY the skull), converted from the user's disc by tools/extract-menu-graphics.py to /cd/difficulty.argb:
 *   'DIF1' | u16 w | u16 h | u16 count | u16 0, then count x w x h ARGB4444 (little endian, as the SH4).
 * The title menu's CPU frame blits them (menu_sink_frame.c menu_frame_icon): main RAM only, no VRAM. A Halo: DCE use of a CE graphic: OpenCE draws them on its own
 * difficulty select, here they badge the OUTPOST contract card (the contract's fixed rating) and the FIREFIGHT card (the player's DIFFICULTY). Pure, host tested. */
#define MENU_ICON_W 32
#define MENU_ICON_H 35
enum { MENU_ICON_EASY, MENU_ICON_NORMAL, MENU_ICON_HEROIC, MENU_ICON_LEGENDARY, MENU_ICONS };
#define MENU_ICONS_HEAD 12u
#define MENU_ICONS_BYTES (MENU_ICONS_HEAD + (size_t)MENU_ICONS * MENU_ICON_W * MENU_ICON_H * 2u)

typedef struct { const uint16_t *pixels; } menu_icons_t;   /* MENU_ICONS x MENU_ICON_W x MENU_ICON_H, or NULL: none loaded */

#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
/* Same header checks as the whole-file parser. A phase-owned menu arena may
 * discard these twelve bytes after loading the unchanged pixel payload. */
static inline int menu_icons_header(const uint8_t *blob, size_t size) {
    if (!blob || size != MENU_ICONS_BYTES || blob[0] != 'D' || blob[1] != 'I' || blob[2] != 'F' || blob[3] != '1') return -1;
    const unsigned w = blob[4] | blob[5] << 8, h = blob[6] | blob[7] << 8, n = blob[8] | blob[9] << 8;
    return w == MENU_ICON_W && h == MENU_ICON_H && n == MENU_ICONS ? 0 : -1;
}
#endif

/* 0 and out->pixels into blob when blob is a whole DIF1 file of the size the menu lays out; -1 otherwise (out untouched). blob must stay alive and 2 byte aligned. */
static inline int menu_icons_parse(const uint8_t *blob, size_t size, menu_icons_t *out) {
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
    if (menu_icons_header(blob, size) || ((uintptr_t)blob & 1u)) return -1;
#else
    if (!blob || size != MENU_ICONS_BYTES || blob[0] != 'D' || blob[1] != 'I' || blob[2] != 'F' || blob[3] != '1' || ((uintptr_t)blob & 1u)) return -1;
    const unsigned w = blob[4] | blob[5] << 8, h = blob[6] | blob[7] << 8, n = blob[8] | blob[9] << 8;
    if (w != MENU_ICON_W || h != MENU_ICON_H || n != MENU_ICONS) return -1;
#endif
    out->pixels = (const uint16_t *)(const void *)(blob + MENU_ICONS_HEAD);
    return 0;
}

/* A contract's rating (outpost_chain.h stars, 1..4; out of range clamped) -> its icon: 1 EASY .. 4 LEGENDARY. */
static inline unsigned menu_icon_of_stars(unsigned stars) { return stars <= 1u ? MENU_ICON_EASY : stars >= MENU_ICONS ? MENU_ICON_LEGENDARY : stars - 1u; }
/* A DIFFICULTY level (firefight_difficulty.h FF_DIFF_EASY .. FF_DIFF_LEGENDARY) -> its icon, the same order. */
static inline unsigned menu_icon_of_level(unsigned level) { return level < MENU_ICONS ? level : MENU_ICON_LEGENDARY; }

/* An icon texel over a frame texel (both ARGB4444): source over, 4 bit alpha; an empty frame texel (the 3D scene shows through) takes the texel as it is, a
 * covered one ends opaque, as menu_sink_frame.c frame_rect. x / 15 is (x * 4369 + 32768) >> 16 (the SH4 has no divide instruction). */
static inline uint16_t menu_icon_blend(uint16_t dst, uint16_t src) {
    const unsigned a = src >> 12;
    if (!a) return dst;
    if (a == 15u || !(dst >> 12)) return src;
    const unsigned keep = 15u - a;
    unsigned out = 0xf000u;
    for (unsigned shift = 0; shift < 12u; shift += 4u) {
        const unsigned v = ((src >> shift) & 15u) * a + ((dst >> shift) & 15u) * keep;
        out |= ((v * 4369u + 32768u) >> 16) << shift;
    }
    return (uint16_t)out;
}

#endif
