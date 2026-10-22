#include "credits_art.h"
#include <string.h>

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

uint32_t credits_art_bytes(unsigned format) {
    if (format == CREDITS_ART_VQ) return 2048 + (CREDITS_ART_SIDE / 2) * (CREDITS_ART_SIDE / 2);
    if (format == CREDITS_ART_RAW) return CREDITS_ART_SIDE * CREDITS_ART_SIDE * 2;
    return 0;
}

int credits_art_parse(const uint8_t *head, size_t head_bytes, size_t file_size, credits_art_t *out) {
    if (!head || !out || head_bytes < 16 || memcmp(head, "DCCA", 4) || rd32(head + 4) != 1) return -1;
    const uint32_t count = rd32(head + 8), start = rd32(head + 12);
    if (count < 1 || count > CREDITS_ART_MAX) return -1;
    if (start != (16 + count * 32 + 31) / 32 * 32 || head_bytes < 16 + count * 32 || start > file_size) return -1;
    credits_art_t parsed;
    memset(&parsed, 0, sizeof(parsed));
    parsed.count = count;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *r = head + 16 + i * 32;
        credits_art_row_t *row = &parsed.row[i];
        row->offset = rd32(r); row->length = rd32(r + 4);
        row->width = rd16(r + 8); row->height = rd16(r + 10);
        row->format = r[12]; row->flags = r[13];
        row->zoom0 = rd16(r + 14); row->zoom1 = rd16(r + 16);
        row->drift_x = (int16_t)rd16(r + 18); row->drift_y = (int16_t)rd16(r + 20);
        memcpy(row->name, r + 22, 10);
        row->name[10] = 0;
        if (row->width != CREDITS_ART_SIDE || row->height != CREDITS_ART_SIDE) return -1;
        if (!credits_art_bytes(row->format) || row->length != credits_art_bytes(row->format)) return -1;
        if (row->offset < start || row->offset % 32 || row->offset > file_size || row->length > file_size - row->offset) return -1;
        if (row->zoom0 < 128 || row->zoom1 < 128 || row->zoom0 > 1024 || row->zoom1 > 1024) return -1;   /* 0.5 .. 4.0 */
    }
    *out = parsed;
    return 0;
}

/* PowerVR twiddle: x on the odd bits, y on the even bits of the texel (or block) index. */
static uint32_t spread(uint32_t v) {
    v = (v | v << 8) & 0x00ff00ffu;
    v = (v | v << 4) & 0x0f0f0f0fu;
    v = (v | v << 2) & 0x33333333u;
    v = (v | v << 1) & 0x55555555u;
    return v;
}
static uint32_t twiddle(uint32_t x, uint32_t y) { return spread(x) << 1 | spread(y); }

int credits_art_decode(const uint8_t *blob, size_t length, unsigned format, uint16_t *rgb565) {
    if (!blob || !rgb565 || length != credits_art_bytes(format)) return -1;
    const unsigned side = CREDITS_ART_SIDE;
    if (format == CREDITS_ART_RAW) {
        for (unsigned y = 0; y < side; y++)
            for (unsigned x = 0; x < side; x++) {
                const uint8_t *p = blob + twiddle(x, y) * 2;
                rgb565[y * side + x] = rd16(p);
            }
        return 0;
    }
    const uint8_t *book = blob, *index = blob + 2048;
    for (unsigned by = 0; by < side / 2; by++)
        for (unsigned bx = 0; bx < side / 2; bx++) {
            const uint8_t *word = book + index[twiddle(bx, by)] * 8;   /* four texels: (x0 y0) (x0 y1) (x1 y0) (x1 y1) */
            rgb565[(2 * by) * side + 2 * bx] = rd16(word);
            rgb565[(2 * by + 1) * side + 2 * bx] = rd16(word + 2);
            rgb565[(2 * by) * side + 2 * bx + 1] = rd16(word + 4);
            rgb565[(2 * by + 1) * side + 2 * bx + 1] = rd16(word + 6);
        }
    return 0;
}
