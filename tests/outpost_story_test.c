/* tests/outpost_story_test <fonts.pak> <fixture.bin> <story.bin>: src/outpost_story.h (OUTPOST's packed story texts and their loader).
 * fixture.bin: a small hand written file (tests/test_outpost_story.py packs it): the loader, the unlock rules, the short texts, bad files.
 * story.bin: the real texts (the text files under tools/assets/outpost_story): the opening equals the one in outpost_intro_text.c, the 27 reports, the tie-in, the ending and the bridge exist and open with the right bits,
 * every line fits the reader's column (with {TAG} as WWW) and every short text the chat panel, with the real fonts. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "firefight_chat.h"
#include "outpost_story.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = (uint8_t *)malloc(*n + 1);
    if (d && fread(d, 1, *n, f) != *n) { free(d); d = NULL; }
    fclose(f);
    return d;
}
static int px(const char *s) { return font_width_scaled(FONT_SMALL, s, 100); }

int main(int argc, char **argv) {
    if (argc < 4 || font_load(argv[1]) != 0) { printf("usage: outpost_story_test fonts.pak fixture.bin story.bin\n"); return 2; }
    size_t fn = 0, sn = 0;
    uint8_t *fb = slurp(argv[2], &fn), *sb = slurp(argv[3], &sn);
    CHECK(fb && sb);
    if (!fb || !sb) return 2;

    /* ---- the loader on the fixture ---- */
    ost_img_t fx;
    static ost_doc_t doc;
    CHECK(ost_open(&fx, fb, fn) && fx.entries == 6);
    CHECK(ost_load_doc(&fx, 0, &doc) && !strcmp(doc.doc.title, "OPENING") && doc.doc.count == 3 && doc.doc.unlock_bit == OI_ALWAYS && doc.unlock_mask == 0);
    CHECK(doc.doc.lines[0].kind == OI_HEADER && !strcmp(doc.doc.lines[0].text, "THE FIRST") && doc.doc.lines[1].kind == OI_BLANK && doc.doc.lines[2].kind == OI_TEXT && !strcmp(doc.doc.lines[2].text, "Hello, {TAG}."));
    char line[64];
    outpost_doc_line(&doc.doc, 2, "ab7", 1, line, sizeof(line));
    CHECK(!strcmp(line, "Hello, AB7."));   /* the reader's placeholders work on a loaded document */
    CHECK(ost_load_doc(&fx, OST_DOC_REPORT(6), &doc) && doc.unlock_mask == 1u << 5 && doc.doc.unlock_bit == 5 && !strcmp(doc.doc.title, "SIMULATION REPORT"));
    CHECK(ost_doc_unlocked(&doc, 1u << 5) && !ost_doc_unlocked(&doc, 1u << 4) && !ost_doc_unlocked(&doc, 0));
    CHECK(ost_load_doc(&fx, OST_DOC_TIE_IN, &doc) && doc.unlock_mask == 0 && doc.doc.unlock_bit == OI_ALWAYS && ost_doc_unlocked(&doc, 0));   /* no bit: always readable */
    CHECK(ost_load_doc(&fx, OST_DOC_ENDING, &doc) && doc.unlock_mask == 1u << 26 && doc.doc.unlock_bit == 26);
    CHECK(ost_doc_unlocked(&doc, 1u << 26) && !ost_doc_unlocked(&doc, 0x3ffffffu) && !ost_doc_unlocked(&doc, 0));
    CHECK(!ost_load_doc(&fx, 7, &doc) && !ost_load_doc(&fx, 31, &doc) && !ost_load_doc(&fx, OST_DOC_BRIDGE, &doc));
    const char *s[3];
    CHECK(ost_brief(&fx, 1, s) == 2 && !strcmp(s[0], "OUTPOST CALLING.") && !strcmp(s[1], "TEN WAVES."));
    CHECK(ost_brief(&fx, 0, s) == 0 && ost_brief(&fx, 2, s) == 0 && ost_brief(&fx, 28, s) == 0);
    CHECK(ost_debrief(&fx, 1, s) == 2 && !strcmp(s[1], "MOVE ON."));
    CHECK(ost_debrief(&fx, 0, s) == 0 && ost_debrief(&fx, 2, s) == 0 && ost_debrief(&fx, 28, s) == 0);
    /* the documents that a first clear opens (the chain mask: contract n = bit n - 1) */
    unsigned ids[2];
    CHECK(ost_opened_by(0, 1u << 4, ids) == 1 && ids[0] == 5);
    CHECK(ost_opened_by(1u << 4, 1u << 4, ids) == 0);
    CHECK(ost_opened_by(0, 1u << 13, ids) == 2 && ids[0] == 14 && ids[1] == OST_DOC_BRIDGE);   /* contract 14 opens the bridge page too */
    CHECK(ost_opened_by(1u << 13, (1u << 13) | (1u << 14), ids) == 1 && ids[0] == 15);          /* the bridge only once */
    CHECK(ost_opened_by(0, 1u << 26, ids) == 2 && ids[0] == 27 && ids[1] == OST_DOC_ENDING);
    CHECK(ost_opened_by(1u << 26, 0x7ffffffu, ids) == 2 && ids[0] == 1 && ids[1] == OST_DOC_BRIDGE);   /* the ending only once; the rest of the mask opens its reports one at a time (the first and the bridge page here) */
    CHECK(ost_opened_by(0, 0xf8000000u, ids) == 0);         /* bits past the 27 open nothing */
    CHECK(OST_DOC_REPORT(1) == 1 && OST_DOC_REPORT(27) == 27 && OST_DOC_TIE_IN == 28 && OST_DOC_ENDING == 29 && OST_DOC_BRIDGE == 30);
    /* bad files */
    ost_img_t bad;
    CHECK(!ost_open(&bad, fb, 8) && !ost_open(&bad, NULL, 100));
    {
        uint8_t *c = (uint8_t *)malloc(fn);
        memcpy(c, fb, fn); c[0] = 'X';
        CHECK(!ost_open(&bad, c, fn));
        memcpy(c, fb, fn); c[4]++;
        CHECK(!ost_open(&bad, c, fn));                                    /* the entry count no longer matches the pool offset */
        memcpy(c, fb, fn);
        uint8_t t[16]; memcpy(t, c + 12, 16); memcpy(c + 12, c + 28, 16); memcpy(c + 28, t, 16);
        CHECK(!ost_open(&bad, c, fn));                                    /* entries out of order */
        memcpy(c, fb, fn);
        c[12 + 4] = 0xff; c[12 + 5] = 0x7f;                                /* a line count far past the file */
        CHECK(!ost_open(&bad, c, fn));
        free(c);
    }

    /* ---- the real texts ---- */
    ost_img_t st;
    CHECK(ost_open(&st, sb, sn));
    if (st.entries) {
        static ost_doc_t d;
        /* the opening is the one in outpost_intro_text.c, line by line */
        CHECK(ost_load_doc(&st, OST_DOC_OPENING, &d) && d.doc.count == outpost_docs[0].count && !strcmp(d.doc.title, outpost_docs[0].title));
        for (unsigned i = 0; i < d.doc.count && i < outpost_docs[0].count; i++)
            CHECK(d.doc.lines[i].kind == outpost_docs[0].lines[i].kind && !strcmp(d.doc.lines[i].text, outpost_docs[0].lines[i].text));
        int widest = 0, total_lines = 0;
        for (unsigned id = 0; id < 32; id++) {
            if (!ost_load_doc(&st, id, &d)) continue;
            const int report = id >= 1 && id <= OST_CONTRACTS;
            if (report) CHECK(d.unlock_mask == 1u << (id - 1));
            if (id == OST_DOC_ENDING) CHECK(d.unlock_mask == 1u << 26);
            if (id == OST_DOC_BRIDGE) CHECK(d.unlock_mask == 1u << 13);
            if (id == OST_DOC_OPENING || id == OST_DOC_TIE_IN) CHECK(d.unlock_mask == 0);
            CHECK(d.doc.count >= 1 && d.doc.count <= OST_MAX_LINES);
            CHECK(px(d.doc.title) <= 300);
            for (unsigned i = 0; i < d.doc.count; i++) {
                const char *tags[6] = { "WWWW", "iii", "", "HALO", "CUM1", "ANAL" };   /* the last three answer the pick lines (impressive, inappropriate, banned) */
                for (int t = 0; t < 6; t++)
                    for (int f = 0; f < 2; f++) {
                        outpost_doc_line(&d.doc, i, tags[t], f, line, sizeof(line));
                        if (d.doc.lines[i].kind == OI_TEXT) {
                            const int w = px(line);
                            if (w > widest) widest = w;
                            if (w > CREDITS_COLUMN_W && t == 0 && f == 0) printf("  wide (%d px): [%s]\n", w, line);
                            CHECK(w <= CREDITS_COLUMN_W);
                            CHECK(strlen(line) <= 34);
                        }
                        CHECK(!strchr(line, '{') && !strchr(line, '}'));
                    }
                total_lines++;
            }
        }
        printf("  story: %d document lines, widest %d px of %d\n", total_lines, widest, CREDITS_COLUMN_W);
        /* every contract has its report, its debrief and its briefing; the other documents exist */
        for (unsigned n = 1; n <= OST_CONTRACTS; n++) {
            const char *b[3], *s2[3];
            CHECK(ost_brief(&st, n, b) == 2 && ost_debrief(&st, n, s2) == 2);
            for (int i = 0; i < 2; i++) CHECK(strlen(b[i]) <= FFB_LINE_MAX && px(b[i]) <= FFC_PANEL_W - 12 && strlen(s2[i]) <= FFB_LINE_MAX && px(s2[i]) <= FFC_PANEL_W - 12);
            CHECK(ost_load_doc(&st, OST_DOC_REPORT(n), &d) && d.unlock_mask == 1u << (n - 1) && d.doc.count >= 20 && d.doc.lines[0].kind == OI_HEADER);
        }
        CHECK(ost_load_doc(&st, OST_DOC_TIE_IN, &d) && d.doc.count >= 20);
        CHECK(ost_load_doc(&st, OST_DOC_ENDING, &d) && d.doc.count >= 40);
        CHECK(ost_load_doc(&st, OST_DOC_BRIDGE, &d) && d.doc.count >= 8);
        /* no two reports are the same text */
        for (unsigned n = 2; n <= OST_CONTRACTS; n++) {
            ost_doc_t r, q;
            ost_load_doc(&st, n, &r);
            for (unsigned o = 1; o < n; o++) {
                ost_load_doc(&st, o, &q);
                int same = q.doc.count == r.doc.count;
                for (unsigned i = 0; same && i < q.doc.count; i++) same = !strcmp(q.doc.lines[i].text, r.doc.lines[i].text);
                CHECK(!same);
            }
        }
    }

    free(fb);
    free(sb);
    if (failures) { printf("outpost_story_test: %d failures\n", failures); return 1; }
    printf("outpost_story_test: ok\n");
    return 0;
}
