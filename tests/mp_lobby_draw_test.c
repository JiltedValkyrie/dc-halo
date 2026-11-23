/* The real menu renderer through a recording sink, using synthetic widths.
 * Tests page dispatch, labels/status and component bounds; not font/pixel QA. */
#include <stdio.h>
#include <string.h>
#include "menu_draw.h"
static int failures;
static char text[16384];
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static void rect(void *u, int x, int y, int w, int h, uint32_t colour) {
    (void)u; (void)colour;
    CHECK(x >= 0 && y >= 0 && w > 0 && h > 0 && x+w <= 640 && y+h <= 480);
}
static void label(void *u, mw_font_t font, int x, int y, const char *value, uint32_t colour, int pct) {
    (void)u; (void)font; (void)x; (void)y; (void)colour; (void)pct;
    size_t used = strlen(text);
    snprintf(text+used, sizeof text-used, "%s ", value);
}
static int width(void *u, mw_font_t font, const char *value, int pct) {
    (void)u; (void)font;
    return (int)strlen(value) * 8 * pct / 100;
}
int main(void) {
    menu_t m; menu_init(&m);
    m.mp_join_digits[MENU_MP_JOIN_ADDR-1]=1; /* joined fixture has a valid host address */
    mw_sink_t sink = {.rect=rect, .text=label, .width=width};
    menu_draw_info_t info = {0}; info.version = "test"; info.save_message = "";
    for (int theme = 0; theme < 2; theme++) {
        m.theme = theme;
        m.page = PAGE_MP_HUB; m.mp_hub_row = MP_HUB_CONSOLE; text[0] = 0;
        CHECK(menu_draw_page(&sink, &m, &info) == 1);
        CHECK(strstr(text,"CONSOLE LIST") && strstr(text,"LOCAL") && strstr(text,"HEAD-TO-HEAD") && !strstr(text,"ONLINE SETUP"));   /* ONLINE SETUP is the CONSOLE LIST page's row, not the hub's */
        CHECK((strstr(text,"FIND MATCH") != NULL) == (DCE_OPENCE != 0));   /* FIND MATCH (the crossplay list) is shown in a crossplay image only: hidden, no faint row (her 11-05 rule) */
        m.page = PAGE_MP_KIND; m.mp_kind = MP_KIND_FIND; text[0] = 0;
        CHECK(menu_draw_page(&sink, &m, &info) == 1);
        CHECK(strstr(text,"CONSOLE LIST") && !strstr(text,"CROSSPLAY") && strstr(text,"JOIN") && strstr(text,"HOST"));   /* native admission off: the console list, never a CROSSPLAY row */
#if DCE_OPENCE
        m.mp_native = 1; text[0] = 0;
        CHECK(menu_draw_page(&sink, &m, &info) == 1);
        CHECK(strstr(text,"FIND MATCH") && !strstr(text,"CROSSPLAY") && !strstr(text,"ONLINE SETUP") && strstr(text,"JOIN") && strstr(text,"HOST"));   /* FIND MATCH: JOIN, HOST only */
        m.mp_native = 0;
#endif
        m.mp_kind = MP_KIND_LAN; text[0] = 0;
        CHECK(menu_draw_page(&sink, &m, &info) == 1);
        CHECK(strstr(text,"CROSSPLAY") && strstr(text,"JOIN") && strstr(text,"HOST"));
        /* F-MP-ROOM-RULES: first setup keeps CROSSPLAY, the room's setup has none and reads DONE */
        m.page = PAGE_MP; m.mp_row = MP_ROW_TYPE; m.mp_round_edit = 0; text[0] = 0;
        CHECK(menu_draw_page(&sink, &m, &info) == 1);
        CHECK(strstr(text,"CROSSPLAY") && strstr(text,"START") && !strstr(text,"DONE"));
        m.mp_round_edit = 1; text[0] = 0;
        CHECK(menu_draw_page(&sink, &m, &info) == 1);
        CHECK(!strstr(text,"CROSSPLAY") && strstr(text,"DONE"));
        m.mp_round_edit = 0;
        const menu_page_t pages[] = {PAGE_MP_HOST,PAGE_MP_JOIN};
        for (unsigned i=0; i<2; i++) {
            m.page=pages[i]; m.mp_join_row=MP_JOIN_GO;
            m.mp_net.checking=1; text[0]=0;
            CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(strstr(text,"CHECKING GAME DATA"));
            CHECK(strstr(text,"Checking the game files.") && !strstr(text,"try again"));
            m.mp_net.checking=3; text[0]=0;
            CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(strstr(text,"CANCELLING DATA CHECK"));
            CHECK(strstr(text,"Finishing cancellation.") && !strstr(text,"try again"));
            m.mp_net.checking=0; m.mp_net.data_error=NET_R_MAP; text[0]=0;
            CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(strstr(text,"GAME DATA CHECK FAILED"));
            m.mp_net.data_error=0; m.mp_net.status=NET_PLAY_JOINED;
            m.mp_net.ind.state=NET_IND_ONLINE; m.mp_net.players=2; text[0]=0;
            CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(strstr(text,"Waiting for"));
            if (i==0) {
                m.mp_net.can_start=1;text[0]=0;
                CHECK(menu_draw_page(&sink,&m,&info)==1);CHECK(strstr(text,"Both players are ready"));
            }
            memset(&m.mp_net,0,sizeof m.mp_net);
        }
    }
    printf("mp_lobby_draw: %d failures\n", failures);
    return failures != 0;
}
