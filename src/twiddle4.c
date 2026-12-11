/* 4-bit paletted texels in the PowerVR twiddled order (twiddle4.h). */
#include "twiddle4.h"
#include "dce_mem.h"
#include <sh4zam/shz_sh4zam.h>

#define FAST_FILL_ALIGN 8u   /* shz_memset8: dst 8-aligned, a multiple of 8 bytes */
#define NIBBLE_MASK 15u
#define NIBBLE_BITS 4u

/* The bits of v (16 bits at most) moved to the even bit positions. */
static uint32_t spread(uint32_t v) {
    v = (v | v << 8) & 0x00ff00ffu;
    v = (v | v << 4) & 0x0f0f0f0fu;
    v = (v | v << 2) & 0x33333333u;
    return (v | v << 1) & 0x55555555u;
}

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
    return square | spread(x & inside) << 1 | spread(y);
}

void twiddle4_put(uint8_t *dst, uint32_t x, uint32_t y, uint32_t th, unsigned n) {
    const uint32_t i = texel_index(x, y, th);
    uint8_t nibble = (uint8_t)(n & NIBBLE_MASK);
    if (i & 1u)
        nibble = (uint8_t)(nibble << NIBBLE_BITS);
    dst[i >> 1] |= nibble;
}

/* The 4-bit index of texel x in one linear row, the even x in the low nibble. */
static unsigned linear_texel(const uint8_t *line, uint32_t x) {
    const uint8_t b = line[x >> 1];
    if (x & 1u)
        return b >> NIBBLE_BITS;
    return b & NIBBLE_MASK;
}

void twiddle4_pack(uint8_t *dst, size_t dst_bytes, const uint8_t *src, uint32_t w, uint32_t h,
                   uint32_t th) {
    twiddle4_clear(dst, dst_bytes);
    const uint32_t stride = (w + 1u) >> 1;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *line = src + (size_t)y * stride;
        for (uint32_t x = 0; x < w; x++) {
            const unsigned n = linear_texel(line, x);
            if (n)
                twiddle4_put(dst, x, y, th, n);
        }
    }
}
