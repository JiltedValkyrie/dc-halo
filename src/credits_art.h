#ifndef DCE_CREDITS_ART_H
#define DCE_CREDITS_ART_H
#include <stddef.h>
#include <stdint.h>

/* The picture carousel behind the credits roll: /cd/credits_art.pak, built by tools/assets/build_credits_art.py from the user's own disc (docs/CAMPAIGN_RUNTIME.md
 * "Credits"). A header and a table of rows, then each picture as a PowerVR texture, 32 byte aligned: a 512 x 512 RGB565 picture squeezed from 640 x 480 (the
 * quad un-squeezes it), either VQ (2048 byte codebook + one index byte per 2 x 2 texels, twiddled: 66 KB) or raw twiddled (512 KB, for the smooth skies VQ
 * would band). Little endian:
 *   'DCCA' | version u32 (1) | count u32 | data_offset u32, then count x 32 byte rows:
 *   offset u32 | length u32 | width u16 | height u16 | format u8 | flags u8 | zoom0 u16 | zoom1 u16 (8.8 fixed point, 256 = fills the screen) |
 *   drift_x i16 | drift_y i16 (screen pixels over the picture's turn) | name[10] */
#define CREDITS_ART_MAX 32
#define CREDITS_ART_SIDE 512
#define CREDITS_ART_HEADER_BYTES (16 + 32 * CREDITS_ART_MAX)   /* the first read: the header and every row the pack can hold */
enum { CREDITS_ART_VQ, CREDITS_ART_RAW };

typedef struct {
    uint32_t offset, length;
    uint16_t width, height;
    uint8_t format, flags;
    uint16_t zoom0, zoom1;
    int16_t drift_x, drift_y;
    char name[11];
} credits_art_row_t;

typedef struct {
    unsigned count;
    credits_art_row_t row[CREDITS_ART_MAX];
} credits_art_t;

/* Parses and validates the head of a pack: `head` holds the first `head_bytes` of a file of `file_size` bytes. Every row must be a 512 x 512 VQ or raw
 * picture of exactly its length, 32 byte aligned, after the table and inside the file. 0 = ok, -1 = refused (pack unchanged). */
int credits_art_parse(const uint8_t *head, size_t head_bytes, size_t file_size, credits_art_t *out);

/* The bytes of a picture of this format (VQ 2048 + 256 x 256, raw 512 x 512 x 2), 0 for an unknown format. */
uint32_t credits_art_bytes(unsigned format);

/* Decodes a picture's blob to RGB565 texels (512 x 512, row major) the way the PowerVR reads it: for the host tests and previews; the Dreamcast uploads
 * the blob unchanged. 0 = ok, -1 = wrong length or format. */
int credits_art_decode(const uint8_t *blob, size_t length, unsigned format, uint16_t *rgb565);

#endif
