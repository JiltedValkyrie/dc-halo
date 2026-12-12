/* 4-bit paletted texels in the PowerVR twiddled order (twiddle4.h), on KOSMOS Maths's
   ksma_twiddle.h. */
#include "twiddle4.h"
#include "dce_mem.h"
#include <sh4zam/shz_sh4zam.h>
#include <ksma_twiddle.h>

#define FAST_FILL_ALIGN 8u   /* shz_memset8: dst 8-aligned, a multiple of 8 bytes */
#define NIBBLE_MASK 15u
#define NIBBLE_BITS 4u

void twiddle4_clear(uint8_t *dst, size_t bytes) {
    const int aligned = ((uintptr_t)dst % FAST_FILL_ALIGN) == 0;
    if (aligned && bytes % FAST_FILL_ALIGN == 0) {
        shz_memset8(dst, 0, bytes);
        return;
    }
    for (size_t i = 0; i < bytes; i++)   /* an odd size or alignment: plain byte stores */
        dst[i] = 0;
}

/* The texel index of (x, y): the square's first texel, then y on the even bits and x on
   the odd bits inside it. */
static uint32_t texel_index(uint32_t x, uint32_t y, uint32_t th) {
    const uint32_t inside = th - 1u;
    const uint32_t square = (x & ~inside) * th;
    return square | ksma_twiddle_spread(x & inside) << 1 | ksma_twiddle_spread(y);
}

void twiddle4_put(uint8_t *dst, uint32_t x, uint32_t y, uint32_t th, unsigned n) {
    const uint32_t i = texel_index(x, y, th);
    uint8_t nibble = (uint8_t)(n & NIBBLE_MASK);
    if (i & 1u)
        nibble = (uint8_t)(nibble << NIBBLE_BITS);
    dst[i >> 1] |= nibble;
}

/* Rows 0 to h - 1 of the source into a cleared buffer, one 2 x 2 block a 16-bit word as
   ksma_twiddle_4bpp writes them; an odd last row pairs with an empty one. KOSMOS Maths
   twiddles only a whole texture, and most sources here are shorter, so this loop is the
   game's. */
static void pack_short(uint16_t *out, const uint8_t *src, uint32_t w, uint32_t h,
                       uint32_t th) {
    const uint32_t inside = th - 1u;
    const uint32_t side_shift = ksma_twiddle_log2(th);
    const uint32_t square_shift = 2u * side_shift - 2u;   /* words in one square: th^2 / 4 */
    const uint32_t row_bytes = w >> 1;
    for (uint32_t y = 0; y < h; y += 2u) {
        const uint8_t *top = src + (size_t)y * row_bytes;
        const uint8_t *bottom = NULL;
        if (y + 1u < h)
            bottom = top + row_bytes;
        const uint32_t y_bits = ksma_twiddle_spread(y >> 1);
        for (uint32_t x = 0; x < w; x += 2u) {
            const uint32_t x_bits = ksma_twiddle_spread((x & inside) >> 1) << 1;
            const uint32_t square = (x >> side_shift) << square_shift;
            uint8_t low = 0;
            if (bottom)
                low = bottom[x >> 1];
            out[(y_bits | x_bits) + square] = ksma_twiddle_block4(top[x >> 1], low);
        }
    }
}

void twiddle4_pack(uint8_t *dst, size_t dst_bytes, const uint8_t *src, uint32_t w, uint32_t h,
                   uint32_t th) {
    twiddle4_clear(dst, dst_bytes);
    pack_short((uint16_t *)dst, src, w, h, th);
}
