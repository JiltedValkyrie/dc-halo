/* Real menu -> lobby -> net_play -> net_proto, with two delayed mock links.
 * No assets or player simulation: this proves connection lifecycle only. */
#include <stdio.h>
#include <stddef.h>
#include "mp_lobby.h"
#include "net_link_mock.h"
static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static menu_t menus[2];
static mp_lobby_t lobbies[2];
static uint32_t builds[2];
static uint64_t input_time;
static void tap(int who, unsigned input) {
    menu_update(&menus[who], 0, input_time += 20);
    menu_update(&menus[who], input, input_time += 20);
}
static void frame(void) {
    for (mock_cur = 0; mock_cur < 2; mock_cur++)
        mp_lobby_tick(&lobbies[mock_cur], &menus[mock_cur], builds[mock_cur]);
    mock_now += 33;
}
static void frames(unsigned n) { while (n--) frame(); }
static void reset(void) {
    memset(links, 0, sizeof links); memset(lobbies, 0, sizeof lobbies);
    nwire = 0; mock_now = 0; mock_dial_ms = 0; mock_fail = 0;
    for (int i = 0; i < 2; i++) {
        menu_init(&menus[i]); menus[i].page = PAGE_MP_NET;
        menus[i].mp_net_role = i; menus[i].mp_net_ip = IPS[0];
        menus[i].mp_net_row = MP_NET_CONNECT;
        builds[i] = mp_lobby_build_id("Halo: DCE 0.5.5+1.abcdef0");
    }
}
static void connect(void) { tap(0, INPUT_ACCEPT); tap(1, INPUT_ACCEPT); frames(50); }
int main(void) {
    reset();
    CHECK(builds[0] == builds[1]);
    CHECK(builds[0] != mp_lobby_build_id("Halo: DCE 0.5.5+2.abcdef0"));
    /* Actual setup action enters the lobby without launching the offline game. */
    menus[0].page = PAGE_MP; menus[0].mp_row = MP_ROW_NETWORK;
    tap(0, INPUT_ACCEPT); CHECK(menus[0].page == PAGE_MP_NET && !menus[0].launch_level);
    tap(0, INPUT_DOWN); CHECK(menus[0].mp_net_row == MP_NET_CONNECT); /* HOST skips address */
    menus[1].mp_net_row = MP_NET_IP3; menus[1].mp_net_ip = 0xC0A801FFu;
    tap(1, INPUT_RIGHT); CHECK(menus[1].mp_net_ip == 0xC0A80100u);
    tap(1, INPUT_LEFT); CHECK(menus[1].mp_net_ip == 0xC0A801FFu);
    menus[1].mp_net_ip = IPS[0]; menus[1].mp_net_row = MP_NET_CONNECT;
    connect();
    CHECK(lobbies[0].play.s.state == NET_S_JOINED && lobbies[1].play.s.state == NET_S_JOINED);
    CHECK(strstr(menus[1].mp_net_status, "Match play is not available") != NULL);
    CHECK(menus[0].mp_net_local_ip == IPS[0] && menus[1].mp_net_local_ip == IPS[1]);
    CHECK(!menus[0].launch_level && !menus[1].launch_level);
    CHECK(menus[0].mp_bots == 3 && menus[1].mp_bots == 3); /* offline picks preserved */
    menus[1].mp_net_row = MP_NET_ROLE;
    tap(1, INPUT_LEFT); CHECK(menus[1].mp_net_role == 1); /* edit locked while open */
    tap(1, INPUT_BACK); frame(); CHECK(menus[1].page == PAGE_MP_NET); /* close is async */
    frames(10); CHECK(menus[1].page == PAGE_MP && !menus[1].mp_net_busy && links[1].state == NET_L_DOWN);
    CHECK(lobbies[0].active && lobbies[0].play.s.state == NET_S_CLOSED);
    menus[1].page = PAGE_MP_NET; menus[1].mp_net_row = MP_NET_CONNECT;
    tap(1, INPUT_ACCEPT); frames(30);
    CHECK(lobbies[0].play.s.state == NET_S_JOINED && lobbies[1].play.s.state == NET_S_JOINED);
    tap(0, INPUT_BACK); frames(30);
    CHECK(menus[0].page == PAGE_MP && !lobbies[1].active);
    CHECK(strstr(menus[1].mp_net_status, "ended") != NULL);

    reset(); builds[1]++;
    connect(); CHECK(!lobbies[1].active && !menus[1].mp_net_busy);
    CHECK(strstr(menus[1].mp_net_status, "Different builds") != NULL);
    frames(500); CHECK(!lobbies[1].active); /* no automatic retry */
    builds[1] = builds[0]; tap(1, INPUT_ACCEPT); frames(30);
    CHECK(lobbies[1].play.s.state == NET_S_JOINED);

    reset(); mock_dial_ms = 12000;
    tap(0, INPUT_ACCEPT); frame(); tap(0, INPUT_BACK); frame();
    CHECK(lobbies[0].closing && menus[0].mp_net_busy && menus[0].page == PAGE_MP_NET);
    frames(400); CHECK(!lobbies[0].active && links[0].state == NET_L_DOWN && menus[0].page == PAGE_MP);
    frames(400); CHECK(links[0].state == NET_L_DOWN);

    reset(); mock_fail = 1; connect();
    CHECK(!lobbies[0].active && !lobbies[1].active);
    CHECK(strstr(menus[0].mp_net_status, "No carrier") != NULL);
    reset(); menus[1].mp_net_ip = 0;
    tap(1, INPUT_ACCEPT); frames(2); CHECK(!lobbies[1].active && links[1].state == NET_L_DOWN);
    CHECK(strstr(menus[1].mp_net_status, "Enter the host") != NULL);
    menus[1].mp_net_ip = IPS[0]; tap(1, INPUT_ACCEPT); frames(400);
    CHECK(!lobbies[1].active && strstr(menus[1].mp_net_status, "No answer") != NULL);
    reset(); connect(); menus[0].page = PAGE_MAIN; frames(20);
    CHECK(!lobbies[0].active && links[0].state == NET_L_DOWN);
    printf("mp_lobby sizes: lobby=%u play=%u menu_fields=%u\n", (unsigned)sizeof(mp_lobby_t), (unsigned)sizeof(net_play_t),
           (unsigned)(sizeof(menu_t) - offsetof(menu_t, mp_net_row)));
    printf("mp_lobby: %d failures\n", failures);
    return failures != 0;
}
