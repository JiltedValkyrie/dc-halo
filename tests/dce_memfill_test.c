/* dce_memset_body (src/dce_memfill.h) on SH4ZAM's host path: every start offset 0..15, every
 * size 0..300 and three fill values; the bytes before and after the range stay untouched. */
#include <stdio.h>
#include "dce_memfill.h"

#define GUARD 16
#define MAX_OFFSET 16
#define MAX_BYTES 300
#define BUFFER_BYTES (GUARD + MAX_OFFSET + MAX_BYTES + GUARD)
#define GUARD_BYTE 0xA5

static _Alignas(8) uint8_t buffer[BUFFER_BYTES];

static int check(size_t offset, size_t bytes, int value)
{
    for (size_t i = 0; i < BUFFER_BYTES; i++)
        buffer[i] = GUARD_BYTE;

    uint8_t *dst = buffer + GUARD + offset;
    if (dce_memset_body(dst, value, bytes) != dst)
        return 0;

    for (size_t i = 0; i < BUFFER_BYTES; i++) {
        const int inside = buffer + i >= dst && buffer + i < dst + bytes;
        const uint8_t want = inside ? (uint8_t)value : GUARD_BYTE;
        if (buffer[i] != want) {
            printf("offset %u bytes %u value %d: byte %u is %u, want %u\n",
                   (unsigned)offset, (unsigned)bytes, value, (unsigned)i,
                   (unsigned)buffer[i], (unsigned)want);
            return 0;
        }
    }
    return 1;
}

int main(void)
{
    static const int values[] = { 0, 0xFF, 0x1234 };

    for (size_t v = 0; v < sizeof values / sizeof values[0]; v++)
        for (size_t offset = 0; offset < MAX_OFFSET; offset++)
            for (size_t bytes = 0; bytes <= MAX_BYTES; bytes++)
                if (!check(offset, bytes, values[v]))
                    return 1;

    puts("dce_memfill_test: ok");
    return 0;
}
