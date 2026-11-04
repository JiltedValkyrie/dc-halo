/* MULTIPLAYER net play: the per-frame driver that joins src/net_proto.h (the session) to src/net.h (the link) (F-NET-TRANSPORT step 3). MP ELF only, header-only.
 *
 * What it owns: one net_play_t per console (the session, the receive / send buffers, the link quality, the serial row counters). Who calls it: the HOST / JOIN
 * pages and the match loop, once a frame, on the game thread: net_play_host / net_play_join open the link (or keep it and move the port), net_play_poll drives
 * it, net_play_send sends INPUT / SNAP, net_play_end says BYE and keeps the link (B on HOST / JOIN), net_play_leave says BYE and closes (leaving MULTIPLAYER,
 * an offline match). The session starts only once the link is NET_L_UP, so a dial never eats the 10 s join timer (Senior's note).
 * The menu reads: net_play_indicator (the dot: state, quality, ping), net_play_slots (the player plates), net_play_take_lost (CONNECTION LOST, once).
 * Menu rule (Senior): after NET_PLAY_LINK_FAILED the menu calls net_play_leave() before HOST / JOIN again (host / join refuse a failed link: one open per
 * player action, never a redial loop).
 * Threading: game thread only (the link's work thread is behind src/net.h). No allocation: the buffers live in net_play_t.
 * Serial rows (NETPLAY_TEST_PLAN.md sec 2, prefix NET A = host, NET B = guest): one row per event (joined, refused, lost, closed, the link lost after the
 * session started) always; the 1 Hz traffic row only when the caller asks (verbose: a PARITYTEST image, SERIAL_VERBOSE). Never a row a frame (serial 1 KB
 * = 94 ms).
 * Memory: one net_play_t, static, 636 B (rx 211 + tx 210 + the session with both callsigns + quality); no heap. SH-4 probe (every entry point): text 6,096 B.
 * txB/s counts what the link took: on the modem a packet dropped inside the PPP device still counts (net_link_tx_dropped has those). */
#ifndef DCE_NET_PLAY_H
#define DCE_NET_PLAY_H

#include <stdio.h>
#include <string.h>
#include "net.h"
#include "net_proto.h"

#define NET_PLAY_RX_PER_FRAME 16u     /* datagrams drained a frame at most: 2 players send 1-2 a tick, the rest waits for the next frame */
#define NET_PLAY_BYE_COPIES 3u        /* BYE is not acked: three copies (net_proto.h net_session_bye) */
#define NET_PLAY_ROW_MS 1000u         /* the 1 Hz window: the traffic row and the link quality */
#define NET_PLAY_QUIET_MS 5000u       /* the peer silent this long while joined: "waiting for the other player" (it is dropped at NET_DROP_MS, 15 s) */
#define NET_PLAY_BETTER_MS 2000u      /* quality: worse shows at once, better only once it held this long (no flicker) */
#define NET_PING_NONE 0xFFFFu         /* net_play_slot_t / net_ind_t ping when there is none (your own plate, no peer yet) */

/* What the HOST / JOIN page shows: the link's state until it is up, then the session's. */
enum {
    NET_PLAY_OFF = 0,        /* never opened, or closed */
    NET_PLAY_CONNECTING,     /* link coming up: DHCP, or dial + PPP */
    NET_PLAY_LINK_FAILED,    /* net_link_error() says why; net_play_leave() before HOST / JOIN again */
    NET_PLAY_WAITING,        /* host: up, no guest yet (also after the guest left) */
    NET_PLAY_JOINING,        /* guest: HELLO sent, no answer yet (up to 10 s) */
    NET_PLAY_JOINED,         /* both: in session */
    NET_PLAY_PEER_QUIET,     /* both: in session, the peer silent NET_PLAY_QUIET_MS (dropped at 15 s) */
    NET_PLAY_REFUSED,        /* guest: REJECT, reason in net_play_reason() */
    NET_PLAY_NO_ANSWER,      /* guest: no WELCOME in 10 s */
    NET_PLAY_LOST,           /* guest: the host silent 15 s */
    NET_PLAY_ENDED,          /* the peer said BYE (guest), or this console left (net_play_end) */
    NET_PLAY_CLOSING         /* the link is closing (hang-up up to 7 s) */
};

/* The dot (net_play_indicator): the menu's words for these are its own (CONNECTING / ONLINE / LINK LOST / LEAVING). */
enum { NET_IND_NONE = 0, NET_IND_CONNECTING, NET_IND_WAITING, NET_IND_JOINING, NET_IND_ONLINE, NET_IND_LOST, NET_IND_LEAVING };
/* Link quality, worse is higher: the colour means "good for this link", the ping in ms is shown next to it (Lead ruling 2026-11-03). */
enum { NET_Q_NONE = 0, NET_Q_GOOD, NET_Q_OKAY, NET_Q_BAD };

/* Per-link limits (NET_PROTOCOL.md "Link quality"): srtt ms for GOOD / OKAY; one end on dial-up = the dial-up row for both ends. */
static const uint16_t NET_Q_RTT_MS[2][2] = { { 80u, 200u }, { 250u, 450u } };   /* [dial-up][okay] */
#define NET_Q_GOOD_AGE_MS 1500u       /* last packet younger than this for GOOD; NET_PLAY_QUIET_MS for OKAY */

#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
#define NET_PLAY_KIND_COUNTS 1   /* test images: the 1 Hz row splits traffic by kind */
#endif
typedef struct { uint8_t state, quality; uint16_t ping_ms; } net_ind_t;   /* NET_IND_*, NET_Q_*, srtt or NET_PING_NONE */

/* One player plate. v1: slot 0 the host, slot 1 the guest. */
typedef struct {
    uint8_t present, is_host, is_you, link, colour, quality;   /* link NET_LINK_*; quality NET_Q_* of the path to that player (none on your own) */
    uint16_t ping_ms;                                        /* srtt, NET_PING_NONE on your own plate */
    char name[NET_NAME_LEN + 1];
} net_play_slot_t;

typedef void (*net_play_data_fn)(void *user, int kind, const uint8_t *data, unsigned len);

typedef struct {
    net_session_t s;
    uint8_t role, opened, started, verbose, last_state, proto;   /* opened: host / join asked; started: net_session_init done (link up); last_state: NET_S_* of the last row */
    uint8_t link, status, lost_event, lost_row;           /* last net_link_state / NET_PLAY_* seen by poll; CONNECTION LOST once (take_lost); its row printed */
    char tag;                                             /* 'A' host, 'B' guest: the row prefix NET A / NET B */
    uint16_t port, host_port;                             /* port: the local port this role binds (5150 host, 5151 guest) */
    uint32_t build, host_ip;
    net_player_t me;
    net_match_t match;                                    /* host: what WELCOME sends */
    uint32_t t_row, row_tx_bytes, row_rx_bytes;           /* the 1 Hz window */
    uint32_t win_rx, win_lost, win_drop;                  /* session / link counters at the window start (quality) */
    uint8_t quality, q_cand;                              /* shown NET_Q_*, and the better one waiting NET_PLAY_BETTER_MS */
    uint32_t q_since;
    uint8_t rx[NET_MAX_PACKET + 1];                       /* + 1: a datagram cut at the cap reads as too long and is dropped (src/net.h) */
    uint8_t tx[NET_MAX_PACKET];
#ifdef NET_PLAY_KIND_COUNTS
    uint16_t kind_pkts[2][NET_K_COUNT], kind_bytes[2][NET_K_COUNT]; /* [0 tx, 1 rx], one window */
    uint16_t rx_dropped;                                            /* datagrams the session refused, one window */
#endif
} net_play_t;

#ifdef NET_PLAY_KIND_COUNTS
static inline void net_play_count(net_play_t *p, unsigned dir, const uint8_t *pkt, unsigned len) {
    const unsigned k = len >= NET_HDR_BYTES && pkt[NET_O_KIND] < NET_K_COUNT ? pkt[NET_O_KIND] : 0u; /* 0: not ours */
    p->kind_pkts[dir][k]++; p->kind_bytes[dir][k] = (uint16_t)(p->kind_bytes[dir][k] + len);
}
static inline void net_play_kinds_row(net_play_t *p, const char *label, unsigned dir) {
    printf(" %s", label);
    for (unsigned k = 0; k < NET_K_COUNT; k++) if (p->kind_pkts[dir][k])
        printf(" %u:%u/%u", k, (unsigned)p->kind_pkts[dir][k], (unsigned)p->kind_bytes[dir][k]);
}
#endif

static inline int net_play_out(net_play_t *p, uint32_t ip, uint16_t port, unsigned len) {
    if (!len) return 0;
    const int n = net_link_send(ip, port, p->tx, len);
    if (n > 0) {
        p->row_tx_bytes += len;
#ifdef NET_PLAY_KIND_COUNTS
        net_play_count(p, 0, p->tx, len);
#endif
    }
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
    case NET_S_JOINED: printf("NET %c join: in session with %s:%u \"%s\"%s, map %u type %u score %u\n", p->tag, ip, (unsigned)s->peer_port, s->peer.name,
                              s->peer_link == NET_LINK_MODEM ? " (on modem)" : " (on BBA)", (unsigned)s->match.map, (unsigned)s->match.gametype,
                              (unsigned)s->match.score); break;
    case NET_S_WAITING: printf("NET %c host: listening on port %u\n", p->tag, (unsigned)net_link_port()); break;
    case NET_S_REFUSED: printf("NET %c join: refused, reason %u\n", p->tag, (unsigned)s->reason); break;
    case NET_S_TIMEOUT: printf("NET %c join: no answer from %s:%u in %u s\n", p->tag, ip, (unsigned)s->peer_port, NET_JOIN_MS / 1000u); break;
    case NET_S_LOST: printf("NET %c lost: %s silent %u s, rx %lu lost %lu\n", p->tag, ip, NET_DROP_MS / 1000u, (unsigned long)s->rx_pkts, (unsigned long)s->lost); break;
    case NET_S_CLOSED: printf("NET %c ended: reason %u, tx %lu rx %lu pkts\n", p->tag, (unsigned)s->reason, (unsigned long)s->tx_pkts, (unsigned long)s->rx_pkts); break;
    default: break;
    }
}

/* The quality for this window (joined only). Limits by link: one end on the modem = the dial-up row. Loss = lost / (rx + lost) in the window. */
static inline int net_play_quality_now(const net_play_t *p, uint32_t now) {
    const net_session_t *s = &p->s;
    const int dial = net_link_type() == NET_LINK_MODEM || s->peer_link == NET_LINK_MODEM;
    const uint32_t rx = s->rx_pkts - p->win_rx, lost = s->lost > p->win_lost ? s->lost - p->win_lost : 0u, all = rx + lost;
    const uint32_t age = now - s->t_rx, drops = net_link_tx_dropped() - p->win_drop;
    if (s->srtt <= NET_Q_RTT_MS[dial][0] && (lost == 0 || lost * 50u < all) && age < NET_Q_GOOD_AGE_MS && !drops) return NET_Q_GOOD;   /* loss < 2 % */
    if (s->srtt <= NET_Q_RTT_MS[dial][1] && (lost == 0 || lost * 10u < all) && age < NET_PLAY_QUIET_MS) return NET_Q_OKAY;
    return NET_Q_BAD;
}

/* Once a second: the link quality (worse at once, better once it held NET_PLAY_BETTER_MS), then the traffic row (verbose only, NETPLAY_TEST_PLAN.md sec 2;
 * ms= is the link clock, t= in the plan is the game tick). */
static inline void net_play_window(net_play_t *p, uint32_t now) {
    if (now - p->t_row < NET_PLAY_ROW_MS) return;
    const net_session_t *s = &p->s;
    if (s->state == NET_S_JOINED) {
        const int q = net_play_quality_now(p, now);
        if (q >= p->quality) { p->quality = p->q_cand = (uint8_t)q; p->q_since = now; }   /* worse (or the same): at once, any hold ends */
        else {   /* better: held NET_PLAY_BETTER_MS at the worst of the better samples, so GOOD / OKAY in turn still gets out of BAD */
            if (p->q_cand == p->quality) { p->q_cand = (uint8_t)q; p->q_since = now; }
            else if (q > p->q_cand) p->q_cand = (uint8_t)q;
            if (now - p->q_since >= NET_PLAY_BETTER_MS) p->quality = p->q_cand;
        }
    }
    /* Also when not joined but datagrams moved: a failed join must show as traffic. */
    if (p->verbose && (s->state == NET_S_JOINED || p->row_tx_bytes || p->row_rx_bytes)) {
        printf("NET %c ms=%lu rtt=%u q=%u txB/s %lu rxB/s %lu pkts %lu lost %lu late %lu dup %lu drop %lu", p->tag, (unsigned long)now, (unsigned)s->srtt,
               (unsigned)p->quality, (unsigned long)p->row_tx_bytes, (unsigned long)p->row_rx_bytes, (unsigned long)s->rx_pkts, (unsigned long)s->lost,
               (unsigned long)s->late, (unsigned long)s->dup, (unsigned long)net_link_tx_dropped());
#ifdef NET_PLAY_KIND_COUNTS
        printf(" off %ld txp %lu refused %u", s->srtt ? (long)s->peer_clock_offset : 0L, (unsigned long)s->tx_pkts, (unsigned)p->rx_dropped);
        net_play_kinds_row(p, "kt", 0); net_play_kinds_row(p, "kr", 1);
#endif
        printf("\n");
    }
#ifdef NET_PLAY_KIND_COUNTS
    memset(p->kind_pkts, 0, sizeof p->kind_pkts); memset(p->kind_bytes, 0, sizeof p->kind_bytes); p->rx_dropped = 0;
#endif
    p->win_rx = s->rx_pkts; p->win_lost = s->lost; p->win_drop = net_link_tx_dropped();
    p->t_row = now; p->row_tx_bytes = p->row_rx_bytes = 0;
}

/* The link failed or dropped after the session started (both roles), or the guest lost the host: CONNECTION LOST once, and its row once. */
static inline void net_play_note_lost(net_play_t *p, int link_failed) {
    if (p->lost_row) return;
    p->lost_row = p->lost_event = 1;
    if (link_failed) printf("NET %c link lost: error %d, in session %s\n", p->tag, net_link_error(), p->s.state == NET_S_JOINED ? "yes" : "no");
}

/* Is this play already doing what host / join asks (same role, same host, session still able to go on)? Then host / join keep it. */
static inline int net_play_live(const net_play_t *p, int role, uint32_t host_ip, uint16_t host_port) {
    if (!p->opened || p->role != role || (role == NET_ROLE_GUEST && (p->host_ip != host_ip || p->host_port != host_port))) return 0;
    if (!p->started) return 1;
    const int st = p->s.state;
    if (role == NET_ROLE_HOST) return st == NET_S_WAITING || st == NET_S_JOINED || st == NET_S_LOST || (st == NET_S_CLOSED && !p->s.self_closed);
    return st == NET_S_JOINING || st == NET_S_JOINED;
}

/* BYE x3 with the reason when in session or joining, then the session is over and this play asks nothing more of the link: a dial still running ends
 * up with no session (B during the dial). The link stays up (B on HOST / JOIN: no hang-up, no second dial).
 * noinline here and in net_play_open: three callers each, inlined they cost 832 B more SH-4 text. */
static __attribute__((noinline, unused)) void net_play_end(net_play_t *p, int reason) {
    if (p->started && net_link_state() == NET_L_UP) {
        const uint32_t ip = p->s.peer_ip;
        const uint16_t port = p->s.peer_port;
        const unsigned n = net_session_bye(&p->s, reason, p->tx);
        for (unsigned i = 0; n && ip && i < NET_PLAY_BYE_COPIES; i++) net_play_out(p, ip, port, n);
        net_play_event_row(p);
    }
    p->opened = 0;
}

/* HOST and JOIN: opens the link on this role's port, or keeps an open link (the socket moves at the next poll: no second dial) and starts over in the new
 * role. -1 when the link failed (net_play_leave first) or is closing. me may be NULL (no callsign, colour 0). */
static __attribute__((noinline, unused)) int net_play_open(net_play_t *p, int role, uint32_t build, const net_player_t *me, uint32_t host_ip, uint16_t host_port, int verbose) {
    const int link = net_link_state();
    if (link == NET_L_FAILED || link == NET_L_CLOSING) return -1;
    if (link != NET_L_DOWN && net_play_live(p, role, host_ip, host_port)) {   /* already hosting / joining that host: keep it, with this player */
        if (me) { p->me = *me; p->me.name[NET_NAME_LEN] = 0; if (p->started) net_session_set_me(&p->s, &p->me); }
        return link == NET_L_STARTING ? net_link_open(p->port, 0) : 0;   /* a close asked during the dial is called off */
    }
    if (link != NET_L_DOWN) net_play_end(p, NET_R_QUIT);                             /* the other role's session ends; the link stays */
    memset(p, 0, sizeof *p);
    p->role = (uint8_t)role; p->build = build; p->verbose = (uint8_t)(verbose != 0); p->opened = 1;
    p->tag = role == NET_ROLE_HOST ? 'A' : 'B';
    p->port = role == NET_ROLE_HOST ? (uint16_t)NET_PORT_DEFAULT : (uint16_t)NET_PORT_CLIENT;
    p->host_ip = host_ip; p->host_port = host_port;
    if (me) { p->me = *me; p->me.name[NET_NAME_LEN] = 0; }
    return link == NET_L_UP ? 0 : net_link_open(p->port, 0);   /* DOWN: open; STARTING: the dial goes on (a close asked meanwhile is called off) */
}

/* Select the compatibility wire after host/join and before the first poll.
 * Runtime menu uses the current default. This is for explicit legacy clients. */
static inline int net_play_protocol(net_play_t *p, uint8_t proto) {
    if (p->started || proto < NET_PROTO_LEGACY || proto > NET_PROTO) return -1;
    p->proto = proto;
    return 0;
}

/* HOST: listen on the OpenCE server port with this match once the link is up. */
static inline int net_play_host(net_play_t *p, uint32_t build, const net_match_t *match, const net_player_t *me, int verbose) {
    const int r = net_play_open(p, NET_ROLE_HOST, build, me, 0, 0, verbose);
    if (r != 0) return r;
    if (!p->started || p->s.state != NET_S_JOINED) {   /* a joined guest keeps the match it was sent; a waiting host sends the new one */
        p->match = *match;
        if (p->started) net_session_set_match(&p->s, match);
    }
    return 0;
}

/* JOIN: the OpenCE client port, then HELLO the host at ip:port (host byte order) once the link is up. */
static inline int net_play_join(net_play_t *p, uint32_t build, const net_player_t *me, uint32_t host_ip, uint16_t host_port, int verbose) {
    return net_play_open(p, NET_ROLE_GUEST, build, me, host_ip, host_port, verbose);
}

static inline int net_play_status(const net_play_t *p, uint32_t now) {
    switch (p->s.state) {
    case NET_S_WAITING: return NET_PLAY_WAITING;
    case NET_S_JOINING: return NET_PLAY_JOINING;
    case NET_S_JOINED: return now - p->s.t_rx >= NET_PLAY_QUIET_MS ? NET_PLAY_PEER_QUIET : NET_PLAY_JOINED;
    case NET_S_REFUSED: return NET_PLAY_REFUSED;
    case NET_S_TIMEOUT: return NET_PLAY_NO_ANSWER;
    case NET_S_LOST: return p->role == NET_ROLE_HOST ? NET_PLAY_WAITING : NET_PLAY_LOST;   /* a host listens again (net_proto.h) */
    case NET_S_CLOSED: return p->role == NET_ROLE_HOST && !p->s.self_closed ? NET_PLAY_WAITING : NET_PLAY_ENDED;
    default: return NET_PLAY_OFF;
    }
}

/* Once a frame: drives the link and the session, hands application payloads to on_data (may be NULL), returns NET_PLAY_*. Never blocks. */
static inline int net_play_poll(net_play_t *p, net_play_data_fn on_data, void *user) {
    const int link = net_link_state();
    p->link = (uint8_t)link;
    if (link != NET_L_UP) {
        if (link == NET_L_FAILED && p->started) net_play_note_lost(p, 1);
        p->status = (uint8_t)(link == NET_L_STARTING ? NET_PLAY_CONNECTING : link == NET_L_CLOSING ? NET_PLAY_CLOSING : link == NET_L_FAILED ? NET_PLAY_LINK_FAILED
                              : p->started ? NET_PLAY_ENDED : NET_PLAY_OFF);
        return p->status;
    }
    if (!p->opened) return p->status = NET_PLAY_ENDED;   /* ended (B), the link kept up: no session until the next host / join */
    const uint32_t now = net_link_ms();
    if (!p->started) {   /* the link just came up (or was kept from the other role): the session starts now, so the join timer counts from here */
        if (net_link_port() != p->port && net_link_set_port(p->port) < 0) return p->status = NET_PLAY_LINK_FAILED;   /* the next poll sees FAILED */
        net_session_init(&p->s, p->role, (uint8_t)net_link_type(), p->build, p->host_ip, p->host_port, now);
        if (p->proto) net_session_protocol(&p->s, p->proto);
        net_session_set_me(&p->s, &p->me);
        if (p->role == NET_ROLE_HOST) net_session_set_match(&p->s, &p->match);
        p->started = 1; p->t_row = now; p->last_state = 0xFF; p->quality = p->q_cand = NET_Q_GOOD;
        p->win_rx = p->win_lost = 0; p->win_drop = net_link_tx_dropped();
    }
    const int was_joined = p->s.state == NET_S_JOINED;
    for (unsigned i = 0; i < NET_PLAY_RX_PER_FRAME; i++) {
        uint32_t ip; uint16_t port;
        const int n = net_link_recv(p->rx, sizeof p->rx, &ip, &port);
        if (n <= 0) break;
        p->row_rx_bytes += (uint32_t)n;
#ifdef NET_PLAY_KIND_COUNTS
        net_play_count(p, 1, p->rx, (unsigned)n);
#endif
        int kind; const uint8_t *data; unsigned dlen, rlen;
        const int r = net_session_recv(&p->s, p->rx, (unsigned)n, ip, port, now, &kind, &data, &dlen, p->tx, &rlen);
#ifdef NET_PLAY_KIND_COUNTS
        if (r == NET_RX_DROP && p->rx_dropped < UINT16_MAX) p->rx_dropped++;
#endif
        if (rlen) net_play_out(p, ip, port, rlen);   /* WELCOME / REJECT / PONG to that sender */
        if (r == NET_RX_DATA && on_data) on_data(user, kind, data, dlen);
    }
    net_play_out(p, p->s.peer_ip, p->s.peer_port, net_session_tick(&p->s, now, p->tx));   /* HELLO / PING when due */
    if (!was_joined && p->s.state == NET_S_JOINED) { p->quality = p->q_cand = NET_Q_GOOD; p->q_since = now; p->win_rx = p->s.rx_pkts; p->win_lost = p->s.lost; }
    if (p->role == NET_ROLE_GUEST && p->s.state == NET_S_LOST) net_play_note_lost(p, 0);
    net_play_event_row(p);
    net_play_window(p, now);
    return p->status = (uint8_t)net_play_status(p, now);
}

/* Application payload to the peer; 0 when not joined, too long, unsupported by the selected protocol, or the link refused it, else the bytes sent. */
static inline unsigned net_play_send(net_play_t *p, int kind, const void *payload, unsigned len) {
    if (!p->started || p->s.state != NET_S_JOINED) return 0;
    const unsigned n = net_session_wrap(&p->s, kind, payload, len, p->tx);
    return net_play_out(p, p->s.peer_ip, p->s.peer_port, n) > 0 ? n : 0;
}

/* Leave MULTIPLAYER (or start an offline match): BYE x3 when in session, then the link closes (on its own thread: poll until NET_PLAY_OFF / ENDED). */
static inline void net_play_leave(net_play_t *p, int reason) {
    net_play_end(p, reason);
    p->opened = 0;
    net_link_close();
}

/* The menu's confirm: leaving MULTIPLAYER would close a link (hang up on the modem). joined: the other player is dropped too. */
static inline int net_play_link_busy(const net_play_t *p) { return p->link != NET_L_DOWN; }
static inline int net_play_joined(const net_play_t *p) { return p->started && p->s.state == NET_S_JOINED; }

/* CONNECTION LOST: 1 once after the link failed / dropped in a session, or the guest lost the host; 0 after (the menu shows it, then the lobby). */
static inline int net_play_take_lost(net_play_t *p) { const int e = p->lost_event; p->lost_event = 0; return e; }

/* The dot, from what the last poll saw (a read, no link call). */
static inline net_ind_t net_play_indicator(const net_play_t *p) {
    net_ind_t d = { NET_IND_NONE, NET_Q_NONE, NET_PING_NONE };
    switch (p->link) {
    case NET_L_STARTING: d.state = NET_IND_CONNECTING; return d;
    case NET_L_CLOSING: d.state = NET_IND_LEAVING; return d;
    case NET_L_FAILED: d.state = NET_IND_LOST; return d;
    case NET_L_UP: break;
    default: return d;
    }
    switch (p->status) {
    case NET_PLAY_LINK_FAILED: d.state = NET_IND_LOST; break;   /* the port move failed this frame: the next poll sees FAILED */
    case NET_PLAY_JOINING: d.state = NET_IND_JOINING; break;
    case NET_PLAY_LOST: d.state = NET_IND_LOST; break;
    case NET_PLAY_JOINED: case NET_PLAY_PEER_QUIET: d.state = NET_IND_ONLINE; d.quality = p->quality; d.ping_ms = p->s.srtt; break;
    case NET_PLAY_WAITING: d.state = NET_IND_WAITING; d.quality = NET_Q_GOOD; break;   /* up, nothing to measure yet */
    default: d.state = NET_IND_ONLINE; d.quality = NET_Q_GOOD; break;                 /* up, no session (refused, no answer, ended): the link is fine */
    }
    return d;
}

/* The player plates, slot 0 the host, slot 1 the guest (v1); returns how many are present. Empty slots have present 0 (the host shows them as WAITING). */
static inline unsigned net_play_slots(const net_play_t *p, net_play_slot_t out[NET_MAX_PLAYERS]) {
    memset(out, 0, sizeof(net_play_slot_t) * NET_MAX_PLAYERS);
    if (!p->started || p->link != NET_L_UP) return 0;   /* no plates off a dead or closing link */
    const unsigned you = p->role == NET_ROLE_HOST ? 0u : 1u;
    net_play_slot_t *m = &out[you];
    m->present = 1; m->is_you = 1; m->is_host = p->role == NET_ROLE_HOST; m->link = p->s.link; m->colour = p->me.colour; m->ping_ms = NET_PING_NONE;
    memcpy(m->name, p->me.name, sizeof m->name);
    if (p->s.state != NET_S_JOINED) return 1;
    net_play_slot_t *o = &out[1u - you];
    o->present = 1; o->is_host = p->role != NET_ROLE_HOST; o->link = p->s.peer_link; o->colour = p->s.peer.colour; o->quality = p->quality; o->ping_ms = p->s.srtt;
    memcpy(o->name, p->s.peer.name, sizeof o->name);
    return 2;
}

static inline int net_play_reason(const net_play_t *p) { return p->s.reason; }
static inline const net_match_t *net_play_match(const net_play_t *p) { return &p->s.match; }

#endif
