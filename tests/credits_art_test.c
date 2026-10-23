/* tests/credits_art_test <pack> <refdir>: the pack tools/assets/build_credits_art.py wrote (the Python test makes a synthetic one with square and rectangular textures,
 * VQ and raw) parses, every texture decodes to exactly the texels the Python decoder made (refdir/ref_<n>.rgb565, little endian, width x height), and damaged heads
 * are refused. */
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
    CHECK(art.count >= 3);
    int vq = 0, raw = 0, rectangles = 0;
    static uint16_t texels[CREDITS_ART_MAX_SIDE * CREDITS_ART_MAX_SIDE], expect[CREDITS_ART_MAX_SIDE * CREDITS_ART_MAX_SIDE];
    for (unsigned i = 0; i < art.count; i++) {
        const credits_art_row_t *row = &art.row[i];
        CHECK(row->name[0] && row->offset % 32 == 0);
        CHECK(row->start[2] >= CREDITS_ART_UNIT / 10 && row->start[0] + row->start[2] <= CREDITS_ART_UNIT && row->end[1] + row->end[3] <= CREDITS_ART_UNIT);
        vq += row->format == CREDITS_ART_VQ; raw += row->format == CREDITS_ART_RAW; rectangles += row->width != row->height;
        const size_t bytes = (size_t)row->width * row->height * 2;
        CHECK(credits_art_decode(pack + row->offset, row->length, row->format, row->width, row->height, texels) == 0);
        char path[1024];
        snprintf(path, sizeof(path), "%s/ref_%u.rgb565", argv[2], i);
        size_t ref_size;
        uint8_t *ref = slurp(path, &ref_size);
        CHECK(ref && ref_size == bytes);
        memcpy(expect, ref, bytes);   /* little endian host */
        free(ref);
        CHECK(memcmp(texels, expect, bytes) == 0);
        CHECK(credits_art_decode(pack + row->offset, row->length - 1, row->format, row->width, row->height, texels) == -1);   /* a short blob is refused */
        CHECK(credits_art_decode(pack + row->offset, row->length, row->format, row->width / 2, row->height, texels) == -1);   /* and a wrong size */
    }
    CHECK(vq >= 1 && raw >= 1 && rectangles >= 1);   /* the synthetic pack carries both formats and a rectangle */
    CHECK(credits_art_decode(pack, 10, 7, 512, 512, texels) == -1);
    CHECK(credits_art_bytes(CREDITS_ART_VQ, 512, 512) == 2048 + 256 * 256 && credits_art_bytes(CREDITS_ART_RAW, 1024, 256) == 1024 * 256 * 2);
    CHECK(credits_art_bytes(CREDITS_ART_RAW, 500, 256) == 0 && credits_art_bytes(CREDITS_ART_RAW, 2048, 256) == 0);

    /* damaged heads are refused and leave the result alone: row 0 sits at byte 16 (offset 16, length 20, width 24, height 26, format 28, start window 30..37, end 38..45) */
    credits_art_t before = art;
    uint8_t *bad = malloc(size);
    CHECK(bad);
    static const struct { size_t at; uint8_t value; size_t at2; uint8_t value2; } damage[] = {
        { 0, 'X', 0, 0 },            /* magic */
        { 4, 3, 0, 0 },              /* version */
        { 8, 0, 0, 0 },              /* count 0 */
        { 11, 1, 0, 0 },             /* count 16777216 and more */
        { 12, 0, 0, 0 },             /* data_offset not what the count says */
        { 16 + 8, 0x40, 0, 0 },      /* a width the PowerVR cannot take */
        { 16 + 12, 9, 0, 0 },        /* an unknown format */
        { 16 + 4, 0x7f, 0, 0 },      /* a length the format does not have */
        { 16 + 0, 1, 0, 0 },         /* an offset that is not 32 byte aligned */
        { 16 + 18, 0, 16 + 19, 0 },  /* the start window is 0 wide */
        { 16 + 22 + 1, 0x7f, 0, 0 }, /* the end window starts past the right of the texture (x high byte 0x7f) */
        { 16 + 29, 0, 16 + 28, 1 },  /* the end window is a 32768th of the texture tall */
    };
    for (unsigned i = 0; i < sizeof(damage) / sizeof(damage[0]); i++) {
        memcpy(bad, pack, size);
        bad[damage[i].at] = damage[i].value;
        if (damage[i].at2) bad[damage[i].at2] = damage[i].value2;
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
