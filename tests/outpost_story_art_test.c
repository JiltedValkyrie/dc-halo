/* tests/outpost_story_art_test <story_art.pak> <outpost_story.bin>: src/outpost_story_art.h (OUTPOST story pictures, Halo: DCE DEPARTURE) on the host: the pack's head as the
 * Dreamcast reads it (tools/assets/story_art.py writes it), the codes of each document, the picture each scroll position shows in the opening (outpost_docs[0]) and in
 * the ending (document 29 of outpost_story.bin), the fallback when a picture is missing, and the moving window (its 4:3 shape in the 16:9 painting, both ends, back). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "outpost_story_art.h"
#include "outpost_story.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static uint8_t *load(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc((size_t)size);
    if (d && fread(d, 1, (size_t)size, f) != (size_t)size) { free(d); d = NULL; }
    fclose(f);
    *n = (size_t)size;
    return d;
}

static float near_eq(float a, float b) { return a - b < 1e-3f && b - a < 1e-3f; }

/* the pictures one document shows over its whole scroll, in order, each at most once and never going back */
static void walk(const oi_doc_t *d, unsigned doc, uint32_t avail) {
    unsigned anchor[OSA_PICS];
    const unsigned n = osa_doc_anchors(d, doc, anchor);
    CHECK(n == OSA_PICS);
    for (unsigned k = 1; k < n; k++) CHECK(anchor[k] > anchor[k - 1]);   /* every section is found and the two pictures of a section are apart */
    const float travel = outpost_doc_travel(d);
    int last = -1, seen = 0;
    for (float y = -200.0f; y <= travel + 50.0f; y += 2.0f) {
        const int k = osa_pick(anchor, n, avail, y);
        CHECK(k >= 0 && (avail >> k & 1u));
        CHECK(k >= last);
        if (k != last) seen++;
        last = k;
    }
    CHECK(seen == __builtin_popcount(avail));
    CHECK(osa_pick(anchor, n, avail, -200.0f) == __builtin_ctz(avail));   /* the first picture there is, from the first line */
    CHECK(osa_pick(anchor, n, avail, travel) == 31 - __builtin_clz(avail));   /* the last one at the end */
}

int main(int argc, char **argv) {
    /* the codes */
    char codes[OSA_PICS][OSA_CODE];
    CHECK(osa_doc_codes(0, codes) == 8 && !strcmp(codes[0], "OPEN-1") && !strcmp(codes[7], "OPEN-8"));
    CHECK(osa_doc_codes(29, codes) == 8 && !strcmp(codes[0], "END-1") && !strcmp(codes[7], "END-8"));
    CHECK(osa_doc_codes(1, codes) == 1 && !strcmp(codes[0], "C01"));
    CHECK(osa_doc_codes(27, codes) == 1 && !strcmp(codes[0], "C27"));
    CHECK(osa_doc_codes(28, codes) == 0 && osa_doc_codes(30, codes) == 0 && osa_doc_codes(31, codes) == 0 && osa_doc_codes(~0u, codes) == 0);
    char c[OSA_CODE];
    osa_contract_code(9, c); CHECK(!strcmp(c, "C09"));
    osa_contract_code(0, c); CHECK(!c[0]);
    osa_contract_code(28, c); CHECK(!c[0]);

    /* the opening: every section of the doc is a heading of the text; all pictures, then a few missing */
    walk(&outpost_docs[0], 0, 0xffu);
    walk(&outpost_docs[0], 0, 0x05u);     /* OPEN-1 and OPEN-3 only */
    walk(&outpost_docs[0], 0, 0x80u);     /* OPEN-8 only: shown from the first line */
    {
        unsigned anchor[OSA_PICS];
        osa_doc_anchors(&outpost_docs[0], 0, anchor);
        CHECK(!strcmp(outpost_docs[0].lines[anchor[0]].text, "BASIS, 2554"));
        CHECK(!strcmp(outpost_docs[0].lines[anchor[7]].text, "THE NEW RECRUIT"));
        CHECK(osa_pick(anchor, 8, 0, 0.0f) == -1);
        unsigned one[OSA_PICS] = { 99 };
        CHECK(osa_doc_anchors(&outpost_docs[0], 5, one) == 1 && one[0] == 0);   /* a report: one picture from the first line */
    }

    /* the ending, from the story file */
    if (argc > 2) {
        size_t n = 0;
        uint8_t *bin = load(argv[2], &n);
        static ost_img_t im;
        static ost_doc_t end;
        CHECK(bin && ost_open(&im, bin, n) && ost_load_doc(&im, 29, &end));
        if (bin) {
            walk(&end.doc, 29, 0xffu);
            walk(&end.doc, 29, 0x42u);
            unsigned anchor[OSA_PICS];
            osa_doc_anchors(&end.doc, 29, anchor);
            CHECK(!strcmp(end.doc.lines[anchor[5]].text, "THE CORE"));
            free(bin);
        }
    }

    /* the window: the start at 0, the end after one sweep, the start again after two; a 4:3 screen in a 16:9 painting squeezed to a square */
    const uint16_t a[4] = { 0, 0, 24576, 32768 }, b[4] = { 8192, 0, 24576, 32768 };
    float uv[4];
    osa_window(a, b, 0.0f, uv);
    CHECK(near_eq(uv[0], 0.0f) && near_eq(uv[2], 0.75f) && near_eq(uv[1], 0.0f) && near_eq(uv[3], 1.0f));
    osa_window(a, b, OSA_SWEEP_S, uv);
    CHECK(near_eq(uv[0], 0.25f) && near_eq(uv[2], 1.0f));
    osa_window(a, b, 2.0f * OSA_SWEEP_S, uv);
    CHECK(near_eq(uv[0], 0.0f));
    for (float t = 0.0f; t < 4.0f * OSA_SWEEP_S; t += 0.37f) {
        osa_window(a, b, t, uv);
        CHECK(uv[0] >= 0.0f && uv[2] <= 1.0f && uv[2] > uv[0] && uv[3] > uv[1]);
        CHECK(near_eq((uv[2] - uv[0]) * 16.0f / ((uv[3] - uv[1]) * 9.0f), 4.0f / 3.0f));
    }

    /* the pack */
    if (argc > 1) {
        size_t n = 0;
        uint8_t *d = load(argv[1], &n);
        static osa_pack_t p;
        CHECK(d && osa_parse(d, n < OSA_HEADER_BYTES ? n : OSA_HEADER_BYTES, n, &p) == 0);
        if (d) {
            CHECK(p.count >= 1 && p.count <= OSA_MAX);
            for (unsigned i = 0; i < p.count; i++) {
                const credits_art_row_t *r = &p.row[i];
                CHECK(r->width == 512 && r->height == 512 && r->format == CREDITS_ART_VQ && r->length == 2048u + 256u * 256u);
                CHECK(osa_find(&p, r->name) == (int)i);
                for (int k = 0; k < 2; k++) {   /* every window has the 4:3 shape in the 16:9 painting */
                    const uint16_t *w = k ? r->end : r->start;
                    CHECK(near_eq((float)w[2] * 16.0f / ((float)w[3] * 9.0f), 4.0f / 3.0f) || (float)w[2] * 16.0f / ((float)w[3] * 9.0f) - 4.0f / 3.0f < 0.002f);
                }
                printf("  %s at %u\n", r->name, (unsigned)r->offset);
            }
            CHECK(osa_find(&p, "C99") == -1);
            static osa_pack_t untouched;
            d[0] = 'X';
            CHECK(osa_parse(d, n < OSA_HEADER_BYTES ? n : OSA_HEADER_BYTES, n, &untouched) == -1);
            d[0] = 'D';
            CHECK(osa_parse(d, 16, n, &untouched) == -1 || p.count == 0);   /* a head too short for its table */
            CHECK(osa_parse(d, n < OSA_HEADER_BYTES ? n : OSA_HEADER_BYTES, n - 1, &untouched) == -1);   /* the last picture past the end */
            free(d);
        }
    }
    if (failures) { printf("outpost_story_art_test: %d failures\n", failures); return 1; }
    printf("outpost_story_art_test: ok\n");
    return 0;
}
