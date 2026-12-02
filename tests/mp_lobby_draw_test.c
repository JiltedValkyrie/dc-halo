/* The real menu renderer through a recording sink, using synthetic widths.
 * Tests page dispatch, labels/status and component bounds; not font/pixel QA. */
#include <stdio.h>
#include <string.h>
#include "menu_draw.h"
static int failures;
static char text[16384];
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static int green_rows;   /* the ONLINE dot (net_dot, 9 one pixel rows) and lit bars drawn in NET_DOT_GOOD */
static void rect(void *u, int x, int y, int w, int h, uint32_t colour) {
    (void)u;
    if (colour == 0xff6fd08cu && h == 1) green_rows++;
    CHECK(x >= 0 && y >= 0 && w > 0 && h > 0 && x+w <= 640 && y+h <= 480);
}
static uint32_t guest_colour;   /* #487: the colour the guest card's name was drawn in */
static void label(void *u, mw_font_t font, int x, int y, const char *value, uint32_t colour, int pct) {
    (void)u; (void)font; (void)x; (void)y; (void)colour; (void)pct;
    if (!strcmp(value, "GUEST")) guest_colour = colour;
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
        m.page = PAGE_MP_HUB; m.mp_hub_row = MP_HUB_ONLINE; text[0] = 0;
        CHECK(menu_draw_page(&sink, &m, &info) == 1);
        CHECK(strstr(text,"PLAY ONLINE") && strstr(text,"LOCAL") && strstr(text,"HEAD-TO-HEAD") && !strstr(text,"ONLINE SETUP") && !strstr(text,"CONSOLE LIST"));   /* ONLINE SETUP is the CONSOLE LIST page's row, not the hub's */
        CHECK(!strstr(text,"FIND MATCH"));   /* FIND MATCH left the hub: PLAY ONLINE opens it (her 2026-11-30) */
        m.page = PAGE_MP_KIND; m.mp_kind = MP_KIND_FIND; text[0] = 0;
        CHECK(menu_draw_page(&sink, &m, &info) == 1);
        CHECK(strstr(text,"CONSOLE LIST") && !strstr(text,"CROSSPLAY") && strstr(text,"JOIN") && strstr(text,"HOST"));   /* native admission off: the console list, never a CROSSPLAY row */
#if DCE_OPENCE
        m.mp_native = 1; text[0] = 0;
        CHECK(menu_draw_page(&sink, &m, &info) == 1);
        CHECK(strstr(text,"FIND MATCH") && !strstr(text,"CROSSPLAY") && !strstr(text,"ONLINE SETUP") && strstr(text,"JOIN") && !strstr(text,"HOST"));   /* FIND MATCH: JOIN only (#483, Gouache 11-30: no HOST row where this build cannot host) */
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
            CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(i==0 ? !strstr(text,"STATUS") && strstr(text,"LOBBY") : strstr(text,"CHECKING GAME DATA") != NULL);   /* #487: the LOBBY has no STATUS row, its line says it */
            CHECK(strstr(text,"Checking the game files.") && !strstr(text,"try again"));
            m.mp_net.checking=3; text[0]=0;
            CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(i==0 || strstr(text,"CANCELLING DATA CHECK"));
            CHECK(strstr(text,"Finishing cancellation.") && !strstr(text,"try again"));
            m.mp_net.checking=0; m.mp_net.data_error=NET_R_MAP; text[0]=0;
            CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(strstr(text,i==0 ? "Game data check failed." : "GAME DATA CHECK FAILED"));   /* #487: the LOBBY line, a sentence (Gouache 11-30) */
            m.mp_net.data_error=0; m.mp_net.status=NET_PLAY_JOINED; m.mp_net.verified=1;
            m.mp_net.ind.state=NET_IND_ONLINE; m.mp_net.players=2; text[0]=0;
            CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(strstr(text,i==0 ? "Start when everyone is ready." : "Tell the host when you are set.") && strstr(text,"LOBBY") && strstr(text,"LEAVE") && !strstr(text,"STATUS"));   /* #487, Gouache 11-30 */
            CHECK(i==0 ? strstr(text,"START") != NULL : !strstr(text,"START") && !strstr(text,"ADDRESS") && strstr(text,"READY") && strstr(text,"LEAVE"));   /* b26: a DC-hosted guest has READY and LEAVE */
            /* b27 (Jilted Valkyrie): a link that is up and has no round trip sample (a native admission, quality 255) shows the GREEN dot, not the muted grey; no bar is lit for it */
#if DCE_OPENCE
            m.mp_net.ind.quality = 255;
#else
            m.mp_net.ind.quality = NET_Q_GOOD;
#endif
            green_rows = 0; text[0] = 0;
            CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(green_rows >= 9);
            if (i==0) {
                m.mp_net.can_start=1;text[0]=0;
                CHECK(menu_draw_page(&sink,&m,&info)==1);CHECK(strstr(text,"Everyone is ready."));
                /* #487: a host's guest card is mute until its file check, white after; a guest sees every name white; the facts sit at the bottom */
                m.mp_net.can_start=0; m.mp_net.ip=0xC0A80105u; m.mp_net.port=5150;
                m.mp_net.slots[0].present=1; m.mp_net.slots[0].is_host=1; m.mp_net.slots[0].is_you=1; m.mp_net.slots[0].ready=1; strcpy(m.mp_net.slots[0].name,"HOSTNAME");
                m.mp_net.slots[1].present=1; strcpy(m.mp_net.slots[1].name,"GUEST");
                guest_colour=0; text[0]=0;
                CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(guest_colour && guest_colour!=MW_WHITE && strstr(text,"ADDRESS 192.168.001.005 : 05150") && strstr(text,"NOT READY") && strstr(text,"PLAYERS"));   /* mute (the theme's) */
                m.mp_net.slots[1].ready=1; guest_colour=0;
                CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(guest_colour==MW_WHITE);
            } else {
                m.mp_net.match.gametype=0; m.mp_net.match.map=0; m.mp_net.match.score=25;
                m.mp_net.slots[0].present=1; m.mp_net.slots[0].is_host=1; strcpy(m.mp_net.slots[0].name,"HOSTNAME");
                m.mp_net.slots[1].present=1; m.mp_net.slots[1].is_you=1; strcpy(m.mp_net.slots[1].name,"GUEST");
                guest_colour=0; text[0]=0;
                CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(guest_colour && guest_colour!=MW_WHITE && strstr(text,"MAP") && strstr(text,"GAME") && strstr(text,"SCORE") && strstr(text,"VEHICLES") && strstr(text,"25 kills") && strstr(text,"NOT READY"));   /* the four info lines; own card mute until the toggle */
                m.mp_net.slots[1].ready=1; guest_colour=0; text[0]=0;
                CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(guest_colour==MW_WHITE && strstr(text,"Waiting for the host to start."));   /* set: white name, the host's turn */
#if DCE_OPENCE
                m.mp_net.slots[1].ready=0; m.mp_native=1; guest_colour=0; text[0]=0;   /* a PC host's room has no ready wire: no name claims "not ready" (Gouache 11-30), no READY word */
                CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(guest_colour==MW_WHITE && !strstr(text,"NOT READY"));
                m.mp_native=0; m.mp_net.slots[1].ready=1;
#endif
                m.mp_net.match.score=0; text[0]=0;
                CHECK(menu_draw_page(&sink,&m,&info)==1); CHECK(strstr(text,"No limit"));
            }
            memset(&m.mp_net,0,sizeof m.mp_net);
        }
    }
    printf("mp_lobby_draw: %d failures\n", failures);
    return failures != 0;
}
