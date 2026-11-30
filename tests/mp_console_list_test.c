/* F-MP-CONSOLE-LIST (Gouache FINAL, her 2026-11-23): the MULTIPLAYER hub and the pages behind CONSOLE LIST and FIND MATCH, through the real menu.c and menu_draw.c.
 * FIND MATCH (the crossplay list) is a hub row only in a crossplay image (DCE_OPENCE): hidden, no faint row, in any other. CONSOLE LIST is the signed console list (native
 * admission off): ONLINE SETUP first where the disc offers it, then JOIN, HOST. A gated CONSOLE LIST is faint, A does nothing, its note says why.
 * Built three ways by tests/test_mp_console_list.py: -DDCE_MULTIPLAYER=1, plus -DDIRECTORY_CONSOLE_SETUP=1, plus -DDCE_OPENCE=1 -DDIRECTORY_CONSOLE_SETUP=1. */
#include <stdio.h>
#include <string.h>
#define MENU_NET_IMPLEMENTATION
#include "menu.h"
#include "menu_draw.h"
#include "net/directory_setup.h"

static int failures, gated;
#if DCE_OPENCE
static int crossplay_calls;
#endif
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static directory_setup_view_t view;
const struct directory_setup_view *menu_online_view(void) { return &view; }
int menu_console_list_gated(void) { return gated; }
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
static int opens;
void menu_online_open(menu_t *m) { (void)m; opens++; }
void menu_directory_cancel(void) {}
#endif
#if DCE_OPENCE
int menu_net_crossplay(menu_t *m, int enabled) { crossplay_calls++; m->mp_native = enabled != 0; return 0; }
#endif

static char drawn[8192];
static void rect(void *u, int x, int y, int w, int h, uint32_t c) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)c; }
static void text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t c, int p) {
    (void)u; (void)f; (void)x; (void)b; (void)c; (void)p;
    if (strlen(drawn) + strlen(s) + 2 < sizeof drawn) { strcat(drawn, s); strcat(drawn, " "); }
}
static int width(void *u, mw_font_t f, const char *s, int p) { (void)u; (void)f; return (int)strlen(s) * 8 * p / 100; }
static int has(const char *s) { return strstr(drawn, s) != NULL; }
static void draw(const menu_t *m) {
    const mw_sink_t sink = { NULL, rect, text, width, NULL, NULL, NULL, NULL };
    const menu_draw_info_t info = { 1, 0, 0, 1, 1, 0, 0, "v0.5.5 Build 8 (host)", "", NULL, 1 };
    drawn[0] = 0;
    CHECK(menu_draw_page(&sink, m, &info));
}

static uint64_t now;
static menu_sound_t tap(menu_t *m, unsigned key) {
    menu_update(m, 0, now += 20);
    return menu_update(m, key, now += 20);
}

int main(void) {
    static menu_t m;
    menu_init(&m);
    view.state = DSET_READY; view.unit = 1; view.needed = 2;

    /* 1. the hub (her 2026-11-30): PLAY ONLINE is the one online row; FIND MATCH and CONSOLE LIST are ids only the PLAY ONLINE page opens; ONLINE SETUP is not a hub row */
    CHECK(MP_HUB_ONLINE == 1 && MP_HUB_FIND == 2 && MP_HUB_CONSOLE == 3 && MP_HUB_ROWS == 8 && MP_KIND_SETUP == MP_KIND_XPLAY);
    CHECK(!menu_mp_hub_shown(MP_HUB_FIND) && !menu_mp_hub_shown(MP_HUB_CONSOLE) && menu_mp_hub_shown(MP_HUB_ONLINE) && menu_mp_hub_shown(MP_HUB_OFFLINE) && menu_mp_hub_shown(MP_HUB_OPTIONS));
    m.page = PAGE_MP_HUB; m.mp_hub_row = MP_HUB_OFFLINE;
    int seq[MP_HUB_ROWS + 1], n = 0;
    seq[n++] = m.mp_hub_row;
    for (int i = 0; i < MP_HUB_ROWS; i++) { tap(&m, INPUT_DOWN); if (m.mp_hub_row == MP_HUB_OFFLINE) break; seq[n++] = m.mp_hub_row; }
    CHECK(n == 6 && m.mp_hub_row == MP_HUB_OFFLINE);   /* wraps to the first row */
    CHECK(seq[0] == MP_HUB_OFFLINE && seq[1] == MP_HUB_ONLINE && seq[2] == MP_HUB_LAN && seq[3] == MP_HUB_H2H && seq[n - 1] == MP_HUB_OPTIONS && seq[n - 2] == MP_HUB_CUSTOM);
    tap(&m, INPUT_UP); CHECK(m.mp_hub_row == MP_HUB_OPTIONS);
    m.mp_hub_row = MP_HUB_FIND;   /* a stored row this image does not show reads as the first row */
    draw(&m);
    CHECK(has("PLAY ONLINE") && has("LOCAL (LAN)") && has("HEAD-TO-HEAD (IP)") && has("CUSTOMISE") && has("GAME OPTIONS") && !has("ONLINE SETUP") && !has("CONSOLE LIST") && !has("FIND MATCH"));

    /* 2. PLAY ONLINE: CROSSPLAY (a crossplay image only, remembered) and GO ONLINE, nothing else */
    menu_init(&m);
    m.page = PAGE_MP_HUB; m.mp_hub_row = MP_HUB_ONLINE; gated = 0;
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_ONLINE && m.mp_online_row == (DCE_OPENCE ? MP_ONLINE_XPLAY : MP_ONLINE_GO));
    draw(&m);
    CHECK(has("PLAY ONLINE") && has("GO ONLINE") && (has("CROSSPLAY") == (DCE_OPENCE != 0)) && !has("JOIN") && !has("HOST"));
    m.mp_online_row = MP_ONLINE_GO; draw(&m);
    CHECK(has("Host or join an online lobby.") && !has("Powered by") && !has("Console matches are unavailable."));   /* CROSSPLAY OFF (or no row): no credit line (her 2026-11-30) */
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_HUB && m.mp_hub_row == MP_HUB_ONLINE);

    /* 3. CROSSPLAY OFF: GO ONLINE opens the console list, native admission off, on ONLINE SETUP where the disc offers it, else on JOIN */
    m.page = PAGE_MP_ONLINE; m.mp_online_row = MP_ONLINE_GO; m.mp_crossplay &= (uint8_t)~MENU_XPLAY_FIND;
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_KIND && m.mp_kind == MP_KIND_FIND && !menu_mp_crossplay_on(&m) && menu_mp_console_list(&m));
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    CHECK(m.mp_kind_row == MP_KIND_SETUP && menu_mp_kind_first(&m) == MP_KIND_SETUP);
    draw(&m);
    CHECK(has("CONSOLE LIST") && has("ONLINE SETUP") && has("JOIN") && has("HOST") && !has("CROSSPLAY") && !has("FIND MATCH"));
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_SETUP && opens == 1);
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_KIND && m.mp_kind_row == MP_KIND_SETUP);   /* B from ONLINE SETUP: CONSOLE LIST, on that row */
    tap(&m, INPUT_UP); CHECK(m.mp_kind_row == MP_KIND_HOST);   /* wraps over three rows */
    tap(&m, INPUT_DOWN); CHECK(m.mp_kind_row == MP_KIND_SETUP);
#else
    CHECK(m.mp_kind_row == MP_KIND_JOIN && menu_mp_kind_first(&m) == MP_KIND_JOIN);
    draw(&m);
    CHECK(has("CONSOLE LIST") && !has("ONLINE SETUP") && has("JOIN") && has("HOST") && !has("CROSSPLAY"));
    tap(&m, INPUT_UP); CHECK(m.mp_kind_row == MP_KIND_HOST);   /* two rows only */
    tap(&m, INPUT_DOWN); CHECK(m.mp_kind_row == MP_KIND_JOIN);
#endif
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_ONLINE && m.mp_online_row == MP_ONLINE_GO);   /* B returns to GO ONLINE */

    /* 4. the gate: GO ONLINE faint with CROSSPLAY OFF, its own note, A does nothing */
    gated = 1;
    draw(&m);
    CHECK(has("Console matches are unavailable.") && !has("Host or join an online lobby."));
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.page == PAGE_MP_ONLINE);
    gated = 0;
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_HUB);

    /* 5. LOCAL (LAN) keeps its own CROSSPLAY row and starts on it */
    m.mp_hub_row = MP_HUB_LAN;
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_KIND && m.mp_kind == MP_KIND_LAN && m.mp_kind_row == MP_KIND_XPLAY);
    draw(&m);
    CHECK(has("LOCAL (LAN)") && has("CROSSPLAY") && has("JOIN") && has("HOST"));
    tap(&m, INPUT_BACK);

#if DCE_OPENCE
    /* 6. CROSSPLAY ON: GO ONLINE opens the crossplay list (native admission on), JOIN only, no CROSSPLAY and no ONLINE SETUP row; B ends it and returns to PLAY ONLINE */
    menu_init(&m);
    m.page = PAGE_MP_ONLINE; m.mp_online_row = MP_ONLINE_XPLAY;
    CHECK(tap(&m, INPUT_RIGHT) == MENU_MOVE && (m.mp_crossplay & MENU_XPLAY_FIND) && menu_mp_online_xplay(&m));   /* remembered: the saved bit */
    draw(&m);
    CHECK(has("CROSSPLAY") && has("ON") && has("GO ONLINE") && has("Play with gamers on other platforms."));
    m.mp_online_row = MP_ONLINE_GO; draw(&m);
    CHECK(has("Host or join an online lobby. Powered by RetroNetPlay and Chupathingy."));   /* CROSSPLAY ON: her credit line */
    m.mp_online_row = MP_ONLINE_XPLAY;
    CHECK(tap(&m, INPUT_DOWN) == MENU_MOVE && m.mp_online_row == MP_ONLINE_GO);
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_KIND && m.mp_kind == MP_KIND_FIND && menu_mp_crossplay_on(&m) && !menu_mp_console_list(&m) && m.mp_kind_row == MP_KIND_JOIN);
    CHECK(menu_mp_kind_first(&m) == MP_KIND_JOIN);
    draw(&m);
    CHECK(has("FIND MATCH") && has("JOIN") && !has("HOST") && !has("CROSSPLAY") && !has("ONLINE SETUP") && !has("CONSOLE LIST"));   /* #483: no HOST row (Gouache 11-30) */
    tap(&m, INPUT_UP); CHECK(m.mp_kind_row == MP_KIND_JOIN);   /* one row only */
    CHECK(tap(&m, INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_ONLINE && m.mp_online_row == MP_ONLINE_GO && !m.mp_native);
    /* CROSSPLAY OFF again: native off, one call */
    crossplay_calls = 0;
    m.mp_native = 1; m.mp_crossplay &= (uint8_t)~MENU_XPLAY_FIND;
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_KIND && !m.mp_native && crossplay_calls == 1);
    /* a gated console list leaves native admission alone */
    menu_init(&m); m.page = PAGE_MP_ONLINE; m.mp_online_row = MP_ONLINE_GO; m.mp_native = 1; crossplay_calls = 0; gated = 1;
    CHECK(tap(&m, INPUT_ACCEPT) == MENU_SILENT && m.mp_native && !crossplay_calls);
#endif
    printf("mp_console_list: %d failures\n", failures);
    return failures != 0;
}
