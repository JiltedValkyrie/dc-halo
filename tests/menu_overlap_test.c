/* tests/menu_overlap_test <fonts.pak>: no two texts of a menu page overlap (her playtest: "overlapping text on the FIREFIGHT start menu"). Every page is drawn through a recording sink with the real fonts, in every
 * state that changes its text (every row, side, arena, players, frame rate, profile pick), at 640x480 and at the 768x480 WIDE mode; each text becomes a box (its width at the scale it was drawn, the capitals' height plus
 * a descender) and two boxes that share more than one pixel in both directions fail the test, unless they are the same string drawn twice in the same place. Texts must also stay inside the screen. */
#include "net/pubaddr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "menu.h"
#include "menu_draw.h"
#include "outpost_chat.h"
#include "outpost_docs.h"
#include "firefight_players.h"
#if defined(MENU_LANG) && MENU_LANG   /* tests/test_lang.py: LANG_TABLE=<a baked table> draws through it; built with src/lang.c */
#include "lang.h"
static int lang_miss(const char *s);
#endif
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include "map_mp.h"   /* the MULTIPLAYER page (tests/test_menu_overlap.py builds it a second time with the MP ELF's -D) */
#include "menu_mp_opt.h"
/* src/net.h stubs: built without -O, every file that includes net_play.h keeps its noinline net_play_open / net_play_end, which call the link.
 * The link never comes up here (DOWN), so the pages draw offline. */
int net_link_open(uint16_t local_port, const net_static_t *static_ip) { (void)local_port; (void)static_ip; return -1; }
int net_link_state(void) { return NET_L_DOWN; }
uint32_t net_link_ms(void) { return 0; }
uint16_t net_link_port(void) { return 0; }
int net_link_send(uint32_t ip, uint16_t port, const void *buf, unsigned len) { (void)ip; (void)port; (void)buf; (void)len; return -1; }
#endif

static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
typedef struct { mw_font_t font; int x, base, pct, width; char text[160]; } text_t;
static text_t texts[512]; static int text_count;

typedef struct { int x, y, w, h; } chip_t;
static chip_t chips[64]; static int chip_count;
static int dump;   /* MENU_TEXT_DUMP set: every rect, text and glow the sink gets, one line each (F-LANG-TABLE: tests/test_lang.py compares a baseline build with this one) */
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) {   /* the card's chips (0x99324858 off, MW_ACCENT on; 12 to 30 px tall, the rules and slider bars are not) */
    (void)u;
    if (dump) printf("R %d %d %d %d %08lx\n", x, y, w, h, (unsigned long)argb);
    if ((argb == 0x99324858u || argb == MW_ACCENT) && h >= 12 && h <= 30 && w > 12 && chip_count < 64) chips[chip_count++] = (chip_t){ x, y, w, h };
}
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u; (void)argb;
    if (dump) printf("T %d %d %d %d %08lx %s\n", (int)f, x, b, pct, (unsigned long)argb, s);
#if defined(MENU_LANG) && MENU_LANG
    if (lang_miss(s)) printf("MISS %s\n", s);
#endif
    if (text_count < 512) {
        text_t *t = &texts[text_count++];
        t->font = f; t->x = x; t->base = b; t->pct = pct; t->width = rec_width(NULL, f, s, pct);
        snprintf(t->text, sizeof(t->text), "%s", s);
    }
}
static void rec_glow(void *u, int x, int y, int w, int h) { (void)u; if (dump) printf("G %d %d %d %d\n", x, y, w, h); }
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, rec_glow, NULL, NULL, NULL };
static const char *section_name(unsigned s) { return s == 0 ? "BEGINNING" : "FINAL"; }

static void cap_of(mw_font_t f, int pct, int *top, int *bottom) {
    const uint8_t *atlas;
    int aw;
    const font_glyph_t *g = font_glyph(font_of[f], 'H', &atlas, &aw);
    int first = -1, last = -1;
    for (int row = 0; row < g->h; row++) {
        int ink = 0;
        for (int col = 0; col < g->w; col++) if (atlas[(g->y + row) * aw + g->x + col] > 100) ink = 1;
        if (ink) { if (first < 0) first = row; last = row; }
    }
    *top = (first - g->origin_y) * pct / 100;
    *bottom = (last + 1 - g->origin_y) * pct / 100;
    *bottom += (*bottom - *top) / 4;   /* a descender */
}

static int failures, states;
static char what[200];

#if defined(MENU_LANG) && MENU_LANG
/* F-LANG-TABLE: the table's hook wrapped; every text it is asked for on this page is noted (K <hash> when found), and a drawn text the table holds that
 * no lookup saw is a MISS (a sink without the proxy, a raw text that skipped its entry). */
static const char *(*table_hook)(const char *, const char *);
static uint32_t asked[4096]; static int asked_count;
static const char *seen_hook(const char *ctx, const char *en) {
    const char *r = table_hook(ctx, en);
    if (asked_count < 4096) asked[asked_count++] = lang_hash(ctx, en);
    if (dump && r != en) printf("K %08lx\n", (unsigned long)lang_hash(ctx, en));
    return r;
}
static int lang_miss(const char *s) {
    if (!table_hook || !s[0] || table_hook(NULL, s) == s) return 0;
    const uint32_t h = lang_hash(NULL, s);
    for (int i = 0; i < asked_count; i++) if (asked[i] == h) return 0;
    return 1;
}
static void lang_table_load(void) {
    const char *path = getenv("LANG_TABLE");
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) return;
    static uint32_t table[32768];
    const size_t n = fread(table, 1, sizeof table, f);
    fclose(f);
    if (lang_use(table, n) != 0) { fprintf(stderr, "LANG_TABLE: not a table\n"); exit(2); }
    table_hook = lang_hook; lang_hook = seen_hook;
}
#endif

static void analyse(int wide);
static void check_page(const menu_t *m, int wide) {
    menu_draw_info_t info = { 1, 0, 0, 1, 1, 0, 1000, "v0.5.5 Build 999 Debug Mode (abcdef0-dirty)", "", section_name, 0 };   /* F-MP-VERSION: the widest short lines ("v0.55 b999", "MP 0.15 b999", title "v0.55 b999  MP 0.15") drawn and checked on every page */
    for (int music = 0; music < (m->page == PAGE_TITLE ? 3 : 1); music++) {   /* F-MP-VERSION: on the title the footer's music status sits left of the version: ready, "Music unavailable", "Music muted" */
        info.music_ready = music != 1; info.music_muted = music == 2;
        text_count = 0; chip_count = 0;
        if (dump) printf("PAGE %d [%s] music %d\n", (int)m->page, what, music);
#if defined(MENU_LANG) && MENU_LANG
        asked_count = 0;
#endif
        menu_draw_page(&sink, m, &info);
#if defined(MENU_LANG) && MENU_LANG
        if (dump && table_hook) printf("ASKED %d\n", asked_count);   /* lookups this frame (the CPU line) */
#endif
        states++;
        analyse(wide);
    }
}
static void analyse(int wide) {
    const int right = wide ? 768 : 640;
    for (int i = 0; i < text_count; i++) {
        const text_t *a = &texts[i];
        if (a->x < 0 || a->x + a->width > right) {
            if (failures++ < 12) fprintf(stderr, "OFF SCREEN [%s] x %d w %d: \"%s\"\n", what, a->x, a->width, a->text);
        }
        int at, ab;
        cap_of(a->font, a->pct, &at, &ab);
        for (int c = 0; c < chip_count; c++) {   /* a text either sits inside a chip (its label) or clear of it */
            const chip_t *k = &chips[c];
            const int inside = a->x >= k->x - 1 && a->x + a->width <= k->x + k->w + 1 && a->base + at >= k->y - 1 && a->base + ab <= k->y + k->h + 2;
            const int hit = a->x < k->x + k->w - 1 && a->x + a->width > k->x + 1 && a->base + at < k->y + k->h - 1 && a->base + ab > k->y + 1;
            if (hit && !inside && failures++ < 12)
                fprintf(stderr, "CHIP [%s]: \"%s\" (x %d..%d base %d) crosses a chip (x %d..%d y %d..%d)\n", what, a->text, a->x, a->x + a->width, a->base, k->x, k->x + k->w, k->y, k->y + k->h);
        }
        for (int j = i + 1; j < text_count; j++) {
            const text_t *b = &texts[j];
            if (a->x - b->x <= 1 && b->x - a->x <= 1 && a->base - b->base <= 1 && b->base - a->base <= 1 && !strcmp(a->text, b->text)) continue;   /* the same text, or its 1 px drop shadow (draw_version) */
            int bt, bb;
            cap_of(b->font, b->pct, &bt, &bb);
            const int ox = (a->x + a->width < b->x + b->width ? a->x + a->width : b->x + b->width) - (a->x > b->x ? a->x : b->x);
            const int y0 = a->base + at > b->base + bt ? a->base + at : b->base + bt, y1 = a->base + ab < b->base + bb ? a->base + ab : b->base + bb;
            if (ox > 1 && y1 - y0 > 1 && failures++ < 12)
                fprintf(stderr, "OVERLAP [%s]: \"%s\" (x %d..%d base %d %d%%) and \"%s\" (x %d..%d base %d %d%%)\n", what, a->text, a->x, a->x + a->width, a->base, a->pct, b->text, b->x, b->x + b->width, b->base, b->pct);
        }
    }
}

int main(int argc, char **argv) {
    menu_dev_image = 1;   /* the dev images' DEBUG / COMPARE / TOOLS tabs are laid out too (2026-10-27) */
    dump = getenv("MENU_TEXT_DUMP") != NULL;
    if (argc < 2 || font_load(argv[1]) != 0) { fprintf(stderr, "usage: menu_overlap_test fonts.pak\n"); return 2; }
    static menu_t m;
    {   /* the detector itself: two texts one line apart overlap, a text across a chip too, a text off the screen; clear texts do not */
        const int before = failures;
        text_count = 0; chip_count = 0;
        rec_text(NULL, MW_FONT_SMALL, 100, 200, "HELLO WORLD", 0, 100);
        rec_text(NULL, MW_FONT_SMALL, 130, 204, "OVERLAPPING", 0, 100);
        rec_text(NULL, MW_FONT_SMALL, 100, 240, "CLEAR", 0, 100);
        rec_text(NULL, MW_FONT_SMALL, 620, 300, "TOO FAR RIGHT", 0, 100);
        rec_rect(NULL, 110, 232, 80, 20, 0x99324858u);
        analyse(0);
        if (failures - before != 3) { fprintf(stderr, "menu_overlap: the detector self test found %d problems, wanted 3\n", failures - before); return 2; }
        failures = 0;
    }
#if defined(MENU_LANG) && MENU_LANG
    lang_table_load();   /* after the detector's own texts */
#endif
    static const unsigned arena_masks[4] = { 0x33u, 0x0Fu, 0x3Fu, 0x03u };
    for (int wide = 0; wide < 2; wide++) {
        /* FIREFIGHT / MISSIONS: every row, every side, every arena the menu can offer, players, frame rate, every disc */
        for (int row = 0; row < MENU_FF_ROWS; row++)
            for (int side = 0; side < MENU_FF_SIDES; side++)
                for (int arena = 0; arena < MENU_FF_ARENAS; arena++)
                    for (int v = 0; v < 8; v++) {
                        menu_init(&m);
                        if (wide) m.video.res_index = VIDEO_RES_WIDE;
                        m.page = PAGE_FIREFIGHT; m.ff_row = row; m.ff_side = side; m.ff_arena = arena;
                        m.ff_sides = (v & 1) ? 7u : (v & 2) ? 3u : 0u;
                        for (int s = 0; s < MENU_FF_SIDES; s++) m.ff_arenas[s] = arena_masks[(v + s) & 3];
                        m.op.contracts = (v & 1) ? 0xFFFFFFu : (v & 2) ? 0x49u : 0u;   /* the ARENA row's contract status line, cleared and not */
                        m.ff_table.flags = (uint8_t)((v & 4) ? FFR_FLAG_FPS30 : 0);
                        m.ff_table.flags = (uint8_t)ffa_flags_with_players(m.ff_table.flags, (unsigned)(v % 4) + 1u);
                        m.ff_table.flags = (uint8_t)ffd_flags_with_level(m.ff_table.flags, (unsigned)(v % FF_DIFFS));   /* DIFFICULTY: every word's card */
                        snprintf(what, sizeof(what), "FIREFIGHT wide %d row %d side %d arena %d v %d", wide, row, side, arena, v);
                        check_page(&m, wide);
                    }
        for (int row = 0; row < 6; row++) {   /* AUDIO, CONSOLE */
            menu_init(&m);
            if (wide) m.video.res_index = VIDEO_RES_WIDE;
            m.page = row < 3 ? PAGE_AUDIO : PAGE_CONSOLE; m.audio_row = row % AUDIO_ROWS; m.console_row = row % CONSOLE_ROWS;
            check_page(&m, wide);
        }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        /* HOST / JOIN / LEAVE use the real fonts in both themes, including the
         * long DHCP error and peer-quiet status, player plates and edited digits. */
        static const menu_net_view_t network_states[] = {
            { .status = NET_PLAY_OFF },
            { .status = NET_PLAY_CONNECTING, .ind = { .state = NET_IND_CONNECTING }, .trying = NET_LINK_MODEM },
            { .status = NET_PLAY_LINK_FAILED, .error = NET_E_DHCP },
            { .checking = 1 },
            { .checking = 3 },
            { .data_error = NET_R_GAMETYPE },
            { .status = NET_PLAY_WAITING, .ind = { .state = NET_IND_WAITING }, .players = 1, .busy = 1 },
            { .status = NET_PLAY_JOINING, .ind = { .state = NET_IND_JOINING }, .busy = 1 },
            { .status = NET_PLAY_JOINED, .ind = { .state = NET_IND_ONLINE }, .players = NET_MAX_HUMANS, .busy = 1, .can_start = 1 },
            { .status = NET_PLAY_PEER_QUIET, .ind = { .state = NET_IND_ONLINE }, .players = NET_MAX_HUMANS, .busy = 1 },
            { .status = NET_PLAY_REFUSED, .ind = { .state = NET_IND_WAITING }, .reason = NET_R_MAP },
            { .status = NET_PLAY_NO_ANSWER, .ind = { .state = NET_IND_WAITING } },
            { .status = NET_PLAY_LOST, .ind = { .state = NET_IND_LOST }, .lost = 1 },
            { .status = NET_PLAY_ENDED, .ind = { .state = NET_IND_WAITING } },
            { .status = NET_PLAY_CLOSING, .ind = { .state = NET_IND_LEAVING }, .busy = 1 }
        };
        for (int theme = 0; theme < 2; theme++)
            for (unsigned state = 0; state < sizeof network_states / sizeof network_states[0]; state++) {
                menu_init(&m);
                if (wide) m.video.res_index = VIDEO_RES_WIDE;
                m.theme = theme; m.mp_net = network_states[state];
                m.mp_net.ip = 0xC8C8C8C8u; m.mp_net.port = 65535;
                m.mp_net.link = NET_LINK_MODEM; m.mp_net.ind.ping_ms = 999;
                m.mp_net.match.gametype = 1; m.mp_net.match.score = 50;
                memset(m.mp_join_digits, 2, sizeof m.mp_join_digits);
                for (unsigned slot = 0; slot < NET_MAX_HUMANS; slot++) {
                    net_play_slot_t *sl = &m.mp_net.slots[slot];
                    sl->present = slot < m.mp_net.players; sl->is_host = slot == 0; sl->is_you = slot == 0;
                    sl->ping_ms = slot == 0 ? NET_PING_NONE : 999;
                    memset(sl->name, 'W', NET_NAME_MAX); sl->name[NET_NAME_MAX] = 0;
                }
                m.page = PAGE_MP_HOST;
                snprintf(what, sizeof what, "HOST wide %d theme %d state %u", wide, theme, state);
                check_page(&m, wide);
                m.page = PAGE_MP_JOIN;
                for (unsigned slot = 0; slot < NET_MAX_HUMANS; slot++) m.mp_net.slots[slot].is_you = slot == 1;
                for (int row = 0; row < MP_JOIN_ROWS; row++)
                    for (int edit = -1; edit < MENU_MP_JOIN_DIGITS; edit++) {
                        if (edit >= 0 && row != (edit < MENU_MP_JOIN_ADDR ? MP_JOIN_ADDRESS : MP_JOIN_PORT)) continue;
                        m.mp_join_row = (uint8_t)row; m.mp_join_edit = edit >= 0; m.mp_join_pos = (uint8_t)(edit < 0 ? 0 : edit);
                        snprintf(what, sizeof what, "JOIN wide %d theme %d state %u row %d edit %d", wide, theme, state, row, edit);
                        check_page(&m, wide);
                    }
#if DCE_OPENCE
                m.mp_join_edit = 0; m.mp_native = 1;
                for (unsigned slot = 0; slot < NET_MAX_HUMANS; slot++) m.mp_net.slots[slot].is_host = 0;
                for (int reason = MENU_NATIVE_WAIT_PLAYER; reason <= MENU_NATIVE_CONNECTION; reason++)
                    for (int row = 0; row < MP_JOIN_ROWS; row++) {
                        m.mp_net.reason = (uint8_t)reason; m.mp_join_row = (uint8_t)row;
                        snprintf(what, sizeof what, "NATIVE JOIN wide %d theme %d state %u row %d reason %d", wide, theme, state, row, reason);
                        check_page(&m, wide);
                    }
                m.mp_native = 0;
#endif
                m.page = PAGE_MP_LEAVE;
                for (int row = 0; row < MP_LEAVE_ROWS; row++) {
                    m.mp_leave_row = (uint8_t)row;
                    snprintf(what, sizeof what, "LEAVE wide %d theme %d state %u row %d", wide, theme, state, row);
                    check_page(&m, wide);
                }
            }
        /* The hub, FIND MATCH / LOCAL (LAN), the signed list and each host's ADDRESS: both themes, every row. */
        for (int theme = 0; theme < 2; ++theme) {
            for (int row = 0; row < MP_HUB_ROWS; ++row) {
                menu_init(&m); m.page = PAGE_MP_HUB; m.theme = theme; m.mp_hub_row = (uint8_t)row;
                if (wide) m.video.res_index = VIDEO_RES_WIDE;
                snprintf(what, sizeof what, "MP HUB theme %d row %d wide %d", theme, row, wide);
                check_page(&m, wide);
            }
            for (int kind = MP_KIND_FIND; kind <= MP_KIND_LAN; ++kind)
                for (int row = 0; row < MP_KIND_ROWS; ++row) {
                    menu_init(&m); m.page = PAGE_MP_KIND; m.theme = theme; m.mp_kind = (uint8_t)kind; m.mp_kind_row = (uint8_t)row;
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    snprintf(what, sizeof what, "MP KIND %d theme %d row %d wide %d", kind, theme, row, wide);
                    check_page(&m, wide);
                }
            for (int row = 0; row < 2; ++row) {
                menu_init(&m); m.page = PAGE_MP_BROWSER; m.theme = theme; m.mp_row = row; m.mp_kind = MP_KIND_FIND;
                if (wide) m.video.res_index = VIDEO_RES_WIDE;
                snprintf(what, sizeof what, "MP LIST theme %d row %d wide %d", theme, row, wide);
                check_page(&m, wide);
            }
            for (int kind = MP_KIND_FIND; kind <= MP_KIND_H2H; ++kind)
                for (unsigned st = PA_IDLE; st <= PA_GATED; ++st) {
                    menu_init(&m); m.page = PAGE_MP_HOST; m.theme = theme; m.mp_kind = (uint8_t)kind;
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    m.mp_net.pub_state = (uint8_t)st; m.mp_net.pub_ip = st == PA_OPEN || st == PA_UNCONFIRMED ? 0xC8C8C8C8u : 0u; m.mp_net.ip = kind == MP_KIND_LAN ? 0xC0A80164u : 0u;
                    snprintf(what, sizeof what, "MP HOST kind %d address state %u theme %d wide %d", kind, st, theme, wide);
                    check_page(&m, wide);
                }
        }
        /* SET UP MATCH (F15 S7, UI-13): every row, every game type, every map, 0 / 1 / 7 bots, a release disc and the single image, each kind, PC CROSSPLAY off / on */
        for (int row = 0; row < MP_ROWS; row++)
            for (int type = 0; type < MP_TYPE_COUNT; type++)
                for (int map = 0; map < MAP_MP_COUNT; map++)
                    for (int v = 0; v < 6; v++) {
                        menu_init(&m);
                        if (wide) m.video.res_index = VIDEO_RES_WIDE;
                        m.page = PAGE_MP; m.mp_row = row; m.mp_type = type; m.mp_map = map;
                        m.mp_bots = v % 3 == 0 ? 0 : v % 3 == 1 ? 1 : MENU_MP_BOTS_MAX; m.single_image = (uint8_t)(v >= 3);
                        m.mp_team = v & 1; m.mp_score = v % menu_mp_score_count(type); m.mp_skill = (v + row) % MENU_MP_SKILLS;
                        m.mp_kind = (uint8_t)((v + map) % 4); m.mp_crossplay = (uint8_t)((v + type) % 3 == 1 ? MENU_XPLAY_FIND | MENU_XPLAY_LAN : (v + type) % 3 == 2 ? MENU_XPLAY_FIND | MENU_XPLAY_LAN_XBOX : 0);   /* LAN NONE / PC / XBOX */
                        snprintf(what, sizeof(what), "SET UP MATCH wide %d row %d type %d map %d v %d", wide, row, type, map, v);
                        check_page(&m, wide);
                    }
        /* UI-13: the hub, FIND MATCH and LOCAL (LAN), JOIN BY ADDRESS and HEAD-TO-HEAD (IP): every row, both themes, PC CROSSPLAY off / on, a link up or not */
        for (int pg = 0; pg < 5; pg++)
            for (int row = 0; row < MP_HUB_ROWS; row++)
                for (int theme = 0; theme < 2; theme++)
                    for (int v = 0; v < 4; v++) {
                        if (pg == 0 && row >= MP_HUB_ROWS) continue;
                        if ((pg == 1 || pg == 2) && row >= MP_KIND_ROWS) continue;
                        if (pg == 3 && row >= MP_JOIN_ROWS) continue;
                        if (pg == 4 && row > MP_JOIN_HOST) continue;
                        menu_init(&m);
                        if (wide) m.video.res_index = VIDEO_RES_WIDE;
                        m.theme = theme; m.mp_crossplay = (uint8_t)(v & 1 ? MENU_XPLAY_FIND | (v & 2 ? MENU_XPLAY_LAN : 0) : 0);
                        if (v & 2) { m.mp_net.ind.state = NET_IND_ONLINE; m.mp_net.busy = 1; }
                        if (v & 2) memcpy(m.mp_name, "WWWWWWWW", MENU_MP_NAME_LEN);
                        if (v == 3) m.mp_net.pub_ip = 0xFFFFFFF8u;   /* the longest address the HOST page can show */
                        if (pg == 0) { m.page = PAGE_MP_HUB; m.mp_hub_row = (uint8_t)row; }
                        else if (pg < 3) { m.page = PAGE_MP_KIND; m.mp_kind = pg == 1 ? MP_KIND_FIND : MP_KIND_LAN; m.mp_kind_row = (uint8_t)row; }
                        else { m.page = PAGE_MP_JOIN; m.mp_kind = pg == 3 ? MP_KIND_LAN : MP_KIND_H2H; m.mp_join_row = (uint8_t)row; }
                        snprintf(what, sizeof(what), "MP TYPE wide %d page %d row %d theme %d v %d", wide, pg, row, theme, v);
                        check_page(&m, wide);
                    }
        /* GAME OPTIONS (UI-12): the hub and every page, every cursor row, both themes, both types, default and custom */
        for (int pg = 0; pg <= MPO_PAGES; pg++)
            for (int sub = 0; sub < 9; sub++)
                for (int theme = 0; theme < 2; theme++)
                    for (int type = 0; type < MENU_MP_TYPES; type++) {
                        menu_init(&m);
                        if (wide) m.video.res_index = VIDEO_RES_WIDE;
                        m.theme = theme; m.mp_type = type;
                        if (pg == MPO_PAGES) { m.page = PAGE_MP_OPT; m.mp_opt_row = (uint8_t)(sub % MPO_HUB_ROWS); }
                        else { m.page = PAGE_MP_OPTP; m.mp_opt_page = (uint8_t)pg; m.mp_opt_sub = (uint8_t)sub; }
                        memset(menu_mp_opt_store, 0, MP_SET_COUNT);
                        if (sub & 1) for (int f = 0; f < MP_SET_COUNT; f++) menu_mp_opt_store[f] = 2;
                        snprintf(what, sizeof(what), "GAME OPTIONS wide %d page %d row %d theme %d type %d", wide, pg, sub, theme, type);
                        check_page(&m, wide);
                    }
        memset(menu_mp_opt_store, 0, MP_SET_COUNT);
        /* CUSTOMISE (UI-09): every row, both themes, every shade, an empty / a 4 character callsign, editing it, GENDER locked */
        for (int row = 0; row < MP_CUSTOM_ROWS; row++)
            for (int theme = 0; theme < 2; theme++)
                for (int v = 0; v <= MENU_MP_ARMOURS; v++) {
                    menu_init(&m);
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    m.page = PAGE_MP_CUSTOM; m.mp_custom_row = (uint8_t)row; m.theme = theme; m.mp_armour = (uint8_t)v;
                    memset(m.mp_name, 0, sizeof(m.mp_name));
                    if (v & 1) memcpy(m.mp_name, "WWWWWWWW", MENU_MP_NAME_LEN);
                    m.profile_edit = row == MP_CUSTOM_NAME && (v & 2); m.profile_pos = v % MENU_MP_NAME_LEN;
                    m.op.gender = (uint8_t)(v & 1); if (v & 4) m.op.flags |= OPS_F_CREATED;
                    m.mp_armour |= (uint8_t)(v % 3 << 6);   /* SEX not set (the profile's), MALE, FEMALE */
                    snprintf(what, sizeof(what), "CUSTOMISE wide %d row %d theme %d v %d", wide, row, theme, v);
                    check_page(&m, wide);
                }
        for (int row = 0; row < 8; row++) {
            menu_init(&m);
            if (wide) m.video.res_index = VIDEO_RES_WIDE;
            m.page = PAGE_MAIN; m.main_row = row;
            snprintf(what, sizeof(what), "MAIN (MP ELF) wide %d row %d", wide, row);
            check_page(&m, wide);
        }
#endif
        /* EXTRAS (her 11-04 night): every row, scene seen or not, both themes */
        for (int row = 0; row < EXTRAS_ROWS; row++)
            for (int v = 0; v < 4; v++) {
                menu_init(&m);
                if (wide) m.video.res_index = VIDEO_RES_WIDE;
                m.page = PAGE_EXTRAS; m.extras_row = (uint8_t)row; m.theme = v & 1; m.played = (v & 2) ? 1u : 0u;
                snprintf(what, sizeof(what), "EXTRAS wide %d row %d v %d", wide, row, v);
                check_page(&m, wide);
            }
        /* every other page, every row and a few states of each */
        for (int page = 0; page <= PAGE_OP_REWARD; page++)
            for (int row = 0; row < 24; row++)
                for (int v = 0; v < 4; v++) {
                    menu_init(&m);
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    m.page = (menu_page_t)page;
                    m.theme = m.theme_row = row & 1; m.main_row = row % 6; m.settings_row = row % SETTINGS_ROWS; m.controls_row = row % CONTROLS_ROWS; m.campaign_row = row % 3; m.pause_row = row % PAUSE_ROWS; m.vmu_row = row % (VMU_SLOTS + 1); m.remap_row = row % REMAP_ROWS;
                    m.story_row = row % OD_DOCS; m.cdx_tab = (row + v) & 1; m.op.flags = (uint8_t)(v & 2 ? m.op.flags | OPS_F_INTRO_SEEN : m.op.flags & ~OPS_F_INTRO_SEEN); m.op.global_hi = v & 1 ? 0xFFFFFFFFu : 0u; m.op.contracts = (row & 1) ? 0xFFFFFFu : (uint32_t)(row * 11);
                    m.cdx_row = row % OPS_ROSTER; m.cdx_scroll = v * 5;
                    m.talk_id = row % OPS_ROSTER; m.talk_stage = v & 1; m.talk_sel = row % 10; m.talk_choice_kind = 1 + v % 3; m.talk_topic_n = 20; m.talk_choice_n = 16;
                    for (int q = 0; q < 24; q++) { m.talk_topics[q] = (uint8_t)(OCT_T_GREETING + q % 28); m.talk_choice[q] = (uint8_t)(q % 8); }
                    m.talk_log_n = (row + v) % (MENU_TALK_LOG + 1);
                    for (int q = 0; q < MENU_TALK_LOG; q++) { m.talk_who[q] = (uint8_t)(q % 3); snprintf(m.talk_log[q], sizeof(m.talk_log[q]), "%s", q & 1 ? "I was a hull rigger before the war and I still check every weld twice." : "How are you holding up out here?"); }
                    m.base_row = row % BASE_ROWS; m.base_msg = (row + v) % 6; m.op.supply = (uint32_t)(v * 33333); m.op.contracts = v ? 0xFFFFFFu : 0u; m.op.armoury_pick = (uint8_t)(v % 4);
                    for (int q = 0; q < OPS_FACILITIES; q++) m.op.base[q] = (uint8_t)((q + v + row) % 4);
                    m.rost_row = row % OPS_ROSTER; m.au_old = row % 2; m.au_new = row % 2 + 1; m.op.earned = (uint32_t)(row * 400);
                    for (int q = 0; q < OPS_ROSTER; q++) { m.op.bot[q].state = (uint8_t)((q + v) % 3); m.op.bot[q].affinity = (uint8_t)(q * 5); }
                    m.op_row = row % OP_ROWS; m.profile_row = row % PROFILE_ROWS; m.int_row = row % OPS_INTEREST_BITS; m.profile_edit = v & 1; m.profile_pos = v % MENU_MP_NAME_LEN;
                    m.ff_codex_row = row % FFB_BOTS; m.ff_score_row = row % 10; m.ff_table.count = (uint8_t)(v * 5); m.ff_saved = v & 1;
                    for (int q = 0; q < FFR_MAX; q++) { m.ff_table.e[q].score = 999999u - (unsigned)q; m.ff_table.e[q].wave = 255; m.ff_table.e[q].won = 1; ffr_entry_set_difficulty(&m.ff_table.e[q], (unsigned)(q % FF_STEPS), (unsigned)((q + v) % FF_DIFFS), (q & 1) ? 127u : 0u); m.ff_table.e[q].side = (uint8_t)((q % 3) | (q % MENU_FF_ARENAS) << 4); m.ff_table.e[q].seconds = 5999; m.ff_table.e[q].kills = 9999; m.ff_table.e[q].humans = 4; m.ff_table.e[q].bots = 3; m.ff_table.e[q].shots[q % 8] = 9; }
                    for (int q = 0; q < OPS_BACKSTORY; q++) m.op.backstory[q] = (uint8_t)((row + q + v) % OPS_BACKSTORY_CHOICES);
                    m.op.interests = (uint16_t)(v == 1 ? 0x8001u : v == 2 ? 0xE000u : 0u); strcpy(m.op.tag, v == 3 ? "WWWW" : "A0Z9");
                    m.dg_view = v % 3; m.dg_row = row % DISCOG_TRACKS; m.dg_album = row & 1; m.dg_button = row % DG_BUTTONS;   /* DISCOGRAPHY, as menu_draw_test sets it */
                    memset(m.dg_present, 1, sizeof(m.dg_present));
                    for (int q = 0; q < DISCOG_TRACKS; q++) m.dg_length_ms[q] = 59000u + 61000u * (unsigned)q;
                    m.dg_player.active = 1; m.dg_player.flat = row % DISCOG_TRACKS; m.dg_player.paused = v & 1; m.dg_player.loop = v % 3; m.dg_player.pos_ms = 3599000u; m.dg_player.len_ms = 3599000u;
                    m.music_volume = 10; m.controls.scheme = v; m.campaign_active = v & 1; m.save_present = v >> 1; m.save_map = 4; m.save_difficulty = 3; m.difficulty = 3;
                    snprintf(m.objective, sizeof(m.objective), "Return to the bridge, find Captain Keyes, then meet the marines at the hangar now.");
                    snprintf(m.help, sizeof(m.help), "RESTORE THE POWER\nFind the three power cells and carry them to the lift.\n\nPress X to use a device.");
                    if (page == PAGE_VIDEO) { m.video_tab = row % VIDEO_TABS_ALL; m.video_row = row / VIDEO_TABS_ALL; if (m.video_row >= video_tab_row_count[m.video_tab]) continue; }
                    snprintf(what, sizeof(what), "page %d wide %d row %d v %d", page, wide, row, v);
                    check_page(&m, wide);
                }
    }
    for (int wide = 0; wide < 2; wide++)
        for (int contracts = 0; contracts < 2; contracts++)
            for (int row = 0; row < 2; row++) {
                menu_init(&m);
                if (wide) m.video.res_index = VIDEO_RES_WIDE;
                m.page = contracts ? PAGE_OP_CONTRACTS : PAGE_OP_STORY;
                m.story_menu_row = row;
                snprintf(what, sizeof(what), "story shell wide %d contracts %d row %d", wide, contracts, row);
                check_page(&m, wide);
            }
    for (int wide = 0; wide < 2; wide++)   /* SETTINGS with the extra row offered (test only): every row of the full list selected */
        for (int row = 0; row < SETTINGS_ROWS_MAX; row++) {
            menu_init(&m);
            if (wide) m.video.res_index = VIDEO_RES_WIDE;
            m.page = PAGE_SETTINGS; m.unlocks |= (int)MENU_UNLOCK_H2_CHIEF; m.unlocks |= (row & 1) ? (int)MENU_FLAG_ALT_CHIEF : 0; m.settings_row = row;
            snprintf(what, sizeof(what), "settings full list wide %d row %d", wide, row);
            check_page(&m, wide);
        }
#if defined(MENU_LANG) && MENU_LANG
    if (getenv("LANG_OFFER")) {   /* F-LANG-TABLE: a disc with PORTUGUES and subtitles: LANGUAGE and SUBTITLES on the hub, every row, both languages, both SUBTITLES values */
        lang_offered = 1u << LANG_EN | 1u << LANG_PT_BR | 1u << LANG_RU; lang_subtitle_data = 1;   /* H3: Russian too */
        for (int wide = 0; wide < 2; wide++)
            for (int v = 0; v < 4; v++)
                for (int row = 0; row < SETTINGS_ROWS_ALL; row++) {
                    menu_init(&m);
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    m.page = PAGE_SETTINGS; m.unlocks |= (int)MENU_UNLOCK_H2_CHIEF; m.settings_row = row;
                    m.language = (uint8_t)(v & 1 ? LANG_PT_BR : LANG_EN); m.subtitles = (uint8_t)(v & 2 ? MENU_SUBS_OFF : MENU_SUBS_FOLLOW);
                    m.campaign_active = getenv("LANG_INGAME") != NULL;   /* her order 11-13: the pause / in-level SETTINGS have no LANGUAGE */
                    snprintf(what, sizeof(what), "settings with LANGUAGE wide %d v %d row %d", wide, v, row);
                    check_page(&m, wide);
                }
        lang_offered = 1u << LANG_EN; lang_subtitle_data = 0;
    }
#endif
    {   /* the failed-load pop-up on its own (it is drawn over a dimmed page, so only its own texts must stay clear of each other): the A chip and the ENTER plate, short, long and unbreakable messages */
        char word[260];
        memset(word, 'W', 200); word[200] = 0;
        const char *const errors[4] = { "NO DISC", "Level a30_a failed: Out of RAM: render buffers 11 KB free, 283 KB needed",
            "Level b30a failed: Out of RAM: render buffers 11 KB free, 283 KB needed after the shadow proxies, the cards and the texture copies took the heap of this map and then some more words", word };
        for (int wide = 0; wide < 2; wide++)
        for (int kb = 0; kb < 2; kb++)
            for (int e = 0; e < 8; e++) {   /* 4..7: F15.exec's hop pop-up (no title, B BACK) */
                mw_set_keyboard_keys(kb);
                text_count = 0; chip_count = 0;
                menu_draw_load_error(&sink, errors[e & 3], e >= 4);
                snprintf(what, sizeof(what), "load error pop-up wide %d keyboard %d error %d", wide, kb, e);
                states++;
                analyse(wide);
                for (int i = 0; i < text_count; i++) if (strstr(texts[i].text, "...") && failures++ < 12) fprintf(stderr, "CUT [%s]: \"%s\"\n", what, texts[i].text);
            }
        mw_set_keyboard_keys(0);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        /* her rule 11-05: each MULTIPLAYER failure pop-up (menu_mp_fail), both themes, keyboard or pad: its texts clear of each other, the reason whole in its two lines (its last word drawn) */
        for (int why = 0; why < MP_FAIL_COUNT; why++)
            for (int theme = 0; theme < 2; theme++)
                for (int kb = 0; kb < 2; kb++) {
                    menu_t pm;
                    menu_init(&pm);
                    menu_mp_fail(&pm, why);
                    mw_set_keyboard_keys(kb);
                    mw_theme_set(theme);
                    text_count = 0; chip_count = 0;
                    menu_draw_load_error(&sink, pm.load_error, pm.load_error_back);
                    snprintf(what, sizeof(what), "MP failure pop-up %d theme %d keyboard %d", why, theme, kb);
                    states++;
                    analyse(0);
                    const char *last = strrchr(pm.load_error, ' ');
                    int whole = 0;
                    for (int i = 0; i < text_count; i++) if (strstr(texts[i].text, last ? last + 1 : pm.load_error)) whole = 1;
                    if ((!whole || pm.load_error_back < MENU_POP_JOIN) && failures++ < 12) fprintf(stderr, "MP POP-UP [%s]: \"%s\" not whole or no title\n", what, pm.load_error);
                }
        mw_set_keyboard_keys(0);
#endif
    }
    /* OUTPOST Friend ID (a Halo: DCE DEPARTURE, docs/archive/outpost/OUTPOST_SHARE_CODE.md): the PROFILE page with and without the FRIEND ID row, the ROSTER with imported friends, every stage of the IMPORT page */
    for (int wide = 0; wide < 2; wide++) {
        static const char *const tags[] = { "A0Z9", "WWWW", "ANAL", "A--9", "R-Z" };
        for (int made = 0; made < 2; made++)
            for (unsigned t = 0; t < sizeof(tags) / sizeof(tags[0]); t++)
                for (int row = 0; row < PROFILE_ROWS; row++) {
                    menu_init(&m);
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    m.page = PAGE_OP_PROFILE; m.profile_row = row;
                    memset(m.op.tag, 0, sizeof(m.op.tag)); strcpy(m.op.tag, tags[t]);
                    m.op.flags = (uint8_t)(made ? OPS_F_CREATED : 0); m.op.char_id = 0xABCDu; m.op.colour = (uint8_t)(t * 50); m.op.interests = (uint16_t)(t & 1 ? 0xE000u : 0u);
                    snprintf(what, sizeof(what), "profile friend wide %d made %d tag %u row %d", wide, made, t, row);
                    check_page(&m, wide);
                }
        for (int friends = 0; friends <= OPS_IMPORTS; friends += OPS_IMPORTS)
            for (int row = 0; row < OPS_ROSTER + friends + 1; row++)
                for (int v = 0; v < 3; v++) {
                    menu_init(&m);
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    m.page = PAGE_OP_ROSTER; m.rost_row = row;
                    for (int q = 0; q < OPS_ROSTER; q++) { m.op.bot[q].state = (uint8_t)((q + v) % 3); m.op.bot[q].affinity = (uint8_t)(q * 5); }
                    for (int q = 0; q < friends; q++) {
                        ops_share_t s; unsigned slot;
                        memset(&s, 0, sizeof(s)); memcpy(s.tag, v == 0 ? "WWWW" : "XK7Q", 4); s.gender = (uint8_t)(q & 1); s.swatch = (uint8_t)q; s.tier = (uint8_t)((q + v) % 3);
                        s.interests = (uint16_t)(v == 2 ? OPX_I(OPX_I_MECHANICS) | OPX_I(OPX_I_BOARD_GAMES) | OPX_I(OPX_I_OLD_WAR_STORIES) : 0x4100u << (q % 2));
                        (void)opsh_import(&m.op, &s, &slot);
                    }
                    snprintf(what, sizeof(what), "roster friends wide %d friends %d row %d v %d", wide, friends, row, v);
                    check_page(&m, wide);
                }
        for (int err = 0; err <= OPSH_E_DUPLICATE; err++)
            for (int n = 0; n <= OPSH_SYMBOLS; n++)
                for (int cell = 0; cell < IMP_CELLS; cell += 5) {
                    menu_init(&m);
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    m.page = PAGE_OP_IMPORT; m.imp_stage = IMP_GRID; m.imp_err = err; m.imp_n = n; m.imp_cell = cell;
                    for (int q = 0; q < n; q++) m.imp_code[q] = opsh_alphabet[(q * 7 + cell) % 64];
                    memcpy(m.op.import[0].tag, "WWWW", 4); m.op.import[0].flags = 1; m.op.import[0].counter = 36;
                    snprintf(what, sizeof(what), "import grid wide %d err %d n %d cell %d", wide, err, n, cell);
                    check_page(&m, wide);
                }
        for (int stage = IMP_CONFIRM; stage <= IMP_SENDHOME; stage++)
            for (int v = 0; v < 6; v++) {
                menu_init(&m);
                if (wide) m.video.res_index = VIDEO_RES_WIDE;
                m.page = PAGE_OP_IMPORT; m.imp_stage = stage; m.imp_n = OPSH_SYMBOLS; m.imp_pending = stage != IMP_SENDHOME || (v & 1); m.imp_row = v; m.imp_slot = v;
                memcpy(m.imp_code, "Aa0+/zZ9", OPSH_SYMBOLS + 1);
                memcpy(m.imp_decoded.tag, v & 1 ? "WWWW" : "W-W", 4); m.imp_decoded.gender = (uint8_t)(v & 1); m.imp_decoded.tier = (uint8_t)(v % 3);
                m.imp_decoded.interests = (uint16_t)(v >= 4 ? OPX_I(OPX_I_MECHANICS) | OPX_I(OPX_I_BOARD_GAMES) | OPX_I(OPX_I_OLD_WAR_STORIES) : 0x4100u << (v & 1));
                for (int q = 0; q < OPS_IMPORTS; q++) { memcpy(m.op.import[q].tag, "WWWW", 4); m.op.import[q].flags = 1; m.op.import[q].counter = (uint8_t)(q ? 36 - q : 0); m.op.import[q].interests = (uint16_t)(1u << q); }
                snprintf(what, sizeof(what), "import stage %d wide %d v %d", stage, wide, v);
                check_page(&m, wide);
            }
    }
    fprintf(stderr, "menu_overlap: %d page states, %d problems\n", states, failures);
    if (failures) return 2;
    puts("menu_overlap_test: ok");
    return 0;
}
