/* Byte fill of any alignment and size on SH4ZAM, the body of dce_memset (dce_mem.h).
 * Host tested: tests/dce_memfill_test.c. */
#ifndef DCE_MEMFILL_H
#define DCE_MEMFILL_H

#include <stddef.h>
#include <stdint.h>
#include <sh4zam/shz_mem.h>

#define DCE_MEM_FILL_ALIGN 8u
#define DCE_MEM_BYTE_SPREAD 0x0101010101010101ull

/* Fewer than 8 bytes, one byte store at a time, with no loop: a byte loop here is turned back
 * into a C library memset call by the compiler. Returns the byte after the last one. */
static inline uint8_t *dce_memfill_short(uint8_t *d, uint8_t byte, size_t bytes)
{
    if (bytes & 4u) {
        d[0] = byte;
        d[1] = byte;
        d[2] = byte;
        d[3] = byte;
        d += 4;
    }
    if (bytes & 2u) {
        d[0] = byte;
        d[1] = byte;
        d += 2;
    }
    if (bytes & 1u) {
        d[0] = byte;
        d += 1;
    }
    return d;
}

/* The bytes up to an 8-byte boundary, shz_memset8 over the whole 8-byte words, then the last
 * bytes. */
static inline void *dce_memset_body(void *dst, int value, size_t bytes)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t byte = (uint8_t)value;

    size_t head = (size_t)(0u - (uintptr_t)d) & (DCE_MEM_FILL_ALIGN - 1u);
    if (head > bytes)
        head = bytes;
    d = dce_memfill_short(d, byte, head);
    bytes -= head;

    const size_t words = bytes & ~(size_t)(DCE_MEM_FILL_ALIGN - 1u);
    if (words) {
        shz_memset8(d, (uint64_t)byte * DCE_MEM_BYTE_SPREAD, words);
        d += words;
        bytes -= words;
    }

    dce_memfill_short(d, byte, bytes);
    return dst;
}

#endif
