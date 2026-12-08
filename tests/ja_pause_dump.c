/* tests/ja_pause_dump <dossier_fonts_ja.pak> <lang_ja.bin>: every text the Japanese pause pages really draw (#522 follow-up, tools/assets/ja_pause_paks.py).
 * The pages are drawn through a recording sink with the Japanese menu table in and the Japanese menu pak's widths, in every state a page has, and each text that reaches the
 * sink goes out as "T <page>/<font row> <hex of its bytes>" (the row: font_id_t FONT_DOSSIER_TITLE, TEXT or SMALL). Two texts of the pause card are level text, not menu text (the OBJECTIVE line, the SAVE result): they are drawn through
 * the HUD's own glyphs (menu_sink_hud.c), so they carry a marker here and the dump leaves them out. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "lang.h"
#include "menu.h"
#include "menu_draw.h"
#include "menu_sink_frame.h"

#define MARK_OBJECTIVE "@@OBJECTIVE@@"
#define MARK_SAVE "@@SAVE@@"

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
    if (!s[0] || strstr(s, MARK_OBJECTIVE) || strstr(s, MARK_SAVE)) return;
    int p = pct;
    printf("T %s/%d ", label, (int)menu_page_font(f, &p));
    for (const unsigned char *c = (const unsigned char *)s; *c; c++) printf("%02x", *c);
    printf("\n");
}
static void rec_glow(void *u, int x, int y, int w, int h) { (void)u; (void)x; (void)y; (void)w; (void)h; }
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, rec_glow, NULL, NULL, NULL };
static const char *section_name(unsigned s) { return s == 0 ? "BEGINNING" : "FINAL"; }

static void draw(const menu_t *m, const char *name, int level_paused) {
    menu_draw_info_t info = { 1, 1, level_paused, 1, 1, 0, 1000, "v1.00 b99", "", section_name, 0 };
    label = name;
    menu_draw_page(&sink, m, &info);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: ja_pause_dump dossier_fonts_ja.pak lang_ja.bin\n"); return 2; }
    if (font_dossier_load(argv[1]) != 0) { fprintf(stderr, "no ja pak\n"); return 2; }
    mw_dossier_loaded = 1;
    lang_offered |= 1u << LANG_JA;   /* the build takes -DLANG_DISABLED_MASK=0u: Japanese is in; lang_get() reads JA (the wraps cut between whole characters) */
    lang_set(LANG_JA);
    FILE *f = fopen(argv[2], "rb");
    if (!f) { fprintf(stderr, "no table\n"); return 2; }
    static uint32_t table[32768];
    const size_t n = fread(table, 1, sizeof table, f);
    fclose(f);
    if (lang_use(table, n) != 0) { fprintf(stderr, "not a table\n"); return 2; }

    menu_t m;
    for (int wide = 0; wide < 2; wide++)
        for (int theme = 0; theme < 2; theme++)
            for (int row = 0; row < PAUSE_ROWS; row++)
                for (int confirm = 0; confirm <= PAUSE_ROWS; confirm++) {
                    if (confirm == 1) continue;   /* menu.h: 0 none, 2..PAUSE_ROWS the row asked about (+1) */
                    for (int yes = 0; yes < 2; yes++)
                        for (int nockpt = 0; nockpt < 2; nockpt++)
                            for (int extra = 0; extra < 4; extra++) {
                                menu_init(&m);
                                if (wide) m.video.res_index = VIDEO_RES_WIDE;
                                m.page = PAGE_PAUSE; m.theme = theme; m.campaign_active = 1;
                                m.pause_row = row; m.pause_confirm = confirm; m.pause_confirm_yes = yes; m.pause_no_checkpoint = nockpt;
                                if (extra & 1) snprintf(m.objective, sizeof(m.objective), "%s", MARK_OBJECTIVE);
                                if (extra & 2) { snprintf(m.pause_save_result, sizeof(m.pause_save_result), "%s", MARK_SAVE); m.pause_save_failed = (uint8_t)(row & 1); }
                                if (extra == 3) m.pause_save = 2;
                                draw(&m, "PAUSE", 1);
                            }
                }
    return 0;
}
