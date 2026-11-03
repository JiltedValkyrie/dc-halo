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
    mw_sink_t sink = {NULL, rect, label, width, NULL};
    menu_draw_info_t info = {0}; info.version = "test"; info.save_message = "";
    for (int theme = 0; theme < 2; theme++) {
        m.theme = theme;
        m.page = PAGE_MP; m.mp_row = MP_ROW_NETWORK; text[0] = 0;
        CHECK(menu_draw_page(&sink, &m, &info) == 1);
        CHECK(strstr(text, "NETWORK") && strstr(text, "START"));
        m.page = PAGE_MP_NET;
        for (int role = 0; role < 2; role++) for (int row = 0; row < MP_NET_ROWS; row++) {
            m.mp_net_role = role; m.mp_net_row = row; text[0] = 0;
            CHECK(menu_draw_page(&sink, &m, &info) == 1);
            CHECK(strstr(text, "NETWORK") && strstr(text, "CONNECT"));
            CHECK(strstr(text, role ? "JOIN" : "HOST"));
        }
        m.mp_net_busy = 1; m.mp_net_local_ip = 0xC0A80114u;
        snprintf(m.mp_net_status, sizeof m.mp_net_status, "Connected. Match play is not available in this build.");
        text[0] = 0; CHECK(menu_draw_page(&sink, &m, &info) == 1);
        CHECK(strstr(text, "DISCONNECT") && strstr(text, "YOUR ADDRESS") && strstr(text, "192.168.1.20"));
        CHECK(strstr(text, "Connected.") && strstr(text, "not available"));
        m.mp_net_busy = 0;
    }
    printf("mp_lobby_draw: %d failures\n", failures);
    return failures != 0;
}
