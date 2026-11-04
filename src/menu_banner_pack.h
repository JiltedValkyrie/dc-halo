#ifndef DCE_MENU_BANNER_PACK_H
#define DCE_MENU_BANNER_PACK_H
/* The level banner pack (F-MENU-BANNERS; tools/assets/build_menu_banners.py writes it): /cd/menu_banners_sp.pak (the campaign's ten maps, a10 .. d40) and
 * /cd/menu_banners_mp.pak (the match maps, MIDSHIP last). Each banner is one 256 x 128 RGB565 twiddled texture, 65,536 bytes; the picture is drawn 270 x 152.
 * Pure C, no KOS: tests/menu_banner_test.c runs the parser on the host.
 *
 * Layout (little endian): 'DCBN' | version u32 (1) | count u32 | data_offset u32 (32 aligned), then count x 32 byte rows:
 *   offset u32 | length u32 | width u16 | height u16 | format u8 (1 = raw RGB565 twiddled) | flags u8 | reserved u16 | name[16] (ASCII, NUL padded)
 * then the textures, each 32 byte aligned. A pack that does not hold exactly this is refused (no banners, the page keeps its text). */
#include <stddef.h>
#include <stdint.h>

#define MENU_BANNER_MAGIC "DCBN"
#define MENU_BANNER_VERSION 1
#define MENU_BANNER_W 256
#define MENU_BANNER_H 128
#define MENU_BANNER_BYTES (MENU_BANNER_W * MENU_BANNER_H * 2)   /* 65,536 */
#define MENU_BANNER_FORMAT_RAW565 1
#define MENU_BANNER_MAX 16                 /* the largest set: MP's fourteen, with room */
#define MENU_BANNER_HEAD_BYTES 16
#define MENU_BANNER_ROW_BYTES 32
#define MENU_BANNER_HEAD_MAX (MENU_BANNER_HEAD_BYTES + MENU_BANNER_MAX * MENU_BANNER_ROW_BYTES)   /* 528: the most the parser reads */
#define MENU_BANNER_ALIGN 32

typedef struct {
    uint32_t offset, length;   /* the names are the tool's (the disc has its own list); the reader needs the place only */
} menu_banner_row_t;

typedef struct {
    uint32_t count, data_offset;
    menu_banner_row_t row[MENU_BANNER_MAX];
} menu_banner_pack_t;

static inline uint32_t menu_banner_le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static inline uint32_t menu_banner_le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }

/* 1 when `head` (`got` bytes read from the start of a file of `size` bytes) is a banner pack this build reads, the rows in `out`; 0 otherwise. */
static inline int menu_banner_pack_parse(const uint8_t *head, size_t got, size_t size, menu_banner_pack_t *out) {
    if (!head || !out || got < MENU_BANNER_HEAD_BYTES) return 0;
    if (head[0] != 'D' || head[1] != 'C' || head[2] != 'B' || head[3] != 'N') return 0;
    if (menu_banner_le32(head + 4) != MENU_BANNER_VERSION) return 0;
    const uint32_t count = menu_banner_le32(head + 8), data = menu_banner_le32(head + 12);
    if (count < 1 || count > MENU_BANNER_MAX) return 0;
    const uint32_t table_end = MENU_BANNER_HEAD_BYTES + count * MENU_BANNER_ROW_BYTES;
    const uint32_t first = (table_end + MENU_BANNER_ALIGN - 1) / MENU_BANNER_ALIGN * MENU_BANNER_ALIGN;
    if (data != first || got < table_end || size < table_end) return 0;
    out->count = count;
    out->data_offset = data;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *r = head + MENU_BANNER_HEAD_BYTES + i * MENU_BANNER_ROW_BYTES;
        const uint32_t off = menu_banner_le32(r), len = menu_banner_le32(r + 4);
        if (menu_banner_le16(r + 8) != MENU_BANNER_W || menu_banner_le16(r + 10) != MENU_BANNER_H) return 0;
        if (r[12] != MENU_BANNER_FORMAT_RAW565 || len != MENU_BANNER_BYTES) return 0;
        if (off < data || off % MENU_BANNER_ALIGN || (uint64_t)off + len > size) return 0;
        out->row[i].offset = off;
        out->row[i].length = len;
    }
    return 1;
}

#endif
