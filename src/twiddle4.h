/* 4-bit paletted texels in the PowerVR twiddled order, built in RAM for a PVR DMA copy.
   A w x th texture with w >= th is a row of twiddled squares of side th: inside a square,
   y takes the even bits and x the odd bits of the texel index. Two texels share a byte,
   the even index in the low nibble. The bytes match KallistiOS
   pvr_txr_load_ex(..., PVR_TXRLOAD_4BPP) for the same texture.
   w and th are powers of two with w >= th; the buffer holds w * th / 2 bytes. */
#ifndef TWIDDLE4_H
#define TWIDDLE4_H
#include <stddef.h>
#include <stdint.h>

/* Fills bytes of dst with 0. 8-aligned dst and a multiple of 8 bytes take the fast fill. */
void twiddle4_clear(uint8_t *dst, size_t bytes);

/* ORs palette index n (0..15) into the texel at (x, y) of a cleared twiddled buffer. */
void twiddle4_put(uint8_t *dst, uint32_t x, uint32_t y, uint32_t th, unsigned n);

/* Twiddles src into dst and fills the rest of dst (dst_bytes long) with 0. src is h linear
   rows of w / 2 bytes, the even x in the low nibble, at any alignment; th >= 2, h <= th, and
   the rows from h to th stay 0. dst is 2-byte aligned, dst_bytes is at least w * th / 2;
   dst does not overlap src. For a PVR DMA copy, dst is 32-byte aligned and dst_bytes a
   multiple of 32. */
void twiddle4_pack(uint8_t *dst, size_t dst_bytes, const uint8_t *src, uint32_t w, uint32_t h,
                   uint32_t th);
#endif
