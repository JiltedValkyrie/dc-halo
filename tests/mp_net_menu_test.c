/* tests/mp_net_menu_test.c (F-NET-JOIN-UI, MP ELF only: -DDCE_MULTIPLAYER=1): the MULTIPLAYER HOST / JOIN / LEAVE pages through the real menu.c and
 * src/net/menu_net.c over the mock link (tests/net_mock.h). Console 0 is the menu's; console 1 a bare net_play.h peer. HOST dials, waits, a player joins
 * (plates, callsigns, colours), B keeps the link, B back to the hub asks LEAVE MULTIPLAYER, DISCONNECT closes it; JOIN types the address digit by digit (clamped),
 * joins a peer host and shows its setup; the lobby's START alone (UI-13: the match with bots) closes the link first; a failed link is closed at once and its error
 * stays. HOST is SET UP MATCH's START from LOCAL (LAN); JOIN is LOCAL (LAN)'s JOIN BY ADDRESS. Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "menu.h"
#include "net_mock.h"
#include "mp_data.h"
#include "loading_service.h"
#include "net_pregame.h"
#include "net_roster.h"
#include "net/directory_browser.h"
#include "net/pubaddr.h"
#include "net_lan_beacon.h"
#include "net/directory_dce.h"
#include "net/directory_setup.h"
#include "net/directory_relay.h"
void directory_mock_selected(const directory_dce_entry_t *);
void directory_mock_setup(unsigned state,unsigned delay);
#include "map_mp.h"           /* MAP_MP_DEFAULT */

#if !(defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER)
#error "mp_net_menu_test needs -DDCE_MULTIPLAYER=1 (the MP ELF's menu)"
#endif

static int failures;
/* Before can_start, the view ended its byte fields with verified. Readiness
 * must occupy that padding, without moving the port or growing menu storage. */
typedef struct {
    net_ind_t ind;
    uint8_t status, trying, link, error, reason, lost, players, busy;
    uint8_t checking, data_error, verified;
    uint16_t port; uint32_t ip; uint32_t pub_ip; net_match_t match;   /* F-MP-PUBADDR: pub_state in the port's padding, pub_ip +4 B */
    net_play_slot_t slots[NET_MAX_HUMANS];
    uint8_t capacity;
} menu_net_before_t;
_Static_assert(sizeof(menu_net_view_t)==sizeof(menu_net_before_t),"reuse menu view padding");
_Static_assert(offsetof(menu_net_view_t,port)==offsetof(menu_net_before_t,port),"keep view layout");
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
/* Mock the asynchronous file worker; actual file/worker tests are separate. */
static int data_active, data_cancelled;
static uint32_t build_hash(void) { return 0x98765432u; }
int mp_data_begin(int map) { (void)map; if (data_active) return -1; data_active=1; data_cancelled=0; return 0; }
int mp_data_poll(mp_data_result_t *out) {
    if (!data_active) return -1;
    data_active=0; *out=(mp_data_result_t){build_hash(),0x12345678u,0};
    return data_cancelled ? -1 : 1;
}
void mp_data_cancel(void) { data_cancelled=1; }
uint32_t mp_data_build(void) { return build_hash(); }   /* menu_net.c's LOCAL (LAN) list (F-DC-HOST-BBA-LIST) */
uint32_t mp_data_map_crc(int map) { (void)map; return 0x12345678u; }

static menu_t m;
static net_play_t peer;
static int st_peer;
static unsigned audio_pumps;
static void audio_pump(void) { audio_pumps++; }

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
static void reset(uint32_t dial_ms) {
    memset(links, 0, sizeof links); nwire = 0; mock_dial_ms = dial_ms; mock_fail = 0; mock_port_fail = 0; mock_opens[0] = mock_opens[1] = 0;
    memset(&peer, 0, sizeof peer);
    menu_init(&m);
    memcpy(m.op.tag, "VALK", 5);
    m.page = PAGE_MP; m.mp_kind = MP_KIND_LAN;   /* SET UP MATCH from LOCAL (LAN) */
}

/* Complete the peer's real pregame state while the production controller on
 * side 0 runs through the exported match API, with no menu updates. */
static net_pregame_t peer_game;
static net_roster_t peer_roster;
static unsigned peer_bytes;
static int peer_auto_ready=1;
static int peer_kind;
static void peer_pregame(void *user, int kind, const uint8_t *b, unsigned n) {
    (void)user;
    if (kind == NET_K_PREGAME) net_pregame_recv(&peer_game, &peer.s, b, n);
    else if (kind == NET_K_ROSTER) { if (net_roster_take(&peer_roster, peer.s.nonce, peer.s.match.seed, b, n)) { peer_game.roster = peer_roster.version; peer_game.roster_valid = 1; } }
    else { peer_kind = kind; peer_bytes = n; CHECK(n && b[0] == 37); }
}
static void network_frames(uint32_t ms) {
    for (uint32_t t=0; t<ms; t+=33, mock_now+=33) {
        mock_cur=0; mp_net_poll(NULL, NULL);
        mock_cur=1; st_peer=net_play_poll(&peer, peer_pregame, NULL);
        if (net_pregame_bind(&peer_game, &peer.s)) {
            uint8_t data[NET_PREGAME_BYTES];
            net_pregame_advance(&peer_game, peer.role, 1);
            if (peer.role==NET_ROLE_HOST) {   /* the host side of the lobby, by hand: the list, RUN when both loaded */
                net_roster_t list={.valid=1,.version=1,.you=1,.humans=2,.capacity=NET_MAX_HUMANS};
                list.p[0].colour=peer.me.colour; memcpy(list.p[0].name,peer.me.name,sizeof list.p[0].name);
                list.p[1].colour=peer.s.peer.colour; memcpy(list.p[1].name,peer.s.peer.name,sizeof list.p[1].name);
                list.p[0].link=peer.s.link; list.p[1].link=peer.s.peer_link;
                uint8_t r[NET_ROSTER_BYTES];
                const unsigned rn=net_roster_put(r,&list,1,peer.s.peer_nonce,peer.s.match.seed);
                peer_game.roster=1; peer_game.roster_valid=1;
                (void)net_play_send(&peer,NET_K_ROSTER,r,rn);
                if (peer_game.phase==NET_PRE_LOADED && peer_game.peer_phase>=NET_PRE_LOADED) net_pregame_phase(&peer_game,NET_PRE_RUN);
            }
            if (peer.role==NET_ROLE_GUEST && peer_auto_ready && peer_game.phase==NET_PRE_READY) (void)net_pregame_set_ready(&peer_game,1);   /* F-LOBBY16: the player who says READY the moment the check lets them */
            unsigned n=net_pregame_tick(&peer_game, &peer.s, mock_now, data);
            if (n) net_play_send(&peer, NET_K_PREGAME, data, n);
        }
    }
    mock_cur=0;
}
static int score_row(int type,int value) { for(int i=0;i<menu_mp_score_count(type);i++) if(mp_type_score_value(type,i)==value) return i; return 0; }
static void ticket_checks(const net_player_t *other) {
    /* The host's agreed values and peer identities survive local menu edits. */
    menu_net_leave(); frames(200); mock_type[0]=mock_type[1]=NET_LINK_BBA; reset(0); net_pregame_reset(&peer_game);   /* broadband both: a phone line hosts 1 vs 1 with no bots (F-DC-HOST-BBA-LIST), and a modem guest needs ALLOW MODEM */
    m.mp_kind=MP_KIND_FIND; m.mp_map=2; m.mp_type=0; m.mp_score=score_row(0,25); m.mp_bots=0;   /* alone with no bots: START waits for a guest (#531) */
    CHECK(menu_net_host(&m)==0); frames(100);
    m.page=PAGE_MP_HOST;
    CHECK(tap(INPUT_ACCEPT)==MENU_SILENT && !m.launch_level && !m.mp_net.can_start);
    mock_cur=1; CHECK(net_play_join(&peer, build_hash(), other, IPS[0], NET_PORT_DEFAULT, 0)==0);
    network_frames(1000);
    mp_net_ticket_t ticket={0}, again={0}, bad={0};
    uint8_t payload[NET_MAX_PAYLOAD] = {37};
    CHECK(mp_net_can_start() && !mp_net_take_load(&ticket));
    CHECK(mp_net_match_state(&ticket)<0 && !mp_net_loaded(&ticket));
    CHECK(tap(INPUT_ACCEPT)==MENU_ACCEPT && m.mp_net.can_start);
    CHECK(m.launch_level==20 && m.page==PAGE_MAIN && !mp_net_start());
    m.launch_level=0; /* main dispatches the online entry, then takes the ticket */
    network_frames(500);CHECK(menu_net_load_ready());
    CHECK(mp_net_take_load(&ticket) && !mp_net_take_load(&again));
    CHECK(!menu_net_load_ready());
    CHECK(ticket.role==NET_ROLE_HOST && ticket.match.map==2 && ticket.match.gametype==0);
    CHECK(ticket.local_link==peer.s.peer_link && ticket.peer_link==peer.s.link);
    CHECK(ticket.proto==NET_PROTO && ticket.proto==peer.s.proto);
    CHECK(ticket.match.score==25 && ticket.match.seed==peer.s.match.seed);
    CHECK(!strcmp(ticket.player[0].name,"VALK") && !strcmp(ticket.player[1].name,other->name));
    m.mp_map=4; m.mp_type=1; m.mp_score=score_row(1,10);
    CHECK(ticket.match.map==2 && mp_net_match_state(&ticket)==0);
    CHECK(!mp_net_send(&ticket,1,NET_K_SNAP,payload,sizeof payload) && !mp_net_playing(&ticket,1));
    CHECK(!mp_net_send(&ticket,1,NET_K_DAMAGE,payload,64));
    peer_bytes=0;mock_cur=1;CHECK(net_play_send(&peer,NET_K_DAMAGE_ACK,payload,16));
    mock_cur=0;mock_now+=100;mp_net_poll(peer_pregame,NULL);CHECK(!peer_bytes); /* not RUN */
    bad=ticket; bad.match.score^=1; CHECK(mp_net_match_state(&bad)<0 && !mp_net_loaded(&bad));
    bad=ticket; bad.proto=NET_PROTO_LEGACY; CHECK(mp_net_match_state(&bad)<0 && !mp_net_loaded(&bad));
    CHECK(mp_net_loaded(&ticket) && mp_net_loaded(&ticket));
    network_frames(20130); CHECK(mp_net_match_state(&ticket)==0 && st_peer==NET_PLAY_JOINED);
    CHECK(net_pregame_take_load(&peer_game) && net_pregame_loaded(&peer_game,peer.role));
    network_frames(500); CHECK(mp_net_match_state(&ticket)==1 && peer_game.phase==NET_PRE_RUN);
    CHECK(!mp_net_send(&ticket,1,NET_K_INPUT,payload,sizeof payload));
    CHECK(!mp_net_send(&ticket,1,NET_K_SNAP,NULL,1) && !mp_net_send(&ticket,1,NET_K_SNAP,payload,0));
    CHECK(!mp_net_send(&ticket,1,NET_K_SNAP,payload,NET_MAX_PAYLOAD+1));
    CHECK(!mp_net_send(NULL,1,NET_K_SNAP,payload,1) && !mp_net_playing(&bad,1));
    peer_bytes=0; CHECK(mp_net_send(&ticket,1,NET_K_SNAP,payload,sizeof payload));
    network_frames(100); CHECK(peer_kind==NET_K_SNAP && peer_bytes==sizeof payload);
    CHECK(!mp_net_send(&ticket,1,NET_K_DAMAGE_ACK,payload,16));
    peer_bytes=0; CHECK(mp_net_send(&ticket,1,NET_K_DAMAGE,payload,64));
    network_frames(100); CHECK(peer_kind==NET_K_DAMAGE && peer_bytes==64);
    peer_bytes=0;mock_cur=1;CHECK(net_play_send(&peer,NET_K_DAMAGE_ACK,payload,16));
    mock_cur=0;mock_now+=100;mp_net_poll(peer_pregame,NULL);
    CHECK(peer_kind==NET_K_DAMAGE_ACK && peer_bytes==16);
    CHECK(mp_net_playing(&ticket,1));
    CHECK(!mp_net_take_load(&again));
    mp_net_finish(&ticket,NET_R_QUIT); network_frames(200);
    CHECK(mp_net_match_state(&ticket)<0 && st_peer==NET_PLAY_ENDED && links[0].state==NET_L_UP);
    CHECK(!mp_net_send(&ticket,1,NET_K_DAMAGE,payload,64));

    /* A guest back with a new nonce during the load is refused: no join after START.
     * Alone with no bots, the ticket is dead; a new lobby takes the guest again. */
    m.mp_bots=3; CHECK(menu_net_host(&m)==0); frames(100);
    net_pregame_reset(&peer_game); mock_cur=1;
    CHECK(net_play_join(&peer, build_hash(), other, IPS[0], NET_PORT_DEFAULT, 0)==0);
    network_frames(1000); CHECK(mp_net_start()); network_frames(400);
    CHECK(mp_net_take_load(&ticket));
    mock_cur=1; net_play_end(&peer,NET_R_QUIT); nwire=0; mock_now+=100;
    CHECK(net_play_join(&peer, build_hash(), other, IPS[0], NET_PORT_DEFAULT, 0)==0);
    net_pregame_reset(&peer_game); network_frames(1000);
    CHECK(peer.s.state==NET_S_REFUSED);
    CHECK(ticket.bots==3 && mp_net_match_state(&ticket)==0); /* the menu's bots keep the host playing with its guest gone (broadband: all 3; a phone line hosts 1 vs 1, no bots) */
    m.mp_bots=0; mp_net_finish(&ticket,NET_R_CLOSED); network_frames(100);
    CHECK(menu_net_host(&m)==0); frames(100); net_pregame_reset(&peer_game); mock_cur=1; net_play_end(&peer,NET_R_QUIT);
    CHECK(net_play_join(&peer, build_hash(), other, IPS[0], NET_PORT_DEFAULT, 0)==0);
    network_frames(1000); CHECK(mp_net_start()); network_frames(400); CHECK(mp_net_take_load(&ticket) && !ticket.bots);
    mock_cur=1; net_play_end(&peer,NET_R_QUIT); nwire=0; mock_now+=100;
    CHECK(net_play_join(&peer, build_hash(), other, IPS[0], NET_PORT_DEFAULT, 0)==0);
    net_pregame_reset(&peer_game); network_frames(1000); CHECK(peer.s.state==NET_S_REFUSED);
    CHECK(mp_net_match_state(&ticket)<0 && !mp_net_loaded(&ticket));
    CHECK(!mp_net_send(&ticket,1,NET_K_SNAP,payload,1) && !mp_net_playing(&ticket,1));
    mp_net_finish(&ticket,NET_R_CLOSED); network_frames(100);
    CHECK(menu_net_host(&m)==0); frames(100);
    net_pregame_reset(&peer_game); mock_cur=1; net_play_end(&peer,NET_R_QUIT);
    CHECK(net_play_join(&peer, build_hash(), other, IPS[0], NET_PORT_DEFAULT, 0)==0);
    peer_auto_ready=0; network_frames(1000);
    CHECK(peer_game.phase==NET_PRE_READY && !mp_net_can_start() && !mp_net_start());   /* F-LOBBY16: checked is not set */
    peer_auto_ready=1; network_frames(400);
    CHECK(mp_net_can_start() && mp_net_start()); network_frames(400);
    CHECK(mp_net_take_load(&again) && again.nonce[1]!=ticket.nonce[1]);
    /* Cancellation while loading sends BYE, not a false completion. */
    mp_net_finish(&again,NET_R_QUIT); network_frames(200);
    CHECK(mp_net_match_state(&again)<0 && st_peer==NET_PLAY_ENDED);

    /* Guest consumes only the host's LOAD, and waits for host RUN. */
    menu_net_leave(); frames(200); mock_type[0]=mock_type[1]=0; reset(0); net_pregame_reset(&peer_game);
    const net_match_t match={1,3,0,25,19u,0x12345678u};
    mock_cur=1; CHECK(net_play_host(&peer,build_hash(),&match,other,0)==0);
    memcpy(m.mp_join_digits,(const uint8_t[]){1,9,2,1,6,8,0,0,1,0,2,1},12);
    mock_cur=0; CHECK(menu_net_join(&m)==0); network_frames(1000);
    CHECK(!mp_net_can_start() && !mp_net_start() && !mp_net_take_load(&ticket));
    m.page=PAGE_MP_JOIN;
    CHECK(peer_game.phase==NET_PRE_READY); net_pregame_phase(&peer_game,NET_PRE_LOAD); network_frames(400);
    CHECK(menu_net_load_ready());mock_cur=0;menu_update(&m,0,mock_now+=20);
    CHECK(m.launch_level==20 && m.page==PAGE_MAIN);
    m.launch_level=0;
    CHECK(mp_net_take_load(&ticket) && ticket.role==NET_ROLE_GUEST && ticket.match.map==3 && ticket.match.score==25);
    CHECK(!menu_net_load_ready());
    CHECK(!strcmp(ticket.player[0].name,other->name) && !strcmp(ticket.player[1].name,"VALK"));
    CHECK(mp_net_loaded(&ticket)); network_frames(400); CHECK(mp_net_match_state(&ticket)==0);
    CHECK(net_pregame_take_load(&peer_game) && net_pregame_loaded(&peer_game,peer.role));
    network_frames(500); CHECK(mp_net_match_state(&ticket)==1);
    CHECK(ticket.local_link==peer.s.peer_link && ticket.peer_link==peer.s.link);
    CHECK(!mp_net_send(&ticket,1,NET_K_SNAP,payload,1));
    peer_bytes=0; CHECK(mp_net_send(&ticket,1,NET_K_INPUT,payload,28));
    network_frames(100); CHECK(peer_kind==NET_K_INPUT && peer_bytes==28);
    CHECK(!mp_net_send(&ticket,1,NET_K_DAMAGE,payload,64));
    peer_bytes=0; CHECK(mp_net_send(&ticket,1,NET_K_DAMAGE_ACK,payload,16));
    network_frames(100); CHECK(peer_kind==NET_K_DAMAGE_ACK && peer_bytes==16);
    peer_bytes=0;mock_cur=1;CHECK(net_play_send(&peer,NET_K_DAMAGE,payload,64));
    mock_cur=0;mock_now+=100;mp_net_poll(peer_pregame,NULL);
    CHECK(peer_kind==NET_K_DAMAGE && peer_bytes==64);
    CHECK(mp_net_playing(&ticket,1));
    /* A link failure before the next poll is already a failed ticket. */
    links[0].state=NET_L_FAILED; CHECK(mp_net_match_state(&ticket)<0 && !mp_net_loaded(&ticket));
    CHECK(!mp_net_send(&ticket,1,NET_K_INPUT,payload,1) && !mp_net_playing(&ticket,1));
    menu_net_leave(); frames(200);

    /* Back on the frame LOAD arrives wins over auto-launch. No stale loader
     * ticket survives cancellation, and the link remains available for rejoin. */
    reset(0);net_pregame_reset(&peer_game);
    CHECK(menu_net_host(&m)==0);frames(100);
    mock_cur=1;CHECK(net_play_join(&peer,build_hash(),other,IPS[0],NET_PORT_DEFAULT,0)==0);
    network_frames(1000);CHECK(mp_net_start());network_frames(400);
    m.page=PAGE_MP_HOST;m.previous=0;mock_cur=0;
    CHECK(menu_update(&m,INPUT_BACK,mock_now+=20)==MENU_BACK);
    CHECK(m.page==PAGE_MP && !m.launch_level && !menu_net_load_ready() && !mp_net_take_load(&again));
    menu_net_leave();frames(200);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    CHECK(menu_net_host && menu_net_join && menu_net_tick && menu_net_end && menu_net_leave);
    if (failures) return 1; /* missing implementation hooks must fail, never call NULL */
    mock_now = 5000;
    const net_player_t PEER = { 40, "ZEALOT" };

    /* Copy at most four callsign bytes, even if its spare terminator is dirty;
     * an embedded NUL still ends a short callsign. Empty uses SPARTAN below. */
    for (int short_name = 0; short_name < 2; short_name++) {
        reset(0);
        memcpy(m.op.tag, short_name ? "V\0LKX" : "VALKX", sizeof m.op.tag);
        mock_cur = 0;
        CHECK(menu_net_host(&m) == 0);
        frames(200);
        CHECK(m.mp_net.players == 1 && !strcmp(m.mp_net.slots[0].name, short_name ? "V" : "VALK"));
        mock_cur = 0; menu_net_leave(); frames(200);
    }

    /* HOST on dial-up: CONNECTING while dialling (the status line knows it dials), then WAITING with this console's address and one plate */
    reset(3000);
    m.mp_row = MP_ROW_START;
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_HOST && mock_opens[0] == 0);
    frames(500);
    CHECK(m.mp_net.ind.state == NET_IND_CONNECTING && m.mp_net.trying == NET_LINK_MODEM && m.mp_net.busy && m.mp_net.players == 0);
    frames(3000);
    CHECK(m.mp_net.ind.state == NET_IND_WAITING && m.mp_net.status == NET_PLAY_WAITING && m.mp_net.ip == IPS[0] && m.mp_net.port == NET_PORT_DEFAULT);
    CHECK(m.mp_net.players == 1 && m.mp_net.slots[0].is_you && m.mp_net.slots[0].is_host && !strcmp(m.mp_net.slots[0].name, "VALK") && !m.mp_net.slots[1].present);
    CHECK(m.mp_net.slots[0].colour == (uint8_t)menu_mp_armour(&m));
    /* a player joins: two plates, its callsign and ping; the peer has the host's callsign and this page's setup */
    mock_cur = 1; CHECK(net_play_join(&peer, build_hash(), &PEER, IPS[0], NET_PORT_DEFAULT, 0) == 0);   /* its own 3 s dial */
    frames(4500);
    CHECK(m.mp_net.status == NET_PLAY_JOINED && m.mp_net.ind.state == NET_IND_ONLINE && m.mp_net.players == 2);
    CHECK(!strcmp(m.mp_net.slots[1].name, "ZEALOT") && net_colour_row(m.mp_net.slots[1].colour) == net_colour_row(40) && m.mp_net.slots[1].ping_ms != NET_PING_NONE);
    CHECK(st_peer == NET_PLAY_JOINED && !strcmp(peer.s.peer.name, "VALK") && net_play_match(&peer)->map == (uint8_t)m.mp_map && net_play_match(&peer)->score == 15);
    CHECK(tap(INPUT_ACCEPT) == MENU_SILENT && m.page == PAGE_MP_HOST);   /* START: the network match is step 5 */
    /* Leave menu_update for 20 seconds, as a cooperative asset load does.
     * Changing/clearing its audio callback must not stop the same session. */
    for (unsigned i = 0; i < 610; i++, mock_now += 33) {
        mock_cur = 0; loading_service(i & 1u ? audio_pump : NULL);
        mock_cur = 1; st_peer = net_play_poll(&peer, NULL, NULL);
    }
    CHECK(audio_pumps==305 && st_peer==NET_PLAY_JOINED);
    CHECK(mock_opens[0]==1 && mock_opens[1]==1);
    frames(66); CHECK(m.mp_net.status==NET_PLAY_JOINED && !m.mp_net.lost);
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

    /* a phone line hosts 1 vs 1 (F-DC-HOST-BBA-LIST): whatever the page says, Slayer to 10, no team colour; this mock link is a modem */
    reset(0);
    m.mp_type = 1; m.mp_team = 1; m.mp_score = menu_mp_score_default(1); m.op.tag[0] = 0;
    m.mp_row = MP_ROW_START; tap(INPUT_ACCEPT);
    frames(200);
    mock_cur = 1; net_play_join(&peer, build_hash(), &PEER, IPS[0], NET_PORT_DEFAULT, 0);
    frames(1000);
    CHECK(st_peer == NET_PLAY_JOINED && peer.s.peer.colour == (uint8_t)menu_mp_armour(&m) && !strcmp(peer.s.peer.name, "SPARTAN") && net_play_match(&peer)->gametype == 0 && net_play_match(&peer)->score == 10);
    CHECK(m.mp_net.capacity == 2 && mock_lan_sends == 0);   /* a room of two; a phone line has no LAN to beacon on */
    mock_cur = 0; menu_net_leave(); frames(200);

    /* TEAM SLAYER on a BBA: the team's colour on the wire (BLUE); no callsign: SPARTAN */
    mock_type[0] = mock_type[1] = NET_LINK_BBA;   /* broadband both: a modem guest is refused unless ALLOW MODEM */
    reset(0);
    m.mp_type = 1; m.mp_team = 1; m.mp_score = menu_mp_score_default(1); m.op.tag[0] = 0;
    m.mp_row = MP_ROW_START; tap(INPUT_ACCEPT);
    frames(200);
    mock_cur = 1; net_play_join(&peer, build_hash(), &PEER, IPS[0], NET_PORT_DEFAULT, 0);
    frames(1000);
    CHECK(st_peer == NET_PLAY_JOINED && peer.s.peer.colour == (uint8_t)((unsigned)menu_mp_armour(&m) | NET_COLOUR_BLUE) && !strcmp(peer.s.peer.name, "SPARTAN") && net_play_match(&peer)->gametype == 1 && net_play_match(&peer)->score == 50);
    mock_cur = 0; menu_net_leave(); frames(200);
    mock_type[0] = mock_type[1] = 0;

    /* F-DC-HOST-BBA-LIST, the host: a LOCAL (LAN) host on the BBA beacons about once a second while its lobby is open, with its setup and its count, and stops when it leaves */
    mock_type[0] = mock_type[1] = NET_LINK_BBA;   /* broadband both: a modem guest is refused unless ALLOW MODEM */
    reset(0);
    m.mp_type = 1; m.mp_team = 0; m.mp_score = menu_mp_score_default(1); m.mp_row = MP_ROW_START; tap(INPUT_ACCEPT);
    frames(500);
    { const unsigned s0 = mock_lan_sends; frames(3000); CHECK(mock_lan_sends - s0 >= 2 && mock_lan_sends - s0 <= 4); }
    { lan_beacon_t b; CHECK(lan_beacon_decode(&b, mock_lan_last, mock_lan_last_len) && b.port == NET_PORT_DEFAULT && b.players == 1 && b.capacity == 4 && b.mode == 1 && b.score == 50 && b.map == (uint8_t)m.mp_map && b.build == build_hash() && !(b.flags & LAN_BEACON_FULL)); }
    mock_cur = 1; net_play_join(&peer, build_hash(), &PEER, IPS[0], NET_PORT_DEFAULT, 0); frames(1500);
    { lan_beacon_t b; CHECK(lan_beacon_decode(&b, mock_lan_last, mock_lan_last_len) && b.players == 2); }   /* the count moves with the lobby */
    mock_cur = 0; menu_net_leave(); frames(200);
    { const unsigned s0 = mock_lan_sends; frames(2500); CHECK(mock_lan_sends == s0); }   /* nothing after the leave */

    /* the guest: LOCAL (LAN)'s JOIN opens the list, which holds ONE link (connect first) and one beacon socket; rows come, go and join */
    reset(0);
    mock_lan_n = 0; { const unsigned c0 = mock_lan_closes, o0 = mock_lan_opens;
    m.page = PAGE_MP_HUB; frames(100);   /* off the net pages for a tick, as the player is: the first net page of a visit dials */
    m.page = PAGE_MP_KIND; m.mp_kind_row = MP_KIND_JOIN;
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_BROWSER);
    CHECK(menu_directory_view()->state == DB_LOADING);   /* scanning: REFRESH greyed, "finding" */
    frames(3000);
    CHECK(mock_lan_opens == o0 + 1 && menu_directory_view()->state == DB_EMPTY && menu_directory_view()->count == 0);
    lan_beacon_t hb; memset(&hb, 0, sizeof hb);
    hb.build = build_hash(); hb.map_crc = 0x12345678u; hb.port = NET_PORT_DEFAULT; hb.map = 4; hb.mode = 1; hb.score = 25; hb.players = 1; hb.capacity = 4; strcpy(hb.name, "HOSTY");
    uint8_t w[LAN_BEACON_BYTES]; lan_beacon_encode(w, &hb); mock_lan_push(IPS[1], w, LAN_BEACON_BYTES); frames(200);
    { const directory_browser_view_t *v = menu_directory_view();
      CHECK(v->state == DB_READY && v->count == 1 && !strcmp(v->rows[0].name, "HOSTY") && v->rows[0].joinable && v->rows[0].players == 1 && v->rows[0].capacity == 4 && !strcmp(v->rows[0].mode, "TEAM SLAYER")); }
    /* another build, a full lobby, a started match, a stranger's datagram: greyed or ignored, never joinable */
    lan_beacon_t ob = hb; ob.port = 5160; ob.build ^= 1u; strcpy(ob.name, "OLD"); lan_beacon_encode(w, &ob); mock_lan_push(IPS[1], w, LAN_BEACON_BYTES);
    lan_beacon_t fb = hb; fb.port = 5170; fb.players = 4; strcpy(fb.name, "FULL"); lan_beacon_encode(w, &fb); mock_lan_push(IPS[1], w, LAN_BEACON_BYTES);
    lan_beacon_t sb = hb; sb.port = 5180; sb.flags |= LAN_BEACON_FULL; strcpy(sb.name, "RUNNING"); lan_beacon_encode(w, &sb); mock_lan_push(IPS[1], w, LAN_BEACON_BYTES);
    mock_lan_push(IPS[1], "garbage", 7); frames(200);
    { const directory_browser_view_t *v = menu_directory_view();
      CHECK(v->count == 4 && v->rows[0].joinable && !v->rows[1].joinable && !v->rows[2].joinable && !v->rows[3].joinable); }
    frames(4500);   /* nobody beacons any more: the rows go, the page says none */
    CHECK(menu_directory_view()->count == 0 && menu_directory_view()->state == DB_EMPTY);
    /* the host is back: a row, and A on it joins that host */
    lan_beacon_encode(w, &hb); mock_lan_push(IPS[1], w, LAN_BEACON_BYTES); frames(200);
    const net_match_t pm = { 1, 4, 1, 25, 3u, 0x12345678u };
    mock_cur = 1; CHECK(net_play_host(&peer, build_hash(), &pm, &PEER, 0) == 0); frames(100);
    m.mp_row = 1; CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_JOIN && m.mp_join_listed);
    frames(1500);
    CHECK(m.mp_net.status == NET_PLAY_JOINED && m.mp_net.match.map == 4 && m.mp_net.match.gametype == 1 && m.mp_net.match.score == 25 && st_peer == NET_PLAY_JOINED);
    CHECK(mock_lan_closes == c0 + 1 && !mock_lan_on);   /* the list's socket went with the walk */
    mock_cur = 0; menu_net_leave(); frames(200); }
    mock_type[0] = mock_type[1] = 0;

    /* JOIN: the address is typed; the default (192.168.001.000) is no host, so JOIN does nothing; a digit over 255 reads 255 */
    reset(0);
    m.page = PAGE_MP_KIND; m.mp_kind_row = MP_KIND_JOIN;
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_BROWSER);   /* LOCAL (LAN): the list first (F-DC-HOST-BBA-LIST); the typed address is HEAD-TO-HEAD (IP)'s JOIN */
    CHECK(tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_KIND);
    m.page = PAGE_MP_JOIN; m.mp_join_row = MP_JOIN_ADDRESS; m.mp_join_edit = 0; m.mp_join_listed = 0;   /* the typed-address page as DIRECT CONNECT opened it (the join page walk below is unchanged); HEAD-TO-HEAD (IP) reaches it with its own HOST row (menu_mp_join_rows) */
    CHECK(m.page == PAGE_MP_JOIN && m.mp_join_row == MP_JOIN_ADDRESS && mock_opens[0] == 0);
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
    const net_match_t pm = { 1, 4, 1, 25, 3u, 0x12345678u };
    mock_cur = 1; CHECK(net_play_host(&peer, build_hash(), &pm, &PEER, 0) == 0);
    frames(100);
    tap(INPUT_DOWN); CHECK(m.mp_join_row == MP_JOIN_GO);
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && mock_opens[0] == 0);
    frames(1000);
    CHECK(m.mp_net.status == NET_PLAY_JOINED && m.mp_net.match.map == 4 && m.mp_net.match.gametype == 1 && m.mp_net.match.score == 25 && st_peer == NET_PLAY_JOINED);
    CHECK(m.mp_net.players == 2 && m.mp_net.slots[0].is_host && !strcmp(m.mp_net.slots[0].name, "ZEALOT") && m.mp_net.slots[1].is_you);

    /* back, HOST, START: the lobby on the same link; a modem host has no bots, so its START alone waits for a guest (#531) */
    CHECK(tap(INPUT_BACK) == MENU_BACK && m.page == PAGE_MP_KIND && m.mp_kind_row == MP_KIND_JOIN);
    tap(INPUT_DOWN); CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP);
    m.mp_bots = 3; m.mp_row = MP_ROW_START;
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MP_HOST && mock_opens[0] == 1);
    frames(100);
    CHECK(tap(INPUT_ACCEPT) == MENU_SILENT && !m.mp_start_wait && m.page == PAGE_MP_HOST && links[0].state == NET_L_UP && !mp_net_can_start());
    mock_cur = 0; menu_net_leave(); frames(200);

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
    m.mp_bots = 3; m.mp_row = MP_ROW_START; tap(INPUT_ACCEPT);
    frames(200);
    CHECK(tap(INPUT_ACCEPT) == MENU_SILENT && !m.mp_start_wait && m.page == PAGE_MP_HOST);   /* START alone on a live modem link: no bots there, nothing starts (#531) */
    mock_cur = 0; menu_net_leave();   /* LEAVE: the close starts */
    CHECK(links[0].state == NET_L_CLOSING);
    CHECK(menu_net_host(&m) == -1 && menu_net_join(&m) == -1);   /* HOST / JOIN refused while the link closes (the page stays) */
    frames(200);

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
    frames(100); CHECK(mock_opens[0] == 2 && m.mp_net.error == 0);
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
    frames(100); CHECK(!m.mp_net.lost && mock_opens[0] == 3);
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
    CHECK(m.mp_net.status == NET_PLAY_REFUSED && popup(MENU_POP_JOIN, "Your disc does not match the host. Both need the same build.") && close_popup(INPUT_BACK));
    mock_cur = 0; menu_net_leave(); frames(200);
    mock_cur = 1; net_play_leave(&peer, NET_R_QUIT);
    frames(200);
    reset(0);
    mock_cur = 0;
    CHECK(menu_mp_fail(&m, MP_FAIL_COUNT) == MENU_SILENT && !m.load_error[0]);


    /* F-MP-PUBADDR: only a HEAD-TO-HEAD (IP) host asks; a LOCAL (LAN) or listed host sends nothing and shows no public address; the browser test gateway's subnet sends nothing */
    for (int kind = MP_KIND_FIND; kind <= MP_KIND_H2H; kind++) {
        mock_cur = 0; menu_net_leave(); frames(200); reset(0);
        m.page = PAGE_MP; m.mp_kind = (uint8_t)kind; m.mp_row = MP_ROW_START; mock_aux_sends = 0;
        CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT);
        frames(1500);
        CHECK(m.page == PAGE_MP_HOST && m.mp_net.status == NET_PLAY_WAITING);
        CHECK(kind == MP_KIND_H2H ? mock_aux_sends > 0 && m.mp_net.pub_state != PA_IDLE : mock_aux_sends == 0 && m.mp_net.pub_state == PA_IDLE && !m.mp_net.pub_ip);
        CHECK(kind == MP_KIND_LAN ? m.mp_net.ip == IPS[0] : !m.mp_net.ip);
    }
    mock_cur = 0; menu_net_leave(); frames(200); reset(0);
    mock_ip0 = 0x0A4D010Fu;   /* 10.77.1.15: the gateway's guest */
    m.page = PAGE_MP; m.mp_kind = MP_KIND_H2H; m.mp_row = MP_ROW_START; mock_aux_sends = 0;
    CHECK(tap(INPUT_ACCEPT) == MENU_ACCEPT);
    frames(1500);
    CHECK(mock_aux_sends == 0 && m.mp_net.pub_state == PA_GATED && !m.mp_net.pub_ip);
    mock_ip0 = 0;

    /* VMU check failure never opens a lobby; navigation cancels remembered
     * actions, even when completion would arrive on that frame. */
    mock_cur=0;menu_net_leave();frames(200);reset(0);
    directory_mock_setup(DSET_NO_CARD,2);m.page=PAGE_MP;m.mp_kind=MP_KIND_FIND;m.mp_row=MP_ROW_START;
    CHECK(tap(INPUT_ACCEPT)==MENU_ACCEPT&&m.page==PAGE_MP&&!mock_opens[0]);
    frames(100);CHECK(menu_online_view()->state==DSET_NO_CARD&&!mock_opens[0]&&!data_active);
    const uint32_t failed_generation=menu_online_view()->generation;
    directory_mock_setup(DSET_READY,2); /* same device pointer; imported contents fixed */
    CHECK(tap(INPUT_ACCEPT)==MENU_ACCEPT&&menu_online_view()->generation>failed_generation);
    frames(500);CHECK(m.page==PAGE_MP_HOST&&mock_opens[0]==1);
    mock_cur=0;menu_net_leave();frames(200);reset(0);
    directory_mock_setup(DSET_NO_CARD,2);m.page=PAGE_MP;m.mp_kind=MP_KIND_FIND;m.mp_row=MP_ROW_START;tap(INPUT_ACCEPT);frames(100);
    CHECK(tap(INPUT_BACK)==MENU_BACK&&m.page==PAGE_MP_KIND);
    directory_mock_setup(DSET_READY,2);m.page=PAGE_MP;m.mp_kind=MP_KIND_FIND;m.mp_row=MP_ROW_START;
    CHECK(tap(INPUT_ACCEPT)==MENU_ACCEPT);frames(500);CHECK(m.page==PAGE_MP_HOST&&m.mp_net.status==NET_PLAY_WAITING);
    mock_cur=0;menu_net_leave();frames(200);reset(0);
    directory_mock_setup(DSET_READY,2);m.page=PAGE_MP;m.mp_kind=MP_KIND_FIND;m.mp_row=MP_ROW_START;tap(INPUT_ACCEPT);
    tap(INPUT_UP);frames(200);CHECK(m.page==PAGE_MP&&!mock_opens[0]&&!data_active);
    reset(0);m.page=PAGE_MP;m.mp_kind=MP_KIND_FIND;m.mp_row=MP_ROW_START;tap(INPUT_ACCEPT);
    menu_init(&m);frames(200);CHECK(!mock_opens[0]&&!data_active); /* reset discards completion */
    reset(0);directory_mock_setup(DSET_NO_CARD,100);m.page=PAGE_MP_BROWSER;m.mp_kind=MP_KIND_FIND;m.mp_row=0;   /* FIND MATCH: the signed list; LOCAL (LAN)'s list has no setup */
    mock_cur=0;menu_directory_refresh(&m);CHECK(!directory_setup_drained());
    m.page=PAGE_MP_JOIN;memcpy(m.mp_join_digits,(const uint8_t[]){1,9,2,1,6,8,0,0,1,0,2,1},12);
    CHECK(menu_net_join(&m)==0&&data_active); /* manual LAN path has no VMU prerequisite */
    menu_net_leave();frames(200);directory_mock_setup(DSET_READY,0);
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    /* Owner 11-09: a card due renewal (DSET_RENEW: a browser record whose enrollment failed, or a lapsed window) offered only CHECK VMU, which read
     * the same record again: a dead end on FIND MATCH > JOIN, SET UP MATCH and ONLINE SETUP. A now runs the signed-time sync on the intact record
     * (session disarmed first, no gather, so the same HALONETK); the recheck finds it READY and the action goes on. Other states still re-check. */
    {
        extern int directory_mock_console_begun[2],directory_mock_console_hosting,directory_mock_disarmed;
        int *const begun=directory_mock_console_begun;
        /* JOIN: REFRESH (row 0) */
        reset(0);directory_mock_setup(DSET_RENEW,0);m.page=PAGE_MP_BROWSER;m.mp_kind=MP_KIND_FIND;m.mp_row=0;
        CHECK(tap(INPUT_ACCEPT)==MENU_ACCEPT);frames(100);
        CHECK(menu_online_view()->state==DSET_RENEW&&!begun[0]&&!begun[1]&&!directory_mock_disarmed);   /* the first A only checks the card */
        const uint32_t renew_generation=menu_online_view()->generation;
        directory_mock_setup(DSET_READY,0);   /* what the sync leaves on the card */
        CHECK(tap(INPUT_ACCEPT)==MENU_ACCEPT&&begun[0]==1&&!begun[1]&&directory_mock_disarmed==1&&directory_mock_console_hosting==0);
        CHECK(menu_online_view()->state==DSET_CONNECTING);
        frames(100);
        CHECK(menu_online_view()->state==DSET_READY&&menu_online_view()->generation>renew_generation);
        CHECK(menu_directory_view()->state==DB_EMPTY);   /* the list it asked for was fetched */
        /* CORRUPT (a failed job's verdict): A re-checks, nothing is started; the check routes to what the card needs now */
        menu_directory_cancel();reset(0);directory_mock_setup(DSET_CORRUPT,0);m.page=PAGE_MP_BROWSER;m.mp_kind=MP_KIND_FIND;m.mp_row=0;
        tap(INPUT_ACCEPT);frames(100);
        const uint32_t corrupt_generation=menu_online_view()->generation;
        CHECK(menu_online_view()->state==DSET_CORRUPT);
        directory_mock_setup(DSET_RENEW,0);
        CHECK(tap(INPUT_ACCEPT)==MENU_ACCEPT&&begun[0]==1&&!begun[1]&&menu_online_view()->generation>corrupt_generation&&menu_online_view()->state==DSET_RENEW);
        CHECK(tap(INPUT_ACCEPT)==MENU_ACCEPT&&begun[0]==2);   /* and then renews */
        directory_mock_setup(DSET_READY,0);frames(100);CHECK(menu_online_view()->state==DSET_READY);
        /* CLOCK keeps its advice: A re-checks only */
        menu_directory_cancel();reset(0);directory_mock_setup(DSET_CLOCK,0);m.page=PAGE_MP_BROWSER;m.mp_kind=MP_KIND_FIND;m.mp_row=0;
        tap(INPUT_ACCEPT);frames(100);tap(INPUT_ACCEPT);frames(100);
        CHECK(menu_online_view()->state==DSET_CLOCK&&begun[0]==2&&!begun[1]);
        /* a blank card still gets the gather (SET UP) */
        directory_mock_setup(DSET_NEEDS_TRANSFER,0);tap(INPUT_ACCEPT);frames(100);
        CHECK(menu_online_view()->state==DSET_NEEDS_TRANSFER&&!begun[1]);
        directory_mock_setup(DSET_READY,0);CHECK(tap(INPUT_ACCEPT)==MENU_ACCEPT&&begun[1]==1&&begun[0]==2);frames(100);
        /* SET UP MATCH START (HOST): the same renewal, for the host (it may then need its key: NEEDS_TRANSFER, the gather) */
        menu_directory_cancel();menu_net_leave();frames(200);reset(0);
        directory_mock_setup(DSET_RENEW,0);m.page=PAGE_MP;m.mp_kind=MP_KIND_FIND;m.mp_row=MP_ROW_START;
        tap(INPUT_ACCEPT);frames(100);CHECK(menu_online_view()->state==DSET_RENEW&&!mock_opens[0]&&begun[0]==2);
        directory_mock_setup(DSET_READY,0);
        CHECK(tap(INPUT_ACCEPT)==MENU_ACCEPT&&begun[0]==3&&directory_mock_console_hosting==1);
        frames(500);CHECK(m.page==PAGE_MP_HOST&&mock_opens[0]==1);
        /* MULTIPLAYER > ONLINE SETUP: opening checks, A renews */
        menu_net_leave();frames(200);reset(0);directory_mock_setup(DSET_RENEW,0);m.page=PAGE_MP_SETUP;
        menu_online_open(&m);frames(100);CHECK(menu_online_view()->state==DSET_RENEW&&begun[0]==3);
        directory_mock_setup(DSET_READY,0);
        CHECK(tap(INPUT_ACCEPT)==MENU_ACCEPT&&begun[0]==4&&directory_mock_console_hosting==0);
        frames(100);CHECK(menu_online_view()->state==DSET_READY&&m.page==PAGE_MP_SETUP);
        menu_online_cancel();directory_mock_setup(DSET_READY,0);
    }
#endif

    /* Selected advertised settings replace LOCAL choices, then use the same
     * asynchronous boot/map admission and real mock DCE handshake as direct. */
    reset(0);m.mp_map=9;m.mp_type=0;m.mp_score=0;
    const net_match_t directory_match={1,4,1,25,3u,0x12345678u};
    mock_cur=1;CHECK(net_play_host(&peer,build_hash(),&directory_match,&PEER,0)==0);
    frames(100);mock_cur=0;
    directory_dce_entry_t listing={.build=0x98765432u,.map_crc=0x12345678u,.ip=IPS[1],.port=NET_PORT_DEFAULT,.map=4,.mode=1,.score=25,.players=1,.capacity=2};
    directory_mock_selected(&listing);
    CHECK(menu_directory_join(&m,0)==0&&m.mp_map==4&&m.mp_type==1&&mp_type_score_value(1,m.mp_score)==25);
    CHECK(data_active&&mock_opens[0]==0); /* directory selection never skips admission */
    frames(1000);CHECK(m.mp_net.status==NET_PLAY_JOINED&&m.mp_net.match.map==4&&m.mp_net.match.score==25);
    CHECK(menu_directory_join(&m,0)==-1); /* consumed/stale row does not redial */
    directory_dce_entry_t refused=listing;refused.ip=0;directory_mock_selected(&refused);
    CHECK(menu_directory_join(&m,0)!=0&&menu_directory_view()->state==DB_ERROR&&menu_directory_view()->error==DB_ERR_JOIN); /* a refused open is shown, not silent */

    /* Relay join: no relay here falls back to the same lobby at the listed address; pending reads JOINING, no lobby yet. */
    extern int directory_mock_relay;
    /* A refused join opens no lobby at the relay's port: it reads as lost, not as a 10 s "no answer". */
    menu_net_leave();frames(200);directory_mock_relay=3;directory_mock_selected(&listing);
    CHECK(menu_directory_join(&m,0)==0);frames(2);CHECK(!data_active&&m.mp_net.lost);
    menu_net_leave();frames(200);directory_mock_relay=2;directory_mock_selected(&listing);
    CHECK(menu_directory_join(&m,0)==0&&!data_active);
    frames(1);CHECK(data_active||m.mp_net.status==NET_PLAY_JOINING);
    /* Leaving during the token wait starts nothing. */
    menu_net_leave();frames(200);directory_mock_relay=1;directory_mock_selected(&listing);
    CHECK(menu_directory_join(&m,0)==0);menu_net_leave();frames(5);CHECK(!data_active&&directory_relay_drained());
    directory_mock_relay=0;

    /* DISCONNECT with a worker that never drains (owner 11-09, it never hung up): the link closes within NET_CLOSE_WAIT_MS (8 s) all the same. */
    extern int directory_mock_stuck;
    menu_net_leave();frames(200);reset(0);m.mp_kind=MP_KIND_FIND;m.mp_map=2;m.mp_type=0;m.mp_score=score_row(0,25);
    CHECK(menu_net_host(&m)==0);frames(300);mock_cur=0;CHECK(links[0].state==NET_L_UP);
    directory_mock_stuck=1;menu_net_leave();frames(7000);
    CHECK(links[0].state==NET_L_UP);   /* the workers get their wait first */
    frames(1500);
    CHECK(links[0].state==NET_L_CLOSING||links[0].state==NET_L_DOWN);   /* then the link closes under them */
    directory_mock_stuck=0;frames(500);CHECK(links[0].state==NET_L_DOWN);

    mock_cur=0; ticket_checks(&PEER);
    printf("mp_net_menu: %d failures\n", failures);
    return failures != 0;
}
