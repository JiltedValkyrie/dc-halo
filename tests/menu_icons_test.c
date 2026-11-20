/* The difficulty badge (menu_icons.h, menu_sink_frame.c menu_frame_icon, menu_draw.c badge_draw): tests/menu_icons_test <fonts.pak>
 * A DIF1 blob is accepted only whole and at the menu's size; a contract's stars and a DIFFICULTY level pick EASY .. LEGENDARY; the texel blend is source over;
 * the OUTPOST CONTRACTS / CONTINUE / BRIEFING cards and the FIREFIGHT card draw the icon at the card's top right through the hook (the contract's fixed rating, the
 * player's FIREFIGHT DIFFICULTY), and without the hook the four small squares, lit up to the level. Pure host code. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "menu.h"
#include "menu_draw.h"
#include "menu_icons.h"
#include "menu_sink_frame.h"
#include "outpost_chain.h"
#include "firefight_difficulty.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "menu_icons_test failed at line %d: %s\n", __LINE__, #c); return 1; } } while (0)
#define W 640
#define H 480

static uint16_t blob[MENU_ICONS_BYTES / 2u];
static int last_icon = -1, last_x, last_y, hook_calls, lit_squares, dark_squares, slate_6x6;
static char best_word[32];

static int fake_hook(const mw_sink_t *s, unsigned icon, int x, int y) { (void)s; last_icon = (int)icon; last_x = x; last_y = y; hook_calls++; return 1; }
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) {
    (void)u;
    if (w == 6 && h == 6 && y < 200 && x >= MD_CARD_X) slate_6x6++;   /* pass 1's squares: gone (the badge is a word) */
    if (w == 12 && h == 12 && y < 200 && (x >= MD_CARD_R - 64 || (x >= 200 && x < 300))) { if (argb == mw_wash_theme->accent) lit_squares++; else dark_squares++; }   /* the page's accent (FEET FIRST pass 1: paper) */
}
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {   /* FIREFIGHT: "BEST HEROIC", slate, note size, on the card */
    (void)u; (void)b; (void)pct;
    if (!strncmp(s, "BEST ", 5) && f == MW_FONT_SMALL && x >= 150 && argb == MW_MUTE) snprintf(best_word, sizeof(best_word), "%s", s);
}
static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static const char *section_name(unsigned s) { (void)s; return "X"; }

static void draw(const mw_sink_t *s, const menu_t *m) {
    menu_draw_info_t info = { 1, 0, 0, 1, 1, 0, 1000, "0.3.8", "", section_name, 0 };
    last_icon = -1; hook_calls = lit_squares = dark_squares = slate_6x6 = 0; best_word[0] = 0;
    menu_draw_page(s, m, &info);
}

int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1])) { fprintf(stderr, "fonts.pak not loaded\n"); return 1; }
    /* the file: 'DIF1', 32 x 35, 4 icons, nothing more or less */
    uint8_t *b = (uint8_t *)blob;
    memset(blob, 0, sizeof(blob));
    memcpy(b, "DIF1", 4); b[4] = MENU_ICON_W; b[6] = MENU_ICON_H; b[8] = MENU_ICONS;
    menu_icons_t icons = { NULL };
    CHECK(MENU_ICONS_BYTES == 12u + 4u * 32u * 35u * 2u);
    CHECK(menu_icons_parse(b, sizeof(blob), &icons) == 0 && icons.pixels == (const uint16_t *)(blob + 6));
    CHECK(menu_icons_parse(b, sizeof(blob) - 2u, &icons) == -1);
    b[0] = 'X'; CHECK(menu_icons_parse(b, sizeof(blob), &icons) == -1); b[0] = 'D';
    b[4] = 64; CHECK(menu_icons_parse(b, sizeof(blob), &icons) == -1); b[4] = MENU_ICON_W;
    b[8] = 3; CHECK(menu_icons_parse(b, sizeof(blob), &icons) == -1); b[8] = MENU_ICONS;
    CHECK(menu_icons_parse(NULL, 0, &icons) == -1);

    /* the mapping: stars 1..4 and the four DIFFICULTY words, both EASY .. LEGENDARY in order */
    CHECK(menu_icon_of_stars(0) == MENU_ICON_EASY && menu_icon_of_stars(1) == MENU_ICON_EASY && menu_icon_of_stars(2) == MENU_ICON_NORMAL);
    CHECK(menu_icon_of_stars(3) == MENU_ICON_HEROIC && menu_icon_of_stars(4) == MENU_ICON_LEGENDARY && menu_icon_of_stars(9) == MENU_ICON_LEGENDARY);
    CHECK(menu_icon_of_level(FF_DIFF_EASY) == MENU_ICON_EASY && menu_icon_of_level(FF_DIFF_NORMAL) == MENU_ICON_NORMAL);
    CHECK(menu_icon_of_level(FF_DIFF_HEROIC) == MENU_ICON_HEROIC && menu_icon_of_level(FF_DIFF_LEGENDARY) == MENU_ICON_LEGENDARY && menu_icon_of_level(7) == MENU_ICON_LEGENDARY);
    CHECK(FF_STARS_MAX == (int)MENU_ICONS && (int)FF_DIFFS == (int)MENU_ICONS);

    /* the blend: clear keeps, opaque replaces, an empty frame texel takes the icon's, half over a colour ends between and opaque */
    CHECK(menu_icon_blend(0xf123, 0x0fff) == 0xf123 && menu_icon_blend(0xf123, 0xfabc) == 0xfabc && menu_icon_blend(0x0000, 0x7abc) == 0x7abc);
    { const uint16_t v = menu_icon_blend(0xf000, 0x8fff); CHECK(v >> 12 == 15u && ((v >> 8) & 15u) == 8u && ((v >> 4) & 15u) == 8u && (v & 15u) == 8u); }
    for (unsigned a = 0; a < 16u; a++) for (unsigned s = 0; s < 16u; s++) for (unsigned d = 0; d < 16u; d++) {   /* every channel stays within 0..15 and between the two */
        const uint16_t v = menu_icon_blend((uint16_t)(0xf000u | d), (uint16_t)(a << 12 | s));
        const unsigned c = v & 15u, lo = s < d ? s : d, hi = s < d ? d : s;
        CHECK(c >= lo && c <= hi);
    }

    /* the frame sink blits only when icons are set, only for itself, and clips to the frame */
    static uint16_t frame[W * H];
    mw_sink_t fs; menu_frame_t surface = { frame, W, H, 0, 0, 0, 0, 0 };
    menu_frame_sink(&fs, &surface);
    menu_frame_set_icons(NULL);
    CHECK(menu_frame_icon(&fs, 0, 10, 10) == 0);
    uint16_t *px = blob + 6;
    for (int i = 0; i < MENU_ICONS * MENU_ICON_W * MENU_ICON_H; i++) px[i] = (uint16_t)(0xf000u | (unsigned)(i / (MENU_ICON_W * MENU_ICON_H)));   /* icon k: opaque, blue k */
    CHECK(menu_icons_parse(b, sizeof(blob), &icons) == 0);
    menu_frame_set_icons(&icons);
    const mw_sink_t other = { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL };
    CHECK(menu_frame_icon(&other, 0, 10, 10) == 0);
    CHECK(menu_frame_icon(&fs, MENU_ICONS, 10, 10) == 0);
    memset(frame, 0, sizeof(frame));
    CHECK(menu_frame_icon(&fs, MENU_ICON_HEROIC, W - 10, -5) == 1);
    CHECK(frame[0 * W + W - 1] == 0xf002 && frame[0 * W + W - 11] == 0 && frame[(MENU_ICON_H - 5) * W + W - 1] == 0);

    /* the pages: the hook gets the right icon at the card's top right */
    static menu_t m;
    const mw_sink_t rec = { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL };
    menu_draw_set_icon_hook(fake_hook);
    for (unsigned level = 0; level < FF_DIFFS; level++) {   /* FIREFIGHT: the hardest DIFFICULTY beaten (a won run), whatever the DIFFICULTY row says */
        for (int row = 0; row <= MENU_FF_ROW_START; row++) {
            menu_init(&m); m.page = PAGE_FIREFIGHT; m.ff_row = row; m.ff_table.flags = (uint8_t)ffd_flags_with_level(0, (level + 1u) % FF_DIFFS);
            m.ff_table.count = 2;
            m.ff_table.e[0].won = 1; ffr_entry_set_difficulty(&m.ff_table.e[0], FF_STEP_TODAY, level, 0);
            m.ff_table.e[1].won = 0; ffr_entry_set_difficulty(&m.ff_table.e[1], FF_STEP_TODAY, FF_DIFFS - 1u, 0);   /* lost: never the badge */
            draw(&rec, &m);
            static const char *const want[4] = { "BEST EASY", "BEST NORMAL", "BEST HEROIC", "BEST LEGENDARY" };
            CHECK(hook_calls == 0 && lit_squares == 0 && slate_6x6 == 0 && !strcmp(best_word, want[level]));   /* the word, never the art or squares */
        }
    }
    menu_init(&m); m.page = PAGE_FIREFIGHT; m.ff_table.count = 1; m.ff_table.e[0].won = 0;   /* none won: no badge */
    draw(&rec, &m);
    CHECK(hook_calls == 0 && lit_squares + dark_squares == 0 && slate_6x6 == 0 && !best_word[0]);
    for (unsigned n = 1; n <= OPC_CONTRACTS; n++) {
        menu_init(&m); m.page = PAGE_OP_CONTRACTS; m.con_row = (int)n - 1;
        draw(&rec, &m);
        CHECK(hook_calls == 1 && last_icon == (int)menu_icon_of_stars(opc_stars(n)));
        menu_init(&m); m.page = PAGE_OP_BRIEFING; m.brief_n = (int)n;
        for (int r = 0; r < BRIEF_ROWS; r++) {   /* the briefing shows the contract's rating whatever the player's DIFFICULTY */
            m.brief_row = r; m.op.mission_difficulty = (uint8_t)(n % FF_DIFFS);
            draw(&rec, &m);
            CHECK(hook_calls == 1 && last_icon == (int)menu_icon_of_stars(opc_stars(n)));
        }
    }
    menu_init(&m); m.page = PAGE_OP_STORY; m.story_menu_row = 0;
    draw(&rec, &m);
    CHECK(hook_calls == 1 && last_icon == (int)menu_icon_of_stars(opc_stars(opc_next(m.op.chain))));
    menu_init(&m); m.page = PAGE_OP_STORY; m.story_menu_row = 1;   /* the CONTRACTS row's card is not a contract: no badge */
    draw(&rec, &m);
    CHECK(hook_calls == 0);
    menu_init(&m); m.page = PAGE_SETTINGS;   /* no other card has one */
    draw(&rec, &m);
    CHECK(hook_calls == 0);

    /* no hook: the squares, lit up to the level */
    menu_draw_set_icon_hook(NULL);
    menu_init(&m); m.page = PAGE_FIREFIGHT; m.ff_row = MENU_FF_ROW_DIFF; m.ff_table.count = 1; m.ff_table.e[0].won = 1;
    ffr_entry_set_difficulty(&m.ff_table.e[0], FF_STEP_TODAY, FF_DIFF_HEROIC, 0);
    draw(&rec, &m);
    CHECK(!strcmp(best_word, "BEST HEROIC") && slate_6x6 == 0 && lit_squares == 0);
    menu_init(&m); m.page = PAGE_OP_CONTRACTS; m.con_row = 0;
    draw(&rec, &m);
    CHECK(lit_squares == (int)opc_stars(1) && lit_squares + dark_squares == 4);
    printf("menu_icons_test: ok\n");
    return 0;
}
