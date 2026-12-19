/* MULTIPLAYER network protocol: the packet header, the join handshake, rtt, sequence / ack bits and the drop timer (F-NET-TRANSPORT, Lead go 2026-11-03,
 * docs/archive/multiplayer/NETPLAY_SPIKE.md, NETPLAY.md sec 4, OPENCE_REPLICATION_MODEL.md sec 6). The wire table is docs/archive/multiplayer/NET_PROTOCOL.md: change both together.
 * Owns: net_session_t (one per match) and the pure functions on it. Does NOT own a socket, a clock or a printf: the caller passes the time in ms and moves the bytes
 * (src/net.h backends: KOS UDP over BBA or modem PPP, the mock wire in tests/net_proto_test.c). MP ELF only. Host tested by tests/net_proto_test.c.
 * Who calls it (the MULTIPLAYER match loop, game thread only, no locks, no globals here):
 *   once a frame:   net_session_tick(now)  -> a HELLO / PING to send to the peer (also runs the join and drop timers), then
 *                   net_session_recv()     for every datagram net_link_recv() has waiting -> NET_RX_DATA hands over INPUT / SNAP, *reply_len > 0 is an answer to send to
 *                   the SENDER of that datagram (not always the peer: a stranger's HELLO gets a REJECT);
 *   when it has data: net_session_wrap(kind, payload) -> a packet to send;
 *   on leaving:     net_session_bye() -> send the packet 3 times (BYE is not acked, copies drop as dups).
 * One session = one peer. A host keeps one per guest (src/net_play.h routes by ip, port, channel); star, a guest talks only to the host. OpenCE, CONFIRMED (cites in OPENCE_REPLICATION_MODEL.md):
 * - join: join request -> machine accepted {random seed, machine index}, or rejected with a reason (version old / new, full, closed):
 *   source/networking/network_client_manager.c:1836-1880, network_game_protocol.h:19-29. Here HELLO -> WELCOME / REJECT, same reasons, plus a build hash.
 * - ping / pong datagrams (network_server_message_handler.c:1443-1545): PING / PONG, the pong echoes the sender's ms for the rtt.
 * - join must finish in 10 s, a silent peer is dropped after 15 s (network_server_manager.c:527-532, network_client_manager.c:411-414).
 * DEPARTURE (FEATURE_GAPS F-NET-SNAPSHOT): OpenCE runs a TCP reliable endpoint + a UDP endpoint per connection (network_connection.c:239-267); here one UDP socket,
 * sequence + 16 ack bits on every packet, because TCP's retransmit stalls everything behind one lost segment on a 33.6k modem (NETPLAY.md sec 3).
 * Wire: little-endian, byte packed, NET_HDR_BYTES header then at most NET_MAX_PAYLOAD bytes (fixed ceiling: one packet a frame stays under the 576 B IPv4 minimum
 * MTU and under the modem's 1-1.4 KB/s at 10 Hz). */
#ifndef DCE_NET_PROTO_H
#define DCE_NET_PROTO_H

#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

/* ---- wire constants ---------------------------------------------------------------------------------------------------------------------------------------- */
#define NET_MAGIC 0x4E44u            /* "DN" first two bytes: anything else on the port is dropped */
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
#define NET_PROTO 12u                /* v12: up to 32 players, SNAP_MORE after each SNAP above 8 */
#else
#define NET_PROTO 11u                /* v3 added PREGAME; v4 ITEMS; v5 N players (per-guest SNAP, ROSTER, RULES, relay channel in the flags byte) and, on another branch, the vehicle trailer: never compatible, so neither stays; v6 both together; v7 CTF and Oddball (RULES trailer, SNAP carrier bit, mp_net_modes.h) and rejoin and late join (HELLO + last nonce, ROSTER during RUN). WELCOME retains its v2 layout. v8 the READY toggle (F-LOBBY16): PREGAME byte 3 bit 0 and the ROSTER entry's link byte bit 7. v9 Halo 2 dual wield (#530): the own block of the match SNAP grows 9 B (the left hand's gun) and INPUT flag bit 15 is the left trigger. v10 (#569) ITEMS grows to three mask words (24 B): spots past 64 (Zanzibar's 65) and bit 72 Zanzibar's gate. v11 (#580) ITEMS grows to four mask words (28 B): bits 73 on are explosive props destroyed. An older HELLO is refused with NET_R_OLD, a newer one NET_R_NEW (a clear DIFFERENT VERSION). No automatic downgrade. */
#endif
#define NET_DIRECTORY_VERSION 4u     /* directory catalog family, separate from the wire: build ID still gates join. v4: capacity 2..8, flags field */
#define NET_PROTO_V2 2u              /* explicit upstream-v2 compatibility, without PREGAME */
#define NET_PROTO_LEGACY 1u          /* explicit compatibility mode only; no automatic downgrade */
#define NET_WELCOME_LEGACY_BYTES 12u
#define NET_HELLO_MIN 6u             /* proto u8, link u8, build u32: what every HELLO version starts with, so an old one still gets REJECT old / new */
#define NET_HDR_BYTES 10u            /* magic u16, kind u8, flags u8, seq u16, ack u16, ack bits u16 */
#define NET_MAX_PAYLOAD 400u         /* fixed ceiling: 8-player SNAP 253 B + vehicle trailer 116 B (mp_net_vehicles.h); with headers under the 576 B IPv4 minimum MTU */
#define NET_MAX_PACKET (NET_HDR_BYTES + NET_MAX_PAYLOAD)
#define NET_PORT_DEFAULT 5150u       /* the host listens here: OpenCE NETWORK_GAME_SERVER_PORT 0x141E (networking/network_game_protocol.h:15); editable on the JOIN / HOST page */
#define NET_PORT_CLIENT 5151u        /* the guest binds here: OpenCE NETWORK_GAME_CLIENT_PORT 0x141F (:16); distinct ports also keep two Flycasts on one PC apart */
#define NET_ACK_BITS 16u             /* ack bits cover the 16 seqs before `ack`: bit n = seq ack - 1 - n */
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
#define NET_MAX_PLAYERS 32u          /* a large match: wire slots, host and bots included */
#define NET_MAX_HUMANS 32u           /* a large match: consoles, host included */
#else
#define NET_MAX_PLAYERS 8u           /* wire slots, host and bots included: mp_engine.h MP_MAX_PLAYERS. Host 0, humans 1.., bots after */
#define NET_MAX_HUMANS 4u            /* consoles in one match, host included (RAM and bytes allow 8; raise with console CPU numbers). Compile time: buffers sized from it */
#endif
#define NET_MAX_GUESTS (NET_MAX_HUMANS - 1u)
#define NET_NAME_LEN 12u             /* callsign bytes on the wire (the player's profile name), zero padded */
#define NET_NAME_MAX 11u             /* ... at most 11 characters + a NUL: OpenCE's network player name (players.c:1249-1250, max 0xB; empty L"" :1246) */

/* header byte offsets */
enum { NET_O_MAGIC = 0, NET_O_KIND = 2, NET_O_FLAGS = 3, NET_O_SEQ = 4, NET_O_ACK = 6, NET_O_ACK_BITS = 8 };

/* control payload sizes (bytes after the header) */
#define NET_HELLO_BYTES 23u          /* proto u8, link u8, build u32, colour u8, name 12, session nonce u32 */
#define NET_HELLO_REJOIN_BYTES 27u   /* v7: + the nonce of this console's last match session, 0 none: claims a held slot (F-NET-REJOIN); the host reads a shorter one as none */
#define NET_WELCOME_BYTES 27u        /* slot, map, gametype, score u8; seed u32; map crc u32; players u8, host link u8, host colour u8, host name 12 */
#define NET_PING_BYTES 4u            /* PING and PONG: the sender's ms u32 (the PONG echoes it back unchanged) */
#define NET_REASON_BYTES 1u          /* REJECT and BYE: a NET_R_* reason u8 (a BYE with no payload reads as NET_R_QUIT) */

/* ---- timers (ms, from the caller's clock; all unsigned so the 32-bit wrap is harmless) ------------------------------------------------------------------------ */
#define NET_HELLO_MS 500u            /* a guest sends HELLO every 500 ms until WELCOME / REJECT (NETPLAY.md sec 4); also lets a lost WELCOME be sent again */
#define NET_JOIN_MS 10000u           /* join must finish in 10 s (network_server_manager.c:527-532) */
#define NET_PING_MS 1000u            /* one PING a second once joined: the rtt and the keep-alive (the peer's PONG counts as traffic for the drop timer) */
#define NET_DROP_MS 15000u           /* silent peer dropped after 15 s (network_client_manager.c:411-414); also the longest rtt sample kept */
#define NET_HOLD_MS 120000u          /* a console dropped in a running match keeps its slot and numbers this long, counted to its next HELLO: a redial takes up to 60 s (DEPARTURE, OpenCE has no rejoin) */
#define NET_LATE_LOAD_MS 150000u     /* a rejoin or late join has this long to load, then the slot goes back */

_Static_assert(NET_DROP_MS <= 0xFFFFu, "rtt samples (<= NET_DROP_MS) are stored in a u16");

/* ---- enums ------------------------------------------------------------------------------------------------------------------------------------------------- */
enum {
    NET_K_HELLO = 1,
    NET_K_WELCOME,
    NET_K_REJECT,
    NET_K_PING,
    NET_K_PONG,
    NET_K_BYE,
    NET_K_INPUT,
    NET_K_SNAP,
    NET_K_PREGAME,
    NET_K_DAMAGE,
    NET_K_DAMAGE_ACK,
    NET_K_ITEMS,
    NET_K_ROSTER,
    NET_K_RULES,
    NET_K_BLAST,
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
    NET_K_SNAP_MORE,
    NET_K_RULES_MORE,
    NET_K_ROSTER_MORE,
#endif
    NET_K_COUNT };   /* packet kinds, wire value = enum value */
enum { NET_ROLE_HOST = 1, NET_ROLE_GUEST };
/* session state. Host: WAITING -> JOINED -> (LOST | CLOSED) and back to taking a guest; guest: JOINING -> JOINED | REFUSED | TIMEOUT, then LOST | CLOSED. */
enum { NET_S_IDLE = 0, NET_S_JOINING, NET_S_WAITING, NET_S_JOINED, NET_S_REFUSED, NET_S_TIMEOUT, NET_S_LOST, NET_S_CLOSED };
/* reject / bye reasons (network_game_protocol.h:19-29 old / new / full / closed; build, map, game type ours). Sent today: OLD, NEW, BUILD, FULL (REJECT), MAP, QUIT (BYE);
 * CLOSED and GAMETYPE are reserved wire values for the lobby (a host that quit answers FULL, a game type is part of WELCOME). */
enum { NET_R_NONE = 0, NET_R_OLD, NET_R_NEW, NET_R_BUILD, NET_R_FULL, NET_R_CLOSED, NET_R_MAP, NET_R_GAMETYPE, NET_R_QUIT };
enum { NET_RX_DROP = 0, NET_RX_CONTROL, NET_RX_DATA };   /* what net_session_recv did with a packet */

/* The match the host sends in WELCOME (network_client_manager.c:1836-1880 accepted {random seed, machine index}, plus the lobby record's map and variant,
 * network_game_manager.h:33-78). The guest checks map_crc against its own build's value for that map (src/net_version.h, no disc read) and leaves with BYE NET_R_MAP on a mismatch. */
typedef struct { uint8_t slot, map, gametype, score; uint32_t seed, map_crc; } net_match_t;
/* What a network match plays: MP_TYPE_* numbers (mp_types.h) and their SCORE rows: kills; captures (mp_set_captures); minutes (mp_set_minutes). King, Crazy King and Race have minutes and laps; Team King, Rally and the rest stay offline: F-NET-MODES says what they need. */
enum { NET_GAME_SLAYER = 0, NET_GAME_TEAM_SLAYER = 1, NET_GAME_CTF = 2, NET_GAME_KING = 3, NET_GAME_CRAZY_KING = 4, NET_GAME_ODDBALL = 5, NET_GAME_RACE = 6 };
static inline const char *net_game_name(unsigned type) { return type == NET_GAME_TEAM_SLAYER ? "TEAM SLAYER" : type == NET_GAME_CTF ? "CTF" : type == NET_GAME_ODDBALL ? "ODDBALL" : type == NET_GAME_KING ? "KING" : type == NET_GAME_CRAZY_KING ? "CRAZY KING" : type == NET_GAME_RACE ? "RACE" : "SLAYER"; }
static inline int32_t net_game_score_to_win(unsigned type, unsigned score) { return type == NET_GAME_ODDBALL || type == NET_GAME_KING || type == NET_GAME_CRAZY_KING ? (int32_t)score * 1800 : (int32_t)score; }   /* minutes in ticks, MP_MINUTE_TICKS */
static inline int net_game_teams(unsigned type) { return type == NET_GAME_TEAM_SLAYER || type == NET_GAME_CTF; }
static inline int net_game_valid(unsigned type, unsigned score) {
    switch (type) {
    case NET_GAME_SLAYER: case NET_GAME_TEAM_SLAYER: return score == 10 || score == 15 || score == 25 || score == 50;
    case NET_GAME_CTF: return score == 1 || score == 3 || score == 5 || score == 10 || score == 15;
    case NET_GAME_RACE: return score == 1 || score == 3 || score == 5 || score == 10 || score == 15 || score == 25;
    case NET_GAME_KING: case NET_GAME_CRAZY_KING: case NET_GAME_ODDBALL: return score == 1 || score == 2 || score == 5 || score == 10 || score == 15;
    default: return 0;
    }
}

/* One player as the plates show it: colour = the team colour in team games (OpenCE game_engine.c:7150), else the profile colour; the caller picks it. */
typedef struct { uint8_t colour; char name[NET_NAME_LEN + 1]; } net_player_t;

typedef struct {
    uint8_t role, state, reason, link;              /* reason: why REFUSED / CLOSED; link: NET_LINK_* of this machine (src/net.h), sent in HELLO for the row */
    uint8_t proto;                              /* explicit wire mode, fixed before the first packet */
    uint8_t self_closed;                            /* this machine sent BYE: a host that quit takes no new guest */
    uint8_t peer_chan;                              /* relay channel of the peer (header flags byte), 0 direct: a host keys a guest by ip, port, channel */
    uint8_t refuse;                                 /* host: why a stranger is not taken, 0 NET_R_FULL */
    uint32_t build;                                 /* caller's version value (src/net_version.h): equal or refuse */
    uint32_t peer_ip; uint16_t peer_port;           /* host: learned from the first good HELLO; guest: what the player typed */
    uint16_t seq_out, seq_in, in_bits; uint8_t in_any, peer_link;   /* seq_out: last seq sent; seq_in + in_bits: the receive window (newest seen, 16 before it); in_any: window started */
    uint32_t t_start, t_rx, t_hello, t_ping;        /* ms: session start (join timer), last accepted packet (drop timer), last HELLO sent, last PING sent */
    int32_t peer_clock_offset;                      /* peer ms - our ms from its PING + srtt/2; telemetry only, valid once srtt != 0 */
    uint16_t rtt, srtt;                             /* last sample, smoothed (1/8, as TCP's srtt), ms */
    uint32_t tx_pkts, rx_pkts, tx_bytes, rx_bytes, lost, dup, late;   /* counters for the debug row; lost = gaps not (yet) filled by a late packet */
    net_match_t match;                              /* host: set before the join; guest: filled by WELCOME */
    net_player_t me, peer;                          /* me: set by the caller (net_session_set_me); peer: from its HELLO (host) or WELCOME (guest) */
    uint8_t players;                                /* capacity in humans: guest from WELCOME; host: its own (net_limits.h) */
    uint32_t nonce, peer_nonce;                     /* guest: this session's (in every HELLO); host: the joined guest's: a new one = the guest started over */
    uint32_t last_nonce;                            /* guest: its last match session's, sent in HELLO; host: the joined guest's claim */
} net_session_t;

/* ---- byte order and sequence helpers ----------------------------------------------------------------------------------------------------------------------- */
static inline void net_put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void net_put32(uint8_t *p, uint32_t v) { net_put16(p, (uint16_t)v); net_put16(p + 2, (uint16_t)(v >> 16)); }
static inline uint16_t net_get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t net_get32(const uint8_t *p) { return net_get16(p) | ((uint32_t)net_get16(p + 2) << 16); }
/* Callsign to / from the wire: at most NET_NAME_MAX characters, zero padded to NET_NAME_LEN (the last byte is always 0); read back the same, terminated, a byte the
 * menu font has no glyph for (outside ' '..'~') shown as '?'. An empty name stays empty: the sender gives the default (menu_net.c). */
static inline void net_put_name(uint8_t *p, const char *name) {
    unsigned i = 0;
    for (; i < NET_NAME_MAX && name[i]; i++) p[i] = (uint8_t)name[i];
    for (; i < NET_NAME_LEN; i++) p[i] = 0;
}
static inline void net_get_name(char *name, const uint8_t *p) {
    unsigned i = 0;
    for (; i < NET_NAME_MAX && p[i]; i++) name[i] = (p[i] >= 0x20u && p[i] <= 0x7Eu) ? (char)p[i] : '?';
    name[i] = 0;
}

/* a is newer than b across the 16-bit wrap */
static inline int net_seq_newer(uint16_t a, uint16_t b) { return (int16_t)(uint16_t)(a - b) > 0; }

/* ---- sending ----------------------------------------------------------------------------------------------------------------------------------------------- */
/* host: listen; guest: join ip:port. now = ms. Call it once the link is NET_L_UP (src/net.h): the guest's 10 s join timer starts here, a dial must not eat it. */
static inline void net_session_init(net_session_t *s, int role, uint8_t link, uint32_t build, uint32_t peer_ip, uint16_t peer_port, uint32_t now) {
    dce_memset(s, 0, sizeof *s);
    s->role = (uint8_t)role; s->link = link; s->build = build; s->peer_ip = peer_ip; s->peer_port = peer_port;
    s->state = role == NET_ROLE_HOST ? NET_S_WAITING : NET_S_JOINING;
    s->t_start = s->t_rx = now; s->t_hello = now - NET_HELLO_MS;   /* the first HELLO goes on the first tick */
    s->players = NET_MAX_HUMANS; s->proto = NET_PROTO;
    s->nonce = (now ^ build ^ peer_ip ^ (uint32_t)peer_port << 16) | 1u;   /* differs per session of one console (the ms clock moves): never 0 */
}

/* Explicit v1/v2 modes preserve their control layouts. Both peers must select
 * the same mode before any packet; the current default never downgrades.
 * v1 lacks names, the host link type and reconnect nonces; neither has PREGAME. */
static inline int net_session_protocol(net_session_t *s, uint8_t proto) {
    if ((proto < NET_PROTO_LEGACY || proto > NET_PROTO) || s->tx_pkts || s->rx_pkts) return -1;
    s->proto = proto;
    return 0;
}

/* This machine's player (callsign, colour), sent in HELLO / WELCOME. Set after init, before the first tick. */
static inline void net_session_set_me(net_session_t *s, const net_player_t *me) { s->me = *me; s->me.name[NET_NAME_LEN] = 0; }

/* Kinds only this exact protocol sends or takes. */
static inline int net_kind_needs_proto(int k) {
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
    if (k == NET_K_SNAP_MORE || k == NET_K_RULES_MORE || k == NET_K_ROSTER_MORE)
        return 1;
#endif
    return k == NET_K_PREGAME || k == NET_K_DAMAGE || k == NET_K_DAMAGE_ACK || k == NET_K_ITEMS ||
           k == NET_K_ROSTER || k == NET_K_RULES || k == NET_K_BLAST;
}

/* Wraps payload (len <= NET_MAX_PAYLOAD) into out (NET_MAX_PACKET bytes); returns the packet length, 0 if too long. Every packet carries seq / ack / ack bits. */
static inline unsigned net_session_wrap(net_session_t *s, int kind, const void *payload, unsigned len, uint8_t *out) {
    if (len > NET_MAX_PAYLOAD || (net_kind_needs_proto(kind) && s->proto != NET_PROTO))
        return 0;
    net_put16(out + NET_O_MAGIC, NET_MAGIC); out[NET_O_KIND] = (uint8_t)kind; out[NET_O_FLAGS] = s->peer_chan;
    net_put16(out + NET_O_SEQ, ++s->seq_out); net_put16(out + NET_O_ACK, s->seq_in); net_put16(out + NET_O_ACK_BITS, s->in_bits);
    if (len) dce_memcpy(out + NET_HDR_BYTES, payload, len);
    s->tx_pkts++; s->tx_bytes += NET_HDR_BYTES + len;
    return NET_HDR_BYTES + len;
}

static inline unsigned net_session_hello(net_session_t *s, uint8_t *out) {
    uint8_t b[NET_HELLO_REJOIN_BYTES];
    b[0] = s->proto; b[1] = s->link; net_put32(b + 2, s->build);
    b[6] = s->me.colour; net_put_name(b + 7, s->me.name); net_put32(b + 19, s->nonce); net_put32(b + 23, s->last_nonce);
    return net_session_wrap(s, NET_K_HELLO, b, s->proto == NET_PROTO_LEGACY ? NET_HELLO_MIN : s->proto == NET_PROTO ? NET_HELLO_REJOIN_BYTES : NET_HELLO_BYTES, out);
}

/* Host: the match to send in WELCOME (set before a guest joins). */
static inline void net_session_set_match(net_session_t *s, const net_match_t *m) { s->match = *m; }

static inline unsigned net_session_welcome(net_session_t *s, uint8_t *out) {
    uint8_t r[NET_WELCOME_BYTES];
    r[0] = s->match.slot; r[1] = s->match.map; r[2] = s->match.gametype; r[3] = s->match.score;
    net_put32(r + 4, s->match.seed); net_put32(r + 8, s->match.map_crc);
    r[12] = s->players; r[13] = s->link; r[14] = s->me.colour; net_put_name(r + 15, s->me.name);
    return net_session_wrap(s, NET_K_WELCOME, r, s->proto == NET_PROTO_LEGACY ? NET_WELCOME_LEGACY_BYTES : NET_WELCOME_BYTES, out);
}

/* The control packet this tick needs (HELLO, PING, or none): returns its length in out, 0 for none. Also runs the join and drop timers. The host sends nothing
 * until a guest has joined (it only answers). */
static inline unsigned net_session_tick(net_session_t *s, uint32_t now, uint8_t *out) {
    if (s->state == NET_S_JOINING) {
        if (now - s->t_start >= NET_JOIN_MS) { s->state = NET_S_TIMEOUT; return 0; }
        if (now - s->t_hello < NET_HELLO_MS) return 0;
        s->t_hello = now;
        return net_session_hello(s, out);
    }
    if (s->state != NET_S_JOINED) return 0;
    if (now - s->t_rx >= NET_DROP_MS) { s->state = NET_S_LOST; return 0; }
    if (now - s->t_ping < NET_PING_MS) return 0;
    s->t_ping = now;
    uint8_t b[NET_PING_BYTES];
    net_put32(b, now);
    return net_session_wrap(s, NET_K_PING, b, NET_PING_BYTES, out);
}

/* Leave (QUIT, or the guest's map check failed): one BYE with the reason; the session is closed. BYE is not acked: the caller sends the returned packet
 * 3 times (the copies are dropped as dups); if all are lost the peer's 15 s drop timer ends it. Nothing to send (0) when not joined or joining. */
static inline unsigned net_session_bye(net_session_t *s, int reason, uint8_t *out) {
    const uint8_t r = (uint8_t)reason;
    const unsigned n = (s->state == NET_S_JOINED || s->state == NET_S_JOINING) ? net_session_wrap(s, NET_K_BYE, &r, NET_REASON_BYTES, out) : 0;
    s->state = NET_S_CLOSED; s->reason = (uint8_t)reason; s->self_closed = 1;
    return n;
}

/* ---- receiving --------------------------------------------------------------------------------------------------------------------------------------------- */
/* Which kinds this end takes from its peer: the host INPUT/DAMAGE_ACK and a repeated HELLO, the guest WELCOME / REJECT (only while joining) and SNAP/DAMAGE; both PING / PONG / BYE.
 * While joining the guest takes only the answer to its HELLO, so data that overtakes WELCOME never moves the window past it. */
static inline int net_kind_for(int role, int state, int k) {
    if (k == NET_K_BYE) return 1;
    if (state == NET_S_JOINING) return k == NET_K_WELCOME || k == NET_K_REJECT;
    if (k == NET_K_PING || k == NET_K_PONG || k == NET_K_PREGAME) return 1;
    if (role == NET_ROLE_HOST)
        return k == NET_K_INPUT || k == NET_K_HELLO || k == NET_K_DAMAGE_ACK;
    return k == NET_K_SNAP || k == NET_K_DAMAGE || k == NET_K_ITEMS || k == NET_K_ROSTER ||
           k == NET_K_RULES || k == NET_K_BLAST
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
           || k == NET_K_SNAP_MORE || k == NET_K_RULES_MORE || k == NET_K_ROSTER_MORE
#endif
           ;
}

/* A datagram is ours when it is long enough, short enough and starts with the magic; returns its kind, 0 if not. */
static inline int net_pkt_kind(const uint8_t *pkt, unsigned len) {
    if (len < NET_HDR_BYTES || len > NET_MAX_PACKET || net_get16(pkt + NET_O_MAGIC) != NET_MAGIC) return 0;
    const int k = pkt[NET_O_KIND];
    return (k >= NET_K_HELLO && k < NET_K_COUNT) ? k : 0;
}

/* The guest after join, or the host once a guest joined, only talks to ip:port. Through the relay every guest has the relay's ip:port; the channel tells them apart
 * (the relay stamps it, a guest cannot choose it; a guest always reads 0). */
static inline int net_from_peer(const net_session_t *s, uint32_t ip, uint16_t port, uint8_t chan) {
    return (s->role == NET_ROLE_GUEST || (s->state == NET_S_JOINED && chan == s->peer_chan)) && ip == s->peer_ip && port == s->peer_port;
}

/* Host, HELLO from someone who is not the joined guest: accept (WELCOME) or refuse (REJECT with the reason). b / n = the HELLO payload, seq / len from its header. */
static inline int net_host_join_request(net_session_t *s, uint16_t seq, unsigned len, const uint8_t *b, unsigned n, uint32_t ip, uint16_t port, uint8_t chan, uint32_t now,
                                        uint8_t *reply, unsigned *reply_len) {
    /* a host whose guest left (BYE) or went silent (LOST) listens again: the same or another guest may join; one that quit itself (self_closed) does not */
    const int open = s->state == NET_S_WAITING || s->state == NET_S_LOST || (s->state == NET_S_CLOSED && !s->self_closed);
    int why = NET_R_NONE;
    if (n < NET_HELLO_MIN) return NET_RX_DROP;
    if (b[0] < s->proto) why = NET_R_OLD;
    else if (b[0] > s->proto) why = NET_R_NEW;
    else if (net_get32(b + 2) != s->build) why = NET_R_BUILD;
    else if (n < (s->proto == NET_PROTO_LEGACY ? NET_HELLO_MIN : NET_HELLO_BYTES)) return NET_RX_DROP;   /* this version, short: junk */
    else if (!open) why = s->refuse ? s->refuse : NET_R_FULL;
    if (why) {   /* answer with a stateless REJECT from a scratch copy: the joined guest's seq / ack stay untouched (no false gap on its side) */
        net_session_t t = *s;
        uint8_t r = (uint8_t)why;
        t.seq_in = seq; t.in_bits = 0; t.peer_chan = chan;
        *reply_len = net_session_wrap(&t, NET_K_REJECT, &r, NET_REASON_BYTES, reply);
        s->tx_pkts = t.tx_pkts; s->tx_bytes = t.tx_bytes;
        return NET_RX_CONTROL;
    }
    s->peer_ip = ip; s->peer_port = port; s->peer_chan = chan; s->peer_link = b[1]; s->reason = NET_R_NONE;
    dce_memset(&s->peer, 0, sizeof s->peer); s->peer_nonce = 0;
    if (s->proto != NET_PROTO_LEGACY) {
        s->peer.colour = b[6]; net_get_name(s->peer.name, b + 7); s->peer_nonce = net_get32(b + 19);
        s->last_nonce = n >= NET_HELLO_REJOIN_BYTES ? net_get32(b + 23) : 0u;
    }
    s->state = NET_S_JOINED; s->t_rx = s->t_ping = now;
    s->seq_in = seq; s->in_bits = 0; s->in_any = 1;   /* the window starts at the HELLO, so the WELCOME acks it */
    s->rx_pkts++; s->rx_bytes += len;
    *reply_len = net_session_welcome(s, reply);
    return NET_RX_CONTROL;
}

/* Moves the receive window for seq: a newer seq slides it (the skipped seqs count as lost), a seq inside the 16 behind fills its bit and gives one loss back,
 * a repeat is a dup, older than the window is late. Returns 1 if the packet is to be used, 0 for a dup or one too old. */
static inline int net_ack_window_update(net_session_t *s, uint16_t seq) {
    if (!s->in_any) { s->seq_in = seq; s->in_bits = 0; s->in_any = 1; return 1; }
    if (net_seq_newer(seq, s->seq_in)) {
        const uint16_t d = (uint16_t)(seq - s->seq_in);
        s->lost += d - 1u;   /* the gap, given back when a late one lands in the window */
        s->in_bits = d > NET_ACK_BITS ? 0 : (uint16_t)(((uint32_t)s->in_bits << d) | (1u << (d - 1u)));   /* d = 16: the old seq_in is bit 15 */
        s->seq_in = seq;
        return 1;
    }
    const uint16_t d = (uint16_t)(s->seq_in - seq);
    if (d == 0 || (d <= NET_ACK_BITS && (s->in_bits & (1u << (d - 1u))))) { s->dup++; return 0; }
    if (d > NET_ACK_BITS) { s->late++; return 0; }
    s->in_bits |= (uint16_t)(1u << (d - 1u));
    if (s->lost) s->lost--;
    s->late++;   /* arrived out of order: counted, still used */
    return 1;
}

/* WELCOME (guest, joining): take the match, the join is done. */
static inline int net_rx_welcome(net_session_t *s, const uint8_t *b, unsigned n, uint32_t now) {
    if (n < (s->proto == NET_PROTO_LEGACY ? NET_WELCOME_LEGACY_BYTES : NET_WELCOME_BYTES)) return NET_RX_DROP;
    s->match.slot = b[0]; s->match.map = b[1]; s->match.gametype = b[2]; s->match.score = b[3];
    s->match.seed = net_get32(b + 4); s->match.map_crc = net_get32(b + 8);
    s->players = 2u; s->peer_link = 0; dce_memset(&s->peer, 0, sizeof s->peer);
    if (s->proto != NET_PROTO_LEGACY) {
        s->players = b[12]; s->peer_link = b[13]; s->peer.colour = b[14]; net_get_name(s->peer.name, b + 15);
    }
    s->state = NET_S_JOINED; s->t_ping = now;
    return NET_RX_CONTROL;
}

/* PONG: rtt = now - the ms we put in the PING; srtt moves 1/8 of the way to each sample (first sample taken whole), as TCP's srtt. */
static inline int net_rx_pong(net_session_t *s, const uint8_t *b, unsigned n, uint32_t now) {
    if (n < NET_PING_BYTES) return NET_RX_DROP;
    const uint32_t rtt = now - net_get32(b);
    if (rtt > NET_DROP_MS) return NET_RX_DROP;   /* an echo from the future (bad peer clock) or older than the drop timer: no sample. Else rtt fits a u16 (15000). */
    s->rtt = (uint16_t)rtt;
    s->srtt = s->srtt ? (uint16_t)(s->srtt + ((int)s->rtt - (int)s->srtt) / 8) : s->rtt;
    return NET_RX_CONTROL;
}

/* What an accepted packet of this kind does (the window has already moved). */
static inline int net_rx_dispatch(net_session_t *s, int k, const uint8_t *b, unsigned n, uint32_t now,
                                  int *kind, const uint8_t **data, unsigned *data_len, uint8_t *reply, unsigned *reply_len) {
    switch (k) {
    case NET_K_HELLO:   /* the joined guest again: its WELCOME was lost, send it again */
        *reply_len = net_session_welcome(s, reply);
        return NET_RX_CONTROL;
    case NET_K_WELCOME:
        return net_rx_welcome(s, b, n, now);
    case NET_K_REJECT:
        if (n < NET_REASON_BYTES) return NET_RX_DROP;
        s->state = NET_S_REFUSED; s->reason = b[0];
        return NET_RX_CONTROL;
    case NET_K_PING:   /* the echo goes back as the PONG payload */
        if (n < NET_PING_BYTES) return NET_RX_DROP;
        s->peer_clock_offset = (int32_t)(net_get32(b) + s->srtt / 2u - now);
        *reply_len = net_session_wrap(s, NET_K_PONG, b, NET_PING_BYTES, reply);
        return NET_RX_CONTROL;
    case NET_K_PONG:
        return net_rx_pong(s, b, n, now);
    case NET_K_BYE:
        s->state = NET_S_CLOSED; s->reason = n ? b[0] : NET_R_QUIT;
        return NET_RX_CONTROL;
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
    case NET_K_SNAP_MORE:
    case NET_K_RULES_MORE:
    case NET_K_ROSTER_MORE:
#endif
    case NET_K_INPUT: case NET_K_SNAP: case NET_K_PREGAME: case NET_K_DAMAGE: case NET_K_DAMAGE_ACK: case NET_K_ITEMS: case NET_K_ROSTER: case NET_K_RULES: case NET_K_BLAST:
        *kind = k; *data = b; *data_len = n;
        return NET_RX_DATA;
    default:
        return NET_RX_DROP;
    }
}

/* Feeds one datagram from ip:port. Returns NET_RX_DATA with *data / *data_len / *kind for INPUT / SNAP / PREGAME / DAMAGE / DAMAGE_ACK, NET_RX_CONTROL when the session used it, NET_RX_DROP else.
 * *reply_len > 0 when an answer is due to that sender (also for a REJECT to a stranger while a guest is joined). *data points into pkt. */
static inline int net_session_recv(net_session_t *s, const uint8_t *pkt, unsigned len, uint32_t ip, uint16_t port, uint32_t now,
                                   int *kind, const uint8_t **data, unsigned *data_len, uint8_t *reply, unsigned *reply_len) {
    *reply_len = 0; *data = 0; *data_len = 0; *kind = 0;
    const int k = net_pkt_kind(pkt, len);
    if (!k) return NET_RX_DROP;
    const uint16_t seq = net_get16(pkt + NET_O_SEQ);
    const uint8_t *b = pkt + NET_HDR_BYTES;
    const unsigned n = len - NET_HDR_BYTES;
    const uint8_t chan = pkt[NET_O_FLAGS];
    const int from_peer = net_from_peer(s, ip, port, chan);
    if (s->role == NET_ROLE_HOST && k == NET_K_HELLO && !from_peer) return net_host_join_request(s, seq, len, b, n, ip, port, chan, now, reply, reply_len);
    if (s->role == NET_ROLE_HOST && k == NET_K_HELLO && s->state == NET_S_JOINED && s->proto != NET_PROTO_LEGACY && n >= NET_HELLO_BYTES && net_get32(b + 19) != s->peer_nonce) {
        /* the joined guest started a new session (its link dropped and came back inside the 15 s drop timer): a new nonce, its seq restarted below the
         * window (dropped as late or dup at any distance). Take it as a new join (build check again, the window starts at this HELLO). */
        s->state = NET_S_WAITING;
        return net_host_join_request(s, seq, len, b, n, ip, port, chan, now, reply, reply_len);
    }
    if (!from_peer) return NET_RX_DROP;
    if (net_kind_needs_proto(k) && s->proto != NET_PROTO)
        return NET_RX_DROP;
    if (s->state != NET_S_JOINED && s->state != NET_S_JOINING) return NET_RX_DROP;   /* refused, lost, closed: nothing more */
    if (!net_kind_for(s->role, s->state, k)) return NET_RX_DROP;   /* checked before the window moves: a stray kind never shifts the acks */
    if (!net_ack_window_update(s, seq)) return NET_RX_DROP;
    s->t_rx = now; s->rx_pkts++; s->rx_bytes += len;
    return net_rx_dispatch(s, k, b, n, now, kind, data, data_len, reply, reply_len);
}

#endif
