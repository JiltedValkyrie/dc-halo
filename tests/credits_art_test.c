/* tests/credits_art_test <pack> <refdir>: the pack tools/assets/build_credits_art.py wrote (the Python test makes a synthetic one) parses, every picture decodes
 * to exactly the texels the Python decoder made (refdir/ref_<n>.rgb565, little endian, 512 x 512), and damaged heads are refused. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "credits_art.h"

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "credits_art check failed at line %d: %s\n", __LINE__, #condition); \
        return 2; \
    } \
} while (0)

static uint8_t *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *data = malloc(*size ? *size : 1);
    if (data && fread(data, 1, *size, f) != *size) { free(data); data = NULL; }
    fclose(f);
    return data;
}

int main(int argc, char **argv) {
    CHECK(argc >= 3);
    size_t size;
    uint8_t *pack = slurp(argv[1], &size);
    CHECK(pack);
    credits_art_t art;
    CHECK(credits_art_parse(pack, size < CREDITS_ART_HEADER_BYTES ? size : CREDITS_ART_HEADER_BYTES, size, &art) == 0);
    CHECK(art.count >= 2);
    int vq = 0, raw = 0;
    static uint16_t texels[CREDITS_ART_SIDE * CREDITS_ART_SIDE], expect[CREDITS_ART_SIDE * CREDITS_ART_SIDE];
    for (unsigned i = 0; i < art.count; i++) {
        const credits_art_row_t *row = &art.row[i];
        CHECK(row->name[0] && row->offset % 32 == 0 && row->zoom1 >= row->zoom0);
        vq += row->format == CREDITS_ART_VQ; raw += row->format == CREDITS_ART_RAW;
        CHECK(credits_art_decode(pack + row->offset, row->length, row->format, texels) == 0);
        char path[1024];
        snprintf(path, sizeof(path), "%s/ref_%u.rgb565", argv[2], i);
        size_t ref_size;
        uint8_t *ref = slurp(path, &ref_size);
        CHECK(ref && ref_size == sizeof(expect));
        memcpy(expect, ref, sizeof(expect));   /* little endian host */
        free(ref);
        CHECK(memcmp(texels, expect, sizeof(expect)) == 0);
        CHECK(credits_art_decode(pack + row->offset, row->length - 1, row->format, texels) == -1);   /* a short blob is refused */
    }
    CHECK(vq >= 1 && raw >= 1);   /* the synthetic pack carries both formats */
    CHECK(credits_art_decode(pack, 10, 7, texels) == -1);

    /* damaged heads are refused and leave the result alone */
    credits_art_t before = art;
    uint8_t *bad = malloc(size);
    CHECK(bad);
    static const struct { size_t at; uint8_t value; } damage[] = {   /* byte at -> value */
        { 0, 'X' },          /* magic */
        { 4, 2 },            /* version */
        { 8, 0 },            /* count 0 */
        { 11, 1 },           /* count 16777216 and more */
        { 12, 0 },           /* data_offset not what the count says */
        { 16 + 8, 0x40 },    /* a row of the wrong width */
        { 16 + 12, 9 },      /* an unknown format */
        { 16 + 4, 0x7f },    /* a length the format does not have */
        { 16 + 0, 1 },       /* an offset that is not 32 byte aligned */
        { 16 + 14, 0 },      /* zoom0 0 (the table is 32 bytes a row: zoom0 sits at +14, high byte kept) */
    };
    for (unsigned i = 0; i < sizeof(damage) / sizeof(damage[0]); i++) {
        memcpy(bad, pack, size);
        bad[damage[i].at] = damage[i].value;
        if (damage[i].at == 14 + 16) bad[16 + 15] = 0;
        credits_art_t out = before;
        CHECK(credits_art_parse(bad, size < CREDITS_ART_HEADER_BYTES ? size : CREDITS_ART_HEADER_BYTES, size, &out) == -1);
        CHECK(memcmp(&out, &before, sizeof(out)) == 0);
    }
    memcpy(bad, pack, size);
    credits_art_t out;
    CHECK(credits_art_parse(bad, 15, size, &out) == -1);                    /* a head cut inside the header */
    CHECK(credits_art_parse(bad, size, size - 1000, &out) == -1);           /* a file shorter than its last picture */
    CHECK(credits_art_parse(NULL, 0, 0, &out) == -1);
    free(bad);
    free(pack);
    puts("credits_art_test: ok");
    return 0;
}
