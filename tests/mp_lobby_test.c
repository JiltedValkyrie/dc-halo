/* Real menu -> lobby -> net_play -> net_proto, with two delayed mock links.
 * No assets or player simulation: this proves connection lifecycle only. */
#include <stdio.h>
#include <stddef.h>
#include "mp_lobby.h"
#include "net_mock.h"
static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static mp_lobby_t lobbies[2];
static uint32_t builds[2];
static uint32_t map_crcs[2];
static int data_fail[2], data_delay[2], data_jobs[2], data_ticks[2], data_cancelled[2], data_maps[2];
int mp_data_begin(int map) {
    if (data_jobs[mock_cur]) return -1;
    data_jobs[mock_cur] = 1; data_cancelled[mock_cur] = 0; data_maps[mock_cur] = map;
    data_ticks[mock_cur] = map < 0 ? 2 : data_delay[mock_cur];
    return 0;
}
int mp_data_poll(mp_data_result_t *out) {
    if (!data_jobs[mock_cur]) return -1;
    if (data_ticks[mock_cur]-- > 0 && !data_cancelled[mock_cur]) return 0;
    data_jobs[mock_cur] = 0;
    out->build = builds[mock_cur]; out->map_crc = data_maps[mock_cur] < 0 ? 0 : map_crcs[mock_cur];
    out->error = data_fail[mock_cur] || data_cancelled[mock_cur];
    return out->error ? -1 : 1;
}
void mp_data_cancel(void) { data_cancelled[mock_cur] = 1; }
static net_player_t players[2] = {{0,"HOST"},{40,"GUEST"}};
static net_match_t match = {1,0,0,15,1,0};
static unsigned game_rx[2];
static void game_data(void *user, int kind, const uint8_t *data, unsigned len) {
    unsigned *count = user;
    CHECK(kind == (mock_cur ? NET_K_SNAP : NET_K_INPUT));
    CHECK(len == 2 && data[0] == 0xAB && data[1] == 0xCD);
    ++*count;
}
static void send_game(int peer) {
    mock_cur = peer;
    const uint8_t data[2] = { 0xAB, 0xCD };
    CHECK(net_play_send(&lobbies[peer].play, peer ? NET_K_INPUT : NET_K_SNAP, data, sizeof data) > 0);
}
static int auto_ready = 1;   /* F-LOBBY16: a player who sets READY the moment the check lets them (the older cases are about the connection, not the toggle) */
static void frame(void) {
    for (mock_cur = 0; mock_cur < 2; mock_cur++) {
        mp_lobby_poll(&lobbies[mock_cur], game_data, &game_rx[mock_cur]);
        if (auto_ready && mock_cur == 1 && lobbies[1].game[0].phase == NET_PRE_READY) mp_lobby_set_ready(&lobbies[1], 1);
    }
    mock_now += 33;
}
static void frames(unsigned n) { while (n--) frame(); }
static void reset(void) {
    memset(links, 0, sizeof links); memset(lobbies, 0, sizeof lobbies);
    memset(mock_opens, 0, sizeof mock_opens);
    memset(game_rx, 0, sizeof game_rx);
    nwire = 0; mock_now = 0; mock_dial_ms = 0; mock_fail = mock_port_fail = 0;
    match = (net_match_t){1,0,0,15,1,0};
    for (int i = 0; i < 2; i++) {
        builds[i] = 0xAABBCCDDu; map_crcs[i] = 0x12345678u;
        data_jobs[i] = data_fail[i] = data_cancelled[i] = 0; data_delay[i] = 2;
    }
}
static int open_peer(int i) {
    mock_cur = i;
    return mp_lobby_open(&lobbies[i], i ? NET_ROLE_GUEST : NET_ROLE_HOST,
                         i ? NULL : &match, &players[i], i ? IPS[0] : 0,
                         i ? NET_PORT_DEFAULT : 0, 0);
}
static void connect(void) { CHECK(open_peer(0)==0); CHECK(open_peer(1)==0); frames(50); }
int main(void) {
    /* F-LOBBY16 (wire v8): START needs the guest's toggle as well as its file check; the toggle is refused before the check and after the LOAD; the roster carries it. */
    auto_ready = 0; reset(); connect();
    CHECK(lobbies[0].checked && lobbies[1].checked && lobbies[0].game[0].peer_phase >= NET_PRE_READY);
    CHECK(!mp_lobby_can_start(&lobbies[0]));   /* checked, not set */
    CHECK(lobbies[0].roster.valid && lobbies[0].roster.p[0].ready && !lobbies[0].roster.p[1].ready);
    mock_cur = 1; CHECK(mp_lobby_set_ready(&lobbies[1], 1) && mp_lobby_my_ready(&lobbies[1]) && !mp_lobby_set_ready(&lobbies[1], 1)); frames(10);
    CHECK(lobbies[0].game[0].peer_ready && mp_lobby_can_start(&lobbies[0]));
    CHECK(lobbies[0].roster.p[1].ready && lobbies[1].roster.valid && lobbies[1].roster.p[1].ready && lobbies[1].roster.p[0].ready);   /* every console reads it */
    mock_cur = 1; CHECK(mp_lobby_set_ready(&lobbies[1], 0) && !mp_lobby_my_ready(&lobbies[1])); frames(10);
    CHECK(!lobbies[0].game[0].peer_ready && !mp_lobby_can_start(&lobbies[0]) && !lobbies[1].roster.p[1].ready);   /* NOT READY takes START back */
    mock_cur = 1; mp_lobby_set_ready(&lobbies[1], 1); frames(10);
    CHECK(mp_lobby_start(&lobbies[0])); frames(20);
    CHECK(lobbies[1].game[0].phase == NET_PRE_LOAD);
    mock_cur = 1; CHECK(!mp_lobby_set_ready(&lobbies[1], 0) && lobbies[1].game[0].ready);   /* LOAD is final */
    auto_ready = 0; reset(); data_delay[1] = 100; connect();   /* the guest still checks: no toggle yet */
    mock_cur = 1; CHECK(!lobbies[1].checked && !mp_lobby_set_ready(&lobbies[1], 1) && !mp_lobby_my_ready(&lobbies[1]));
    frames(100); mock_cur = 1; CHECK(lobbies[1].checked && mp_lobby_set_ready(&lobbies[1], 1));
    auto_ready = 1;

    reset(); connect();
    CHECK(lobbies[0].play.s.state == NET_S_JOINED && lobbies[1].play.s.state == NET_S_JOINED);
    CHECK(lobbies[0].checked && lobbies[1].checked && !data_jobs[0] && !data_jobs[1]);
    CHECK(lobbies[0].play.s.match.map_crc == map_crcs[0] && data_maps[1] == match.map);
    CHECK(lobbies[1].play.s.match.slot == 1 && lobbies[1].play.s.proto == NET_PROTO);
    CHECK(!strcmp(lobbies[0].play.s.peer.name,"GUEST"));
    send_game(0); send_game(1); frames(10);
    CHECK(!game_rx[0] && !game_rx[1]); /* JOINED/READY is not gameplay */
    const uint32_t tx = lobbies[1].play.s.tx_pkts;
    CHECK(open_peer(1)==0 && lobbies[1].checked && !data_jobs[1]);
    CHECK(lobbies[1].play.s.tx_pkts == tx); /* repeated JOIN does not restart */
    mock_cur=1; mp_lobby_end(&lobbies[1], NET_R_QUIT, 0); frames(10);
    CHECK(links[1].state == NET_L_UP && !lobbies[1].checked && !lobbies[1].play.opened);
    CHECK(open_peer(1)==0); frames(50);
    CHECK(lobbies[1].checked && lobbies[0].play.s.state == NET_S_JOINED && mock_opens[1]==1);

    reset(); data_delay[1]=550; connect();
    CHECK(lobbies[1].preparing == 2 && !lobbies[1].checked);
    CHECK(!mp_lobby_can_start(&lobbies[0])); /* WELCOME is not ready */
    frames(510); /* >15 s: still keep-alives while the map worker runs */
    CHECK(lobbies[1].play.s.state == NET_S_JOINED && lobbies[0].play.s.state == NET_S_JOINED);
    frames(70); CHECK(lobbies[1].checked && !data_jobs[1]);
    CHECK(mp_lobby_can_start(&lobbies[0]) && !mp_lobby_can_start(&lobbies[1]));
    CHECK(mp_lobby_start(&lobbies[0])); frame(); nwire=0; /* lose first LOAD */
    CHECK(lobbies[1].game[0].phase==NET_PRE_READY);
    frames(20); CHECK(lobbies[1].game[0].phase==NET_PRE_LOAD);
    CHECK(mp_lobby_take_load(&lobbies[0]));
    CHECK(net_pregame_take_load(&lobbies[1].game[0]));
    CHECK(!net_pregame_take_load(&lobbies[1].game[0]));
    CHECK(mp_lobby_loaded(&lobbies[0]));
    frames(600); /* 19.8 seconds of loading while both links keep polling */
    CHECK(lobbies[0].game[0].phase==NET_PRE_LOADED);
    CHECK(lobbies[1].game[0].phase==NET_PRE_LOAD);
    CHECK(net_play_joined(&lobbies[0].play) && net_play_joined(&lobbies[1].play));
    send_game(0); send_game(1); frames(10);
    CHECK(!game_rx[0] && !game_rx[1]); /* still blocked during actual loader wait */
    CHECK(net_pregame_loaded(&lobbies[1].game[0],NET_ROLE_GUEST)); frames(40);
    CHECK(lobbies[0].game[0].phase==NET_PRE_RUN && lobbies[1].game[0].phase==NET_PRE_RUN);
    send_game(0); send_game(1); frames(10);
    CHECK(game_rx[0]==1 && game_rx[1]==1); /* same session delivers gameplay after RUN */
    /* A guest back with a new nonce in a running match: its old session is dropped and it returns to its held slot by name and colour (F-NET-REJOIN). */
    lobbies[0].play.late=1;   /* PR55 S3-15: name and colour claim a held seat only with late join on */
    lobbies[1].play.opened=lobbies[1].play.started=0; CHECK(open_peer(1)==0); frames(60);
    CHECK(lobbies[1].play.s.state==NET_S_JOINED);
    CHECK(lobbies[0].play.peer[0].state==NET_S_JOINED);
    CHECK(game_rx[0]==1); /* stale match receiver stays shut */

    /* In the lobby the same crash and rejoin is a fresh guest: no old ready state. */
    reset(); data_delay[1]=2; connect(); frames(20); CHECK(mp_lobby_can_start(&lobbies[0]));
    const uint32_t old_nonce=lobbies[0].game[0].nonce;
    data_delay[1]=550; mock_cur=1; lobbies[1].checked=0; lobbies[1].play.opened=lobbies[1].play.started=0; CHECK(open_peer(1)==0); frames(60);
    CHECK(lobbies[0].game[0].nonce!=old_nonce && lobbies[0].game[0].phase==NET_PRE_READY && !lobbies[0].game[0].load_taken);
    CHECK(!mp_lobby_can_start(&lobbies[0])); /* replacement guest still checks map */
    frames(550); CHECK(mp_lobby_can_start(&lobbies[0]));

    reset(); connect(); CHECK(mp_lobby_start(&lobbies[0])); frames(20);
    CHECK(mp_lobby_take_load(&lobbies[0]));
    CHECK(mp_lobby_loaded(&lobbies[0]));
    frames(1840); /* guest remains live but never finishes loading: abort at 60 s */
    CHECK(!lobbies[0].play.opened && lobbies[0].play.s.reason==NET_R_CLOSED);
    CHECK(lobbies[1].play.s.state==NET_S_CLOSED && lobbies[1].play.s.reason==NET_R_CLOSED);
    CHECK(lobbies[0].game[0].phase==NET_PRE_OFF && lobbies[1].game[0].phase==NET_PRE_OFF);
    CHECK(mock_opens[0]==1 && mock_opens[1]==1); /* keep link; no automatic redial */

    reset(); map_crcs[1] ^= 1; connect();
    CHECK(lobbies[1].data_error == NET_R_MAP && !lobbies[1].checked && !lobbies[1].play.opened);
    CHECK(lobbies[0].play.s.state == NET_S_WAITING && lobbies[0].play.peer[0].reason == NET_R_MAP); /* that guest only: the lobby stays open */
    frames(100); CHECK(mock_opens[1] == 1); /* never redial on a failure */

    reset(); builds[1] ^= 1; connect();
    CHECK(lobbies[1].play.s.state == NET_S_REFUSED && lobbies[1].play.s.reason == NET_R_BUILD);
    CHECK(!lobbies[1].checked);

    reset(); match.map=MP_DATA_NET_MAPS; CHECK(open_peer(0)==0);
    CHECK(lobbies[0].data_error == NET_R_GAMETYPE && !data_jobs[0] && !mock_opens[0]);
    reset(); match.map=MP_DATA_PACK_FIRST+MP_DATA_PACK_COUNT; CHECK(open_peer(0)==0);   /* #589: past the Map Pack rows */
    CHECK(lobbies[0].data_error == NET_R_GAMETYPE && !data_jobs[0] && !mock_opens[0]);
    reset(); match.gametype=7; CHECK(open_peer(0)==0);
    CHECK(lobbies[0].data_error == NET_R_GAMETYPE && !data_jobs[0]);
    reset(); match.slot=0; CHECK(open_peer(0)==0); CHECK(lobbies[0].data_error == NET_R_GAMETYPE);

    reset(); data_delay[0]=100; CHECK(open_peer(0)==0); CHECK(open_peer(0)==-1);
    mock_cur=0; mp_lobby_end(&lobbies[0], NET_R_QUIT, 0);
    CHECK(lobbies[0].preparing==3 && mp_lobby_busy(&lobbies[0])); frames(3);
    CHECK(!lobbies[0].preparing && !data_jobs[0] && !mock_opens[0]);
    data_delay[0]=2; connect(); CHECK(lobbies[1].checked);

    reset(); data_delay[1]=550; connect();
    mock_cur=0; mp_lobby_end(&lobbies[0],NET_R_QUIT,0); frames(5);
    CHECK(!lobbies[1].checked && !data_jobs[1] && !lobbies[1].preparing);

    reset(); data_delay[1]=550; connect();
    mock_cur=1; mp_lobby_end(&lobbies[1],NET_R_QUIT,1); frames(5);
    CHECK(!lobbies[1].checked && !data_jobs[1] && !mp_lobby_busy(&lobbies[1]));

    reset(); data_fail[0]=1; CHECK(open_peer(0)==0); frames(10);
    CHECK(lobbies[0].data_error == NET_R_MAP && !mock_opens[0]);
    data_fail[0]=0; connect(); CHECK(lobbies[0].checked && lobbies[1].checked);

    reset(); mock_dial_ms=2000; CHECK(open_peer(0)==0); frames(10);
    CHECK(links[0].state == NET_L_STARTING);
    mock_cur=0; mp_lobby_end(&lobbies[0],NET_R_QUIT,0); frames(100);
    CHECK(links[0].state == NET_L_UP && !lobbies[0].play.opened); /* upstream B keeps dial */
    CHECK(open_peer(0)==0); frames(10); CHECK(mock_opens[0]==1);
    mock_cur=0; mp_lobby_end(&lobbies[0],NET_R_QUIT,1); frames(5);
    CHECK(!mp_lobby_busy(&lobbies[0]));

    /* F-MP-REMATCH: a played match, both orders. */
    for (int guest_first = 0; guest_first < 2; guest_first++) {
        reset(); connect();
        const uint32_t nonce = lobbies[1].play.s.nonce, seed = lobbies[0].play.s.match.seed;
        CHECK(mp_lobby_start(&lobbies[0])); frames(20);
        CHECK(mp_lobby_take_load(&lobbies[0]) && net_pregame_take_load(&lobbies[1].game[0]));
        CHECK(mp_lobby_loaded(&lobbies[0]) && net_pregame_loaded(&lobbies[1].game[0],NET_ROLE_GUEST)); frames(40);
        CHECK(lobbies[0].host_phase==NET_PRE_RUN && lobbies[1].game[0].phase==NET_PRE_RUN);
        CHECK(mp_lobby_publish_mode(&lobbies[0]) == 2); /* LOAD: row kept, no TLS (F-NET-REJOIN) */
        const int opens = mock_opens[0] + mock_opens[1];
        if (guest_first) {
            mock_cur=1; mp_lobby_round_end(&lobbies[1]); frames(30);
            CHECK(lobbies[1].round_wait && lobbies[1].play.s.match.seed==seed);
            CHECK(mp_lobby_phase(&lobbies[1])==NET_PRE_RUN && mp_lobby_load_taken(&lobbies[1])); /* cannot resume the old barrier */
            mock_cur=0; mp_lobby_round_end(&lobbies[0]);
        } else {
            mock_cur=0; mp_lobby_round_end(&lobbies[0]); frames(100);
            CHECK(lobbies[1].play.s.match.seed==seed && lobbies[1].round_next==lobbies[0].play.s.match.seed); /* still on the report */
            CHECK(!mp_lobby_can_start(&lobbies[0]));
            send_game(1); /* the report is still a live session */
            mock_cur=1; mp_lobby_round_end(&lobbies[1]);
        }
        frames(60);
        CHECK(lobbies[0].play.s.match.seed!=seed && lobbies[1].play.s.match.seed==lobbies[0].play.s.match.seed);
        CHECK(lobbies[0].play.peer[0].match.seed==lobbies[0].play.s.match.seed);
        CHECK(lobbies[1].play.s.nonce==nonce && mock_opens[0]+mock_opens[1]==opens); /* no new HELLO, no redial */
        CHECK(lobbies[0].checked && lobbies[1].checked && lobbies[1].roster.valid);
        CHECK(lobbies[0].round_again && !mp_lobby_publish_open(&lobbies[0])); /* off the list with its guest */
        CHECK(!mp_lobby_load_taken(&lobbies[1]) && mp_lobby_phase(&lobbies[1])==NET_PRE_READY);
        CHECK(mp_lobby_can_start(&lobbies[0]));
        CHECK(mp_lobby_start(&lobbies[0])); frames(20);
        CHECK(!lobbies[0].round_prev && mp_lobby_phase(&lobbies[1])==NET_PRE_LOAD);
        CHECK(mp_lobby_take_load(&lobbies[0]) && net_pregame_take_load(&lobbies[1].game[0]));
        /* The guest goes: the host is alone and lists again. */
        mock_cur=0; mp_lobby_round_end(&lobbies[0]);
        mock_cur=1; mp_lobby_round_end(&lobbies[1]); frames(30);
        mock_cur=1; mp_lobby_end(&lobbies[1], NET_R_QUIT, 0); frames(10);
        CHECK(lobbies[0].round_again && !net_play_guests(&lobbies[0].play) && mp_lobby_publish_open(&lobbies[0]));
    }

    /* F-MP-ROOM-RULES: map and rules change in the room; a guest on the report and a guest in the room both follow, twice. */
    for (int on_report = 0; on_report < 2; on_report++) {
        reset(); connect();
        CHECK(mp_lobby_start(&lobbies[0])); frames(20);
        CHECK(mp_lobby_take_load(&lobbies[0]) && net_pregame_take_load(&lobbies[1].game[0]));
        CHECK(mp_lobby_loaded(&lobbies[0]) && net_pregame_loaded(&lobbies[1].game[0],NET_ROLE_GUEST)); frames(40);
        const uint32_t nonce = lobbies[1].play.s.nonce;
        const int opens = mock_opens[0] + mock_opens[1];
        mock_cur=0; mp_lobby_round_end(&lobbies[0]);
        if (!on_report) { mock_cur=1; mp_lobby_round_end(&lobbies[1]); frames(60); CHECK(mp_lobby_can_start(&lobbies[0])); }
        for (unsigned change = 0; change < 2; change++) {
            const uint8_t map = (uint8_t)(lobbies[0].play.s.match.map == 1 ? 2 : 1);
            const uint32_t was = lobbies[0].play.s.match.seed;
            mock_cur=0; CHECK(mp_lobby_round_rules(&lobbies[0], map, NET_GAME_TEAM_SLAYER, 10, 0) == 0);
            CHECK(!mp_lobby_can_start(&lobbies[0])); /* no START while its data is checked */
            CHECK(mp_lobby_round_rules(&lobbies[0], map, NET_GAME_TEAM_SLAYER, 10, 0) < 0);
            frames(30);
            CHECK(lobbies[0].checked && lobbies[0].round_again && lobbies[0].round_prev && lobbies[0].play.s.match.seed != was);
            CHECK(lobbies[0].play.s.match.map == map && lobbies[0].play.s.match.gametype == NET_GAME_TEAM_SLAYER && lobbies[0].play.peer[0].match.map == map);
            CHECK(lobbies[0].play.s.match.slot == 1 && lobbies[0].play.peer[0].match.slot == 1);
            if (on_report) { CHECK(lobbies[1].round_next == lobbies[0].play.s.match.seed && lobbies[1].round_rules.map == map); }
            else { CHECK(lobbies[1].play.s.match.map == map && lobbies[1].play.s.match.score == 10); CHECK(lobbies[1].checked); CHECK(mp_lobby_can_start(&lobbies[0])); }
        }
        if (on_report) { mock_cur=1; mp_lobby_round_end(&lobbies[1]); }
        frames(200); /* a roster sent ahead of the round word waits for its 1 s repeat */
        CHECK(lobbies[1].play.s.match.seed == lobbies[0].play.s.match.seed && lobbies[1].play.s.match.map == lobbies[0].play.s.match.map && lobbies[1].play.s.match.gametype == NET_GAME_TEAM_SLAYER);
        CHECK(lobbies[1].play.s.nonce == nonce); CHECK(mock_opens[0] + mock_opens[1] == opens); CHECK(lobbies[1].checked); CHECK(lobbies[1].roster.valid);
        CHECK(mp_lobby_can_start(&lobbies[0]) && mp_lobby_start(&lobbies[0])); frames(20);
        CHECK(mp_lobby_phase(&lobbies[1]) == NET_PRE_LOAD);
        /* not during a match */
        mock_cur=0; CHECK(mp_lobby_round_rules(&lobbies[0], 1, NET_GAME_SLAYER, 15, 0) < 0);
    }

    /* F-MP-ROOM-RULES: bots and score on the same map; vehicles with a modem in the room. */
    {
        reset(); connect();
        CHECK(mp_lobby_start(&lobbies[0])); frames(20);
        CHECK(mp_lobby_take_load(&lobbies[0]) && net_pregame_take_load(&lobbies[1].game[0]));
        CHECK(mp_lobby_loaded(&lobbies[0]) && net_pregame_loaded(&lobbies[1].game[0],NET_ROLE_GUEST)); frames(40);
        mock_cur=0; mp_lobby_round_end(&lobbies[0]);
        mock_cur=1; mp_lobby_round_end(&lobbies[1]); frames(200);
        const uint8_t map = lobbies[0].play.s.match.map;
        lobbies[0].bots_wanted = 3;
        mock_cur=0; CHECK(mp_lobby_round_rules(&lobbies[0], map, NET_GAME_SLAYER, 25, 0) == 0); frames(200);
        CHECK(lobbies[1].play.s.match.score == 25 && lobbies[1].checked && lobbies[1].roster.valid);
        CHECK(lobbies[1].roster.bots == lobbies[0].roster.bots && lobbies[0].roster.bots == 0u); /* this mock is a modem host: 1 vs 1, no bots even when 3 are wanted (F-DC-HOST-BBA-LIST) */
        CHECK(mp_lobby_can_start(&lobbies[0]));
        /* a modem guest: 2 consoles fit with vehicles, the bots go, the guest is told the set */
        lobbies[0].play.peer[0].peer_link = NET_LINK_MODEM;
        mock_cur=0; CHECK(mp_lobby_round_rules(&lobbies[0], map, NET_GAME_SLAYER, 25, 2) == 0); frames(200);
        CHECK(lobbies[0].roster.bots == 0u && (lobbies[0].roster.flags & NET_LIMIT_VEHICLES) && (lobbies[0].roster.flags & NET_LIMIT_DIALUP));
        CHECK(lobbies[1].roster.flags == lobbies[0].roster.flags && lobbies[1].roster.bots == 0u);
        /* 3 consoles do not fit: refused, nothing moved. Without vehicles they do. */
        const uint32_t seed = lobbies[0].play.s.match.seed;
        lobbies[0].play.peer[1].state = NET_S_JOINED; lobbies[0].play.s.link = NET_LINK_BBA;
        mock_cur=0; CHECK(mp_lobby_round_rules(&lobbies[0], map, NET_GAME_TEAM_SLAYER, 50, 2) == -2);
        CHECK(!lobbies[0].preparing && lobbies[0].checked && lobbies[0].vehicles_wanted == 2u && lobbies[0].play.s.match.seed == seed && lobbies[0].play.s.match.score == 25);
        CHECK(mp_lobby_round_rules(&lobbies[0], map, NET_GAME_TEAM_SLAYER, 50, 0) == 0 && lobbies[0].vehicles_wanted == 0u);
        lobbies[0].play.peer[1].state = NET_S_IDLE; lobbies[0].play.s.link = NET_LINK_MODEM;
        frames(30);
    }

    printf("mp_lobby sizes: controller=%u session=%u play=%u\n",(unsigned)sizeof(mp_lobby_t),
           (unsigned)sizeof(net_session_t),(unsigned)sizeof(net_play_t));
    printf("mp_lobby: %d failures\n", failures);
    return failures != 0;
}
