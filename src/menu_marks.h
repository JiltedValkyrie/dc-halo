#ifndef DCE_MENU_MARKS_H
#define DCE_MENU_MARKS_H
#include <stddef.h>
#include <stdint.h>

/* The map marks of the MULTIPLAYER menus: a small white sign before a match map's name that
 * says which game the map comes from. A Halo 2 map gets the "2" of Halo 2's logo, a Halo 2 Map
 * Pack map the same "2" with a small plus at its top right, a Halo map the ring O of Halo CE's
 * logo. tools/assets/map_marks.py cuts them into /cd/map_marks.argb, one 32 x 32 ARGB4444 sheet:
 *   'MRK1' | u16 w | u16 h | u16 count | u16 0, then w x h ARGB4444 texels (little endian).
 * The texels are white; the shape is in the alpha. The title menu's CPU frame blits them
 * (menu_sink_frame.c menu_frame_mark): main RAM only, no VRAM. */
#define MAP_MARKS_W 32
#define MAP_MARKS_H 32
#define MAP_MARKS_COUNT 3   /* the "2", the plus, the ring O */
#define MAP_MARKS_HEAD 12u
#define MAP_MARKS_BYTES (MAP_MARKS_HEAD + (size_t)MAP_MARKS_W * MAP_MARKS_H * 2u)
#define MAP_MARK_H 12       /* every mark's height (the plus is its top 5 rows) */
#define MAP_MARK_GAP 4      /* between a mark and the name after it, and the "<" before it */
#define MAP_MARK_PLUS_GAP 1 /* the plus sits 1 px right of the "2" */

enum {
    MAP_MARK_NONE,
    MAP_MARK_CE,
    MAP_MARK_H2,
    MAP_MARK_H2_PACK
};

/* Where each glyph sits on the sheet: the same numbers as tools/assets/map_marks.py GLYPHS. */
typedef struct {
    uint8_t x;
    uint8_t y;
    uint8_t w;
    uint8_t h;
} map_mark_rect_t;
#define MAP_MARK_RECT_TWO  { 0, 0, 17, 12 }
#define MAP_MARK_RECT_PLUS { 18, 0, 5, 5 }
#define MAP_MARK_RECT_RING { 0, 13, 25, 12 }

/* A mark's width in pixels (0: none). */
static inline int map_mark_w(unsigned mark) {
    static const map_mark_rect_t two = MAP_MARK_RECT_TWO;
    static const map_mark_rect_t plus = MAP_MARK_RECT_PLUS;
    static const map_mark_rect_t ring = MAP_MARK_RECT_RING;
    switch (mark) {
    case MAP_MARK_CE:
        return ring.w;
    case MAP_MARK_H2:
        return two.w;
    case MAP_MARK_H2_PACK:
        return two.w + MAP_MARK_PLUS_GAP + plus.w;
    default:
        return 0;
    }
}

#define MAP_MARKS_MAGIC_LO 0x524Du   /* "MR" as a little-endian u16 */
#define MAP_MARKS_MAGIC_HI 0x314Bu   /* "K1" */
_Static_assert(MAP_MARKS_HEAD % 2u == 0u, "the texels start on a u16");

/* 0 and *pixels into words when words (the file read into a u16 array, so 2 byte aligned, no
 * cast) is a whole MRK1 file of this layout; -1 otherwise (*pixels untouched). */
static inline int map_marks_parse(const uint16_t *words, size_t size, const uint16_t **pixels) {
    if (!words || size != MAP_MARKS_BYTES)
        return -1;
    if (words[0] != MAP_MARKS_MAGIC_LO || words[1] != MAP_MARKS_MAGIC_HI)
        return -1;
    if (words[2] != MAP_MARKS_W || words[3] != MAP_MARKS_H || words[4] != MAP_MARKS_COUNT)
        return -1;
    *pixels = words + MAP_MARKS_HEAD / 2u;
    return 0;
}

/* A mark texel (its alpha) in the colour `argb` (ARGB8888: the text's colour, its alpha scaling
 * the texel's) -> the ARGB4444 texel menu_icon_blend lays over the frame.
 * x / 255 is (x * 257 + 257) >> 16 for x <= 255 * 15, so no divide. */
static inline uint16_t map_mark_texel(uint16_t texel, uint32_t argb) {
    const unsigned a = ((texel >> 12) * (argb >> 24) * 257u + 257u) >> 16;
    const unsigned r = (argb >> 20) & 15u;
    const unsigned g = (argb >> 12) & 15u;
    const unsigned b = (argb >> 4) & 15u;
    return (uint16_t)(a << 12 | r << 8 | g << 4 | b);
}

#endif
