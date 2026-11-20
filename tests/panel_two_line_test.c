/* tests/panel_two_line_test <fonts.pak> [dossier.pak dossier_ru.pak rows.tsv]: the panel's two-line rows (Gouache 2026-11-14, OUTPOST profile backstory): panel_row (menu_draw.c) draws a
 * two_line row as list_row_at does: the label alone on line 1 at the full size, the value on line 2 (VALUE_LINE = 16 px lower) right-aligned at PANEL_VALUE_R (288), never cut, the same
 * size as the label, the next row below the second line, in both themes, every choice of the five backstory rows, selected or not. The optional TSV (lang, label, value) is the PT / RU
 * width audit of those rows with the Saira faces: label <= 272 px, value <= 260 px at 100 %. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "menu.h"
#include "menu_draw.h"
#include "outpost_profile.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

typedef struct { int x, base, pct, width; char text[64]; } text_t;
static text_t texts[200]; static int text_count;
static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)argb; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u; (void)argb;
    if (text_count < 200) { text_t *t = &texts[text_count++]; t->x = x; t->base = b; t->pct = pct; t->width = rec_width(NULL, f, s, pct); snprintf(t->text, sizeof t->text, "%s", s); }
}
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL };
static const char *section_name(unsigned s) { return s ? "FINAL" : "BEGINNING"; }
static const text_t *find(const char *s) {
    for (int i = 0; i < text_count; i++) if (!strcmp(texts[i].text, s)) return &texts[i];
    return NULL;
}
static void draw(const menu_t *m) {
    menu_draw_info_t info = { 1, 0, 0, 1, 1, 0, 1234, "v0.55 b1", "", section_name, 0 };
    text_count = 0;
    CHECK(menu_draw_page(&sink, m, &info) == 1);
}

int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1]) != 0) { fprintf(stderr, "usage: panel_two_line_test fonts.pak [dossier.pak dossier_ru.pak rows.tsv]\n"); return 2; }
    static menu_t m;
    int rows_checked = 0;
    for (int theme = 0; theme < 2; theme++)
        for (int f = 0; f < OPS_BACKSTORY; f++)
            for (int pick = 0; pick < OPS_BACKSTORY_CHOICES; pick++)
                for (int selected = 0; selected < 2; selected++) {
                    menu_init(&m);
                    m.theme = theme;
                    m.page = PAGE_OP_PROFILE;
                    m.op.flags = OPS_F_CREATED; m.op.char_id = 0xABCDu; memset(m.op.tag, 0, sizeof m.op.tag); strcpy(m.op.tag, "QA");
                    m.op.backstory[f] = (uint8_t)pick;
                    const int other = f ? f - 1 : 1;   /* an unselected draw: the neighbour is under the cursor, so this row stays in the window */
                    m.profile_row = selected ? PROFILE_FIELD0 + f : PROFILE_FIELD0 + other;
                    draw(&m);
                    const text_t *label = find(opp_field_names[f]), *value = find(opp_choices[f][pick]), *tag = find(opp_field_names[other]);   /* tag: any other label of the page, the size reference */
                    if (!(label && value && tag)) printf("MISS theme %d f %d pick %d sel %d: label %d value %d ref %d\n", theme, f, pick, selected, label != NULL, value != NULL, tag != NULL);
                    CHECK(label && value && tag);
                    if (!label || !value || !tag) continue;
                    rows_checked++;
                    CHECK(value->base == label->base + 16);                   /* the value one VALUE_LINE under its label */
                    CHECK(value->x + value->width == 288);                     /* right-aligned at PANEL_VALUE_R */
                    CHECK(label->x == 16);                                      /* the label at PANEL_TEXT_X */
                    CHECK(label->pct == tag->pct && value->pct == label->pct); /* never shrunk: the same size as an ordinary row's label */
                    CHECK(!strstr(value->text, "...") && !strstr(label->text, "..."));   /* never cut */
                    if (f + 1 < OPS_BACKSTORY) {                                /* the next backstory row starts below the value line */
                        const text_t *next = find(opp_field_names[f + 1]);
                        if (next) CHECK(next->base >= value->base + 4);
                    }
                }
    CHECK(rows_checked == 2 * OPS_BACKSTORY * OPS_BACKSTORY_CHOICES * 2);   /* every draw found its label, its value and a reference label */
    printf("panel_two_line_test: %d backstory draws checked (2 themes, selected and not)\n", rows_checked);

    if (argc > 4 && font_dossier_load(argv[2]) == 0) {   /* the PT / RU audit (the translator re-fits what is over) */
        FILE *tsv = fopen(argv[4], "r");
        char line[512];
        int over = 0, over_en = 0, total = 0;
        const char *loaded = argv[2];
        while (tsv && fgets(line, sizeof line, tsv)) {
            char *lang = strtok(line, "\t"), *label = strtok(NULL, "\t"), *value = strtok(NULL, "\t\r\n");
            if (!lang || !label || !value) continue;
            const char *want = !strcmp(lang, "ru") ? argv[3] : argv[2];
            if (want != loaded) { if (font_dossier_load(want) != 0) continue; loaded = want; }
            const int lw = font_width_scaled(FONT_DOSSIER_TEXT, label, 100), vw = font_width_scaled(FONT_DOSSIER_TEXT, value, 100);
            total++;
            if (lw > 272 || vw > 260) { over++; if (!strcmp(lang, "en")) over_en++; printf("OVER %s %-24s %3d px | %-34s %3d px\n", lang, label, lw, value, vw); }
        }
        if (tsv) fclose(tsv);
        printf("backstory width audit (Saira, 100 %%, label <= 272, value <= 260): %d of %d over\n", over, total);
        CHECK(total > 0);
        CHECK(over_en == 0);   /* English must fit; PT and RU are listed, the translator re-fits what is over */
    }
    if (failures) { printf("panel_two_line_test: %d failures\n", failures); return 1; }
    printf("panel_two_line_test: ok\n");
    return 0;
}
