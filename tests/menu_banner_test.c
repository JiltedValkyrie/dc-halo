/* F-MENU-BANNERS host test: tests/menu_banner_test <menu_banners_sp.pak>
 * (1) the pack parser (src/menu_banner_pack.h) takes the pack the tool wrote and refuses each broken variant;
 * (2) the frame sink's picture requests (menu_sink_frame.c): BEGIN / request / END, the loader and the freer, a refused set, no loader;
 * (3) LEVEL SELECT on the title page asks for the picture of the selected map, not during a game in progress, not for the pause (level_paused), and
 *     DOSSIER draws its 1 px rule round the picture (FEET FIRST none). The picture itself is drawn by scene.c (not in this build). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "menu_banner_pack.h"
#include "menu_draw.h"
#include "menu_sink_frame.h"
#include "menu_widgets.h"
#include "menu_draw.h"

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "menu_banner_test FAILED line %d: %s\n", __LINE__, #c); failures++; } } while (0)

/* ---- (2) the frame sink's requests, with a fake loader and freer */
static int loads, frees, load_answer = 1, last_set = -1;
static int fake_load(int set) { loads++; last_set = set; return load_answer; }
static void fake_free(void) { frees++; }
static int fake_count = 10;   /* the banners the fake pack holds (a short pack holds fewer) */
static int fake_has(int set, int id) { return set == MW_IMAGE_SP && id >= 0 && id < fake_count; }
static const menu_frame_banners_t fake = { fake_load, fake_free, fake_has };

/* ---- (3) the page: recording sink, the frame sink's image hook (set by menu_frame_sink) */
static int rules_drawn, rects_total;
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) {
    (void)u; (void)argb;
    rects_total++;
    /* DOSSIER v2: the picture 236 x 133 at (363, 76), the card's width (Gouache 2026-11-03: the level's name is the row, the list to x 339) */
    if ((x == 335 && y == 111 && w == 290 && h == 1) || (x == 335 && y == 274 && w == 290 && h == 1) || (x == 335 && y == 112 && w == 1 && h == 162) || (x == 624 && y == 112 && w == 1 && h == 162)) rules_drawn++;   /* UI-11: the picture right of the panel, 336,112 288 x 162 */
}
static int card_min, card_max;   /* the baselines of the card's text (x from the card's left edge, above the help strip) */
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u; (void)f; (void)s; (void)argb; (void)pct;
    if (x >= mw_theme->card_x && b > 120 && b < 440) {   /* the theme's own card */ if (b < card_min) card_min = b; if (b > card_max) card_max = b; }
}
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; (void)f; (void)pct; return (int)strlen(s) * 7; }

static int page_draw(menu_t *m, int level_paused, int *requested_set, int *requested_id, int *drawn_rect) {
    static menu_frame_t surface;   /* the frame sink's pixels are not touched here: the rect and text of the recording sink replace its drawing */
    mw_sink_t s;
    menu_frame_sink(&s, &surface);
    s.rect = rec_rect; s.text = rec_text; s.width = rec_width;   /* keep s.image: the frame sink's picture requests */
    menu_draw_info_t info = { 0, 0, level_paused, 1, 1, 0, 1234, "0.5.5 Build 1", "", NULL, 0 };
    rules_drawn = rects_total = 0;
    card_min = 9999; card_max = 0;
    menu_draw_page(&s, m, &info);
    int set = -1, id = -1, x = 0, y = 0, w = 0, h = 0;
    const int on = menu_frame_banner(&set, &id, &x, &y, &w, &h);
    *requested_set = set; *requested_id = id;
    drawn_rect[0] = x; drawn_rect[1] = y; drawn_rect[2] = w; drawn_rect[3] = h;
    return on;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: menu_banner_test menu_banners_sp.pak\n"); return 2; }

    /* (1) the pack */
    FILE *f = fopen(argv[1], "rb");
    CHECK(f != NULL);
    if (!f) return 1;
    static uint8_t blob[1 << 20];
    const size_t size = fread(blob, 1, sizeof(blob), f);
    fclose(f);
    menu_banner_pack_t pack;
    CHECK(menu_banner_pack_parse(blob, size < MENU_BANNER_HEAD_MAX ? size : MENU_BANNER_HEAD_MAX, size, &pack));
    CHECK(pack.count == 10);                                   /* the ten campaign maps */
    CHECK(pack.data_offset == 352);                            /* 16 + 10 x 32 = 336, aligned to 32 */
    CHECK(pack.row[0].length == MENU_BANNER_BYTES && pack.row[0].offset == pack.data_offset);
    CHECK(MENU_BANNER_BYTES == 65536);
    {   /* broken variants: each refused (a clean copy of the head for each one) */
        static uint8_t bad[MENU_BANNER_HEAD_MAX];
#define BAD(index, value) do { memcpy(bad, blob, MENU_BANNER_HEAD_MAX); bad[index] = (value); CHECK(!menu_banner_pack_parse(bad, MENU_BANNER_HEAD_MAX, size, &pack)); } while (0)
        BAD(0, 'X');             /* magic */
        BAD(4, 2);               /* version */
        BAD(8, 0);               /* count 0 */
        BAD(8, 17);              /* count past the table's room */
        BAD(12, 64);             /* data offset not the first aligned byte after the table */
        BAD(16 + 12, 2);         /* format */
        BAD(16 + 4, 0x10);       /* length (low byte of 65,536 + 16) */
        BAD(16 + 8, 128);        /* width */
        BAD(16, 0x21);           /* offset: not 32 aligned, and before the data */
#undef BAD
        CHECK(!menu_banner_pack_parse(blob, 15, size, &pack));                              /* short head */
        CHECK(!menu_banner_pack_parse(blob, MENU_BANNER_HEAD_MAX, 1000, &pack));             /* a file smaller than its last banner */
        CHECK(menu_banner_pack_parse(blob, MENU_BANNER_HEAD_MAX, size, &pack));              /* the good pack still parses */
    }

    /* (2) the frame sink's requests */
    menu_frame_t surface = { NULL, 640, 480, 0, 0, 0, 0, 0 };
    mw_sink_t s;
    menu_frame_sink(&s, &surface);
    CHECK(s.image != NULL);
    int set = -1, id = -1, x = 0, y = 0, w = 0, h = 0;
    menu_frame_set_banners(&fake);
    CHECK(s.image(s.user, MW_IMAGE_BEGIN, 0, 0, 0, 0, 0) == 0);
    CHECK(menu_frame_banner(&set, &id, &x, &y, &w, &h) == 0);
    CHECK(s.image(s.user, MW_IMAGE_SP, 3, 334, 76, 270, 152) == 1 && loads == 1 && last_set == MW_IMAGE_SP);
    CHECK(menu_frame_banner(&set, &id, &x, &y, &w, &h) == 1 && set == MW_IMAGE_SP && id == 3 && x == 334 && y == 76 && w == 270 && h == 152);
    CHECK(s.image(s.user, MW_IMAGE_END, 0, 0, 0, 0, 0) == 0 && frees == 0);   /* asked for: kept */
    CHECK(menu_frame_banner(&set, &id, &x, &y, &w, &h) == 1);                 /* the held request, on the next frame too */
    CHECK(s.image(s.user, MW_IMAGE_BEGIN, 0, 0, 0, 0, 0) == 0);
    CHECK(s.image(s.user, MW_IMAGE_END, 0, 0, 0, 0, 0) == 0 && frees == 1);   /* no picture on this page: freed */
    CHECK(menu_frame_banner(&set, &id, &x, &y, &w, &h) == 0);
    load_answer = 0;
    CHECK(s.image(s.user, MW_IMAGE_SP, 5, 334, 76, 270, 152) == 0 && loads == 2);   /* the loader refuses (no pack, no VRAM): no picture */
    CHECK(menu_frame_banner(&set, &id, &x, &y, &w, &h) == 0);
    CHECK(s.image(s.user, MW_IMAGE_SP, 6, 334, 76, 270, 152) == 0 && loads == 2);   /* refused on this page: the loader is not asked again on every redraw */
    CHECK(s.image(s.user, MW_IMAGE_END, 0, 0, 0, 0, 0) == 0 && frees == 1);        /* the page asked (and was refused): the memory stays */
    CHECK(s.image(s.user, MW_IMAGE_BEGIN, 0, 0, 0, 0, 0) == 0);
    CHECK(s.image(s.user, MW_IMAGE_END, 0, 0, 0, 0, 0) == 0 && frees == 2);        /* the page left: freed, the refusal forgotten */
    load_answer = 1;
    CHECK(s.image(s.user, MW_IMAGE_SP, 6, 334, 76, 270, 152) == 1 && loads == 3);  /* asked again after the page was left */
    CHECK(s.image(s.user, MW_IMAGE_BEGIN, 0, 0, 0, 0, 0) == 0);
    CHECK(s.image(s.user, MW_IMAGE_END, 0, 0, 0, 0, 0) == 0 && frees == 3);
    load_answer = 1;
    CHECK(s.image(s.user, MW_IMAGE_SP, -1, 334, 76, 270, 152) == 0);          /* no id */
    menu_frame_set_banners(NULL);
    CHECK(s.image(s.user, MW_IMAGE_SP, 4, 334, 76, 270, 152) == 0);           /* no loader in this build: text only */
    menu_frame_set_banners(&fake);

    /* (3) LEVEL SELECT on the title page */
    menu_t m;
    menu_init(&m);
    m.page = PAGE_CAMPAIGN; m.level = 2; m.campaign_row = 1; m.theme = 1; m.campaign_active = 0;
    int requested_set, requested_id, rect[4];
    int on = page_draw(&m, 0, &requested_set, &requested_id, rect);
    CHECK(on == 1 && requested_set == MW_IMAGE_SP && requested_id == 2);       /* the selected map's picture (a50) */
    CHECK(rect[0] == 336 && rect[1] == 112 && rect[2] == 288 && rect[3] == 162);   /* UI-11: right of the panel (304 wide), 288 wide */
    CHECK(rules_drawn == 4);                                                    /* DOSSIER: the 1 px rule round the picture */
    m.theme = 0;
    on = page_draw(&m, 0, &requested_set, &requested_id, rect);
    CHECK(on == 1 && rules_drawn == 0);                                         /* FEET FIRST: the picture, no rule */
    CHECK(rect[0] == 336 && rect[1] == 112 && rect[2] == 288 && rect[3] == 162);   /* the same picture in both themes */
    CHECK(rect[0] >= 304);                                                      /* the picture sits right of the panel: no text under it */
    m.level = 9;
    on = page_draw(&m, 0, &requested_set, &requested_id, rect);
    CHECK(on == 1 && requested_id == 9);                                        /* the selected level follows the list */
    CHECK(rect[0] >= 304);
    m.campaign_active = 1; m.campaign_row = 3;
    on = page_draw(&m, 0, &requested_set, &requested_id, rect);
    CHECK(on == 0);                                                             /* a game in progress keeps the text, no picture */
    m.campaign_active = 0;
    on = page_draw(&m, 1, &requested_set, &requested_id, rect);
    CHECK(on == 0);                                                             /* the pause page (level_paused) keeps its text */
    m.page = PAGE_CAMPAIGN; m.level = 9; m.campaign_active = 0; m.theme = 1;
    fake_count = 9;   /* a pack with nine banners: id 9 (d40) is not in it */
    on = page_draw(&m, 0, &requested_set, &requested_id, rect);
    CHECK(on == 0 && rules_drawn == 0);                                         /* no hole: no picture */
    fake_count = 10;
    on = page_draw(&m, 0, &requested_set, &requested_id, rect);
    CHECK(on == 1 && rect[0] >= 304);
    m.page = PAGE_MAIN;
    on = page_draw(&m, 0, &requested_set, &requested_id, rect);
    CHECK(on == 0 && frees >= 1);                                               /* another page: nothing asked, the pictures freed */

    if (failures) { printf("menu_banner_test: %d failures\n", failures); return 1; }
    printf("menu_banner_test: ok\n");
    return 0;
}
