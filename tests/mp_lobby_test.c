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
static void frame(void) {
    for (mock_cur = 0; mock_cur < 2; mock_cur++) mp_lobby_tick(&lobbies[mock_cur]);
    mock_now += 33;
}
static void frames(unsigned n) { while (n--) frame(); }
static void reset(void) {
    memset(links, 0, sizeof links); memset(lobbies, 0, sizeof lobbies);
    memset(mock_opens, 0, sizeof mock_opens);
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
    reset(); connect();
    CHECK(lobbies[0].play.s.state == NET_S_JOINED && lobbies[1].play.s.state == NET_S_JOINED);
    CHECK(lobbies[0].checked && lobbies[1].checked && !data_jobs[0] && !data_jobs[1]);
    CHECK(lobbies[0].play.s.match.map_crc == map_crcs[0] && data_maps[1] == match.map);
    CHECK(lobbies[1].play.s.match.slot == 1 && lobbies[1].play.s.proto == NET_PROTO);
    CHECK(!strcmp(lobbies[0].play.s.peer.name,"GUEST"));
    const uint32_t tx = lobbies[1].play.s.tx_pkts;
    CHECK(open_peer(1)==0 && lobbies[1].checked && !data_jobs[1]);
    CHECK(lobbies[1].play.s.tx_pkts == tx); /* repeated JOIN does not restart */
    mock_cur=1; mp_lobby_end(&lobbies[1], NET_R_QUIT, 0); frames(10);
    CHECK(links[1].state == NET_L_UP && !lobbies[1].checked && !lobbies[1].play.opened);
    CHECK(open_peer(1)==0); frames(50);
    CHECK(lobbies[1].checked && lobbies[0].play.s.state == NET_S_JOINED && mock_opens[1]==1);

    reset(); data_delay[1]=550; connect();
    CHECK(lobbies[1].preparing == 2 && !lobbies[1].checked);
    frames(510); /* >15 s: still keep-alives while the map worker runs */
    CHECK(lobbies[1].play.s.state == NET_S_JOINED && lobbies[0].play.s.state == NET_S_JOINED);
    frames(70); CHECK(lobbies[1].checked && !data_jobs[1]);

    reset(); map_crcs[1] ^= 1; connect();
    CHECK(lobbies[1].data_error == NET_R_MAP && !lobbies[1].checked && !lobbies[1].play.opened);
    CHECK(lobbies[0].play.s.state == NET_S_CLOSED && lobbies[0].play.s.reason == NET_R_MAP);
    frames(100); CHECK(mock_opens[1] == 1); /* never redial on a failure */

    reset(); builds[1] ^= 1; connect();
    CHECK(lobbies[1].play.s.state == NET_S_REFUSED && lobbies[1].play.s.reason == NET_R_BUILD);
    CHECK(!lobbies[1].checked);

    reset(); match.map=MP_DATA_CE_MAPS; CHECK(open_peer(0)==0);
    CHECK(lobbies[0].data_error == NET_R_GAMETYPE && !data_jobs[0] && !mock_opens[0]);
    reset(); match.gametype=2; CHECK(open_peer(0)==0);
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

    printf("mp_lobby sizes: controller=%u session=%u play=%u\n",(unsigned)sizeof(mp_lobby_t),
           (unsigned)sizeof(net_session_t),(unsigned)sizeof(net_play_t));
    printf("mp_lobby: %d failures\n", failures);
    return failures != 0;
}
