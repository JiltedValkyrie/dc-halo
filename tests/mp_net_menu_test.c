/* tests/mp_net_menu_test.c (F-NET-JOIN-UI, MP ELF only: -DDCE_MULTIPLAYER=1): the MULTIPLAYER HOST / JOIN / LEAVE pages through the real menu.c and
 * src/net/menu_net.c over the mock link (tests/net_mock.h). Console 0 is the menu's; console 1 a bare net_play.h peer. HOST dials, waits, a player joins
 * (plates, callsigns, colours), B keeps the link, B back to the hub asks LEAVE MULTIPLAYER, DISCONNECT closes it; JOIN types the address digit by digit (clamped),
 * joins a peer host and shows its setup; the lobby's START alone (UI-13: the match with bots) closes the link first; a failed link is closed at once and its error
 * stays. HOST is SET UP MATCH's START from LOCAL (LAN); JOIN is LOCAL (LAN)'s JOIN BY ADDRESS. Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "net_mock.h"
#include "net/xbox_probe.h"   /* XBP_RUN_MS */
#include "map_mp.h"           /* MAP_MP_DEFAULT */

#if !(defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER)
#error "mp_net_menu_test needs -DDCE_MULTIPLAYER=1 (the MP ELF's menu)"
#endif

const char *halo_version_long(void) { return "Halo: DCE 0.0.0+1.test"; }

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint32_t build_hash(void) {   /* as menu_net.c: FNV-1a of the version */
    uint32_t h = 2166136261u;
    for (const char *c = halo_version_long(); *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
    return h;
}

static menu_t m;
static net_play_t peer;
static int st_peer;

/* ms of 33 ms frames: the menu (console 0) then the peer (console 1) */
static void frames(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 33, mock_now += 33) {
        mock_cur = 0; menu_update(&m, 0, mock_now);
        mock_cur = 1; st_peer = net_play_poll(&peer, 0, 0);
    }
}
static menu_sound_t tap(unsigned key) {
    mock_cur = 0;
    menu_update(&m, 0, mock_now += 20);
    return menu_update(&m, key, mock_now += 20);
}
/* her rule 11-05: a failure is a pop-up with its reason (menu_mp_fail); A or B closes it with the menu tick */
static int popup(int kind, const char *text) { return m.load_error[0] && m.load_error_back == kind && !strcmp(m.load_error, text); }
static int close_popup(unsigned key) { return tap(key) == MENU_MOVE && !m.load_error[0]; }
#define XBOX_IP 0xC0A8011Eu   /* 192.168.1.30: a fake Xbox on the wire */
/* frames as frames(), and a fake Xbox: takes each broadcast search off the wire and, if answer, echoes its nonce from 5150 to the search's 5151; returns the searches seen */
static int xbox_frames(uint32_t ms, int answer) {
    int seen = 0;
    for (uint32_t t = 0; t < ms; t += 33, mock_now += 33) {
        mock_cur = 0; menu_update(&m, 0, mock_now);
        for (int i = 0; i < nwire; i++) {
            if (wire[i].to_ip != 0xFFFFFFFFu) continue;
            const mock_dg_t s = wire[i];
            wire[i--] = wire[--nwire];
            seen++;
            if (!answer || nwire >= 256) continue;
            mock_dg_t *r = &wire[nwire++];
            memset(r, 0, sizeof *r);
            r->at = mock_now + 20; r->from_ip = XBOX_IP; r->from_port = 5150; r->to_ip = s.from_ip; r->to_port = s.from_port; r->len = 48;
            memcpy(r->b, s.b + 7, 8);   /* an advert starts with the client's nonce */
        }
    }
    return seen;
}
static void reset(uint32_t dial_ms) {
    memset(links, 0, sizeof links); nwire = 0; mock_dial_ms = dial_ms; mock_fail = 0; mock_port_fail = 0; mock_opens[0] = mock_opens[1] = 0;
    memset(&peer, 0, sizeof peer);
    menu_init(&m);
    memcpy(m.op.tag, "VALK", 5);
    m.page = PAGE_MP; m.mp_kind = MP_KIND_LAN;   /* SET UP MATCH from LOCAL (LAN) */
}

int main(void) {
    mock_now = 5000;
    const net_player_t PEER = { 40, "ZEALOT" };

    /* HOST on dial-up: CONNECTING while dialling (the status line knows it dials), then WAITING with this console's address and one plate */
    reset(3000);
    m.mp_row = MP_ROW_START;
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_HOST && mock_opens[0] == 1);
    frames(500);
    CHECK(m.mp_net.ind.state == NET_IND_CONNECTING && m.mp_net.trying == NET_LINK_MODEM && m.mp_net.busy && m.mp_net.players == 0);
    frames(3000);
    CHECK(m.mp_net.ind.state == NET_IND_WAITING && m.mp_net.status == NET_PLAY_WAITING && m.mp_net.ip == IPS[0] && m.mp_net.port == NET_PORT_DEFAULT);
    CHECK(m.mp_net.players == 1 && m.mp_net.slots[0].is_you && m.mp_net.slots[0].is_host && !strcmp(m.mp_net.slots[0].name, "VALK") && !m.mp_net.slots[1].present);
    CHECK(m.mp_net.slots[0].colour == m.op.colour);
    /* a player joins: two plates, its callsign and ping; the peer has the host's callsign and this page's setup */
    mock_cur = 1; CHECK(net_play_join(&peer, build_hash(), &PEER, IPS[0], NET_PORT_DEFAULT, 0) == 0);   /* its own 3 s dial */
    frames(4500);
    CHECK(m.mp_net.status == NET_PLAY_JOINED && m.mp_net.ind.state == NET_IND_ONLINE && m.mp_net.players == 2);
    CHECK(!strcmp(m.mp_net.slots[1].name, "ZEALOT") && m.mp_net.slots[1].colour == 40 && m.mp_net.slots[1].ping_ms != NET_PING_NONE);
    CHECK(st_peer == NET_PLAY_JOINED && !strcmp(peer.s.peer.name, "VALK") && net_play_match(&peer)->map == (uint8_t)m.mp_map && net_play_match(&peer)->score == 15);
    CHECK(tap(INPUT_ACCEPT) == MENU_SILENT && m.page == PAGE_MP_HOST && !m.mp_start_wait);   /* START with a player: the network match is not in this build */
    /* B: the session ends (the peer sees it), the link stays up, no second dial */
    CHECK(tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MP);
    frames(300);
    CHECK(links[0].state == NET_L_UP && m.mp_net.busy && st_peer == NET_PLAY_ENDED && mock_opens[0] == 1);
    CHECK(tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_KIND && tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_HUB);   /* SET UP MATCH, LOCAL (LAN): no question */
    /* B on the hub: LEAVE MULTIPLAYER asks; STAY CONNECTED goes back; DISCONNECT closes the link and leaves */
    CHECK(tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_LEAVE && m.mp_leave_row == MP_LEAVE_STAY);
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_HUB);
    tap(INPUT_BACK); tap(INPUT_DOWN);
    CHECK(m.page == PAGE_MP_LEAVE && m.mp_leave_row == MP_LEAVE_DISCONNECT);
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MAIN);
    frames(200);
    CHECK(links[0].state == NET_L_DOWN && !m.mp_net.busy && m.mp_net.ind.state == NET_IND_NONE);

    /* TEAM SLAYER: the team's colour on the wire (BLUE); no callsign: SPARTAN */
    reset(0);
    m.mp_type = 1; m.mp_team = 1; m.mp_score = menu_mp_score_default(1); m.op.tag[0] = 0;
    m.mp_row = MP_ROW_START; tap(INPUT_ACCEPT);
    frames(200);
    mock_cur = 1; net_play_join(&peer, build_hash(), &PEER, IPS[0], NET_PORT_DEFAULT, 0);
    frames(1000);
    CHECK(st_peer == NET_PLAY_JOINED && peer.s.peer.colour == 170 && !strcmp(peer.s.peer.name, "SPARTAN") && net_play_match(&peer)->gametype == 1 && net_play_match(&peer)->score == 50);
    mock_cur = 0; menu_net_leave(); frames(200);

    /* JOIN: the address is typed; the default (192.168.001.000) is no host, so JOIN does nothing; a digit over 255 reads 255 */
    reset(0);
    m.page = PAGE_MP_KIND; m.mp_kind_row = MP_KIND_JOIN;
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_JOIN && m.mp_join_row == MP_JOIN_ADDRESS && mock_opens[0] == 0);
    CHECK(menu_mp_join_ip(&m) == 0 && menu_mp_join_port(&m) == NET_PORT_DEFAULT);
    tap(INPUT_UP); tap(INPUT_UP); CHECK(m.mp_join_row == MP_JOIN_PORT); tap(INPUT_DOWN); CHECK(m.mp_join_row == MP_JOIN_GO);
    CHECK(tap(INPUT_ACCEPT) == MENU_MOVE && mock_opens[0] == 0 && popup(MENU_POP_JOIN, "The address is not valid. Check all four numbers."));
    CHECK(tap(INPUT_DOWN) == MENU_SILENT && m.mp_join_row == MP_JOIN_GO);   /* the pop-up has the pad */
    CHECK(close_popup(INPUT_ACCEPT) && m.page == PAGE_MP_JOIN && m.mp_join_row == MP_JOIN_GO);
    memcpy(m.mp_join_digits, (const uint8_t[]){ 1, 9, 2, 1, 6, 8, 0, 0, 1, 0, 2, 1, 0, 0, 0, 0, 0 }, MENU_MP_JOIN_DIGITS);   /* a host, port 00000 */
    CHECK(tap(INPUT_ACCEPT) == MENU_MOVE && popup(MENU_POP_JOIN, "The port must be between 1 and 65535.") && mock_opens[0] == 0 && close_popup(INPUT_BACK));
    memcpy(m.mp_join_digits, (const uint8_t[]){ 1, 9, 2, 1, 6, 8, 0, 0, 1, 0, 0, 0, 0, 5, 1, 5, 0 }, MENU_MP_JOIN_DIGITS);
    tap(INPUT_UP); tap(INPUT_UP); CHECK(m.mp_join_row == MP_JOIN_ADDRESS);
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.mp_join_edit && m.mp_join_pos == 0);
    tap(INPUT_UP);   /* 192 -> 292 -> 255 */
    CHECK(m.mp_join_digits[0] == 2 && m.mp_join_digits[1] == 5 && m.mp_join_digits[2] == 5);
    tap(INPUT_LEFT); CHECK(m.mp_join_pos == MENU_MP_JOIN_ADDR - 1);   /* LEFT from the first digit wraps to the last digit of the address */
    tap(INPUT_DOWN); CHECK(m.mp_join_digits[MENU_MP_JOIN_ADDR - 1] == 9);   /* 0 -> 9 */
    tap(INPUT_RIGHT); CHECK(m.mp_join_pos == 0);
    CHECK(tap(INPUT_BACK) == MENU_ACCEPT && !m.mp_join_edit && m.page == PAGE_MP_JOIN);   /* B ends the edit, stays on the page */
    memcpy(m.mp_join_digits, (const uint8_t[]){ 1, 9, 2, 1, 6, 8, 0, 0, 1, 0, 2, 1 }, 12);
    CHECK(menu_mp_join_ip(&m) == IPS[1]);
    /* port: 99999 reads 65535 */
    tap(INPUT_DOWN); CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.mp_join_pos == MENU_MP_JOIN_ADDR);
    tap(INPUT_DOWN);   /* 05150 -> 95150 -> 65535 */
    CHECK(menu_mp_join_port(&m) == 65535u);
    tap(INPUT_ACCEPT);
    memcpy(m.mp_join_digits + MENU_MP_JOIN_ADDR, (const uint8_t[]){ 0, 5, 1, 5, 0 }, 5);
    /* the peer hosts; JOIN asks it: JOINING, then JOINED with the host's setup */
    const net_match_t pm = { 0, 4, 1, 25, 3u, 0u };
    mock_cur = 1; CHECK(net_play_host(&peer, build_hash(), &pm, &PEER, 0) == 0);
    frames(100);
    tap(INPUT_DOWN); CHECK(m.mp_join_row == MP_JOIN_GO);
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && mock_opens[0] == 1);
    frames(1000);
    CHECK(m.mp_net.status == NET_PLAY_JOINED && m.mp_net.match.map == 4 && m.mp_net.match.gametype == 1 && m.mp_net.match.score == 25 && st_peer == NET_PLAY_JOINED);
    CHECK(m.mp_net.players == 2 && m.mp_net.slots[0].is_host && !strcmp(m.mp_net.slots[0].name, "ZEALOT") && m.mp_net.slots[1].is_you);

    /* back, HOST, START: the lobby on the same link; its START alone closes the link first, the match with bots starts once it is down */
    CHECK(tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_KIND && m.mp_kind_row == MP_KIND_JOIN);
    tap(INPUT_DOWN); CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP);
    m.mp_row = MP_ROW_START;
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_HOST && mock_opens[0] == 1);
    frames(100);
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.mp_start_wait && m.launch_level == 0 && m.page == PAGE_MP_HOST);
    frames(200);
    CHECK(!m.mp_start_wait && m.launch_level == 17 && m.page == PAGE_MAIN && links[0].state == NET_L_DOWN);

    /* B during the dial: the dial ends with no session (the dot says the link is up, LEAVE asks); START while a dial runs, then B: no LEAVE page, the
     * close goes on and the match starts once the link is down; HOST / JOIN while it closes are refused */
    reset(2000);
    m.mp_row = MP_ROW_START; tap(INPUT_ACCEPT);
    frames(500);
    CHECK(tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MP);
    frames(2000);
    CHECK(links[0].state == NET_L_UP && m.mp_net.status == NET_PLAY_ENDED && m.mp_net.ind.state == NET_IND_ONLINE && m.mp_net.players == 0 && m.mp_net.busy);
    mock_cur = 1; net_play_join(&peer, build_hash(), &PEER, IPS[0], NET_PORT_DEFAULT, 0);
    frames(3000);
    CHECK(m.mp_net.status == NET_PLAY_ENDED && st_peer != NET_PLAY_JOINED);   /* nobody listens */
    mock_cur = 0; menu_net_leave(); frames(200);
    reset(2000);
    m.mp_row = MP_ROW_START; tap(INPUT_ACCEPT);   /* the lobby, dialling */
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.mp_start_wait && m.page == PAGE_MP_HOST);   /* START alone while the dial runs: the close is asked */
    CHECK(tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MP && !m.mp_start_wait);   /* B: the match is off */
    frames(2500);
    CHECK(links[0].state == NET_L_DOWN && m.launch_level == 0);
    reset(0);
    m.mp_row = MP_ROW_START; tap(INPUT_ACCEPT);
    frames(200);
    tap(INPUT_ACCEPT);   /* the lobby's START alone: the close starts */
    CHECK(m.mp_start_wait && links[0].state == NET_L_CLOSING);
    mock_cur = 0; CHECK(menu_net_host(&m) == -1 && menu_net_join(&m) == -1);   /* HOST / JOIN refused while the link closes (the page stays) */
    frames(200);
    CHECK(m.launch_level == 17 && m.page == PAGE_MAIN);

    /* the dial fails (no carrier): the link is closed at once, the error stays on the page; HOST again opens a new one */
    reset(500);
    mock_fail = 1;
    m.mp_row = MP_ROW_START; tap(INPUT_ACCEPT);
    frames(1000);
    CHECK(m.mp_net.error == NET_E_NO_CARRIER && links[0].state == NET_L_DOWN && !m.mp_net.busy && m.mp_net.ind.state == NET_IND_NONE);
    CHECK(popup(MENU_POP_NET, "The number did not answer.") && close_popup(INPUT_BACK) && m.page == PAGE_MP_HOST);
    CHECK(tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MP);
    CHECK(tap(INPUT_BACK) == MENU_BACK && tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_HUB);
    CHECK(tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MAIN);   /* nothing to close: no LEAVE page */
    m.page = PAGE_MP; mock_fail = 0;
    m.mp_row = MP_ROW_START; tap(INPUT_ACCEPT);
    CHECK(mock_opens[0] == 2 && m.mp_net.error == 0);
    frames(1000);
    CHECK(m.mp_net.status == NET_PLAY_WAITING);

    /* the line drops in a session: CONNECTION LOST stays after the link is closed, until the next HOST / JOIN */
    mock_cur = 1; net_play_join(&peer, build_hash(), &PEER, IPS[0], NET_PORT_DEFAULT, 0);
    frames(1000);
    CHECK(m.mp_net.status == NET_PLAY_JOINED);
    links[0].state = NET_L_FAILED; links[0].error = NET_E_LINK_LOST;
    frames(300);
    CHECK(m.mp_net.lost && m.mp_net.error == NET_E_LINK_LOST && links[0].state == NET_L_DOWN && m.mp_net.ind.state == NET_IND_NONE);
    CHECK(popup(MENU_POP_NET, "The connection dropped.") && close_popup(INPUT_ACCEPT));
    m.page = PAGE_MP; m.mp_row = MP_ROW_START; tap(INPUT_ACCEPT);
    CHECK(!m.mp_net.lost && mock_opens[0] == 3);
    mock_cur = 0; menu_net_leave(); frames(200);

    /* a link that never came up: the lobby's START alone is the match with bots at once (nothing to close) */
    reset(500);
    mock_fail = 1;
    m.mp_row = MP_ROW_START; tap(INPUT_ACCEPT);
    frames(1000);
    CHECK(!m.mp_net.busy && m.page == PAGE_MP_HOST && close_popup(INPUT_ACCEPT));
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT);
    frames(100);
    CHECK(m.launch_level == 17 && m.page == PAGE_MAIN && !m.mp_start_wait);

    /* JOIN failures, each a pop-up: no host answers in 10 s; a host of another build refuses (version) */
    reset(0);
    m.page = PAGE_MP_JOIN; m.mp_kind = MP_KIND_LAN; m.mp_join_row = MP_JOIN_GO;
    memcpy(m.mp_join_digits, (const uint8_t[]){ 1, 9, 2, 1, 6, 8, 0, 0, 1, 0, 2, 2, 0, 5, 1, 5, 0 }, MENU_MP_JOIN_DIGITS);   /* .22: nobody there */
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && !m.load_error[0]);
    frames(NET_JOIN_MS + 500);
    CHECK(m.mp_net.status == NET_PLAY_NO_ANSWER && popup(MENU_POP_JOIN, "No answer from the host.") && close_popup(INPUT_ACCEPT));
    mock_cur = 0; menu_net_leave(); frames(200);
    reset(0);
    mock_cur = 1; CHECK(net_play_host(&peer, build_hash() ^ 1u, &(net_match_t){ 0, 4, 1, 25, 3u, 0u }, &PEER, 0) == 0);   /* another build */
    frames(100);
    m.page = PAGE_MP_JOIN; m.mp_kind = MP_KIND_H2H; m.mp_join_row = MP_JOIN_GO;
    memcpy(m.mp_join_digits, (const uint8_t[]){ 1, 9, 2, 1, 6, 8, 0, 0, 1, 0, 2, 1, 0, 5, 1, 5, 0 }, MENU_MP_JOIN_DIGITS);   /* IPS[1]: the peer */
    tap(INPUT_ACCEPT);
    frames(1500);
    CHECK(m.mp_net.status == NET_PLAY_REFUSED && popup(MENU_POP_JOIN, "Different version. Both sides need the same build.") && close_popup(INPUT_BACK));
    mock_cur = 0; menu_net_leave(); frames(200);
    mock_cur = 1; net_play_leave(&peer, NET_R_QUIT);
    frames(200);
    reset(0);
    mock_cur = 0; CHECK(menu_mp_fail(&m, MP_FAIL_XBOX_JOIN) == MENU_MOVE && popup(MENU_POP_JOIN, "This build cannot join Xbox matches.") && close_popup(INPUT_ACCEPT));
    CHECK(menu_mp_fail(&m, MP_FAIL_COUNT) == MENU_SILENT && !m.load_error[0]);

    /* F-MP-XBOX-PROBE through the page (Lead 11-05): LOCAL (LAN) JOIN with CROSSPLAY XBOX runs the search on 5151; the first answer is one pop-up, the run goes on to its end */
    reset(100);
    m.page = PAGE_MP_KIND; m.mp_kind = MP_KIND_LAN; m.mp_kind_row = MP_KIND_JOIN; m.mp_crossplay = MENU_XPLAY_LAN_XBOX;
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.mp_net.xb_state == MENU_XB_SEARCHING && mock_opens[0] == 1 && links[0].port == 5151 && m.page == PAGE_MP_KIND);
    links[0].type = NET_LINK_BBA;   /* the mock dials a modem; this one is a BBA */
    CHECK(tap(INPUT_ACCEPT) == MENU_SILENT);   /* A again while it runs: nothing */
    CHECK(xbox_frames(3000, 1) >= 1);
    CHECK(m.mp_net.xb_count == 1 && m.mp_net.xb_ip[0] == XBOX_IP && popup(MENU_POP_JOIN, "This build cannot join Xbox matches.") && close_popup(INPUT_ACCEPT));
    xbox_frames(XBP_RUN_MS, 1);
    CHECK(m.mp_net.xb_state == MENU_XB_DONE && m.mp_net.xb_count == 1 && !m.load_error[0]);   /* the same Xbox again: no second pop-up */
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.mp_net.xb_state == MENU_XB_SEARCHING && m.mp_net.xb_count == 0 && mock_opens[0] == 1);   /* a new run on the kept link */
    xbox_frames(XBP_RUN_MS + 500, 0);
    CHECK(m.mp_net.xb_state == MENU_XB_DONE && popup(MENU_POP_JOIN, "No Xbox answered.") && close_popup(INPUT_ACCEPT));
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.mp_net.xb_state == MENU_XB_SEARCHING);
    CHECK(tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_HUB);
    xbox_frames(100, 1);
    CHECK(m.mp_net.xb_state == MENU_XB_IDLE && xbox_frames(4000, 1) == 0 && !m.load_error[0]);   /* off the page: stopped, nothing more sent, no pop-up */
    reset(0);   /* a modem has no broadcast: NO NETWORK, nothing sent */
    m.page = PAGE_MP_KIND; m.mp_kind = MP_KIND_LAN; m.mp_kind_row = MP_KIND_JOIN; m.mp_crossplay = MENU_XPLAY_LAN_XBOX;
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT);
    CHECK(xbox_frames(200, 1) == 0 && m.mp_net.xb_state == MENU_XB_IDLE && popup(MENU_POP_NET, "No network link. Check the cable and the adapter.") && close_popup(INPUT_ACCEPT));
    reset(0);

    /* F-MP-FIND-HOOKS (find_hooks.c as the MP ELF links it): FIND MATCH JOIN and SET UP MATCH START give the service's pop-up, CANNOT JOIN / CANNOT HOST */
    m.page = PAGE_MP_KIND; m.mp_kind = MP_KIND_FIND; m.mp_kind_row = MP_KIND_JOIN;
    CHECK(tap(INPUT_ACCEPT) == MENU_MOVE && popup(MENU_POP_JOIN, "This build has no online match service.") && close_popup(INPUT_ACCEPT) && m.page == PAGE_MP_KIND);
    m.mp_kind_row = MP_KIND_HOST;
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP);
    m.mp_row = MP_ROW_START; m.mp_map = MAP_MP_DEFAULT;
    CHECK(tap(INPUT_ACCEPT) == MENU_MOVE && popup(MENU_POP_HOST, "This build has no online match service.") && close_popup(INPUT_ACCEPT) && m.page == PAGE_MP && mock_opens[0] == 0);

    printf("mp_net_menu: %d failures\n", failures);
    return failures != 0;
}
