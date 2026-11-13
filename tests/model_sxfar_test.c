/* tests/model_sxfar_test.c (#265 SUPER XFAR): model_tier.h model_tier_sxfar_hold and model_sxfar_row. Run by tests/test_super_xfar.py with a fake models_x.pak
 * (argv[1]): DCMT, rows {tag, offset, size, base crc}, tiny blobs. The measure is model_tier_far's (OpenCE render_frustum_sphere_diameter_in_pixels):
 * focal * 2 * radius * scale / |depth|, depth clamped to 0.1. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "model_tier.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(int argc, char **argv) {
    const float focal = 320.0f / 0.70020753821f;   /* level.c: the default focal (457 px) */
    const float r = 0.35f, hold = 0.25f;
    const float edge = focal * 2.0f * r / MODEL_TIER_SXFAR_PIXELS;   /* about 13.3 wu */
    /* never drawn above 24 px: from either state, a 1 is a diameter under 24 px */
    for (float d = 0.0f; d < 60.0f; d += 0.01f)
        for (int was = 0; was < 2; was++)
            if (model_tier_sxfar_hold(r, focal, 1.0f, d, was, hold)) CHECK(focal * 2.0f * r < MODEL_TIER_SXFAR_PIXELS * d);
    /* in at edge + 2 * hold, out at the edge: the band lies past the edge */
    CHECK(!model_tier_sxfar_hold(r, focal, 1.0f, edge + 2.0f * hold - 0.01f, 0, hold));
    CHECK(model_tier_sxfar_hold(r, focal, 1.0f, edge + 2.0f * hold + 0.01f, 0, hold));
    CHECK(model_tier_sxfar_hold(r, focal, 1.0f, edge + 0.01f, 1, hold));
    CHECK(!model_tier_sxfar_hold(r, focal, 1.0f, edge - 0.01f, 1, hold));
    CHECK(model_tier_sxfar_hold(r, focal, 1.0f, -(edge + 1.0f), 0, hold));   /* behind the eye: the absolute depth */
    CHECK(!model_tier_sxfar_hold(r, focal, 1.0f, 0.0f, 1, hold));            /* at the eye: clamped to 0.1 */
    CHECK(!model_tier_sxfar_hold(0.0f, focal, 1.0f, 100.0f, 1, hold));       /* no radius: never */
    CHECK(!model_tier_sxfar_hold(r, focal * 2.0f, 1.0f, edge + 1.0f, 0, hold));   /* a 2x zoom: back to the far mesh */
    /* past the far head's switch: a 30 px far head (the marine's floor) is far wherever SUPER XFAR is on */
    const model_tier_t t = { .rows = (const uint8_t *)"x", .far_pixels = 30.0f, .radius = r };
    for (float d = 0.5f; d < 80.0f; d += 0.25f)
        if (model_tier_sxfar_hold(r, focal, 1.0f, d, 1, hold)) CHECK(model_tier_far(&t, focal, 1.0f, d, 0));

    /* the fake models_x.pak */
    if (argc < 2) { printf("usage: model_sxfar_test <models_x.pak>\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    uint32_t head[2] = { 0, 0 };
    CHECK(f && fread(head, 4, 2, f) == 2 && !memcmp(head, "DCMT", 4));
    uint32_t *rows = head[1] && head[1] <= 1024 ? malloc((size_t)head[1] * MODEL_TIER_PAK_WORDS * 4) : NULL;
    CHECK(rows && fread(rows, 4 * MODEL_TIER_PAK_WORDS, head[1], f) == head[1]);
    const size_t plenty = 4u << 20, margin = 512u * 1024u;
    /* row 0: the grunt (tag 0x47, crc 0x1234), a tiny blob; row 1: a stale elite; row 2: an empty jackal; row 3: a tree prop */
    const int g = model_sxfar_row(rows, head[1], 0x47u, 0x1234u, plenty, margin);
    CHECK(g == 0);
    if (g == 0) {
        uint8_t blob[64];
        CHECK(!fseek(f, (long)rows[1], SEEK_SET) && rows[2] <= sizeof(blob) && fread(blob, 1, rows[2], f) == rows[2] && !memcmp(blob, "DCMD", 4));
    }
    CHECK(model_sxfar_row(rows, head[1], 0x47u, 0x9999u, plenty, margin) == MODEL_SXFAR_STALE);   /* models.pak rebaked, models_x.pak not */
    CHECK(model_sxfar_row(rows, head[1], 0x45u, 0x5555u, plenty, margin) == MODEL_SXFAR_STALE);
    CHECK(model_sxfar_row(rows, head[1], 0x4Au, 0x7777u, plenty, margin) == MODEL_SXFAR_SIZE);
    CHECK(model_sxfar_row(rows, head[1], 0x47u, 0x1234u, margin + 10u, margin) == MODEL_SXFAR_RAM);
    CHECK(model_sxfar_row(rows, head[1], 0xF100Du, 0u, plenty, margin) == MODEL_SXFAR_NONE);   /* a Flood form with no row: today's far mesh */
    CHECK(model_sxfar_row(NULL, 0, 0x47u, 0x1234u, plenty, margin) == MODEL_SXFAR_NONE);       /* no models_x.pak */
    free(rows);
    if (f) fclose(f);
    printf("model_sxfar: %d failures\n", failures);
    return failures != 0;
}
