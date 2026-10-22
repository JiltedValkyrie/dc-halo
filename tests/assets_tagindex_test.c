/* Host driver for asset_tagindex_open's chunked read (src/assets.c, tests/test_musicstream.py). argv[1] = a scratch directory. A tagindex of 200 KB + 5 bytes opens
 * to the same names as one fread would give, the read tick runs once per 64 KB chunk, and a bad file still fails after its ticks. Prints "ok". */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"

static unsigned ticks;
static void tick(void) { ticks++; }

static int build(const char *path, size_t size, int good) {
    uint8_t *b = calloc(1, size);
    if (!b) return -1;
    memcpy(b, good ? "DCTI" : "XXXX", 4);
    const uint32_t total = 2, names = 8 + 2 * 12;
    memcpy(b + 4, &total, 4);
    memcpy(b + 8, "bitm", 4);
    memcpy(b + 12, &names, 4);
    memcpy(b + 20, "snd!", 4);
    const uint32_t second = names + 16;
    memcpy(b + 24, &second, 4);
    memcpy(b + names, "alpha_one", 9);
    memcpy(b + second, "beta", 5);
    for (size_t i = names + 24; i < size; i++) b[i] = (uint8_t)(i * 31u);
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fwrite(b, 1, size, f);
    fclose(f);
    free(b);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    char path[512];
    snprintf(path, sizeof(path), "%s/tagindex.bin", argv[1]);
    static const size_t sizes[] = { 200 * 1024 + 5, 64 * 1024, 64 * 1024 + 1, 100 };
    static const unsigned want_ticks[] = { 4, 1, 2, 1 };
    for (size_t k = 0; k < sizeof(sizes) / sizeof(sizes[0]); k++) {
        if (build(path, sizes[k], 1)) { puts("write"); return 1; }
        ticks = 0;
        asset_set_read_tick(tick);
        asset_tagindex_close();
        if (asset_tagindex_open(path) != 0) { printf("open %zu\n", sizes[k]); return 1; }
        if (ticks != want_ticks[k]) { printf("ticks %u want %u at %zu\n", ticks, want_ticks[k], sizes[k]); return 1; }
        if (asset_tag_count() != 2 || strcmp(asset_tag_name(0), "alpha_one") || strcmp(asset_tag_name(1), "beta") || memcmp(asset_tag_class(1), "snd!", 4)) { printf("content at %zu: count %u n0 %s n1 %s\n", sizes[k], asset_tag_count(), asset_tag_name(0) ? asset_tag_name(0) : "(null)", asset_tag_name(1) ? asset_tag_name(1) : "(null)"); return 1; }
    }
    ticks = 0;
    asset_set_read_tick(NULL);
    asset_tagindex_close();
    if (build(path, 70000, 1) || asset_tagindex_open(path) != 0 || ticks != 0) { puts("no tick set"); return 1; }
    ticks = 0;
    asset_set_read_tick(tick);
    asset_tagindex_close();
    if (build(path, 70000, 0) || asset_tagindex_open(path) == 0 || asset_tag_count() != 0 || ticks != 2) { puts("bad magic"); return 1; }
    puts("ok");
    return 0;
}
