/* MULTIPLAYER > ONLINE SETUP (owner 11-09): the hub row, the page, its one action and B, through the real menu.c with the console setup flag on.
 * The network side (menu_net.c) is stubbed: this pins the menu contract. Built with -DDCE_MULTIPLAYER=1 -DDIRECTORY_CONSOLE_SETUP=1 by tests/test_directory_console.py. */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "map_mp.h"
#include "menu_mp_opt.h"
#include "exec_hop.h"

#if !(defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP)
#error "online_setup_page_test needs -DDIRECTORY_CONSOLE_SETUP=1"
#endif

static int failures, opens, acts, cancels;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

void menu_online_open(menu_t *m) { (void)m; opens++; }
void menu_online_act(menu_t *m) { (void)m; acts++; }
void menu_directory_cancel(void) { cancels++; }

static uint64_t now;
static menu_sound_t tap(menu_t *m, unsigned key) {
    menu_update(m, 0, now += 20);
    return menu_update(m, key, now += 20);
}

int main(void) {
    static menu_t m;
    menu_init(&m);
    /* F-MP-CONSOLE-LIST: ONLINE SETUP is the first row of the CONSOLE LIST page, no longer a hub row; the hub ends CUSTOMISE, GAME OPTIONS */
    CHECK(MP_HUB_OPTIONS == MP_HUB_CUSTOM + 1 && MP_HUB_ROWS == MP_HUB_OPTIONS + 1 && PAGE_MP_SETUP > PAGE_DEBUG && PAGE_MP_SETUP != PAGE_MP_BROWSER && PAGE_MP_SETUP != PAGE_SKULLS);
    CHECK(menu_mp_page(PAGE_MP_SETUP));
    m.page = PAGE_MP_HUB; m.mp_hub_row = MP_HUB_OFFLINE;
    tap(&m, INPUT_DOWN);
    CHECK(m.mp_hub_row == MP_HUB_ONLINE && m.page == PAGE_MP_HUB);   /* PLAY ONLINE, then GO ONLINE with CROSSPLAY OFF opens the console list */
    tap(&m, INPUT_ACCEPT);
    CHECK(m.page == PAGE_MP_ONLINE);
    m.mp_online_row = MP_ONLINE_GO; m.mp_crossplay &= (uint8_t)~MENU_XPLAY_FIND;
    tap(&m, INPUT_ACCEPT);
    CHECK(m.page == PAGE_MP_KIND && m.mp_kind == MP_KIND_FIND && !menu_mp_crossplay_on(&m) && m.mp_kind_row == MP_KIND_SETUP && opens == 0);   /* CONSOLE LIST opens on ONLINE SETUP */
    tap(&m, INPUT_ACCEPT);
    CHECK(m.page == PAGE_MP_SETUP && opens == 1);
    tap(&m, INPUT_ACCEPT);
    CHECK(m.page == PAGE_MP_SETUP && acts == 1);
    tap(&m, INPUT_ACCEPT);
    CHECK(acts == 2);
    tap(&m, INPUT_DOWN);   /* no other rows */
    CHECK(m.page == PAGE_MP_SETUP);
    tap(&m, INPUT_BACK);
    CHECK(m.page == PAGE_MP_KIND && m.mp_kind == MP_KIND_FIND && m.mp_kind_row == MP_KIND_SETUP && cancels == 1);   /* back to CONSOLE LIST, on its first row */
    tap(&m, INPUT_DOWN);
    CHECK(m.mp_kind_row == MP_KIND_JOIN);   /* JOIN, HOST follow */
    tap(&m, INPUT_BACK);
    CHECK(m.page == PAGE_MP_ONLINE && m.mp_online_row == MP_ONLINE_GO);
    tap(&m, INPUT_BACK);
    CHECK(m.page == PAGE_MP_HUB && m.mp_hub_row == MP_HUB_ONLINE);
    m.mp_hub_row = MP_HUB_CUSTOM;   /* GAME OPTIONS is the last row; the hub wraps to OFFLINE (BOTS) */
    tap(&m, INPUT_DOWN);
    CHECK(m.mp_hub_row == MP_HUB_OPTIONS);
    tap(&m, INPUT_DOWN);
    CHECK(m.mp_hub_row == MP_HUB_OFFLINE);
    printf("online_setup_page: %d failures\n", failures);
    return failures != 0;
}
