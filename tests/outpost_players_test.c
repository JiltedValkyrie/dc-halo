/* tests/outpost_players_test <fonts.pak>: the OUTPOST FIREFIGHT page's PLAYERS row follows the bots she has recruited and seated on the ROSTER (menu.h menu_ff_bots_seated):
 * never more players than 1 + those bots, only their names in the card's note, "1 bot" / "2 bots", and no wu / triangle talk. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "map.h"
#include "menu.h"
#include "menu_draw.h"
#include "firefight_players.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
static char page_text[4096];
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)argb; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void rec_text(void *u, mw_font_t f, int x, int baseline, const char *s, uint32_t argb, int pct) {
    (void)u; (void)f; (void)x; (void)baseline; (void)argb; (void)pct;
    if (strlen(page_text) + strlen(s) + 2 < sizeof(page_text)) { strcat(page_text, s); strcat(page_text, " "); }
}
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL };
static uint64_t now;
static menu_sound_t tap(menu_t *m, unsigned key) { menu_update(m, 0, now += 20); return menu_update(m, key, now += 20); }

static const char *const names[] = { "REEF", "KILN", "QUILL", "FLINT", "SALVE" };

/* the page as text after `seats` bots (roster rows 0 .. seats-1 recruited and seated, in order), with the stored choice `stored` */
static void setup(menu_t *m, unsigned seats, unsigned stored) {
    menu_init(m);
    ops_default(&m->op);
    for (unsigned s = 0; s < OPS_SLOTS; s++) m->op.slot[s] = OPS_SLOT_NONE;
    for (unsigned i = 0; i < 5; i++) m->op.bot[i].state = OPS_BOT_LOCKED;
    for (unsigned i = 0; i < seats && i < OPS_SLOTS; i++) { m->op.bot[i].state = OPS_BOT_RECRUITED; m->op.slot[i] = (uint8_t)i; }
    m->page = PAGE_FIREFIGHT;
    m->ff_row = MENU_FF_ROW_PLAYERS;
    m->ff_sides = 3u;
    m->ff_table.flags = (uint8_t)ffa_flags_with_players(0u, stored);
}
static const char *draw(const menu_t *m) {
    menu_draw_info_t info = { 0, 0, 0, 1, 1, 0, 1234, "0.3.7  b430  25f0f40-dirty", "", NULL, 0 };
    page_text[0] = 0;
    if (!menu_draw_page(&sink, m, &info)) page_text[0] = 0;
    return page_text;
}

int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1]) != 0) { printf("usage: outpost_players_test fonts.pak\n"); return 2; }
    for (unsigned seats = 0; seats <= 3; seats++) {
        menu_t m;
        setup(&m, seats, 4u);   /* she once chose 4 players: the row never shows or steps past the bots she has */
        CHECK(menu_ff_players_max(&m) == 1u + seats);
        CHECK(menu_ff_players_of(&m, 4u) == 1u + seats && menu_ff_players_of(&m, 1u) == 1u);
        /* RIGHT walks 1 .. top and wraps, LEFT the other way; a stepped value is always inside */
        const unsigned top = 1u + seats;
        unsigned seen = 0;
        for (unsigned i = 0; i < 2 * top + 1; i++) {
            tap(&m, INPUT_RIGHT);
            const unsigned p = menu_ff_players_of(&m, ffa_players_from_flags(m.ff_table.flags));
            CHECK(p >= 1u && p <= top);
            seen |= 1u << p;
        }
        CHECK(seen == ((1u << (top + 1u)) - 2u));   /* every choice from 1 to top came up */
        for (unsigned i = 0; i < 2 * top + 1; i++) {
            tap(&m, INPUT_LEFT);
            const unsigned p = ffa_players_from_flags(m.ff_table.flags);
            CHECK(top == 1u || p <= top);
        }
        /* the card for each player count: only seated bots are named, and the words are right */
        for (unsigned players = 1; players <= top; players++) {
            setup(&m, seats, players);
            const char *text = draw(&m);
            CHECK(text[0]);
            for (unsigned n = 0; n < 5; n++) {
                const int named = strstr(text, names[n]) != NULL;
                CHECK(named == (n < players - 1u));   /* exactly the first players - 1 seated bots */
            }
            CHECK(!strstr(text, "wu") && !strstr(text, "tri") && !strstr(text, "poly"));
            if (players == 1u) CHECK(strstr(text, "alone"));
            if (players == 2u) CHECK(strstr(text, "1 bot: REEF") && !strstr(text, "1 bots"));
            if (players == 3u) CHECK(strstr(text, "2 bots: REEF and KILN"));
            if (players == 4u) CHECK(strstr(text, "3 bots: REEF, KILN and QUILL"));
            if (seats < 3u) CHECK(strstr(text, "ROSTER"));   /* the way to more bots */
            else CHECK(!strstr(text, "more bots"));
        }
    }
    /* a stored 4 with one bot shows as 2 players (the bot that fights), never "4" */
    {
        menu_t m;
        setup(&m, 1, 4u);
        const char *text = draw(&m);
        CHECK(strstr(text, "< 2 >") && !strstr(text, "< 4 >") && !strstr(text, "QUILL") && !strstr(text, "KILN") && strstr(text, "REEF"));
    }
    /* no bot at all: alone only, the row does not step, the note sends her to the ROSTER */
    {
        menu_t m;
        setup(&m, 0, 2u);
        const char *text = draw(&m);
        CHECK(strstr(text, "< 1 >") && strstr(text, "alone") && strstr(text, "Recruit"));
        const uint8_t flags = m.ff_table.flags;
        tap(&m, INPUT_RIGHT); tap(&m, INPUT_LEFT);
        CHECK(m.ff_table.flags == flags && menu_ff_players_max(&m) == 1u);
    }
    /* a recruit who is not seated does not fight: the row offers what the seats hold and says to seat the others */
    {
        menu_t m;
        setup(&m, 1, 2u);
        m.op.bot[2].state = OPS_BOT_RECRUITED;   /* QUILL recruited, not seated */
        CHECK(menu_ff_players_max(&m) == 2u);
        const char *text = draw(&m);
        CHECK(strstr(text, "Seat more bots on ROSTER") && !strstr(text, "QUILL"));
        m.op.slot[1] = 2;   /* now seated */
        CHECK(menu_ff_players_max(&m) == 3u);
        m.ff_table.flags = (uint8_t)ffa_flags_with_players(0u, 3u);
        CHECK(strstr(draw(&m), "2 bots: REEF and QUILL"));
    }
    if (failures) { printf("outpost_players_test: %d failures\n", failures); return 1; }
    printf("outpost_players_test: ok\n");
    return 0;
}
