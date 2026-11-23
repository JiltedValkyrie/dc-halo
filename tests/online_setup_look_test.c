/* MULTIPLAYER > ONLINE SETUP, its hub row and LEAVE as drawn (Gouache 2026-11-10): the real menu_draw.c through a sink that records the calls.
 * One title at one size whatever the link does, the dot alone beside it; a status row takes no bar; the row names what A does; the footer keeps the
 * version; the dial and the lost link say so in the note (the red dot only there); the hub row's value is never blank.
 * Built with -DDCE_MULTIPLAYER=1 -DDIRECTORY_CONSOLE_SETUP=1 by tests/test_directory_console.py. */
#include <stdio.h>
#include <string.h>
#define MENU_NET_IMPLEMENTATION
#include "menu.h"
#include "menu_draw.h"
#include "net/directory_setup.h"
#include "net/directory_console_text.h"

#if !(defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP)
#error "online_setup_look_test needs -DDIRECTORY_CONSOLE_SETUP=1"
#endif

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s (%s)\n", __FILE__, __LINE__, #c, shot); } } while (0)

static directory_setup_view_t view;
const struct directory_setup_view *menu_online_view(void) { return &view; }

/* what the page drew: every text joined by a space (a wrapped note reads as one line again), the bars, the dot */
static char drawn[4096];
static const char *shot = "";
static int bars, dot, title_pct;
static void rect(void *u, int x, int y, int w, int h, uint32_t c) {
    (void)u; (void)c;
    if (x == 0 && w >= 300 && h > 1 && h < 40) bars++;                       /* a selected row's bar: the panel's width, a row high */
    if (x >= 279 && x + w <= 289 && y >= 124 && y <= 134 && h == 1) dot++;   /* net_dot: 9 lines at the header's right end */
}
static void text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t c, int p) {
    (void)u; (void)x; (void)b; (void)c;
    if (f == MW_FONT_HEADER && !strcmp(s, "MULTIPLAYER")) title_pct = p;
    if (strlen(drawn) + strlen(s) + 2 < sizeof drawn) { strcat(drawn, s); strcat(drawn, " "); }
}
static int width(void *u, mw_font_t f, const char *s, int p) { (void)u; (void)f; return (int)strlen(s) * 8 * p / 100; }
static int has(const char *s) { return strstr(drawn, s) != NULL; }
static int count(const char *s) { int n = 0; for (const char *p = drawn; (p = strstr(p, s)) != NULL; p += strlen(s)) n++; return n; }

static menu_t m;
static uint8_t why_next;   /* #339: the held reason the next draw's view carries */
static void draw(const char *name, int page, int state, int ind, int trying, int lost) {
    const mw_sink_t sink = { NULL, rect, text, width, NULL, NULL, NULL, NULL };
    const menu_draw_info_t info = { 1, 0, 0, 1, 1, 0, 0, "v0.5.5 Build 8 (host)", "", NULL, 1 };
    menu_init(&m);
    m.page = (menu_page_t)page; m.mp_hub_row = MP_HUB_CONSOLE; m.mp_leave_row = MP_LEAVE_STAY;
    m.mp_net.ind.state = (uint8_t)ind; m.mp_net.ind.quality = NET_Q_GOOD; m.mp_net.ind.ping_ms = NET_PING_NONE; m.mp_net.trying = (uint8_t)trying; m.mp_net.lost = (uint8_t)lost;
    memset(&view, 0, sizeof view);
    view.state = (uint8_t)state; view.unit = 1; view.needed = 2; view.why = why_next;
    drawn[0] = 0; bars = dot = title_pct = 0; shot = name;
    if (!menu_draw_page(&sink, &m, &info)) { failures++; printf("FAIL %s not drawn\n", name); }
}

int main(void) {
    /* 1. the title: both words at one size in every link state, no link word, no bars; the dot only when there is a link to speak of */
    draw("ready offline", PAGE_MP_SETUP, DSET_READY, NET_IND_NONE, 0, 0);
    const int pct = title_pct;
    CHECK(pct > 0 && has("MULTIPLAYER / ONLINE SETUP") && !dot);
    static const int inds[3] = { NET_IND_CONNECTING, NET_IND_ONLINE, NET_IND_LEAVING };
    for (int i = 0; i < 3; i++) {
        draw("ready with a link", PAGE_MP_SETUP, DSET_READY, inds[i], 0, 0);
        CHECK(title_pct == pct && has("MULTIPLAYER / ONLINE SETUP") && dot == 9);
        CHECK(!has("CONNECTION LOST") && !has("CONNECTING") && count("ONLINE") == 1 && !has("LEAVING"));
    }
    draw("lost, no link", PAGE_MP_SETUP, DSET_SETUP_FAILED, NET_IND_NONE, 0, 1);
    CHECK(title_pct == pct && dot == 9 && !has("CONNECTION LOST"));
    /* a lost link shows its red dot only where the note says so: a set-up card after a lost link shows none, as offline */
    draw("ready, lost", PAGE_MP_SETUP, DSET_READY, NET_IND_LOST, 0, 1);
    CHECK(title_pct == pct && !dot && !has("CONNECTION LOST") && !has(DCON_TEXT_LOST));
    draw("ready, lost earlier", PAGE_MP_SETUP, DSET_READY, NET_IND_NONE, 0, 1);
    CHECK(!dot);

    /* 2. a status row takes no bar and one hint (B CANCEL); a row A acts on takes the bar */
    static const int working[5] = { DSET_IDLE, DSET_CHECKING, DSET_CONNECTING, DSET_SYNC, DSET_SAVING };
    for (int i = 0; i < 5; i++) {
        draw("working", PAGE_MP_SETUP, working[i], NET_IND_NONE, 0, 0);
        CHECK(bars == 0 && has("B CANCEL") && !has("A SELECT"));
        CHECK(i == 0 ? has("CHECK VMU") : has("SETTING UP..."));
    }

    /* 3. the row names what A does; 4. the footer says A SELECT, B BACK and keeps the version */
    static const struct { int state; const char *row; } acts[9] = {
        { DSET_NEEDS_TRANSFER, DCON_TEXT_BUTTON }, { DSET_READY, "RENEW NOW" }, { DSET_RENEW, "RENEW NOW" },
        { DSET_SETUP_FAILED, "TRY AGAIN" }, { DSET_CLOCK, "TRY AGAIN" },
        { DSET_NO_CARD, "CHECK VMU" }, { DSET_FULL, "CHECK VMU" }, { DSET_CORRUPT, "CHECK VMU" }, { DSET_IO, "CHECK VMU" } };
    for (int i = 0; i < 9; i++) {
        draw(acts[i].row, PAGE_MP_SETUP, acts[i].state, NET_IND_NONE, 0, 0);
        CHECK(bars == 1 && count(acts[i].row) == 1);   /* once: the row, not the footer too */
        CHECK(has("A SELECT") && has("B BACK") && has("MP ") && has(" b8"));
    }

    /* the notes: a modem dial says how long, any other link Connecting...; a setup that failed with the link lost says so (the red dot never alone) */
    draw("dial", PAGE_MP_SETUP, DSET_CONNECTING, NET_IND_CONNECTING, NET_LINK_MODEM, 0);
    CHECK(has(DCON_TEXT_DIALLING) && !has(DCON_TEXT_CONNECTING) && dot == 9);
    draw("bba", PAGE_MP_SETUP, DSET_CONNECTING, NET_IND_CONNECTING, NET_LINK_BBA, 0);
    CHECK(has(DCON_TEXT_CONNECTING) && !has(DCON_TEXT_DIALLING));
    draw("link up", PAGE_MP_SETUP, DSET_CONNECTING, NET_IND_ONLINE, 0, 0);
    CHECK(has(DCON_TEXT_CONNECTING) && !has(DCON_TEXT_DIALLING));
    draw("failed", PAGE_MP_SETUP, DSET_SETUP_FAILED, NET_IND_NONE, 0, 0);
    CHECK(has(DCON_TEXT_FAILED) && !has(DCON_TEXT_LOST) && !dot);
    draw("failed, lost", PAGE_MP_SETUP, DSET_SETUP_FAILED, NET_IND_LOST, 0, 1);
    CHECK(has(DCON_TEXT_LOST) && !has(DCON_TEXT_FAILED) && dot == 9);
    CHECK(strlen(DCON_TEXT_DIALLING) <= 60 && strlen(DCON_TEXT_LOST) <= 60);   /* the menu note rule */
    {   /* #339 (her b6: the failure "flashed away"; Gouache's notes 2026-11-14): a held reason stays up over whatever a later check found, TRY AGAIN on the row */
        static const struct { uint8_t why; const char *note; } held[] = {
            { DWHY_NO_CONFIG, DCON_TEXT_NO_CONFIG }, { DWHY_NO_NETWORK, DCON_TEXT_NO_NETWORK }, { DWHY_SERVER, DCON_TEXT_SERVER }, { DWHY_VERIFY, DCON_TEXT_VERIFY },
            { DWHY_VMU_SAVE, DCON_TEXT_VMU_SAVE }, { DWHY_NO_VMU, DCON_TEXT_NO_VMU }, { DWHY_MEMORY, DCON_TEXT_MEMORY }, { DWHY_DAMAGED, DCON_TEXT_DAMAGED },
            { DWHY_CLOCK, DCON_TEXT_CLOCK }, { DWHY_OTHER, DCON_TEXT_FAILED } };
        static const int under[3] = { DSET_SETUP_FAILED, DSET_NEEDS_TRANSFER, DSET_READY };
        for (unsigned i = 0; i < sizeof held / sizeof *held; i++) {
            CHECK(strlen(held[i].note) <= 64);   /* Gouache: all under 64 */
            for (int u = 0; u < 3; u++) {
                why_next = held[i].why;
                draw("held", PAGE_MP_SETUP, under[u], NET_IND_NONE, 0, 0);
                CHECK(has(held[i].note) && has("TRY AGAIN") && !has(DCON_TEXT_OFFER) && !has("RENEW NOW") && !dot && bars == 1);
            }
        }
        why_next = DWHY_SERVER;
        draw("held, lost", PAGE_MP_SETUP, DSET_SETUP_FAILED, NET_IND_LOST, 0, 1);
        CHECK(has(DCON_TEXT_LOST) && !has(DCON_TEXT_SERVER) && dot == 9);
        why_next = DWHY_NO_CONFIG;
        draw("held no config, lost", PAGE_MP_SETUP, DSET_SETUP_FAILED, NET_IND_LOST, 0, 1);
        CHECK(has(DCON_TEXT_NO_CONFIG) && !has(DCON_TEXT_LOST) && !has("VMU A1"));
        why_next = DWHY_NONE;
        draw("cleared", PAGE_MP_SETUP, DSET_NEEDS_TRANSFER, NET_IND_NONE, 0, 0);
        CHECK(has(DCON_TEXT_OFFER) && has(DCON_TEXT_BUTTON));
    }

    /* F-MP-CONSOLE-LIST: the CONSOLE LIST page's first row is ONLINE SETUP with the full word (never blank); the hub row shows the same short status as it is today, no new mapping (Gouache FINAL 2026-11-23): RENEW is RENEW, not CHECK */
    static const struct { int state; const char *value; const char *hub_word; } hub[12] = {
        { DSET_READY, "ONLINE SETUP SET UP", "" }, { DSET_NEEDS_TRANSFER, "ONLINE SETUP NOT SET UP", "NOT SET UP" }, { DSET_RENEW, "ONLINE SETUP RENEW", "RENEW" },
        { DSET_IDLE, "ONLINE SETUP ...", "..." }, { DSET_CHECKING, "ONLINE SETUP ...", "..." }, { DSET_CANCELLED, "ONLINE SETUP ...", "..." },
        { DSET_NO_CARD, "ONLINE SETUP CHECK", "CHECK" }, { DSET_CLOCK, "ONLINE SETUP CHECK", "CHECK" }, { DSET_FULL, "ONLINE SETUP CHECK", "CHECK" },
        { DSET_CORRUPT, "ONLINE SETUP CHECK", "CHECK" }, { DSET_IO, "ONLINE SETUP CHECK", "CHECK" }, { DSET_SETUP_FAILED, "ONLINE SETUP CHECK", "CHECK" } };
    for (int i = 0; i < 12; i++) {
        char want[48];
        snprintf(want, sizeof want, "CONSOLE LIST %s", hub[i].hub_word);
        draw(hub[i].value, PAGE_MP_KIND, hub[i].state, NET_IND_NONE, 0, 0);
        CHECK(has(hub[i].value) && has("CONSOLE LIST") && has("JOIN") && has("HOST") && !has("CROSSPLAY"));
        draw(hub[i].value, PAGE_MP_HUB, hub[i].state, NET_IND_NONE, 0, 0);
        CHECK(!has("ONLINE SETUP") && (hub[i].hub_word[0] ? has(want) : !has("SET UP")) && has("CUSTOMISE SPARTAN") && has("GAME OPTIONS DEFAULT"));   /* v1d: SET UP is blank on the hub row, the page row above keeps it */
        if (strcmp(hub[i].hub_word, "CHECK")) CHECK(!has("CONSOLE LIST CHECK"));   /* RENEW and NOT SET UP never read CHECK */
    }

    /* LEAVE: A SELECT, B CANCEL and the version; no UP/DOWN hint */
    draw("leave", PAGE_MP_LEAVE, DSET_READY, NET_IND_ONLINE, 0, 0);
    CHECK(has("A SELECT B CANCEL") && !has("CHOOSE") && has("MP ") && has(" b8") && has("STAY CONNECTED") && has("DISCONNECT"));

    printf("online_setup_look: %d failures\n", failures);
    return failures != 0;
}
