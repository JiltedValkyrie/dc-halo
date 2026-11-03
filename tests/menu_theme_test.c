/* F-THEME-DOSSIER: after a DOSSIER menu page the shared widgets are FEET FIRST again (FIREFIGHT, gallery, credits, intro call them), the wash stays the page's */
#include <stdio.h>
#include <string.h>
#include "font.h"
#include "menu_draw.h"
#include "menu_sink_frame.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "failed: %s\n", #c); return 1; } } while (0)

int main(int argc, char **argv) {
    static uint16_t frame[640 * 480];
    static menu_t m;
    if (argc < 2 || font_load(argv[1]) != 0) return 2;
    menu_frame_t shown = { frame, 640, 480, 0, 0, 0, 0, 0 };
    mw_sink_t sink;
    menu_frame_sink(&sink, &shown);
    menu_draw_info_t info;
    memset(&info, 0, sizeof(info));
    menu_init(&m);
    m.page = PAGE_MAIN;
    m.theme = 1;
    CHECK(menu_draw_page(&sink, &m, &info));
    CHECK(mw_theme->rules == 0 && mw_wash_theme->rules == 1);
    m.page = PAGE_THEME_ASK; m.theme = 0; m.theme_row = 1;
    CHECK(menu_draw_page(&sink, &m, &info));
    CHECK(mw_theme->rules == 0 && mw_wash_theme->rules == 1);   /* the highlighted row is the preview */
    m.page = PAGE_MAIN;
    CHECK(menu_draw_page(&sink, &m, &info));
    CHECK(mw_wash_theme->rules == 0);
    puts("menu_theme_test: ok");
    return 0;
}
