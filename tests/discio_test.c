/* Host driver for src/discio.c (tests/test_discio.py), built with -DDISCIO_REAL (and once more with -DDISC_UNBUFFERED=0). argv[1] = a scratch
 * file of argv[2] bytes (byte i = i * 31 + 7). Every read of a grid of offsets, sizes and destination misalignments must return exactly fread's
 * bytes and count, and leave the file position where fread would; the short read at the end of the file too. Prints "ok <reads> <bounced>". */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "discio.h"

static uint8_t want_byte(size_t i) { return (uint8_t)(i * 31u + 7u); }

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    const size_t file_size = (size_t)strtoul(argv[2], NULL, 10);
    FILE *w = fopen(argv[1], "wb");
    if (!w) return 2;
    for (size_t i = 0; i < file_size; i++) fputc(want_byte(i), w);
    fclose(w);

    FILE *f = disc_fopen(argv[1], "rb");
    if (!f || disc_stats.opens != 1) { puts("open"); return 1; }
    uint8_t *store = malloc(file_size + 64);
    static const size_t offsets[] = { 0, 1, 31, 32, 2047, 2048, 2049, 4096 + 100, 20000 };
    static const size_t sizes[] = { 0, 1, 31, 2047, 2048, 2049, 4000, 16384, 16385, 40000, 70000 };
    static const size_t elems[] = { 1, 4, 12 };
    for (size_t o = 0; o < sizeof(offsets) / sizeof(offsets[0]); o++)
        for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++)
            for (size_t e = 0; e < sizeof(elems) / sizeof(elems[0]); e++)
                for (size_t mis = 0; mis < 33; mis += 8) {
                    const size_t off = offsets[o], elem = elems[e], count = sizes[s] / elem;
                    if (off > file_size) continue;
                    uint8_t *dst = (uint8_t *)(((uintptr_t)store + 31u) & ~(uintptr_t)31u) + mis;
                    memset(store, 0xEE, file_size + 64);
                    fseek(f, (long)off, SEEK_SET);
                    const size_t got = disc_fread(dst, elem, count, f);
                    size_t expect = (file_size - off) / elem;
                    if (expect > count) expect = count;
                    long expect_pos = (long)(off + (count * elem < file_size - off ? count * elem : file_size - off));
                    if (got != expect || ftell(f) != expect_pos) {
                        printf("count off=%zu size=%zu elem=%zu mis=%zu got=%zu want=%zu pos=%ld want %ld\n", off, sizes[s], elem, mis, got, expect,
                               ftell(f), expect_pos);
                        return 1;
                    }
                    for (size_t i = 0; i < got * elem; i++)
                        if (dst[i] != want_byte(off + i)) {
                            printf("byte off=%zu size=%zu elem=%zu mis=%zu at %zu\n", off, sizes[s], elem, mis, i);
                            return 1;
                        }
                }
    /* a sequential pass (loading_read's chunks): position carried from one read to the next */
    uint8_t *dst = (uint8_t *)(((uintptr_t)store + 31u) & ~(uintptr_t)31u) + 8;
    fseek(f, 1000, SEEK_SET);
    size_t done = 0;
    while (1000 + done < file_size) {
        size_t chunk = 5000;
        const size_t got = disc_fread(dst + done, 1, chunk, f);
        done += got;
        if (got != chunk) break;
    }
    if (done != file_size - 1000) { puts("sequential"); return 1; }
    for (size_t i = 0; i < done; i++)
        if (dst[i] != want_byte(1000 + i)) { printf("sequential byte %zu\n", i); return 1; }
    fclose(f);
    free(store);
    printf("ok %lu %lu\n", (unsigned long)disc_stats.reads, (unsigned long)disc_stats.bounced);
    return 0;
}
