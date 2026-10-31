#ifndef DCE_CREDITS_ART_H
#define DCE_CREDITS_ART_H
#include <stddef.h>
#include <stdint.h>

/* The picture carousel behind the credits roll: /cd/credits_art.pak, built by tools/assets/build_credits_art.py from the user's own disc (docs/archive/campaign/CAMPAIGN_RUNTIME.md
 * "Credits"). Every picture covers the 640 x 480 screen: a window with the screen's 4:3 shape moves over a crop of the source (a slow pan or zoom), so the pack
 * stores the crop as one PowerVR texture (512 x 512, 1024 x 512 or 1024 x 256: the crop stretched to it) and the two windows the picture moves between, as
 * fractions of the texture (32768 = 1.0). A header and a table of rows, then each texture, 32 byte aligned: VQ (2048 byte codebook + one index byte per 2 x 2
 * texels, twiddled) or raw twiddled RGB565 (for the smooth skies VQ would band). Little endian:
 *   'DCCA' | version u32 (2) | count u32 | data_offset u32, then count x 40 byte rows:
 *   offset u32 | length u32 | width u16 | height u16 | format u8 | flags u8 | start window x y w h u16 x 4 | end window x y w h u16 x 4 | name[10] */
#define CREDITS_ART_MAX 32
#define CREDITS_ART_ROW_BYTES 40
#define CREDITS_ART_HEADER_BYTES (16 + CREDITS_ART_ROW_BYTES * CREDITS_ART_MAX)   /* the first read: the header and every row the pack can hold */
#define CREDITS_ART_UNIT 32768                                                   /* 1.0 in a window */
#define CREDITS_ART_MAX_SIDE 1024
enum { CREDITS_ART_VQ, CREDITS_ART_RAW };

typedef struct {
    uint32_t offset, length;
    uint16_t width, height;
    uint8_t format, flags;
    uint16_t start[4], end[4];   /* windows: x, y, w, h */
    char name[11];
} credits_art_row_t;

typedef struct {
    unsigned count;
    credits_art_row_t row[CREDITS_ART_MAX];
} credits_art_t;

/* Parses and validates the head of a pack: `head` holds the first `head_bytes` of a file of `file_size` bytes. Every row must be a VQ or raw texture of 128 ..
 * 1024 texels a side and exactly its length, 32 byte aligned, after the table and inside the file, with two windows inside the texture that are at least a
 * tenth of it. 0 = ok, -1 = refused (pack unchanged). */
int credits_art_parse(const uint8_t *head, size_t head_bytes, size_t file_size, credits_art_t *out);

/* The bytes of a texture of this format and size, 0 for an unknown format or a size the PowerVR cannot take. */
uint32_t credits_art_bytes(unsigned format, unsigned width, unsigned height);

/* Decodes a texture blob to RGB565 texels (width x height, row major) the way the PowerVR reads it: for the host tests and previews; the Dreamcast uploads the
 * blob unchanged. 0 = ok, -1 = wrong length, format or size. */
int credits_art_decode(const uint8_t *blob, size_t length, unsigned format, unsigned width, unsigned height, uint16_t *rgb565);

#endif
