#include "credits_art.h"
#include <string.h>
#include "dce_mem.h"

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

static int side_ok(unsigned v) { return v == 128 || v == 256 || v == 512 || v == 1024; }

uint32_t credits_art_bytes(unsigned format, unsigned width, unsigned height) {
    if (!side_ok(width) || !side_ok(height)) return 0;
    if (format == CREDITS_ART_VQ) return 2048 + (width / 2) * (height / 2);
    if (format == CREDITS_ART_RAW) return width * height * 2;
    return 0;
}

static int window_ok(const uint16_t w[4]) {
    return w[2] >= CREDITS_ART_UNIT / 10 && w[3] >= CREDITS_ART_UNIT / 10 && (uint32_t)w[0] + w[2] <= CREDITS_ART_UNIT && (uint32_t)w[1] + w[3] <= CREDITS_ART_UNIT;
}

int credits_art_parse(const uint8_t *head, size_t head_bytes, size_t file_size, credits_art_t *out) {
    if (!head || !out || head_bytes < 16 || memcmp(head, "DCCA", 4) || rd32(head + 4) != 2) return -1;
    const uint32_t count = rd32(head + 8), start = rd32(head + 12);
    if (count < 1 || count > CREDITS_ART_MAX) return -1;
    if (start != (16 + count * CREDITS_ART_ROW_BYTES + 31) / 32 * 32 || head_bytes < 16 + count * CREDITS_ART_ROW_BYTES || start > file_size) return -1;
    credits_art_t parsed;
    dce_memset(&parsed, 0, sizeof(parsed));
    parsed.count = count;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *r = head + 16 + i * CREDITS_ART_ROW_BYTES;
        credits_art_row_t *row = &parsed.row[i];
        row->offset = rd32(r); row->length = rd32(r + 4);
        row->width = rd16(r + 8); row->height = rd16(r + 10);
        row->format = r[12]; row->flags = r[13];
        for (int k = 0; k < 4; k++) { row->start[k] = rd16(r + 14 + 2 * k); row->end[k] = rd16(r + 22 + 2 * k); }
        dce_memcpy(row->name, r + 30, 10);
        row->name[10] = 0;
        if (!credits_art_bytes(row->format, row->width, row->height) || row->length != credits_art_bytes(row->format, row->width, row->height)) return -1;
        if (row->offset < start || row->offset % 32 || row->offset > file_size || row->length > file_size - row->offset) return -1;
        if (!window_ok(row->start) || !window_ok(row->end)) return -1;
    }
    *out = parsed;
    return 0;
}

/* PowerVR twiddle: x on the odd bits, y on the even bits of the texel (or block) index; a rectangle is a row (or column) of twiddled squares of its shorter side. */
static uint32_t spread(uint32_t v) {
    v = (v | v << 8) & 0x00ff00ffu;
    v = (v | v << 4) & 0x0f0f0f0fu;
    v = (v | v << 2) & 0x33333333u;
    v = (v | v << 1) & 0x55555555u;
    return v;
}
static uint32_t twiddle(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    const uint32_t s = w < h ? w : h;
    return spread(x % s) << 1 | spread(y % s) | (x / s + y / s) * s * s;
}

int credits_art_decode(const uint8_t *blob, size_t length, unsigned format, unsigned width, unsigned height, uint16_t *rgb565) {
    if (!blob || !rgb565 || !credits_art_bytes(format, width, height) || length != credits_art_bytes(format, width, height)) return -1;
    if (format == CREDITS_ART_RAW) {
        for (unsigned y = 0; y < height; y++)
            for (unsigned x = 0; x < width; x++)
                rgb565[y * width + x] = rd16(blob + twiddle(x, y, width, height) * 2);
        return 0;
    }
    const uint8_t *book = blob, *index = blob + 2048;
    const unsigned bw = width / 2, bh = height / 2;
    for (unsigned by = 0; by < bh; by++)
        for (unsigned bx = 0; bx < bw; bx++) {
            const uint8_t *word = book + index[twiddle(bx, by, bw, bh)] * 8;   /* four texels: (x0 y0) (x0 y1) (x1 y0) (x1 y1) */
            rgb565[(2 * by) * width + 2 * bx] = rd16(word);
            rgb565[(2 * by + 1) * width + 2 * bx] = rd16(word + 2);
            rgb565[(2 * by) * width + 2 * bx + 1] = rd16(word + 4);
            rgb565[(2 * by + 1) * width + 2 * bx + 1] = rd16(word + 6);
        }
    return 0;
}
