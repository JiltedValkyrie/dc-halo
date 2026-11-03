/* MULTIPLAYER net play: the per-frame driver that joins src/net_proto.h (the session) to src/net.h (the link) (F-NET-TRANSPORT step 3). MP ELF only, header-only.
 *
 * What it owns: one net_play_t per console (the session, the receive / send buffers, the serial row counters). Who calls it: the HOST / JOIN pages and the
 * match loop, once a frame, on the game thread: net_play_host / net_play_join open the link, net_play_poll drives it, net_play_send sends INPUT / SNAP,
 * net_play_leave says BYE and closes. The session starts only once the link is NET_L_UP, so a dial never eats the 10 s join timer (Senior's note).
 * Threading: game thread only (the link's work thread is behind src/net.h). No allocation: the buffers live in net_play_t.
 * Serial rows (NETPLAY_TEST_PLAN.md sec 2, prefix NET A = host, NET B = guest): one row per event (joined, refused, lost, closed) always; the 1 Hz traffic
 * row only when the caller asks (verbose: a PARITYTEST image, SERIAL_VERBOSE). Never a row a frame (serial 1 KB = 94 ms).
 * Memory: one net_play_t, static, about 0.55 KB (rx 211 + tx 210 + the session ~90 B); no heap. SH-4 probe (every entry point): text 3,833 B.
 * txB/s counts what the link took: on the modem a packet dropped inside the PPP device still counts (net_link_tx_dropped has those). */
#ifndef DCE_NET_PLAY_H
#define DCE_NET_PLAY_H

#include <stdio.h>
#include <string.h>
#include "net.h"
#include "net_proto.h"

#define NET_PLAY_RX_PER_FRAME 16u     /* datagrams drained a frame at most: 2 players send 1-2 a tick, the rest waits for the next frame */
#define NET_PLAY_BYE_COPIES 3u        /* BYE is not acked: three copies (net_proto.h net_session_bye) */
#define NET_PLAY_ROW_MS 1000u         /* the traffic row: once a second */

/* What the HOST / JOIN page shows: the link's state until it is up, then the session's. */
enum {
    NET_PLAY_OFF = 0,        /* never opened, or closed */
    NET_PLAY_CONNECTING,     /* link coming up: DHCP, or dial + PPP */
    NET_PLAY_LINK_FAILED,    /* net_link_error() says why */
    NET_PLAY_WAITING,        /* host: up, no guest yet (also after the guest left) */
    NET_PLAY_JOINING,        /* guest: HELLO sent, no answer yet */
    NET_PLAY_JOINED,         /* both: in session */
    NET_PLAY_REFUSED,        /* guest: REJECT, reason in net_play_reason() */
    NET_PLAY_NO_ANSWER,      /* guest: no WELCOME in 10 s */
    NET_PLAY_LOST,           /* peer silent 15 s */
    NET_PLAY_ENDED,          /* the peer said BYE (guest), or this console left */
    NET_PLAY_CLOSING         /* the link is closing (hang-up) */
};

typedef void (*net_play_data_fn)(void *user, int kind, const uint8_t *data, unsigned len);

typedef struct {
    net_session_t s;
    uint8_t role, started, verbose, last_state;   /* started: net_session_init done (link up); last_state: NET_S_* the last event row was for */
    char tag;                                     /* 'A' host, 'B' guest: the row prefix NET A / NET B */
    uint32_t build, host_ip;
    uint16_t host_port;
    net_match_t match;                            /* host: what WELCOME sends */
    uint32_t t_row, row_tx_bytes, row_rx_bytes;   /* the traffic row's window */
    uint8_t rx[NET_MAX_PACKET + 1];               /* + 1: a datagram cut at the cap reads as too long and is dropped (src/net.h) */
    uint8_t tx[NET_MAX_PACKET];
} net_play_t;

static inline void net_play_reset(net_play_t *p, int role, uint32_t build, int verbose) {
    memset(p, 0, sizeof *p);
    p->role = (uint8_t)role; p->build = build; p->verbose = (uint8_t)(verbose != 0);
    p->tag = role == NET_ROLE_HOST ? 'A' : 'B';
}

/* HOST: open the link on the OpenCE server port, and listen with this match once it is up. -1 when a link is already open (or still closing). */
static inline int net_play_host(net_play_t *p, uint32_t build, const net_match_t *match, int verbose) {
    if (net_link_state() != NET_L_DOWN) return -1;   /* before the reset: a refused open leaves the running session alone */
    net_play_reset(p, NET_ROLE_HOST, build, verbose);
    p->match = *match;
    return net_link_open(NET_PORT_DEFAULT, 0);
}

/* JOIN: open the link on the OpenCE client port, then HELLO the host at ip:port (host byte order) once it is up. */
static inline int net_play_join(net_play_t *p, uint32_t build, uint32_t host_ip, uint16_t host_port, int verbose) {
    if (net_link_state() != NET_L_DOWN) return -1;
    net_play_reset(p, NET_ROLE_GUEST, build, verbose);
    p->host_ip = host_ip; p->host_port = host_port;
    return net_link_open(NET_PORT_CLIENT, 0);
}

static inline int net_play_out(net_play_t *p, uint32_t ip, uint16_t port, unsigned len) {
    if (!len) return 0;
    const int n = net_link_send(ip, port, p->tx, len);
    if (n > 0) p->row_tx_bytes += len;
    return n;
}

static inline void net_play_ip_text(uint32_t ip, char out[16]) {
    snprintf(out, 16, "%u.%u.%u.%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255u), (unsigned)(ip >> 8 & 255u), (unsigned)(ip & 255u));
}

/* One row per session event: the state changed since the last row. */
static inline void net_play_event_row(net_play_t *p) {
    const net_session_t *s = &p->s;
    if (s->state == p->last_state) return;
    p->last_state = s->state;
    char ip[16];
    net_play_ip_text(s->peer_ip, ip);
    switch (s->state) {
    case NET_S_JOINED: printf("NET %c join: in session with %s:%u%s, map %u type %u score %u\n", p->tag, ip, (unsigned)s->peer_port,
                              p->role != NET_ROLE_HOST ? "" : s->peer_link == NET_LINK_MODEM ? " (guest on modem)" : " (guest on BBA)",   /* only the host hears the link type */
                              (unsigned)s->match.map, (unsigned)s->match.gametype, (unsigned)s->match.score); break;
    case NET_S_WAITING: printf("NET %c host: listening on port %u\n", p->tag, (unsigned)net_link_port()); break;
    case NET_S_REFUSED: printf("NET %c join: refused, reason %u\n", p->tag, (unsigned)s->reason); break;
    case NET_S_TIMEOUT: printf("NET %c join: no answer from %s:%u in %u s\n", p->tag, ip, (unsigned)s->peer_port, NET_JOIN_MS / 1000u); break;
    case NET_S_LOST: printf("NET %c lost: %s silent %u s, rx %lu lost %lu\n", p->tag, ip, NET_DROP_MS / 1000u, (unsigned long)s->rx_pkts, (unsigned long)s->lost); break;
    case NET_S_CLOSED: printf("NET %c ended: reason %u, tx %lu rx %lu pkts\n", p->tag, (unsigned)s->reason, (unsigned long)s->tx_pkts, (unsigned long)s->rx_pkts); break;
    default: break;
    }
}

/* The traffic row, once a second while joined (verbose only): NETPLAY_TEST_PLAN.md sec 2 "NET <r> t= ... rtt txB/s rxB/s pkts lost late". */
static inline void net_play_traffic_row(net_play_t *p, uint32_t now) {
    if (now - p->t_row < NET_PLAY_ROW_MS) return;
    const net_session_t *s = &p->s;
    if (p->verbose && s->state == NET_S_JOINED)
        printf("NET %c t=%lu rtt=%u txB/s %lu rxB/s %lu pkts %lu lost %lu late %lu dup %lu\n", p->tag, (unsigned long)now, (unsigned)s->srtt,
               (unsigned long)p->row_tx_bytes, (unsigned long)p->row_rx_bytes, (unsigned long)s->rx_pkts, (unsigned long)s->lost, (unsigned long)s->late,
               (unsigned long)s->dup);
    p->t_row = now; p->row_tx_bytes = p->row_rx_bytes = 0;
}

/* Once a frame: drives the link and the session, hands INPUT / SNAP payloads to on_data (may be NULL), returns NET_PLAY_*. Never blocks. */
static inline int net_play_poll(net_play_t *p, net_play_data_fn on_data, void *user) {
    const int link = net_link_state();
    if (link == NET_L_STARTING) return NET_PLAY_CONNECTING;
    if (link == NET_L_CLOSING) return NET_PLAY_CLOSING;
    if (link == NET_L_FAILED) return NET_PLAY_LINK_FAILED;
    if (link != NET_L_UP) return p->started ? NET_PLAY_ENDED : NET_PLAY_OFF;
    const uint32_t now = net_link_ms();
    if (!p->started) {   /* the link just came up: the session starts now, so the join timer counts from here */
        net_session_init(&p->s, p->role, (uint8_t)net_link_type(), p->build, p->host_ip, p->host_port, now);
        if (p->role == NET_ROLE_HOST) net_session_set_match(&p->s, &p->match);
        p->started = 1; p->t_row = now; p->last_state = 0xFF;
    }
    for (unsigned i = 0; i < NET_PLAY_RX_PER_FRAME; i++) {
        uint32_t ip; uint16_t port;
        const int n = net_link_recv(p->rx, sizeof p->rx, &ip, &port);
        if (n <= 0) break;
        p->row_rx_bytes += (uint32_t)n;
        int kind; const uint8_t *data; unsigned dlen, rlen;
        const int r = net_session_recv(&p->s, p->rx, (unsigned)n, ip, port, now, &kind, &data, &dlen, p->tx, &rlen);
        if (rlen) net_play_out(p, ip, port, rlen);   /* WELCOME / REJECT / PONG to that sender */
        if (r == NET_RX_DATA && on_data) on_data(user, kind, data, dlen);
    }
    net_play_out(p, p->s.peer_ip, p->s.peer_port, net_session_tick(&p->s, now, p->tx));   /* HELLO / PING when due */
    net_play_event_row(p);
    net_play_traffic_row(p, now);
    switch (p->s.state) {
    case NET_S_WAITING: return NET_PLAY_WAITING;
    case NET_S_JOINING: return NET_PLAY_JOINING;
    case NET_S_JOINED: return NET_PLAY_JOINED;
    case NET_S_REFUSED: return NET_PLAY_REFUSED;
    case NET_S_TIMEOUT: return NET_PLAY_NO_ANSWER;
    case NET_S_LOST: return p->role == NET_ROLE_HOST ? NET_PLAY_WAITING : NET_PLAY_LOST;   /* a host listens again (net_proto.h) */
    case NET_S_CLOSED: return p->role == NET_ROLE_HOST && !p->s.self_closed ? NET_PLAY_WAITING : NET_PLAY_ENDED;
    default: return NET_PLAY_OFF;
    }
}

/* INPUT (guest) or SNAP (host) to the peer; 0 when not joined, too long, or the link refused it, else the bytes sent. */
static inline unsigned net_play_send(net_play_t *p, int kind, const void *payload, unsigned len) {
    if (!p->started || p->s.state != NET_S_JOINED) return 0;
    const unsigned n = net_session_wrap(&p->s, kind, payload, len, p->tx);
    return net_play_out(p, p->s.peer_ip, p->s.peer_port, n) > 0 ? n : 0;
}

/* Leave: BYE x3 with the reason (when in session or joining), then the link closes (on its own thread: poll until NET_PLAY_OFF / ENDED). */
static inline void net_play_leave(net_play_t *p, int reason) {
    if (p->started && net_link_state() == NET_L_UP) {
        const uint32_t ip = p->s.peer_ip;
        const uint16_t port = p->s.peer_port;
        const unsigned n = net_session_bye(&p->s, reason, p->tx);
        for (unsigned i = 0; n && ip && i < NET_PLAY_BYE_COPIES; i++) net_play_out(p, ip, port, n);
        net_play_event_row(p);
    }
    net_link_close();
}

static inline int net_play_reason(const net_play_t *p) { return p->s.reason; }
static inline const net_match_t *net_play_match(const net_play_t *p) { return &p->s.match; }

#endif
