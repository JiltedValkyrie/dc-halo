/* tests/ledger_fit_test <fonts.pak> <outpost_story.bin>: F-CONTRACT-LEDGER-DIM geometry. For each of the 27 contracts the brief's two story lines and the Enemy / Hold ledger go through mw_wrap_fit2 with the
 * panel card's numbers (width 272, lead 14, room base + 4 * 14 = PANEL_NOTE_LINES 3 + PANEL_DIM_LINES 2 lines, 100 % down to 70 %); the draw calls are recorded. Pins: contract 1 (story 3 lines + ledger 2 in the menu
 * font) draws at 100 % in 5 lines inside the room; no contract draws below the room; the report line lists the worst. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "menu_widgets.h"
#include "outpost_chain.h"
#include "outpost_story.h"

static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
static int rec_n, rec_pct, rec_last_y;
static void s_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)argb; }
static int s_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void s_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) { (void)u; (void)f; (void)x; (void)s; (void)argb; rec_n++; rec_pct = pct; if (b > rec_last_y) rec_last_y = b; }
int main(int argc, char **argv) {
    if (argc < 3 || font_load(argv[1]) != 0) { fprintf(stderr, "usage: ledger_fit_test fonts.pak outpost_story.bin\n"); return 2; }
    FILE *f = fopen(argv[2], "rb"); if (!f) return 2;
    static uint8_t buf[1 << 18]; const size_t n = fread(buf, 1, sizeof(buf), f); fclose(f);
    ost_img_t im; if (!ost_open(&im, buf, n)) { fprintf(stderr, "bad story bin\n"); return 2; }
    mw_sink_t sink = { NULL, s_rect, s_text, s_width, NULL, NULL, NULL, NULL };
    const int base = 100, bottom = base + 4 * 14, w = 288 - 16;   /* menu_draw.c PANEL_TEXT_X 16, PANEL_VALUE_R 288, PANEL_NOTE_LINES 3 + PANEL_DIM_LINES 2 */
    int worst_y = 0, worst_n = 0, worst_pct = 100, worst_c = 0, c1_pct = 0, c1_n = 0, c1_y = 0, fail = 0;
    for (unsigned k = 1; k <= OPC_CONTRACTS; k++) {
        const opc_contract_t *c = opc_get(k);
        const char *lines[3] = { 0, 0, 0 };
        const int cnt = ost_brief(&im, k, lines);
        char story[200] = "", ledger[128];
        for (int i = 0; i < cnt && i < 2; i++) { strcat(story, lines[i]); if (i + 1 < cnt && i < 1) strcat(story, " "); }
        snprintf(ledger, sizeof(ledger), "Enemy: %s. Hold %s for 10 waves%s.", opc_side_names[c->side], c->place, (c->flags & OPC_F_MAYHEM) ? "; the last wave is MAYHEM" : "");
        rec_n = 0; rec_pct = 100; rec_last_y = 0;
        const int h = mw_wrap_fit2(&sink, MW_FONT_SMALL, 16, base, story, MW_BODY, ledger, MW_MUTE, w, 14, bottom, 100, 70);
        if (k == 1) { c1_pct = rec_pct; c1_n = rec_n; c1_y = rec_last_y; }
        if (rec_last_y > worst_y) { worst_y = rec_last_y; worst_n = rec_n; worst_pct = rec_pct; worst_c = (int)k; }
        if (rec_pct == 70 && rec_last_y > bottom + 4) { printf("contract %u overflows: %d lines at %d %%, last baseline %d, room %d, height %d\n", k, rec_n, rec_pct, rec_last_y, bottom, h); fail++; }
    }
    printf("ledger_fit: contract 1: %d lines at %d %%, last baseline %d (room %d); worst contract %d: %d lines at %d %%, last baseline %d\n", c1_n, c1_pct, c1_y, bottom, worst_c, worst_n, worst_pct, worst_y);
    if (c1_pct != 100 || c1_n != 5 || c1_y > bottom || worst_y > bottom) { printf("FAIL contract 1 must be 100 %% inside the room\n"); fail++; }
    return fail ? 1 : 0;
}
