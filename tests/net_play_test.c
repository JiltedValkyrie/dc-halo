/* tests/net_play_test.c (F-NET-TRANSPORT step 3): src/net_play.h over a mock src/net.h: two consoles in one process (mock_cur picks whose link a call is),
 * a link that comes up after a delay (a dial), a wire with latency. Join after a 12 s dial (the join timer starts at link up), traffic both ways, rtt,
 * BYE, the host listening again, a failed link. Run by tests/test_net.py. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* every serial row net_play.h prints goes through here: counted, so a row a frame fails the test */
static unsigned net_rows, net_lost_rows;   /* all rows; the "link lost" row */
static int net_row_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = vprintf(fmt, ap);
    va_end(ap);
    net_rows++;
    if (strstr(fmt, "link lost")) net_lost_rows++;
    return n;
}
#define printf net_row_printf
#include "net_play.h"
#undef printf

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

#include "net_mock.h"

/* ---- the test ---- */
typedef struct { unsigned n; int kind; uint32_t last; } got_t;
static void on_data(void *user, int kind, const uint8_t *data, unsigned len) {
    got_t *g = user;
    g->n++; g->kind = kind; g->last = len >= 4 ? net_get32(data) : 0;
}

static net_play_t host, guest;
static got_t got_host, got_guest;
static int st_host, st_guest, guest_saw_closing, guest_mute, host_mute;
static const net_player_t ME_A = { 7, "ALPHA" }, ME_B = { 2, "BRAVO" };

/* ms of 33 ms frames (a counter, not an end time: the clock may wrap); a muted console is frozen (not polled, sends nothing) */
static void frames(uint32_t ms, int data) {
    for (uint32_t t = 0; t < ms; t += 33, mock_now += 33) {
        uint8_t p[24] = { 0 };
        net_put32(p, mock_now);
        if (!host_mute) {
            mock_cur = 0; st_host = net_play_poll(&host, on_data, &got_host);
            if (data) net_play_send(&host, NET_K_SNAP, p, sizeof p);
        }
        if (guest_mute) continue;
        mock_cur = 1; st_guest = net_play_poll(&guest, on_data, &got_guest);
        if (st_guest == NET_PLAY_CLOSING) guest_saw_closing = 1;
        if (data) net_play_send(&guest, NET_K_INPUT, p, sizeof p);
    }
}

static void start_at(uint32_t now, uint32_t dial_ms, int fail) {
    memset(links, 0, sizeof links); nwire = 0; mock_now = now; mock_dial_ms = dial_ms; mock_fail = fail; guest_saw_closing = guest_mute = host_mute = 0;
    mock_latency = 20; mock_opens[0] = mock_opens[1] = 0; mock_port_fail = 0;
    memset(&got_host, 0, sizeof got_host); memset(&got_guest, 0, sizeof got_guest);
    const net_match_t m = { 1, 8, 0, 15, 77u, 0xABCDu };
    mock_cur = 0; CHECK(net_play_host(&host, 0x1234u, &m, &ME_A, 1) == 0);
    mock_cur = 1; CHECK(net_play_join(&guest, 0x1234u, &ME_B, IPS[0], NET_PORT_DEFAULT, 1) == 0);
}
static void start(uint32_t dial_ms, int fail) { start_at(1000, dial_ms, fail); }

/* the guest leaves and the link reaches DOWN, then it joins host 0 again */
static void guest_rejoin(uint32_t build) {
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT); frames(100, 0);
    mock_cur = 1; CHECK(net_play_join(&guest, build, &ME_B, IPS[0], NET_PORT_DEFAULT, 0) == 0);
}

int main(void) {
    /* a 12 s dial on both: CONNECTING all through, then the guest joins (the 10 s join timer started at link up, not at open) */
    start(12000, 0);
    frames(11000, 0);
    CHECK(st_host == NET_PLAY_CONNECTING && st_guest == NET_PLAY_CONNECTING);
    frames(2000, 0);
    CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);
    CHECK(links[0].port == NET_PORT_DEFAULT && links[1].port == NET_PORT_CLIENT);
    CHECK(net_play_match(&guest)->map == 8 && net_play_match(&guest)->score == 15 && net_play_match(&guest)->seed == 77u);
    mock_cur = 0; CHECK(net_link_state() == NET_L_UP);   /* HOST again while hosting: kept, no second open, the session goes on */
    CHECK(net_play_host(&host, 0x1234u, net_play_match(&guest), &ME_A, 0) == 0);
    CHECK(host.s.state == NET_S_JOINED && mock_opens[0] == 1);
    {   /* the plates, both consoles: host first, your own plate has no ping, the other has the srtt; callsigns and colours came over */
        net_play_slot_t sl[NET_MAX_PLAYERS];
        CHECK(net_play_slots(&host, sl) == 2);
        CHECK(sl[0].is_you && sl[0].is_host && !strcmp(sl[0].name, "ALPHA") && sl[0].colour == 7 && sl[0].ping_ms == NET_PING_NONE);
        CHECK(!sl[1].is_you && !sl[1].is_host && !strcmp(sl[1].name, "BRAVO") && sl[1].colour == 2 && sl[1].ping_ms == host.s.srtt && sl[1].link == NET_LINK_MODEM);
        CHECK(net_play_slots(&guest, sl) == 2);
        CHECK(sl[0].is_host && !sl[0].is_you && !strcmp(sl[0].name, "ALPHA") && sl[1].is_you && !strcmp(sl[1].name, "BRAVO"));
        CHECK(guest.s.players == 2);   /* a modem host: itself and one guest (net_limits.h) */
        const net_ind_t d = net_play_indicator(&guest);
        CHECK(d.state == NET_IND_ONLINE && d.quality == NET_Q_GOOD && d.ping_ms == guest.s.srtt);
    }

    /* traffic both ways, rtt about 2 x 20 ms latency + a frame */
    start(0, 0);
    net_rows = 0;
    frames(3000, 1);
    CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);
    CHECK(got_guest.n > 60 && got_guest.kind == NET_K_SNAP && got_host.n > 60 && got_host.kind == NET_K_INPUT);
    CHECK(guest.s.srtt >= 40 && guest.s.srtt <= 110);
    CHECK(guest.s.lost == 0 && host.s.lost == 0);
    CHECK(net_rows <= 12);   /* 2 join rows + a traffic row a second each (verbose), over 90 frames a console: never a row a frame */
    {
        uint8_t big[NET_MAX_PAYLOAD + 1] = { 0 };
        CHECK(net_play_send(&host, NET_K_SNAP, big, sizeof big) == 0);   /* over the payload ceiling: refused, nothing sent */
        CHECK(net_play_send(&host, NET_K_SNAP, big, NET_MAX_PAYLOAD) == NET_MAX_PACKET);
    }

    /* the guest leaves: BYE x3, its link closes, the host listens again; a new guest can join */
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT);
    frames(200, 0);
    CHECK(st_host == NET_PLAY_WAITING && st_guest == NET_PLAY_ENDED && guest_saw_closing);   /* it was in session: ENDED, after a CLOSING poll */
    CHECK(host.s.state == NET_S_WAITING && !host.peer[0].self_closed && host.peer[0].state == NET_S_IDLE && host.peer[0].reason == NET_R_QUIT);   /* the first BYE freed that guest only; the copies after it are dropped */
    mock_cur = 1; CHECK(net_play_join(&guest, 0x1234u, &ME_B, IPS[0], NET_PORT_DEFAULT, 0) == 0);
    frames(1000, 0);
    CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);

    /* a build that differs: REFUSED with the reason */
    start(0, 0);
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT); frames(100, 0);
    mock_cur = 1; CHECK(net_play_join(&guest, 0x9999u, &ME_B, IPS[0], NET_PORT_DEFAULT, 0) == 0);
    frames(1000, 0);
    CHECK(st_guest == NET_PLAY_REFUSED && net_play_reason(&guest) == NET_R_BUILD && st_host == NET_PLAY_WAITING);

    /* no host at that address: NO ANSWER after 10 s */
    start(0, 0);
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT); frames(100, 0);
    mock_cur = 1; CHECK(net_play_join(&guest, 0x1234u, &ME_B, 0x0A000001u, NET_PORT_DEFAULT, 0) == 0);
    frames(9000, 0);
    CHECK(st_guest == NET_PLAY_JOINING);
    frames(1500, 0);
    CHECK(st_guest == NET_PLAY_NO_ANSWER);

    /* the link fails (no carrier): LINK FAILED with the link's error */
    start(500, 1);
    frames(1000, 0);
    CHECK(st_host == NET_PLAY_LINK_FAILED && st_guest == NET_PLAY_LINK_FAILED);
    mock_cur = 1; CHECK(net_link_error() == NET_E_NO_CARRIER);

    /* leave during the dial: no BYE (no session yet), the close waits for the bring-up, CLOSING shows, then OFF; the host never saw it */
    start(5000, 0);
    frames(1000, 0);
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT);
    frames(1000, 0);
    CHECK(st_guest == NET_PLAY_CONNECTING);
    frames(4500, 0);
    CHECK(guest_saw_closing && st_guest == NET_PLAY_OFF && links[1].state == NET_L_DOWN && st_host == NET_PLAY_WAITING);

    /* the guest's line drops mid-session and it joins again inside the host's 15 s drop timer: its seq restarted below the host's window */
    start(0, 0);
    frames(1000, 1);
    CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);
    links[1].state = NET_L_FAILED; links[1].error = NET_E_LINK_LOST;
    frames(100, 0);
    CHECK(st_guest == NET_PLAY_LINK_FAILED && st_host == NET_PLAY_JOINED);
    guest_rejoin(0x1234u);
    frames(2000, 0);
    CHECK(st_guest == NET_PLAY_JOINED && st_host == NET_PLAY_JOINED);

    /* the guest console freezes: the host drops it after 15 s and listens again; the guest leaves and joins again */
    start(0, 0);
    frames(1000, 1);
    guest_mute = 1;
    frames(16000, 0);
    CHECK(st_host == NET_PLAY_WAITING && host.s.state == NET_S_WAITING && host.peer[0].state == NET_S_IDLE);
    guest_mute = 0;
    guest_rejoin(0x1234u);
    frames(1000, 0);
    CHECK(st_guest == NET_PLAY_JOINED && st_host == NET_PLAY_JOINED);

    /* the ms clock wraps mid-session (49.7 days of uptime): timers and rtt are unsigned deltas */
    start_at(0xFFFFF000u, 0, 0);
    frames(10000, 1);
    CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);
    CHECK(guest.s.srtt >= 40 && guest.s.srtt <= 110 && guest.s.lost == 0 && host.s.lost == 0);

    /* the dot while dialling and while the host waits */
    start(3000, 0);
    frames(500, 0);
    CHECK(net_play_indicator(&host).state == NET_IND_CONNECTING && net_play_indicator(&guest).state == NET_IND_CONNECTING);
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT);
    frames(3000, 0);
    {
        const net_ind_t d = net_play_indicator(&host);
        CHECK(st_host == NET_PLAY_WAITING && d.state == NET_IND_WAITING && d.quality == NET_Q_GOOD && d.ping_ms == NET_PING_NONE);
        net_play_slot_t sl[NET_MAX_PLAYERS];
        CHECK(net_play_slots(&host, sl) == 1 && sl[0].present && sl[0].is_you && !sl[1].present);   /* the empty plate: WAITING */
        CHECK(net_play_indicator(&guest).state == NET_IND_NONE && !net_play_link_busy(&guest) && net_play_link_busy(&host));
    }

    /* HOST <-> JOIN with the link up: B on the page ends the session (BYE), the link stays, the socket moves, no second dial; the roles swap */
    start(0, 0);
    frames(1000, 0);
    CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);
    mock_cur = 1; net_play_end(&guest, NET_R_QUIT);
    frames(200, 0);
    CHECK(st_guest == NET_PLAY_ENDED && links[1].state == NET_L_UP && st_host == NET_PLAY_WAITING);
    {
        const net_match_t m = { 1, 3, 1, 25, 9u, 0x77u };
        mock_cur = 1; CHECK(net_play_host(&guest, 0x1234u, &m, &ME_B, 0) == 0);         /* console B hosts now */
        frames(100, 0);
        CHECK(links[1].port == NET_PORT_DEFAULT && st_guest == NET_PLAY_WAITING);
        mock_cur = 0; CHECK(net_play_join(&host, 0x1234u, &ME_A, IPS[1], NET_PORT_DEFAULT, 0) == 0);   /* and A joins it */
        frames(1000, 0);
        CHECK(links[0].port == NET_PORT_CLIENT && st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);
        CHECK(mock_opens[0] == 1 && mock_opens[1] == 1 && net_play_match(&host)->map == 3 && !strcmp(host.s.peer.name, "BRAVO"));
    }

    /* link quality on a dial-up link (the mock is a modem): 20 ms GOOD, 150 ms each way OKAY, 300 ms BAD, back to GOOD. srtt moves 1/8 a PING (1 Hz), so
     * each step runs 20 s; the quality follows srtt the window it crosses (worse) or 2 s later (better) */
    start(0, 0);
    frames(3000, 1);
    CHECK(net_play_indicator(&guest).quality == NET_Q_GOOD);
    mock_latency = 150;
    frames(20000, 1);
    CHECK(net_play_indicator(&guest).quality == NET_Q_OKAY && guest.s.srtt > 250 && guest.s.srtt <= 450);
    mock_latency = 300;
    frames(20000, 1);
    CHECK(net_play_indicator(&guest).quality == NET_Q_BAD && net_play_indicator(&guest).ping_ms > 450);
    mock_latency = 20;
    frames(20000, 1);
    CHECK(net_play_indicator(&guest).quality == NET_Q_GOOD && st_guest == NET_PLAY_JOINED);

    /* the peer goes quiet: after 5 s "waiting for the other player" and BAD at once; back, it reads JOINED, not GOOD yet (the late PONGs measured the
     * stall into srtt), GOOD again once srtt is down and 2 s steady */
    start(0, 0);
    frames(2000, 1);
    host_mute = 1;
    frames(6000, 0);
    CHECK(st_guest == NET_PLAY_PEER_QUIET && net_play_indicator(&guest).quality == NET_Q_BAD && net_play_indicator(&guest).state == NET_IND_ONLINE);
    host_mute = 0;
    frames(1100, 1);
    CHECK(st_guest == NET_PLAY_JOINED && net_play_indicator(&guest).quality != NET_Q_GOOD);
    frames(20000, 1);
    CHECK(net_play_indicator(&guest).quality == NET_Q_GOOD);

    /* the line drops in a session: CONNECTION LOST once and its row once; host / join refuse the failed link until net_play_leave (Senior) */
    start(0, 0);
    frames(1000, 1);
    links[1].state = NET_L_FAILED; links[1].error = NET_E_LINK_LOST;
    net_lost_rows = 0;
    frames(500, 0);
    CHECK(st_guest == NET_PLAY_LINK_FAILED && net_play_indicator(&guest).state == NET_IND_LOST && net_lost_rows == 1);
    CHECK(net_play_take_lost(&guest) == 1 && net_play_take_lost(&guest) == 0);
    mock_cur = 1; CHECK(net_play_join(&guest, 0x1234u, &ME_B, IPS[0], NET_PORT_DEFAULT, 0) == -1);
    guest_rejoin(0x1234u);
    frames(1000, 0);
    CHECK(st_guest == NET_PLAY_JOINED && net_play_take_lost(&guest) == 0 && mock_opens[1] == 2);

    /* the guest loses the host (silent 15 s): CONNECTION LOST once; the host side never says it (it listens again) */
    start(0, 0);
    frames(1000, 1);
    host_mute = 1;
    frames(16000, 0);
    CHECK(st_guest == NET_PLAY_LOST && net_play_indicator(&guest).state == NET_IND_LOST && net_play_take_lost(&guest) == 1);
    host_mute = 0;
    frames(100, 0);
    CHECK(net_play_take_lost(&host) == 0);

    /* haiku 2026-11-03 (slice 5): B during the dial (end, not leave): the dial ends with no session; ENDED, the dot ONLINE, no plates; the link stays */
    start(3000, 0);
    frames(500, 0);
    mock_cur = 0; net_play_end(&host, NET_R_QUIT);
    frames(3000, 0);
    {
        net_play_slot_t sl[NET_MAX_PLAYERS];
        CHECK(!host.started && st_host == NET_PLAY_ENDED && links[0].state == NET_L_UP && net_play_indicator(&host).state == NET_IND_ONLINE);
        CHECK(net_play_slots(&host, sl) == 0 && net_play_link_busy(&host) && st_guest == NET_PLAY_JOINING);
    }

    /* haiku 2026-11-03: leave during the dial, then JOIN again before the link is up: the dial goes on (one open), the close is called off, it joins */
    start(5000, 0);
    frames(1000, 0);
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT);
    CHECK(net_link_trying() == NET_LINK_MODEM);
    mock_cur = 1; CHECK(net_play_join(&guest, 0x1234u, &ME_B, IPS[0], NET_PORT_DEFAULT, 0) == 0);
    frames(6000, 0);
    CHECK(st_guest == NET_PLAY_JOINED && st_host == NET_PLAY_JOINED && mock_opens[1] == 1 && !guest_saw_closing);
    mock_cur = 1; CHECK(net_link_trying() == NET_LINK_NONE);

    /* a waiting host asked to HOST again with a new map and a new player: the session is kept, the guest that joins next gets the new ones */
    start(0, 0);
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT);
    frames(500, 0);
    CHECK(st_host == NET_PLAY_WAITING);
    {
        const net_match_t m2 = { 1, 5, 2, 50, 31u, 0x55u };
        const net_player_t me2 = { 9, "CHARLIE" };
        mock_cur = 0; CHECK(net_play_host(&host, 0x1234u, &m2, &me2, 0) == 0);
        CHECK(mock_opens[0] == 1 && host.s.state == NET_S_WAITING);
        mock_cur = 1; CHECK(net_play_join(&guest, 0x1234u, &ME_B, IPS[0], NET_PORT_DEFAULT, 0) == 0);
        frames(1000, 0);
        CHECK(st_guest == NET_PLAY_JOINED && net_play_match(&guest)->map == 5 && net_play_match(&guest)->score == 50 && !strcmp(guest.s.peer.name, "CHARLIE"));
        const net_match_t m3 = { 1, 6, 1, 15, 1u, 0x66u };   /* joined: the guest keeps the match it was sent */
        mock_cur = 0; CHECK(net_play_host(&host, 0x1234u, &m3, &me2, 0) == 0);
        CHECK(host.s.state == NET_S_JOINED && net_play_match(&host)->map == 5);
    }

    /* the guest's line drops after a handful of packets (HELLO / WELCOME, no traffic) and it joins again: a new session nonce, so the host takes the new
     * HELLO though its seq is inside the window (the seq-only rule missed it) */
    start(0, 0);
    frames(150, 0);
    CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED && host.s.seq_in < 16u);
    links[1].state = NET_L_FAILED; links[1].error = NET_E_LINK_LOST;
    frames(66, 0);
    guest_rejoin(0x1234u);
    frames(1000, 0);
    CHECK(st_guest == NET_PLAY_JOINED && st_host == NET_PLAY_JOINED && host.s.peer_nonce == guest.s.nonce);

    /* the socket move to the other role's port fails (port in use): LINK FAILED and the dot says LOST that frame, then the link reads FAILED */
    start(0, 0);
    frames(1000, 0);
    mock_cur = 1; net_play_end(&guest, NET_R_QUIT);
    frames(100, 0);
    mock_port_fail = 1;
    {
        const net_match_t m = { 1, 3, 1, 25, 9u, 0x77u };
        mock_cur = 1; CHECK(net_play_host(&guest, 0x1234u, &m, &ME_B, 0) == 0);
        mock_cur = 1; st_guest = net_play_poll(&guest, on_data, &got_guest);
        CHECK(st_guest == NET_PLAY_LINK_FAILED && net_play_indicator(&guest).state == NET_IND_LOST);
        mock_cur = 1; st_guest = net_play_poll(&guest, on_data, &got_guest);
        CHECK(st_guest == NET_PLAY_LINK_FAILED && net_link_error() == NET_E_BIND);
    }

    /* the quality hold, direct: from BAD, windows alternating GOOD / OKAY still get out (to OKAY, the worst of the better ones), then steady GOOD */
    {
        static net_play_t q;
        memset(&q, 0, sizeof q);
        mock_cur = 0; links[0].state = NET_L_UP; links[0].type = NET_LINK_MODEM;
        q.s.state = NET_S_JOINED; q.quality = q.q_cand = NET_Q_BAD;
        uint32_t now = 100000u;
        q.t_row = now - NET_PLAY_ROW_MS;
        for (int i = 0; i < 6; i++, now += NET_PLAY_ROW_MS) { q.s.t_rx = now; q.s.srtt = (i & 1) ? 300 : 100; net_play_window(&q, now); }
        CHECK(q.quality == NET_Q_OKAY);
        for (int i = 0; i < 3; i++, now += NET_PLAY_ROW_MS) { q.s.t_rx = now; q.s.srtt = 100; net_play_window(&q, now); }
        CHECK(q.quality == NET_Q_GOOD);
        q.s.srtt = 500; q.s.t_rx = now; net_play_window(&q, now);   /* worse: at once (dial-up row: GOOD <= 250 ms, OKAY <= 450) */
        CHECK(q.quality == NET_Q_BAD);
    }

    {   /* PR55 S2-6: a directory datagram does not end the frame's receive, and an endless run of them cannot spin it */
        start(0, 0);
        frames(500, 0);
        CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);
        const unsigned before = got_host.n;
        uint8_t p[24] = { 0 };
        mock_cur = 1; net_play_send(&guest, NET_K_INPUT, p, sizeof p);
        mock_now += mock_latency + 1;
        mock_cur = 0; mock_rx_skip = 3; mock_rx_skip_seen = 0;
        net_play_poll(&host, on_data, &got_host);
        CHECK(mock_rx_skip_seen == 3 && got_host.n == before + 1);   /* the INPUT behind the junk, this frame */
        mock_rx_skip = -1; mock_rx_skip_seen = 0;
        net_play_poll(&host, on_data, &got_host);
        mock_rx_skip = 0;
        CHECK(mock_rx_skip_seen == NET_PLAY_JUNK_CALLS);   /* bounded: #69 stops the frame after NET_PLAY_JUNK_CALLS junk reads */
    }

    printf("net_play: %d failures\n", failures);
    return failures != 0;
}
