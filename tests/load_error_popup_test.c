/* tests/load_error_popup_test <fonts.pak>: a failed level load (her a30_a boot, 2026-10-25: "Level a30_a failed: Out of RAM: render buffers 11 K...") is a pop-up, not a footer line: the whole text wrapped over
 * as many lines as it needs (never "..."), COULD NOT LOAD LEVEL, a lit OK; A / ENTER / START / B dismiss it and nothing else reaches the page behind; the footer no longer carries the error. The sink measures
 * with the real fonts (font.h), as the game and menu_overlap_test do. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "menu.h"
#include "version.h"   /* F-MP-VERSION: the shown line takes its number from version.h */
#include "menu_draw.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "load_error_popup check failed at line %d: %s\n", __LINE__, #c); return 2; } } while (0)

static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
typedef struct { int x, w, base; char text[200]; } shown_t;
static shown_t shown[256];
static int shown_n;
static void s_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)argb; }
static int s_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void s_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)argb;
    if (shown_n < 256) { shown_t *t = &shown[shown_n++]; t->x = x; t->base = b; t->w = s_width(u, f, s, pct); snprintf(t->text, sizeof(t->text), "%s", s); }
}
static const char *section_name(unsigned s) { return s ? "FINAL" : "BEGINNING"; }
static const char *const version = "v0.3.11 Build 598 (37f61ba)";   /* halo_version_string(): the hash stays in the serial log */
static const char *const shown_version = "v" HALO_VERSION_SHOWN(HALO_VERSION_MAJOR, HALO_VERSION_MINOR, HALO_VERSION_PATCH) " b598";   /* menu_draw.c version_text: what the page draws, "v0.55 b598" (F-MP-VERSION: version.h's percent, the string's build number) */
static const char *const full = "Level a30_a failed: Out of RAM: render buffers 11 KB free, 283 KB needed";

static void draw(const menu_t *m, int controller) {
    mw_sink_t sink = { NULL, s_rect, s_text, s_width, NULL, NULL, NULL, NULL };
    menu_draw_info_t info = { controller, 0, 0, 1, 1, 0, 1000, version, "", section_name, 0 };
    shown_n = 0;
    menu_draw_page(&sink, m, &info);
}
static const shown_t *find(const char *needle) {
    for (int i = 0; i < shown_n; i++) if (strstr(shown[i].text, needle)) return &shown[i];
    return NULL;
}

/* the letters of the message as drawn: the popup's body lines start at the card's text edge (x 136) and sit between the title and the button */
static int body_letters(void) {
    int n = 0;
    for (int i = 0; i < shown_n; i++)
        if (shown[i].x == (640 - 440) / 2 + 24 && strcmp(shown[i].text, "COULD NOT LOAD LEVEL")) for (const char *c = shown[i].text; *c; c++) if (*c != ' ') n++;
    return n;
}
static int letters_of(const char *s) {
    int n = 0;
    for (; *s; s++) if (*s != ' ') n++;
    return n;
}

int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1]) != 0) { fprintf(stderr, "usage: load_error_popup_test fonts.pak\n"); return 2; }
    static menu_t m;
    menu_init(&m);
    m.page = PAGE_TITLE;

    /* the footer carries no error any more: the same text appears nowhere on the page, the version and the page's hint stay */
    draw(&m, 1);
    CHECK(!find("Out of RAM") && find(shown_version) && find("PRESS "));   /* the title behind (F-TITLE-LOCKUP: no name line in the footer) */

    /* the pop-up: the title, the numbers that were lost in the footer, the OK, no cut */
    menu_show_load_error(&m, full);
    draw(&m, 1);
    CHECK(find("COULD NOT LOAD LEVEL") && find("Level a30_a failed") && find("needed") && find("OK") && find("A"));
    CHECK(body_letters() == letters_of(full));   /* the numbers that were lost in the footer are all there */
    CHECK(!find("..."));
    CHECK(find(shown_version));   /* the page behind is still drawn, dimmed */
    mw_set_keyboard_keys(0);

    /* Gouache's crossplay wording (level.c campaign_error "TITLE\nline"): the part before the newline is the pop-up's title, the rest its text; no newline keeps COULD NOT LOAD LEVEL */
    menu_show_load_error(&m, "COULD NOT JOIN\nThe other console stopped answering. Try again.");
    draw(&m, 1);
    CHECK(find("COULD NOT JOIN") && find("The other console stopped answering") && find("Try again."));
    CHECK(!find("COULD NOT LOAD LEVEL"));
    for (int i = 0; i < shown_n; i++) CHECK(!strchr(shown[i].text, '\n') && !strstr(shown[i].text, "POC"));
    menu_show_load_error(&m, "Level a30_a failed: Out of RAM");   /* no newline: today's title */
    draw(&m, 1);
    CHECK(find("COULD NOT LOAD LEVEL") && find("Out of RAM") && !find("COULD NOT JOIN"));
    menu_show_load_error(&m, "MATCH DID NOT START\nThe other players did not answer in time. Try again.");
    draw(&m, 1);
    CHECK(find("MATCH DID NOT START") && find("did not answer in time") && !find("COULD NOT LOAD LEVEL"));
    menu_show_load_error(&m, "MATCH CANNOT START\nThis match is not available on this console. Pick another.");
    draw(&m, 1);
    CHECK(find("MATCH CANNOT START") && find("not available on this console") && !find("COULD NOT LOAD LEVEL"));
    menu_show_load_error(&m, full);   /* leave the state as the next block expects it */
    mw_set_keyboard_keys(0);

    /* the keyboard plate */
    m.controls.scheme = SCHEME_KEY_MOUSE;
    draw(&m, 1);
    CHECK(find("ENTER") && find("OK"));
    m.controls.scheme = SCHEME_FACE_MOVE;

    /* the message is whole at the lengths the game can make (campaign_error is 128 bytes) */
    char longest[129];
    memset(longest, 0, sizeof(longest));
    for (int i = 0; i < 127; i++) longest[i] = (i % 9 == 8) ? ' ' : (char)('a' + i % 26);
    menu_show_load_error(&m, longest);
    draw(&m, 0);
    CHECK(!find("...") && find("COULD NOT LOAD LEVEL"));
    CHECK(body_letters() == letters_of(longest));   /* no letter lost */

    /* input: while it is up the page gets nothing; A, ENTER and START (INPUT_ACCEPT) and B dismiss it, once the press that ended the level is let go */
    menu_init(&m);
    m.page = PAGE_MAIN;
    const int row = m.main_row;
    uint64_t now = 1000;
    menu_show_load_error(&m, full);
    CHECK(m.load_error[0]);
    menu_update(&m, INPUT_ACCEPT, now += 20);                        /* the press still held from the level: ignored */
    CHECK(m.load_error[0] && m.page == PAGE_MAIN);
    menu_update(&m, 0, now += 20);
    for (unsigned in = INPUT_UP; in <= INPUT_TAB_NEXT; in <<= 1) {   /* every other key is swallowed: UP / DOWN / LEFT / RIGHT / TABS never move the page behind */
        if (in == INPUT_ACCEPT || in == INPUT_BACK) continue;
        menu_update(&m, in, now += 20);
        menu_update(&m, 0, now += 20);
        CHECK(m.load_error[0] && m.main_row == row && m.page == PAGE_MAIN);
    }
    menu_update(&m, INPUT_DOWN, now += 20);
    menu_update(&m, INPUT_DOWN, now += 600);                        /* a held direction does not repeat into the page */
    CHECK(m.main_row == row && m.load_error[0]);
    menu_update(&m, 0, now += 20);
    CHECK(menu_update(&m, INPUT_ACCEPT, now += 20) == MENU_ACCEPT && !m.load_error[0] && m.page == PAGE_MAIN && m.launch_level == 0);   /* OK: gone, and the press did not also activate the row */
    menu_update(&m, 0, now += 20);
    menu_show_load_error(&m, full);
    menu_update(&m, 0, now += 20);
    CHECK(menu_update(&m, INPUT_BACK, now += 20) == MENU_BACK && !m.load_error[0] && m.page == PAGE_MAIN);   /* B dismisses and does not leave the page */
    menu_update(&m, 0, now += 20);
    menu_show_load_error(&m, "");                                     /* nothing to show */
    CHECK(!m.load_error[0]);
    menu_show_load_error(&m, NULL);
    CHECK(!m.load_error[0]);

    printf("load_error_popup_test: ok\n");
    return 0;
}
