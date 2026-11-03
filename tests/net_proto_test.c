/* tests/net_proto_test.c (F-NET-TRANSPORT): src/net_proto.h over a loopback mock wire with latency, jitter, loss, duplicates and reorder (NETPLAY.md sec 5 tests:
 * 150 +- 50 ms, 2 % loss, bursts, dup, reorder; the modem target 200-400 ms). Run by tests/test_net.py (strict, and with the Dreamcast math flags); prints "net_proto: 0 failures".
 * Layout: the mock wire (send_dg / deliver / tick / run) drives two net_session_t ends (host port 5150, guest port 5151 (OpenCE server / client ports), made-up IPs) on a 33 ms frame clock; main() then goes
 * through, in order: wire basics, LAN join + data, refusals (old / new / build / full, stranger vs joined guest, junk), the 10 s join timer, a lossy modem run, the 15 s drop
 * timer, BYE, and the review cases (stranger REJECT keeps seq, host listens again after LOST / peer BYE not self BYE, a jump of 16, seq wrap, direction, short payloads). */
#include <stdio.h>
#include "net_proto.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

#define IP_HOST 0x0100007Fu
#define IP_GUEST 0x0200007Fu
#define BUILD 0x12345678u

/* the mock wire: datagrams in flight with an arrival time; lossy by a fixed LCG so every run is the same */
typedef struct { uint32_t at, from_ip, to_ip; uint16_t from_port, to_port; unsigned len; uint8_t b[NET_MAX_PACKET]; } dgram_t;
static dgram_t wire[512];
static int nwire;
static uint32_t rng = 1;
static unsigned lat_ms = 1, jit_ms = 0, loss_pct = 0, dup_pct = 0;
static unsigned rnd(unsigned n) { rng = rng * 1103515245u + 12345u; return n ? (rng >> 16) % n : 0; }

static void send_dg(uint32_t now, uint32_t fip, uint16_t fport, uint32_t tip, uint16_t tport, const uint8_t *b, unsigned len) {
    int copies = 1 + (rnd(100) < dup_pct);
    if (rnd(100) < loss_pct) return;
    while (copies-- && nwire < 512) {
        dgram_t *d = &wire[nwire++];
        d->at = now + lat_ms + rnd(jit_ms * 2 + 1) - jit_ms;   /* jitter both ways reorders packets */
        d->from_ip = fip; d->from_port = fport; d->to_ip = tip; d->to_port = tport; d->len = len; memcpy(d->b, b, len);
    }
}

typedef struct { net_session_t s; uint32_t ip; uint16_t port; unsigned data_rx, last_data; } end_t;

/* delivers every datagram due for e at now, answers replies at once */
static void deliver(end_t *e, uint32_t now) {
    for (int i = 0; i < nwire; i++) {
        dgram_t *d = &wire[i];
        if (d->to_ip != e->ip || d->to_port != e->port || d->at > now) continue;
        dgram_t g = *d;
        wire[i--] = wire[--nwire];
        int kind; const uint8_t *data; unsigned dlen, rlen;
        uint8_t reply[NET_MAX_PACKET];
        int r = net_session_recv(&e->s, g.b, g.len, g.from_ip, g.from_port, now, &kind, &data, &dlen, reply, &rlen);
        if (r == NET_RX_DATA) { e->data_rx++; e->last_data = net_get32(data); }
        if (rlen) send_dg(now, e->ip, e->port, g.from_ip, g.from_port, reply, rlen);
    }
}

static void tick(end_t *e, uint32_t now, end_t *peer) {
    uint8_t out[NET_MAX_PACKET];
    unsigned n = net_session_tick(&e->s, now, out);
    if (n) send_dg(now, e->ip, e->port, peer->ip, peer->port, out, n);
}

static void setup(end_t *h, end_t *g, uint32_t guest_build) {
    nwire = 0;
    h->ip = IP_HOST; h->port = NET_PORT_DEFAULT; h->data_rx = 0;
    g->ip = IP_GUEST; g->port = NET_PORT_CLIENT; g->data_rx = 0;
    net_session_init(&h->s, NET_ROLE_HOST, 1, BUILD, 0, 0, 0);
    net_match_t m = { 1, 13, 2, 15, 0xC0FFEEu, 0xDEADBEEFu };
    net_session_set_match(&h->s, &m);
    net_session_init(&g->s, NET_ROLE_GUEST, 2, guest_build, IP_HOST, NET_PORT_DEFAULT, 0);
}

/* runs both ends for ms at 30 Hz (33 ms frames); the host sends a 76 B SNAP a frame and the guest a 14 B INPUT once joined, first 4 bytes the frame number */
static void run(end_t *h, end_t *g, uint32_t from, uint32_t ms, int data) {
    for (uint32_t t = from; t < from + ms; t += 33) {
        deliver(h, t); deliver(g, t);
        tick(h, t, g); tick(g, t, h);
        if (data && h->s.state == NET_S_JOINED && g->s.state == NET_S_JOINED) {
            uint8_t p[76] = { 0 }, out[NET_MAX_PACKET];
            net_put32(p, t);
            unsigned n = net_session_wrap(&h->s, NET_K_SNAP, p, 76, out);
            send_dg(t, h->ip, h->port, g->ip, g->port, out, n);
            n = net_session_wrap(&g->s, NET_K_INPUT, p, 14, out);
            send_dg(t, g->ip, g->port, h->ip, h->port, out, n);
        }
    }
}

int main(void) {
    end_t h, g;
    uint8_t out[NET_MAX_PACKET];

    /* wire basics: little-endian, the seq wrap */
    net_put32(out, 0x11223344u);
    CHECK(out[0] == 0x44 && out[3] == 0x11 && net_get32(out) == 0x11223344u);
    CHECK(net_seq_newer(1, 65535) && !net_seq_newer(65535, 1) && !net_seq_newer(7, 7));
    CHECK(net_session_wrap(&h.s, NET_K_SNAP, out, NET_MAX_PAYLOAD + 1, out) == 0);

    /* LAN: join in one round trip, the match arrives, data flows both ways, rtt under two 33 ms frames (the mock delivers on frame ticks) */
    lat_ms = 1; jit_ms = 0; loss_pct = 0; dup_pct = 0;
    setup(&h, &g, BUILD);
    run(&h, &g, 0, 3000, 1);
    CHECK(h.s.state == NET_S_JOINED && g.s.state == NET_S_JOINED);
    CHECK(h.s.peer_ip == IP_GUEST && h.s.peer_port == NET_PORT_CLIENT && h.s.peer_link == 2);
    CHECK(g.s.match.map == 13 && g.s.match.gametype == 2 && g.s.match.score == 15 && g.s.match.seed == 0xC0FFEEu && g.s.match.map_crc == 0xDEADBEEFu);
    CHECK(g.data_rx > 80 && h.data_rx > 80);
    CHECK(g.s.srtt > 0 && g.s.srtt <= 66 && h.s.srtt > 0 && h.s.srtt <= 66);
    CHECK(g.s.lost == 0 && g.s.dup == 0 && h.s.lost == 0);

    /* refusals: build, proto old / new, full; a stranger never disturbs the joined guest */
    setup(&h, &g, BUILD + 1);
    run(&h, &g, 0, 2000, 0);
    CHECK(g.s.state == NET_S_REFUSED && g.s.reason == NET_R_BUILD && h.s.state == NET_S_WAITING);
    {
        setup(&h, &g, BUILD);
        uint8_t hb[NET_HELLO_BYTES] = { NET_PROTO + 1, 1 };
        net_put32(hb + 2, BUILD);
        net_session_t probe; net_session_init(&probe, NET_ROLE_GUEST, 1, BUILD, IP_HOST, NET_PORT_DEFAULT, 0);
        unsigned n = net_session_wrap(&probe, NET_K_HELLO, hb, NET_HELLO_BYTES, out);
        int kind; const uint8_t *d; unsigned dl, rl; uint8_t reply[NET_MAX_PACKET];
        net_session_recv(&h.s, out, n, 0x0300007Fu, 5000, 0, &kind, &d, &dl, reply, &rl);
        CHECK(rl > NET_HDR_BYTES && reply[2] == NET_K_REJECT && reply[NET_HDR_BYTES] == NET_R_NEW && h.s.state == NET_S_WAITING);
        {   /* Senior 2026-11-03: a proto 1 guest's 6 B HELLO (before the callsign / nonce) is told OLD, not dropped (it would see NO ANSWER) */
            uint8_t old[NET_HELLO_MIN] = { 1, 1 };
            net_put32(old + 2, BUILD);
            n = net_session_wrap(&probe, NET_K_HELLO, old, NET_HELLO_MIN, out);
            net_session_recv(&h.s, out, n, 0x0300007Fu, 5000, 0, &kind, &d, &dl, reply, &rl);
            CHECK(NET_PROTO > 1 && rl > NET_HDR_BYTES && reply[2] == NET_K_REJECT && reply[NET_HDR_BYTES] == NET_R_OLD && h.s.state == NET_S_WAITING);
            n = net_session_wrap(&probe, NET_K_HELLO, old, NET_HELLO_MIN - 1, out);   /* under the common start: dropped */
            CHECK(net_session_recv(&h.s, out, n, 0x0300007Fu, 5000, 0, &kind, &d, &dl, reply, &rl) == NET_RX_DROP && rl == 0);
            old[0] = NET_PROTO;   /* this version, short: dropped */
            n = net_session_wrap(&probe, NET_K_HELLO, old, NET_HELLO_MIN, out);
            CHECK(net_session_recv(&h.s, out, n, 0x0300007Fu, 5000, 0, &kind, &d, &dl, reply, &rl) == NET_RX_DROP && h.s.state == NET_S_WAITING);
        }
        hb[0] = 0;
        n = net_session_wrap(&probe, NET_K_HELLO, hb, NET_HELLO_BYTES, out);
        net_session_recv(&h.s, out, n, 0x0300007Fu, 5000, 0, &kind, &d, &dl, reply, &rl);
        CHECK(reply[NET_HDR_BYTES] == NET_R_OLD);
        run(&h, &g, 0, 1000, 1);
        CHECK(h.s.state == NET_S_JOINED);
        const uint16_t seq_in = h.s.seq_in, bits = h.s.in_bits;
        hb[0] = NET_PROTO;
        n = net_session_wrap(&probe, NET_K_HELLO, hb, NET_HELLO_BYTES, out);
        net_session_recv(&h.s, out, n, 0x0300007Fu, 5000, 1000, &kind, &d, &dl, reply, &rl);
        CHECK(reply[NET_HDR_BYTES] == NET_R_FULL && h.s.state == NET_S_JOINED && h.s.peer_ip == IP_GUEST && h.s.seq_in == seq_in && h.s.in_bits == bits);
        /* junk on the port */
        out[0] ^= 0xFF;
        CHECK(net_session_recv(&h.s, out, n, IP_GUEST, NET_PORT_CLIENT, 1000, &kind, &d, &dl, reply, &rl) == NET_RX_DROP);
        CHECK(net_session_recv(&h.s, out, 3, IP_GUEST, NET_PORT_CLIENT, 1000, &kind, &d, &dl, reply, &rl) == NET_RX_DROP);
    }

    /* no host: the guest gives up after 10 s, about 20 HELLOs */
    setup(&h, &g, BUILD);
    h.port = 1;   /* nobody listens */
    run(&h, &g, 0, 11000, 0);
    CHECK(g.s.state == NET_S_TIMEOUT && g.s.tx_pkts >= 19 && g.s.tx_pkts <= 21);

    /* modem: 300 +- 100 ms, 5 % loss, 3 % dup: the join survives lost HELLO / WELCOME, data flows, loss / dup / late counted, srtt near 600 ms */
    lat_ms = 300; jit_ms = 100; loss_pct = 5; dup_pct = 3; rng = 7;
    setup(&h, &g, BUILD);
    run(&h, &g, 0, 20000, 1);
    CHECK(h.s.state == NET_S_JOINED && g.s.state == NET_S_JOINED);
    CHECK(g.data_rx > 450 && h.data_rx > 450);
    CHECK(g.s.lost > 0 && g.s.dup > 0 && g.s.late > 0);
    CHECK(g.s.srtt >= 400 && g.s.srtt <= 800);
    printf("modem 20 s: guest rx %u lost %u dup %u late %u srtt %u ms; host rx %u lost %u srtt %u ms\n",
           g.data_rx, g.s.lost, g.s.dup, g.s.late, g.s.srtt, h.data_rx, h.s.lost, h.s.srtt);

    /* the host goes silent: the guest drops it after 15 s (LOST), not before */
    lat_ms = 1; jit_ms = 0; loss_pct = 0; dup_pct = 0;
    setup(&h, &g, BUILD);
    run(&h, &g, 0, 1000, 0);
    for (uint32_t t = 1000; t < 1000 + 14000; t += 33) tick(&g, t, &h);
    CHECK(g.s.state == NET_S_JOINED);
    for (uint32_t t = 15000; t < 17100; t += 33) tick(&g, t, &h);
    CHECK(g.s.state == NET_S_LOST);

    /* BYE: the guest leaves with a reason (its map check failed), the host closes */
    setup(&h, &g, BUILD);
    run(&h, &g, 0, 1000, 0);
    unsigned n = net_session_bye(&g.s, NET_R_MAP, out);
    send_dg(1000, g.ip, g.port, h.ip, h.port, out, n);
    deliver(&h, 1100);
    CHECK(n && g.s.state == NET_S_CLOSED && h.s.state == NET_S_CLOSED && h.s.reason == NET_R_MAP);
    CHECK(net_session_bye(&g.s, NET_R_QUIT, out) == 0);

    /* review 2026-11-03 cases */
    {
        int kind; const uint8_t *d; unsigned dl, rl; uint8_t reply[NET_MAX_PACKET], hb[NET_HELLO_BYTES] = { NET_PROTO, 1 };
        net_put32(hb + 2, BUILD);
        net_session_t probe; net_session_init(&probe, NET_ROLE_GUEST, 1, BUILD, IP_HOST, NET_PORT_DEFAULT, 0);

        /* a stranger's REJECT costs the joined guest no seq: no false loss on its side */
        setup(&h, &g, BUILD);
        run(&h, &g, 0, 1000, 1);
        const uint16_t seq_out = h.s.seq_out;
        n = net_session_wrap(&probe, NET_K_HELLO, hb, NET_HELLO_BYTES, out);
        net_session_recv(&h.s, out, n, 0x0300007Fu, 5000, 1000, &kind, &d, &dl, reply, &rl);
        CHECK(rl && reply[2] == NET_K_REJECT && h.s.seq_out == seq_out);
        run(&h, &g, 1000, 500, 1);
        CHECK(g.s.lost == 0);

        /* the host listens again after LOST and after the guest's BYE, not after its own BYE */
        lat_ms = 1; jit_ms = 0; loss_pct = 0; dup_pct = 0;
        setup(&h, &g, BUILD);
        run(&h, &g, 0, 1000, 0);
        for (uint32_t t = 1000; t < 17100; t += 33) tick(&h, t, &g);
        CHECK(h.s.state == NET_S_LOST);
        net_session_init(&g.s, NET_ROLE_GUEST, 2, BUILD, IP_HOST, NET_PORT_DEFAULT, 17100);
        run(&h, &g, 17100, 1000, 1);
        CHECK(h.s.state == NET_S_JOINED && g.s.state == NET_S_JOINED && g.data_rx > 10);
        n = net_session_bye(&g.s, NET_R_QUIT, out);
        send_dg(18100, g.ip, g.port, h.ip, h.port, out, n);
        deliver(&h, 18200);
        CHECK(h.s.state == NET_S_CLOSED);
        net_session_init(&g.s, NET_ROLE_GUEST, 2, BUILD, IP_HOST, NET_PORT_DEFAULT, 18200);
        run(&h, &g, 18200, 1000, 0);
        CHECK(h.s.state == NET_S_JOINED && g.s.state == NET_S_JOINED);
        net_session_bye(&h.s, NET_R_QUIT, out);
        net_session_init(&g.s, NET_ROLE_GUEST, 2, BUILD, IP_HOST, NET_PORT_DEFAULT, 19200);
        run(&h, &g, 19200, 1000, 0);
        CHECK(h.s.state == NET_S_CLOSED && g.s.state == NET_S_REFUSED && g.s.reason == NET_R_FULL);

        /* a jump of exactly 16: the old seq_in is bit 15, so its repeat is a dup, not data twice */
        setup(&h, &g, BUILD);
        run(&h, &g, 0, 1000, 0);
        uint8_t p[4] = { 0 };
        const uint16_t base = h.s.seq_out;
        unsigned n0 = net_session_wrap(&h.s, NET_K_SNAP, p, 4, out);
        uint8_t first[NET_MAX_PACKET]; memcpy(first, out, n0);
        CHECK(net_session_recv(&g.s, first, n0, IP_HOST, NET_PORT_DEFAULT, 1000, &kind, &d, &dl, reply, &rl) == NET_RX_DATA);
        h.s.seq_out = (uint16_t)(base + 16);
        n = net_session_wrap(&h.s, NET_K_SNAP, p, 4, out);
        CHECK(net_session_recv(&g.s, out, n, IP_HOST, NET_PORT_DEFAULT, 1000, &kind, &d, &dl, reply, &rl) == NET_RX_DATA);
        CHECK(g.s.in_bits == 0x8000u && g.s.lost == 15);
        const uint32_t dups = g.s.dup;
        CHECK(net_session_recv(&g.s, first, n0, IP_HOST, NET_PORT_DEFAULT, 1000, &kind, &d, &dl, reply, &rl) == NET_RX_DROP && g.s.dup == dups + 1);

        /* the seq wraps 65535 -> 0 inside a session: data keeps flowing, no loss */
        setup(&h, &g, BUILD);
        h.s.seq_out = 65500; g.s.seq_out = 65500;
        run(&h, &g, 0, 1500, 1);
        CHECK(h.s.seq_out < 100 && g.s.lost == 0 && g.s.dup == 0 && g.data_rx > 20);

        /* direction and joining: the guest drops INPUT, the host drops SNAP; data ahead of WELCOME is dropped and does not move the window */
        setup(&h, &g, BUILD);
        run(&h, &g, 0, 1000, 0);
        n = net_session_wrap(&h.s, NET_K_INPUT, p, 4, out);
        CHECK(net_session_recv(&g.s, out, n, IP_HOST, NET_PORT_DEFAULT, 1000, &kind, &d, &dl, reply, &rl) == NET_RX_DROP);
        n = net_session_wrap(&g.s, NET_K_SNAP, p, 4, out);
        CHECK(net_session_recv(&h.s, out, n, IP_GUEST, NET_PORT_CLIENT, 1000, &kind, &d, &dl, reply, &rl) == NET_RX_DROP);
        net_session_init(&g.s, NET_ROLE_GUEST, 2, BUILD, IP_HOST, NET_PORT_DEFAULT, 0);
        h.s.seq_out = 100;
        n = net_session_wrap(&h.s, NET_K_SNAP, p, 4, out);
        CHECK(net_session_recv(&g.s, out, n, IP_HOST, NET_PORT_DEFAULT, 0, &kind, &d, &dl, reply, &rl) == NET_RX_DROP && !g.s.in_any);
        h.s.seq_out = 50;
        n = net_session_welcome(&h.s, out);
        CHECK(net_session_recv(&g.s, out, n, IP_HOST, NET_PORT_DEFAULT, 0, &kind, &d, &dl, reply, &rl) == NET_RX_CONTROL && g.s.state == NET_S_JOINED);

        /* truncated payloads per kind are dropped; an empty BYE is QUIT */
        n = net_session_wrap(&h.s, NET_K_PING, p, 3, out);
        CHECK(net_session_recv(&g.s, out, n, IP_HOST, NET_PORT_DEFAULT, 0, &kind, &d, &dl, reply, &rl) == NET_RX_DROP && rl == 0);
        n = net_session_wrap(&h.s, NET_K_PONG, p, 2, out);
        CHECK(net_session_recv(&g.s, out, n, IP_HOST, NET_PORT_DEFAULT, 0, &kind, &d, &dl, reply, &rl) == NET_RX_DROP);
        /* a PONG echoing a time ahead of now gives no rtt sample */
        net_put32(p, 5000);
        n = net_session_wrap(&h.s, NET_K_PONG, p, 4, out);
        g.s.srtt = 0;
        CHECK(net_session_recv(&g.s, out, n, IP_HOST, NET_PORT_DEFAULT, 100, &kind, &d, &dl, reply, &rl) == NET_RX_DROP && g.s.srtt == 0);
        n = net_session_wrap(&h.s, NET_K_BYE, p, 0, out);
        CHECK(net_session_recv(&g.s, out, n, IP_HOST, NET_PORT_DEFAULT, 0, &kind, &d, &dl, reply, &rl) == NET_RX_CONTROL && g.s.reason == NET_R_QUIT);
        net_session_init(&g.s, NET_ROLE_GUEST, 2, BUILD, IP_HOST, NET_PORT_DEFAULT, 0);
        n = net_session_wrap(&h.s, NET_K_WELCOME, p, 4, out);
        CHECK(net_session_recv(&g.s, out, n, IP_HOST, NET_PORT_DEFAULT, 0, &kind, &d, &dl, reply, &rl) == NET_RX_DROP && g.s.state == NET_S_JOINING);
    }

    /* Rejoin (Parity 2026-11-03, haiku 11-03): the joined guest restarted (line drop + rejoin inside the drop timer): its HELLO carries a new session
     * nonce, so it resets once at any seq distance (3 behind: inside the window; 17 behind: below it): WELCOME again, the window starts at that HELLO,
     * the callsign / colour come over again. The same nonce never resets: a plain repeat, and 17 behind is a late packet. */
    {
        int kind; const uint8_t *d; unsigned dl, rl; uint8_t reply[NET_MAX_PACKET], hb[NET_HELLO_BYTES] = { NET_PROTO, 1 };
        static const uint8_t behind[2] = { 3, 17 };
        for (int i = 0; i < 2; i++) {
            lat_ms = 1; jit_ms = 0; loss_pct = 0; dup_pct = 0;
            setup(&h, &g, BUILD);
            run(&h, &g, 0, 2000, 1);
            CHECK(h.s.state == NET_S_JOINED && h.s.peer_nonce == g.s.nonce && g.s.nonce != 0);
            const uint16_t back = (uint16_t)(h.s.seq_in - behind[i]);
            net_put32(hb + 2, BUILD); hb[6] = 4; memcpy(hb + 7, "REJOIN", 6);
            net_session_t r; net_session_init(&r, NET_ROLE_GUEST, 1, BUILD, IP_HOST, NET_PORT_DEFAULT, 2000);
            CHECK(r.nonce != g.s.nonce);
            net_put32(hb + 19, r.nonce);
            r.seq_out = (uint16_t)(back - 1u);
            n = net_session_wrap(&r, NET_K_HELLO, hb, NET_HELLO_BYTES, out);
            net_session_recv(&h.s, out, n, g.ip, g.port, 2000, &kind, &d, &dl, reply, &rl);
            CHECK(rl && reply[2] == NET_K_WELCOME && h.s.state == NET_S_JOINED && h.s.seq_in == back && h.s.in_bits == 0 && h.s.peer_nonce == r.nonce);
            CHECK(!strcmp(h.s.peer.name, "REJOIN") && h.s.peer.colour == 4);
            n = net_session_wrap(&r, NET_K_HELLO, hb, NET_HELLO_BYTES, out);   /* back + 1, same nonce: the plain repeat */
            net_session_recv(&h.s, out, n, g.ip, g.port, 2033, &kind, &d, &dl, reply, &rl);
            CHECK(rl && reply[2] == NET_K_WELCOME && h.s.seq_in == (uint16_t)(back + 1u) && (h.s.in_bits & 1u));
            r.seq_out = (uint16_t)(h.s.seq_in - 18u);                           /* 17 behind, same nonce: late, dropped, no reset */
            n = net_session_wrap(&r, NET_K_HELLO, hb, NET_HELLO_BYTES, out);
            CHECK(net_session_recv(&h.s, out, n, g.ip, g.port, 2066, &kind, &d, &dl, reply, &rl) == NET_RX_DROP);
            CHECK(h.s.seq_in == (uint16_t)(back + 1u) && h.s.state == NET_S_JOINED);
        }
    }

    /* callsign + colour both ways (HELLO -> host, WELCOME -> guest), a byte without a glyph read as '?', the host's player count */
    {
        setup(&h, &g, BUILD);
        const net_player_t hm = { 7, "ALPHA" }, gm = { 2, "BR\001VO-LONGNA" };   /* 12 characters: cut to OpenCE's 11 (players.c:1249-1250) */
        net_session_set_me(&h.s, &hm); net_session_set_me(&g.s, &gm);
        run(&h, &g, 0, 1000, 0);
        CHECK(h.s.state == NET_S_JOINED && g.s.state == NET_S_JOINED);
        CHECK(!strcmp(h.s.peer.name, "BR?VO-LONGN") && h.s.peer.colour == 2 && h.s.peer_link == 2);
        CHECK(!strcmp(g.s.peer.name, "ALPHA") && g.s.peer.colour == 7 && g.s.peer_link == 1 && g.s.players == NET_MAX_PLAYERS);
    }
    /* the wire field: 11 characters at most, the 12th byte always 0; a sender's 12th byte is never read; an empty name stays empty */
    {
        uint8_t f[NET_NAME_LEN];
        char back[NET_NAME_LEN + 1];
        net_put_name(f, "ABCDEFGHIJKL");
        CHECK(f[NET_NAME_MAX - 1] == 'K' && f[NET_NAME_MAX] == 0);
        memset(f, 'Z', sizeof f);   /* a sender that filled all 12 */
        net_get_name(back, f);
        CHECK(strlen(back) == NET_NAME_MAX);
        net_put_name(f, "");
        net_get_name(back, f);
        CHECK(back[0] == 0 && f[0] == 0 && f[NET_NAME_MAX] == 0);
    }

    printf("net_proto: %d failures\n", failures);
    return failures != 0;
}
