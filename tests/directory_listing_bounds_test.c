/* Structural sanitizer harness only. Real signatures checked in Python test. */
#include "net/directory_listing.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int framing(void *ctx, const uint8_t key[32], const uint8_t *p,
                   size_t n, const uint8_t signature[64]) {
    (void)ctx; (void)key; (void)signature;
    assert(n >= 11 + 76 && n <= 11 + 204);
    assert(!memcmp(p, "hceu-lobby-1HL", 13));
    return 1;
}
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    assert(f);
    uint8_t raw[300] = {0}, changed[300];
    size_t n = fread(raw, 1, sizeof raw, f);
    fclose(f);
    directory_listing_t out;
    assert(directory_listing_read(&out, raw, n, 38, framing, NULL));
    for (size_t size = 0; size <= sizeof raw; ++size) {
        (void)directory_listing_read(&out, raw, size, 38, framing, NULL);
        for (size_t i = 0; i < n; ++i) {
            memcpy(changed, raw, sizeof raw);
            changed[i] = 255;
            (void)directory_listing_read(&out, changed, size, 38, framing, NULL);
        }
    }
    assert(!directory_listing_read(&out, NULL, n, 38, framing, NULL));
    assert(!directory_listing_read(NULL, raw, n, 38, framing, NULL));
    printf("listing bounds passed; output=%zu bytes\n", sizeof out);
    return 0;
}
