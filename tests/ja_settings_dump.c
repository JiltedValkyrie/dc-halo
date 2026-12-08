/* tests/ja_settings_dump <dossier_fonts_ja.pak> <lang_ja.bin>: every text the Japanese SETTINGS pages draw (F-JA-SETTINGS-PAKS, tools/assets/ja_settings_paks.py).
 * Each page is drawn through a recording sink with the Japanese menu table in, with the cursor on every row and every value of the row stepped through with the right
 * arrow (menu_update, the way the player does it); each text that reaches the sink goes out as "T <page>/<font row> <hex of its bytes>" (the row: font_id_t FONT_DOSSIER_TITLE, TEXT or SMALL).
 * Only the pages the pause can open (level.c pause_pak_group): the first-start questions (theme, scheme, experience) are asked from the main menu, which has the whole pak. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "controls.h"
#include "font.h"
#include "lang.h"
#include "menu.h"
#include "menu_draw.h"
#include "menu_sink_frame.h"

static const char *label;

static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)argb; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) {
    (void)u;
    int p = pct;
    const font_id_t id = menu_page_font(f, &p);
    return font_width_scaled(id, s, p);
}
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u; (void)x; (void)b; (void)argb;
    if (!s[0]) return;
    int p = pct;
    printf("T %s/%d ", label, (int)menu_page_font(f, &p));
    for (const unsigned char *c = (const unsigned char *)s; *c; c++) printf("%02x", *c);
    printf("\n");
}
static void rec_glow(void *u, int x, int y, int w, int h) { (void)u; (void)x; (void)y; (void)w; (void)h; }
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, rec_glow, NULL, NULL, NULL };
static const char *section_name(unsigned s) { return s == 0 ? "BEGINNING" : "FINAL"; }

static uint64_t now = 100000;
static void draw(const menu_t *m, const char *name) {
    menu_draw_info_t info = { 1, 1, 1, 1, 1, 0, 1000, "v1.00 b99", "", section_name, 0 };
    label = name;
    menu_draw_page(&sink, m, &info);
}

static void fresh(menu_t *m, menu_page_t page, int theme, int wide) {
    menu_init(m);
    if (wide) m->video.res_index = VIDEO_RES_WIDE;
    m->page = page; m->theme = theme; m->campaign_active = 1;
}

/* the page, the cursor on row `row` (set directly), the right arrow pressed `steps` times with a draw after each; the page is left alone when it changes */
static void walk(const char *name, menu_page_t page, int theme, int wide, int rows, int *rowvar_off, int steps, int scheme, int run, void (*setup)(menu_t *)) {
    for (int row = 0; row < rows; row++) {
        menu_t m;
        fresh(&m, page, theme, wide);
        m.run_active = (uint8_t)run;
        m.controls.scheme = scheme;
        if (setup) setup(&m);
        *(int *)((char *)&m + *rowvar_off) = row;
        draw(&m, name);
        for (int s = 0; s < steps; s++) {
            now += 1000;
            menu_update(&m, INPUT_RIGHT, now);
            menu_update(&m, 0, now + 10);
            if (m.page != page) break;
            draw(&m, name);
        }
    }
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: ja_settings_dump dossier_fonts_ja.pak lang_ja.bin\n"); return 2; }
    if (font_dossier_load(argv[1]) != 0) { fprintf(stderr, "no ja pak\n"); return 2; }
    mw_dossier_loaded = 1;
    lang_offered |= 1u << LANG_JA;
    lang_set(LANG_JA);
    FILE *f = fopen(argv[2], "rb");
    if (!f) { fprintf(stderr, "no table\n"); return 2; }
    static uint32_t table[32768];
    const size_t n = fread(table, 1, sizeof table, f);
    fclose(f);
    if (lang_use(table, n) != 0) { fprintf(stderr, "not a table\n"); return 2; }

    static const int ROW_SETTINGS = offsetof(menu_t, settings_row), ROW_CONTROLS = offsetof(menu_t, controls_row), ROW_AUDIO = offsetof(menu_t, audio_row),
                     ROW_CONSOLE = offsetof(menu_t, console_row), ROW_VIDEO = offsetof(menu_t, video_row), ROW_REMAP = offsetof(menu_t, remap_row);
    for (int wide = 0; wide < 2; wide++)
        for (int theme = 0; theme < 2; theme++) {
            for (int run = 0; run < 2; run++) {
                int off = ROW_SETTINGS;
                walk("SETTINGS", PAGE_SETTINGS, theme, wide, SETTINGS_ROWS_ALL, &off, 3, 0, run, NULL);
            }
            for (int scheme = 0; scheme < CONTROLS_SCHEMES; scheme++) {
                int off = ROW_CONTROLS;
                char cn[24], rn[24];
                snprintf(cn, sizeof cn, "CONTROLS%d", scheme); snprintf(rn, sizeof rn, "REMAP%d", scheme);
                walk(cn, PAGE_CONTROLS, theme, wide, CONTROLS_ROWS, &off, 8, scheme, 0, NULL);
                off = ROW_REMAP;
                walk(rn, PAGE_REMAP, theme, wide, REMAP_ROWS, &off, 3, scheme, 0, NULL);
            }
            for (int scheme = 0; scheme < CONTROLS_SCHEMES; scheme++) {   /* BUTTON GUIDE: the scheme's bindings */
                menu_t m;
                fresh(&m, PAGE_GUIDE, theme, wide);
                m.controls.scheme = scheme;
                draw(&m, "GUIDE");
            }
            for (int pop = 1; pop <= 2; pop++) {   /* the FILTER note cards on the VIDEO page */
                menu_t m;
                fresh(&m, PAGE_VIDEO, theme, wide);
                m.filter_pop = (uint8_t)(pop == 1 ? VIDEO_CRT_TV : VIDEO_CRT_GRAMPA); m.filter_pop_at = now;
                draw(&m, "VIDEO0");
            }
            { int off = ROW_AUDIO; walk("AUDIO", PAGE_AUDIO, theme, wide, AUDIO_ROWS, &off, 12, 0, 0, NULL); }
            { int off = ROW_CONSOLE; walk("CONSOLE", PAGE_CONSOLE, theme, wide, CONSOLE_ROWS, &off, 4, 0, 0, NULL); }
            for (int tab = 0; tab < VIDEO_TABS; tab++)
                for (int row = 0; row < video_tab_row_count[tab]; row++) {
                    menu_t m;
                    char vn[24];
                    snprintf(vn, sizeof vn, "VIDEO%d", tab);
                    fresh(&m, PAGE_VIDEO, theme, wide);
                    m.video_tab = tab; m.video_row = row;
                    draw(&m, vn);
                    for (int s = 0; s < 14; s++) {
                        now += 1000;
                        menu_update(&m, INPUT_RIGHT, now);
                        menu_update(&m, 0, now + 10);
                        if (m.page != PAGE_VIDEO) break;
                        draw(&m, vn);
                    }
                }
            {   /* the cards and sub-pages reached by A */
                static const menu_page_t cards[] = { PAGE_DEFAULTS_CONFIRM, PAGE_VIDEO_CONFIRM, PAGE_VMU, PAGE_WIDE_TEST };
                static const char *const names[] = { "DEFAULTS", "VIDEO_CONFIRM", "VMU", "WIDE_TEST" };
                for (unsigned c = 0; c < sizeof cards / sizeof *cards; c++)
                    for (int choice = 0; choice < 2; choice++)
                        for (int row = 0; row < 5; row++) {
                            menu_t m;
                            fresh(&m, cards[c], theme, wide);
                            m.defaults_choice = choice; m.video_confirm_choice = choice; m.wide_choice = choice; m.scheme_warn_choice = choice;
                            m.vmu_row = row; m.video_confirm = row & 1;
                            draw(&m, names[c]);
                        }
            }
        }
    return 0;
}
