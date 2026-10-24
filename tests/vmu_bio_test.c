/* Host test of the VMU bio scroller: src/vmu_bio.h (word wrap, the scroll schedule), src/vmu_font.h (a glyph for every character of every bio) and the
 * generated src/gallery_bios.inc. Built by tests/test_vmu_bio.py. */
#include <stdio.h>
#include <string.h>

#include "gallery_bios.h"
#include "vmu_bio.h"
#include "vmu_font.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

int main(void) {
    vmu_bio_t b;
    /* the wrap: 12 columns, words kept whole, a longer word cut, a blank line and the hint at the end */
    int n = vmu_bio_wrap(&b, "SPARTAN-II SUPER SOLDIER IN MJOLNIR ARMOR.", NULL);
    CHECK(n >= 5, "wrapped lines %d", n);
    CHECK(!strcmp(b.line[0], "SPARTAN-II") && !strcmp(b.line[1], "SUPER") && !strcmp(b.line[2], "SOLDIER IN") && !strcmp(b.line[3], "MJOLNIR"),
          "words kept whole: '%s' '%s' '%s' '%s'", b.line[0], b.line[1], b.line[2], b.line[3]);
    CHECK(!strcmp(b.line[n - 3], "") && !strcmp(b.line[n - 2], "PUSH Y TO") && !strcmp(b.line[n - 1], "TOGGLE HUD"), "a blank line, then the hint, ends the text");
    n = vmu_bio_wrap(&b, "AAAAAAAAAAAAAAAAAAAAAAAAB CD", NULL);
    CHECK(!strcmp(b.line[0], "AAAAAAAAAAAA") && !strcmp(b.line[1], "AAAAAAAAAAAA") && !strcmp(b.line[2], "B CD"), "a long word is cut at 12 (%s | %s | %s)", b.line[0], b.line[1], b.line[2]);
    n = vmu_bio_wrap(&b, "  TWO   SPACES  ", NULL);
    CHECK(!strcmp(b.line[0], "TWO SPACES"), "spaces collapse (%s)", b.line[0]);
    n = vmu_bio_wrap(&b, "", NULL);
    CHECK(n == 3 && !strcmp(b.line[1], "PUSH Y TO"), "an empty bio is the hint alone (%d)", n);
    n = vmu_bio_wrap(&b, NULL, NULL);
    CHECK(n == 3, "NULL like empty");
    /* the hint names the real button (user 2026-10-24): a hold, a plain push, a long name wrapped, the lines never over 12 */
    n = vmu_bio_hint(&b, "Y");
    CHECK(n == 2 && !strcmp(b.line[0], "PUSH Y TO") && !strcmp(b.line[1], "TOGGLE HUD"), "Y: %s | %s", b.line[0], b.line[1]);
    n = vmu_bio_hint(&b, "HOLD A");
    CHECK(n == 2 && !strcmp(b.line[0], "HOLD A TO") && !strcmp(b.line[1], "TOGGLE HUD"), "HOLD A: %s | %s", b.line[0], b.line[1]);
    n = vmu_bio_hint(&b, "HOLD D-PAD DOWN");
    CHECK(n <= 4, "a long name takes %d lines", n);
    for (int k = 0; k < b.count; k++) CHECK(strlen(b.line[k]) <= VMU_BIO_COLS, "a line of %zu", strlen(b.line[k]));
    n = vmu_bio_wrap(&b, "HELLO", "WHEEL");
    CHECK(!strcmp(b.line[n - 3], "PUSH WHEEL") && !strcmp(b.line[n - 2], "TO TOGGLE") && !strcmp(b.line[n - 1], "HUD"), "the bio's hint names the button: %s | %s | %s", b.line[n - 3], b.line[n - 2], b.line[n - 1]);

    /* the schedule: hold 2 s, a line every 0.9 s, hold at the end, loop */
    CHECK(vmu_bio_offset(3, 12345) == 0 && vmu_bio_offset(4, 99999) == 0, "a text that fits does not move");
    const int lines = 14;   /* 10 steps */
    CHECK(vmu_bio_offset(lines, 0) == 0 && vmu_bio_offset(lines, 1999) == 0, "the first 4 lines hold for 2 s");
    CHECK(vmu_bio_offset(lines, 2000) == 1 && vmu_bio_offset(lines, 2899) == 1 && vmu_bio_offset(lines, 2900) == 2, "then one line per 0.9 s");
    CHECK(vmu_bio_offset(lines, 2000 + 9 * 900) == 10, "the last line reaches the bottom after the last step");
    const uint32_t loop = 2000 + 10 * 900 + 2000;
    CHECK(vmu_bio_offset(lines, loop - 1) == 10 && vmu_bio_offset(lines, loop) == 0, "the end holds, then it loops from the top");
    CHECK(vmu_bio_offset(lines, loop * 7 + 2100) == 1, "and loops again");
    /* writes: at 30 fps over a long time, the offset changes at most once per 0.9 s and never goes backwards but at the loop */
    int changes = 0, last = 0;
    uint32_t last_change = 0;
    int min_gap_ok = 1;
    for (uint32_t t = 0; t < 3 * loop; t += 33) {
        const int o = vmu_bio_offset(lines, t);
        if (o != last) {
            changes++;
            if (o != 0 && t - last_change < VMU_BIO_STEP_MS - 33 && last_change) min_gap_ok = 0;
            last_change = t;
            last = o;
        }
    }
    CHECK(min_gap_ok && changes == 3 * 11 - 1, "one write per step: %d changes in three loops (10 steps and the jump back each; the last jump is past the window)", changes);
    CHECK((double)changes / (3.0 * loop / 1000.0) <= 1.1, "at most 1.1 writes a second (%f)", (double)changes / (3.0 * loop / 1000.0));

    /* the bios: every character has a glyph, every line fits in 12 after wrapping, no bio needs more than VMU_BIO_LINES */
    int bios = 0, longest = 0;
    for (size_t i = 0; i < sizeof(gallery_bios) / sizeof(gallery_bios[0]); i++) {
        bios++;
        for (const char *p = gallery_bios[i].bio; *p; p++) CHECK(vmu_font_has(*p), "%s: no glyph for '%c'", gallery_bios[i].label, *p);
        for (const char *p = gallery_bios[i].label; *p; p++) CHECK(vmu_font_has(*p), "label %s: no glyph for '%c'", gallery_bios[i].label, *p);
        const int lines_used = vmu_bio_wrap(&b, gallery_bios[i].bio, "HOLD D-PAD DOWN");
        if (lines_used > longest) longest = lines_used;
        CHECK(lines_used < VMU_BIO_LINES, "%s: %d lines (the text was cut)", gallery_bios[i].label, lines_used);
        for (int k = 0; k < b.count; k++) CHECK(strlen(b.line[k]) <= VMU_BIO_COLS, "%s: a line of %zu", gallery_bios[i].label, strlen(b.line[k]));
    }
    CHECK(bios >= 58, "%d bios", bios);
    CHECK(gallery_bio_of("MASTER CHIEF") != NULL && gallery_bio_of("NOT AN ENTRY") == NULL, "lookup by label");
    for (char c = 'A'; c <= 'Z'; c++) CHECK(vmu_font_has(c), "glyph %c", c);
    for (char c = '0'; c <= '9'; c++) CHECK(vmu_font_has(c), "glyph %c", c);
    for (const char *p = ".,-'!?:()/"; *p; p++) CHECK(vmu_font_has(*p), "glyph %c", *p);
    printf("vmu_bio: %d bios, the longest %d lines (%.1f s a loop)\n", bios, longest, (double)(2000 + (longest - 4) * 900 + 2000) / 1000.0);
    if (failures) { printf("vmu_bio_test: %d failures\n", failures); return 1; }
    printf("vmu_bio_test: ok\n");
    return 0;
}
