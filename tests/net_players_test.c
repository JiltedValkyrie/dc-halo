/* The lobby with N consoles over mock links: real mp_lobby, net_play, net_proto, net_roster. Joins and leaves mid-lobby, START, load barrier, dial-up rules, late and dropped guests.
 * The same paths over real UDP and the real relay: tests/test_net_players.py. */
#include <stdio.h>
#include <stddef.h>
#include "mp_lobby.h"
#include "net_mock.h"
static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
#define N NET_MOCK_CONSOLES
static mp_lobby_t l[N];
static int data_jobs[N], data_maps[N], data_ticks[N];
int mp_data_begin(int map) { data_jobs[mock_cur] = 1; data_maps[mock_cur] = map; data_ticks[mock_cur] = 1; return 0; }
int mp_data_poll(mp_data_result_t *o) {
    if (!data_jobs[mock_cur]) return -1;
    if (data_ticks[mock_cur]-- > 0) return 0;
    data_jobs[mock_cur] = 0; o->build = 0xAABBCCDDu; o->map_crc = data_maps[mock_cur] < 0 ? 0u : 0x12345678u; o->error = 0;
    return 1;
}
void mp_data_cancel(void) { data_jobs[mock_cur] = 0; }
static net_player_t names[N] = {{0,"HOST"},{10,"ANN"},{20,"BEA"},{30,"CAL"},{40,"DEE"}};
static uint8_t on[N];
static void frame(void) {
    for (mock_cur = 0; mock_cur < N; mock_cur++) if (on[mock_cur]) {
        mp_lobby_tick(&l[mock_cur]);
        if (mock_cur && l[mock_cur].play.role == NET_ROLE_GUEST && l[mock_cur].game[0].phase == NET_PRE_READY) mp_lobby_set_ready(&l[mock_cur], 1);   /* F-LOBBY16: every player says READY at once */
    }
    mock_now += 33;
}
static void frames(unsigned n) { while (n--) frame(); }
static void reset(void) {
    memset(links, 0, sizeof links); memset(l, 0, sizeof l); memset(mock_opens, 0, sizeof mock_opens); memset(on, 0, sizeof on); memset(data_jobs, 0, sizeof data_jobs);
    nwire = 0; mock_now = 1000; mock_dial_ms = 0;
    for (int i = 0; i < N; i++) mock_type[i] = NET_LINK_BBA;
}
static void host(int link, unsigned bots) {
    net_match_t m = {1,0,0,15,1,0};
    mock_type[0] = link; mock_cur = 0; on[0] = 1;
    CHECK(mp_lobby_open(&l[0], NET_ROLE_HOST, &m, &names[0], 0, 0, 0) == 0);
    l[0].bots_wanted = (uint8_t)bots;
    frames(10);
}
static void join(int i, int link) {
    mock_type[i] = link; mock_cur = i; on[i] = 1;
    CHECK(mp_lobby_open(&l[i], NET_ROLE_GUEST, NULL, &names[i], IPS[0], NET_PORT_DEFAULT, 0) == 0);
    frames(60);
}
static void leave(int i) { mock_cur = i; mp_lobby_end(&l[i], NET_R_QUIT, 0); on[i] = 0; frames(40); }
static const net_roster_player_t *on_roster(const net_roster_t *r, const char *name) {
    for (unsigned s = 0; s < r->humans; s++) if (!strcmp(r->p[s].name, name)) return &r->p[s];
    return NULL;
}
int main(void) {
    /* #531: alone, START waits for a guest. #532: with bots and JOIN IN PROGRESS it may start alone, and one place stays free for a joiner. */
    reset(); host(NET_LINK_BBA, 0); frames(60);
    mock_cur = 0; CHECK(!mp_lobby_can_start(&l[0]));
    l[0].bots_wanted = 7; l[0].late_wanted = 1; frames(10);
    mock_cur = 0; CHECK(mp_lobby_can_start(&l[0])); CHECK(l[0].roster.bots == 6);
    l[0].late_wanted = 0; frames(10);
    mock_cur = 0; CHECK(!mp_lobby_can_start(&l[0]));
    l[0].late_wanted = 1;
    join(1, NET_LINK_BBA); CHECK(l[0].roster.humans == 2 && l[0].roster.bots == 5);
    leave(1); leave(0);

    /* Three guests join: slots in join order, the same list everywhere, capacity 4. */
    reset(); host(NET_LINK_BBA, 7);
    join(1, NET_LINK_BBA); CHECK(l[0].roster.humans == 2 && l[0].roster.bots == 6 && l[1].roster.you == 1);
    join(2, NET_LINK_BBA); join(3, NET_LINK_BBA);
    CHECK(net_play_guests(&l[0].play) == 3 && l[0].roster.humans == 4 && l[0].roster.bots == 4 && l[0].roster.capacity == 4 && !l[0].roster.flags);
    for (unsigned i = 1; i <= 3; i++) {
        CHECK(l[i].roster.valid && l[i].roster.you == i && l[i].roster.humans == 4 && l[i].roster.bots == 4);
        CHECK(!strcmp(l[i].roster.p[0].name, "HOST") && !strcmp(l[i].roster.p[i].name, names[i].name) && l[i].roster.version == l[0].roster.version);
        CHECK(l[i].play.s.match.slot == i && l[i].checked);
    }
    /* Each guest is its own peer, routed by its own address. */
    CHECK(l[0].play.peer[0].peer_ip != l[0].play.peer[1].peer_ip && l[0].play.peer[1].peer_ip != l[0].play.peer[2].peer_ip);
    /* A fifth console: REJECT FULL, nobody else moves. */
    join(4, NET_LINK_BBA);
    CHECK(net_play_status(&l[4].play, net_link_ms()) == NET_PLAY_REFUSED && l[4].play.s.reason == NET_R_FULL);
    CHECK(net_play_guests(&l[0].play) == 3);
    leave(4);

    /* The middle guest leaves the lobby: the others close up, a new one takes the freed place. */
    leave(2);
    CHECK(net_play_guests(&l[0].play) == 2 && l[0].roster.humans == 3 && l[0].roster.bots == 5);
    CHECK(l[1].roster.you == 1 && l[3].roster.you == 2 && l[3].roster.humans == 3 && !on_roster(&l[1].roster, "BEA"));
    join(4, NET_LINK_BBA);
    CHECK(l[4].roster.you == 2 && l[1].roster.humans == 4 && l[3].roster.you == 3 && on_roster(&l[1].roster, "DEE"));

    /* START locks: load waits for every console, then all RUN; a joiner is refused CLOSED. */
    frames(10);
    mock_cur = 0; CHECK(mp_lobby_can_start(&l[0]) && mp_lobby_start(&l[0]));
    join(2, NET_LINK_BBA);
    CHECK(net_play_status(&l[2].play, net_link_ms()) == NET_PLAY_REFUSED && l[2].play.s.reason == NET_R_CLOSED);
    leave(2);
    frames(20);
    for (unsigned i = 1; i <= 4; i++) { if (i == 2) continue; mock_cur = (int)i; CHECK(mp_lobby_take_load(&l[i])); }
    mock_cur = 0; CHECK(mp_lobby_take_load(&l[0]) && mp_lobby_loaded(&l[0]));
    mock_cur = 1; CHECK(mp_lobby_loaded(&l[1])); mock_cur = 3; CHECK(mp_lobby_loaded(&l[3]));
    frames(20); CHECK(l[0].host_phase == NET_PRE_LOADED);   /* DEE still loading */
    mock_cur = 4; CHECK(mp_lobby_loaded(&l[4])); frames(20);
    CHECK(l[0].host_phase == NET_PRE_RUN && l[1].game[0].phase == NET_PRE_RUN && l[3].game[0].phase == NET_PRE_RUN && l[4].game[0].phase == NET_PRE_RUN);
    /* A taken load keeps its slots however the room changes. */
    const uint8_t version = l[0].roster.version;
    /* A guest leaves in the match: the host and the others stay, the roster does not renumber. */
    leave(3);
    CHECK(net_play_guests(&l[0].play) == 2 && l[0].roster.version == version && l[0].roster.humans == 4);
    CHECK(net_play_joined(&l[1].play) && net_play_joined(&l[4].play) && l[4].roster.you == 2);
    /* The same address back with a new session after the lock: refused, never a slot. */
    join(3, NET_LINK_BBA);
    CHECK(net_play_status(&l[3].play, net_link_ms()) == NET_PLAY_REFUSED && net_play_guests(&l[0].play) == 2);
    leave(3);
    /* The host leaves: every guest hears it. */
    leave(0);
    CHECK(l[1].play.s.state != NET_S_JOINED && l[4].play.s.state != NET_S_JOINED);

    /* A guest silent past the drop timer goes, alone. */
    reset(); host(NET_LINK_BBA, 0); join(1, NET_LINK_BBA); join(2, NET_LINK_BBA);
    on[2] = 0; frames((NET_DROP_MS + 2000u) / 33u);
    CHECK(net_play_guests(&l[0].play) == 1 && l[0].roster.humans == 2 && net_play_joined(&l[1].play));

    /* A guest later than the load wait is dropped; the rest RUN. */
    reset(); host(NET_LINK_BBA, 1); join(1, NET_LINK_BBA); join(2, NET_LINK_BBA); frames(10);
    mock_cur = 0; CHECK(mp_lobby_start(&l[0])); frames(20);
    mock_cur = 0; CHECK(mp_lobby_take_load(&l[0]) && mp_lobby_loaded(&l[0]));
    mock_cur = 1; CHECK(mp_lobby_take_load(&l[1]) && mp_lobby_loaded(&l[1]));
    mock_cur = 2; CHECK(mp_lobby_take_load(&l[2]));
    frames((NET_PREGAME_LOAD_WAIT_MS + 2000u) / 33u);
    CHECK(l[0].host_phase == NET_PRE_RUN && net_play_guests(&l[0].play) == 1 && l[1].game[0].phase == NET_PRE_RUN);
    CHECK(l[2].play.s.state != NET_S_JOINED);

    /* F-DC-HOST-BBA-LIST: ALLOW MODEM off (the default): a modem guest is refused FULL, the broadband lobby is as it was. */
    reset(); host(NET_LINK_BBA, 7);
    join(1, NET_LINK_MODEM);
    CHECK(net_play_status(&l[1].play, net_link_ms()) == NET_PLAY_REFUSED && l[1].play.s.reason == NET_R_FULL && net_play_guests(&l[0].play) == 0 && !l[0].roster.flags && l[0].roster.bots == 7);
    join(2, NET_LINK_BBA); CHECK(l[0].roster.humans == 2 && l[0].roster.bots == 6 && !l[0].roster.flags);
    /* Dial-up: ALLOW MODEM on, the dial-up limits from the first console: 4 players, bots trimmed, listed as such. */
    reset(); host(NET_LINK_BBA, 7); l[0].play.allow_modem = 1; frames(10);
    CHECK(l[0].roster.flags == NET_LIMIT_DIALUP && l[0].roster.humans == 1 && l[0].roster.bots == 3 && l[0].roster.capacity == 4);
    join(1, NET_LINK_MODEM);
    CHECK(l[0].roster.flags == NET_LIMIT_DIALUP && l[0].roster.humans == 2 && l[0].roster.bots == 2 && l[0].roster.capacity == 4);
    CHECK(l[1].roster.flags == NET_LIMIT_DIALUP && l[1].roster.bots == 2);
    join(2, NET_LINK_BBA); CHECK(l[0].roster.humans == 3 && l[0].roster.bots == 1);
    join(3, NET_LINK_BBA); CHECK(l[0].roster.humans == 4 && l[0].roster.bots == 0);
    join(4, NET_LINK_BBA); CHECK(net_play_status(&l[4].play, net_link_ms()) == NET_PLAY_REFUSED && l[4].play.s.reason == NET_R_FULL);
    leave(4);
    /* The modem leaves: the room stays a dial-up room (nobody is cut when another modem comes), bots as the 4 allow. */
    leave(1); CHECK(l[0].roster.flags == NET_LIMIT_DIALUP && l[0].roster.humans == 3 && l[0].roster.bots == 1);

    /* Vehicles on, 3 broadband consoles here: a modem console cannot join, the match stays as it is. */
    reset(); host(NET_LINK_BBA, 0); l[0].play.vehicles = 1;   /* ALLOW MODEM off */
    join(1, NET_LINK_BBA); join(2, NET_LINK_BBA);
    join(3, NET_LINK_MODEM);
    CHECK(net_play_status(&l[3].play, net_link_ms()) == NET_PLAY_REFUSED && l[3].play.s.reason == NET_R_FULL && net_play_guests(&l[0].play) == 2 && !(l[0].roster.flags & NET_LIMIT_DIALUP));
    leave(3);
    /* Vehicles on with one modem: 2 players, no bots (the menu never asks for vehicles with ALLOW MODEM on; the rule holds if it did). */
    reset(); host(NET_LINK_BBA, 3); l[0].play.vehicles = 1; l[0].play.allow_modem = 1;
    join(1, NET_LINK_MODEM);
    CHECK(l[0].roster.flags == (NET_LIMIT_DIALUP | NET_LIMIT_VEHICLES) && l[0].roster.humans == 2 && l[0].roster.bots == 0 && l[0].roster.capacity == 2);
    join(2, NET_LINK_BBA); CHECK(net_play_status(&l[2].play, net_link_ms()) == NET_PLAY_REFUSED && net_play_guests(&l[0].play) == 1);

    /* A modem host: 1 vs 1, one guest, no bots even when the menu asked for them (the menu asks for none). */
    reset(); host(NET_LINK_MODEM, 7);
    CHECK(l[0].roster.flags == (NET_LIMIT_DIALUP | NET_LIMIT_ONE_V_ONE) && l[0].roster.capacity == 2 && l[0].roster.bots == 1);
    join(1, NET_LINK_BBA); CHECK(l[0].roster.humans == 2 && l[0].roster.bots == 0);
    join(2, NET_LINK_BBA); CHECK(net_play_status(&l[2].play, net_link_ms()) == NET_PLAY_REFUSED && l[2].play.s.reason == NET_R_FULL);
    /* the same room takes a modem guest too (a modem host is not gated by ALLOW MODEM) */
    reset(); host(NET_LINK_MODEM, 0); join(1, NET_LINK_MODEM); CHECK(net_play_guests(&l[0].play) == 1 && l[0].roster.bots == 0);

    /* Roster wire: bad messages leave the old list. */
    {
        net_roster_t r = {0}, t = {0}; uint8_t b[NET_ROSTER_BYTES];
        t.version = 3; t.humans = 3; t.bots = 5; t.capacity = 4; strcpy(t.p[2].name, "ZED");
        unsigned n = net_roster_put(b, &t, 2, 7, 9);
        CHECK(n == NET_ROSTER_HEAD_BYTES + 3u * NET_ROSTER_ENTRY_BYTES);
        CHECK(!net_roster_take(&r, 8, 9, b, n) && !net_roster_take(&r, 7, 8, b, n) && !net_roster_take(&r, 7, 9, b, n - 1) && !r.valid);
        b[9] = 3; CHECK(!net_roster_take(&r, 7, 9, b, n)); b[9] = 0; CHECK(!net_roster_take(&r, 7, 9, b, n)); b[9] = 2;
        b[11] = 6; CHECK(!net_roster_take(&r, 7, 9, b, n)); b[11] = 5;
        CHECK(net_roster_take(&r, 7, 9, b, n) && r.valid && r.you == 2 && r.bots == 5 && !strcmp(r.p[2].name, "ZED"));
    }
    {   /* F-LOBBY16 (v8): the toggle rides the entry's link byte; the link itself comes back masked, whatever else the byte carries */
        net_roster_t t = {0}, r = {0}; uint8_t b[NET_ROSTER_BYTES];
        t.version = 1; t.humans = 3; t.capacity = 4; t.p[0].link = NET_LINK_BBA; t.p[0].ready = 1; t.p[1].link = NET_LINK_MODEM; t.p[1].ready = 1; t.p[2].link = NET_LINK_MODEM;
        unsigned n = net_roster_put(b, &t, 1, 7, 9);
        CHECK(net_roster_take(&r, 7, 9, b, n) && r.p[0].ready && r.p[1].ready && !r.p[2].ready);
        CHECK(r.p[0].link == NET_LINK_BBA && r.p[1].link == NET_LINK_MODEM && r.p[2].link == NET_LINK_MODEM);   /* a ready modem guest still matches NET_LINK_MODEM */
        b[NET_ROSTER_HEAD_BYTES + 2u * NET_ROSTER_ENTRY_BYTES] |= 0x60;   /* bits 5-6 (b27's quality) never leak into the link */
        CHECK(net_roster_take(&r, 7, 9, b, n) && r.p[2].link == NET_LINK_MODEM && !r.p[2].ready);
    }
    {   /* colours: free for all, each human's own row on every console; a later joiner with the same row takes the next free one; a leave gives it back; saves untouched */
        reset();
        names[0].colour = 5; names[1].colour = 5; names[2].colour = 6; names[3].colour = 9;
        host(NET_LINK_BBA, 0); join(1, NET_LINK_BBA);
        CHECK(l[0].roster.p[0].colour == 5 && l[0].roster.p[1].colour == 6 && l[1].roster.p[1].colour == 6 && l[1].roster.p[0].colour == 5);
        CHECK(l[1].play.me.colour == 5);   /* its own choice: only the match's view moved */
        join(2, NET_LINK_BBA);             /* picked 6: its own, so the earlier clash moves on to 7 */
        CHECK(l[0].roster.p[2].colour == 6 && l[0].roster.p[1].colour == 7 && l[2].roster.p[1].colour == 7 && l[1].roster.p[2].colour == 6);
        leave(2);
        CHECK(l[0].roster.humans == 2 && l[0].roster.p[1].colour == 6 && l[1].roster.p[1].colour == 6);
        leave(1); join(1, NET_LINK_BBA); join(3, NET_LINK_BBA);   /* slot by place, order by join */
        CHECK(l[0].roster.p[0].colour == 5 && on_roster(&l[0].roster, names[3].name)->colour == 9 && on_roster(&l[0].roster, names[1].name)->colour == 6);
        net_roster_t t; memset(&t, 0, sizeof t); t.humans = 3;
        const uint8_t order[3] = { 0, 2, 1 };
        t.p[0].colour = 2; t.p[1].colour = 2; t.p[2].colour = 2;
        net_roster_resolve_colours(&t, order, 0);
        CHECK(t.p[0].colour == 2 && t.p[2].colour == 3 && t.p[1].colour == 4);   /* slot 2 joined before slot 1 */
        t.p[0].colour = 17; t.p[1].colour = 17; t.p[2].colour = 31;
        net_roster_resolve_colours(&t, order, 0);
        CHECK(t.p[0].colour == 17 && t.p[2].colour == 0 && t.p[1].colour == 1);   /* wraps; a bad row clamps */
        t.p[0].colour = 5; t.p[1].colour = 5 | NET_COLOUR_BLUE; t.p[2].colour = 5;
        net_roster_resolve_colours(&t, order, 1);
        CHECK(t.p[0].colour == NET_COLOUR_TEAM_GAME && t.p[1].colour == (NET_COLOUR_TEAM_GAME | NET_COLOUR_BLUE) && t.p[2].colour == NET_COLOUR_TEAM_GAME);   /* team game: teams only */
        names[0].colour = names[1].colour = names[2].colour = names[3].colour = 0;
    }
    {   /* SEX: bit 5 survives the roster, its wire trip, a colour clash and a team game; never reads as a colour */
        net_roster_t t; memset(&t, 0, sizeof t); t.humans = 2; t.version = 1; t.you = 1;
        const uint8_t order[2] = { 0, 1 };
        t.p[0].colour = 5; t.p[1].colour = 5 | NET_COLOUR_FEMALE;
        net_roster_resolve_colours(&t, order, 0);
        CHECK(t.p[0].colour == 5 && t.p[1].colour == (6 | NET_COLOUR_FEMALE) && net_colour_row(t.p[1].colour) == 6);
        uint8_t b[NET_ROSTER_BYTES]; net_roster_t back; memset(&back, 0, sizeof back);
        const unsigned w = net_roster_put(b, &t, 1, 1, 2);
        CHECK(net_roster_take(&back, 1, 2, b, w) && (back.p[1].colour & NET_COLOUR_FEMALE) && !(back.p[0].colour & NET_COLOUR_FEMALE));
        t.p[0].colour = NET_COLOUR_FEMALE | NET_COLOUR_BLUE | 3; t.p[1].colour = 3;
        net_roster_resolve_colours(&t, order, 1);
        CHECK(t.p[0].colour == (NET_COLOUR_TEAM_GAME | NET_COLOUR_BLUE | NET_COLOUR_FEMALE) && t.p[1].colour == NET_COLOUR_TEAM_GAME);
        /* the mask on each console: host (wire 0) female, guest male; bots (bits 2+) keep theirs */
        CHECK(net_roster_female_mask(0x20, 1u, 0, 2, 7) == 0x21);   /* on the host: me = female */
        CHECK(net_roster_female_mask(0x21, 1u, 1, 2, 7) == 0x22);   /* on the guest: slot 1 is the host, its own male bit cleared */
        CHECK(net_roster_female_mask(0x00, 2u, 0, 2, 7) == 0x02);   /* guest female, seen by the host */
        CHECK(net_roster_female_mask(0x00, 2u, 1, 2, 7) == 0x01);   /* her own console */
        CHECK(net_roster_female_mask(0x40, 4u, 2, 3, 7) == 0x41);   /* third console: me is wire 2; bot bit 6 kept */
    }
    {   /* names: the same name on the host's roster, on every console; own name kept */
        reset();
        strcpy(names[1].name, "HOST");
        host(NET_LINK_BBA, 0); join(1, NET_LINK_BBA);
        CHECK(!strcmp(l[0].roster.p[0].name, "HOST") && !strcmp(l[0].roster.p[1].name, "HOST-2") && !strcmp(l[1].roster.p[1].name, "HOST-2") && !strcmp(l[1].roster.p[0].name, "HOST"));
        CHECK(!strcmp(l[1].play.me.name, "HOST") && !strcmp(names[1].name, "HOST"));
        strcpy(names[1].name, "ANN");
        net_roster_t t; memset(&t, 0, sizeof t); t.humans = 4;
        const uint8_t order[4] = { 0, 1, 2, 3 };
        strcpy(t.p[0].name, "SPC"); strcpy(t.p[1].name, "SPC"); strcpy(t.p[2].name, "SPC-2"); strcpy(t.p[3].name, "SPC");
        net_roster_resolve_names(&t, order);
        CHECK(!strcmp(t.p[0].name, "SPC") && !strcmp(t.p[1].name, "SPC-3") && !strcmp(t.p[2].name, "SPC-2") && !strcmp(t.p[3].name, "SPC-4"));
        t.humans = 2; strcpy(t.p[0].name, "ABCDEFGHIJK"); strcpy(t.p[1].name, "ABCDEFGHIJK");
        net_roster_resolve_names(&t, order);
        CHECK(!strcmp(t.p[1].name, "ABCDEFGHI-2") && strlen(t.p[1].name) <= NET_NAME_MAX);   /* the longest wire name still fits */
        uint8_t b[NET_ROSTER_BYTES]; t.version = 1; t.you = 1;
        const unsigned w = net_roster_put(b, &t, 1, 1, 2); net_roster_t back; memset(&back, 0, sizeof back);
        CHECK(net_roster_take(&back, 1, 2, b, w) && !strcmp(back.p[1].name, "ABCDEFGHI-2"));
    }
    {   /* F-NET-REJOIN: who a HELLO claims */
        static net_play_t p; memset(&p, 0, sizeof p);
        p.running = 1;
        p.slot[1].state = NET_SLOT_HELD; p.slot[1].nonce = 77; p.slot[1].colour = 3; strcpy(p.slot[1].name, "ANN");
        p.slot[2].state = NET_SLOT_HELD; p.slot[2].nonce = 88; p.slot[2].colour = 3; strcpy(p.slot[2].name, "SPARTAN");
        uint8_t b[NET_HELLO_REJOIN_BYTES]; memset(b, 0, sizeof b);
        b[6] = 9; net_put_name(b + 7, "BOB"); net_put32(b + 23, 88);
        CHECK(net_play_hold_claim(&p, b, sizeof b) == 2);                 /* its own last session, whatever it is called now */
        net_put32(b + 23, 0);
        CHECK(net_play_hold_claim(&p, b, sizeof b) == -1);                /* a stranger */
        b[6] = 3; net_put_name(b + 7, "ANN");
        CHECK(net_play_hold_claim(&p, b, NET_HELLO_BYTES) == -1);         /* late join off: name and colour prove nothing (PR55 S3-15) */
        p.late = 1;
        CHECK(net_play_hold_claim(&p, b, NET_HELLO_BYTES) == 1);          /* a reset console: same name and colour */
        b[6] = 4; CHECK(net_play_hold_claim(&p, b, sizeof b) == -1);      /* same name, another colour */
        b[6] = 3; net_put_name(b + 7, "SPARTAN");
        CHECK(net_play_hold_claim(&p, b, sizeof b) == -1);                /* the default name proves nothing */
        p.slot[1].state = NET_SLOT_FREE; net_put_name(b + 7, "ANN");
        CHECK(net_play_hold_claim(&p, b, sizeof b) == -1);                /* the hold ran out */
        /* lost: held; said BYE: free; before RUN: free */
        memset(&p, 0, sizeof p); p.running = 1;
        p.slot[0].state = NET_SLOT_LIVE; p.slot[0].peer = 1; p.slot[1].state = NET_SLOT_LIVE; p.slot[1].peer = 0;
        net_play_slot_gone(&p, 1, 0, 500);
        CHECK(p.slot[0].state == NET_SLOT_HELD && p.slot[0].since == 500 && p.slot[1].state == NET_SLOT_LIVE && net_play_held(&p) == 1);
        net_play_slot_gone(&p, 0, 1, 500);
        CHECK(p.slot[1].state == NET_SLOT_FREE);
        p.running = 0; p.slot[1].state = NET_SLOT_LIVE; p.slot[1].peer = 2;
        net_play_slot_gone(&p, 2, 0, 500);
        CHECK(p.slot[1].state == NET_SLOT_FREE);
        /* a seat: nobody else's name or colour moves */
        net_roster_t t; memset(&t, 0, sizeof t); t.humans = 3; t.bots = 1;
        strcpy(t.p[0].name, "ANN"); t.p[0].colour = 2; strcpy(t.p[1].name, "BEA"); t.p[1].colour = 3; strcpy(t.p[2].name, "OLD"); t.p[2].colour = 5;
        net_roster_seat(&t, 2, 3u, "ANN", 3 | NET_COLOUR_FEMALE, NET_LINK_BBA, 0);   /* slot 2 was free: its old row 5 goes */
        CHECK(!strcmp(t.p[2].name, "ANN-2") && !strcmp(t.p[0].name, "ANN") && t.p[0].colour == 2 && t.p[1].colour == 3);
        CHECK((t.p[2].colour & NET_COLOUR_ROW_MASK) == 4 && (t.p[2].colour & NET_COLOUR_FEMALE));
        /* a late copy of an older list is refused, the newest stands */
        uint8_t w[NET_ROSTER_BYTES]; net_roster_t got; memset(&got, 0, sizeof got);
        t.version = 200; unsigned wn = net_roster_put(w, &t, 2, 1, 2); CHECK(net_roster_take(&got, 1, 2, w, wn) && got.version == 200);
        t.version = 199; wn = net_roster_put(w, &t, 2, 1, 2); CHECK(!net_roster_take(&got, 1, 2, w, wn) && got.version == 200);
        t.version = 3; wn = net_roster_put(w, &t, 2, 1, 2); CHECK(net_roster_take(&got, 1, 2, w, wn) && got.version == 3);   /* across the wrap */
    }
    printf("net_players: %d failures\n", failures);
    return failures != 0;
}
