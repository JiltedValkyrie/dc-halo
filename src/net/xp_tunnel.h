/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Invite tunnel joiner, under opence_transport_io_t. Linked only with MP_CHUPATHINGY=1.
 * Written for this repo; interoperates with ChupathingyCE a693af69 port/linux/src/p2p.c,
 * p2p_signal.c, p2p_crypto.c (GPL-3.0-or-later), whose wire format and key derivation it
 * follows. Treated as derived: docs/archive/multiplayer/CROSSPLAY_LICENCES.md.
 *
 * One host peer, one stream, no relay, no hosting. A route is bound to the selected row's
 * invite: the host's key must hash to the invite, and every packet must be sealed by the session.
 * Knows nothing of rosters or player slots, so hostless hosts use the same route.
 *
 * Not thread safe: caller holds its lock around every call (xp_route_kos.c).
 */
#ifndef DCE_XP_TUNNEL_H
#define DCE_XP_TUNNEL_H
#include <stddef.h>
#include <stdint.h>

#define XP_INVITE_TEXT 64u
#define XP_HASH_BYTES 16u
#define XP_TOKEN_BYTES 16u
#define XP_MAX_ENDPOINTS 3u
#define XP_MAX_STUN 2u
#define XP_MAX_CANDIDATES 4u
#define XP_GAME_PORT 5150u
#define XP_CLIENT_PORT 5151u
#define XP_ROUTE_IP 0x64400001u /* internal route name, never sent or dialled */
#define XP_STREAM_RING 8192u
#define XP_DATAGRAM_RING 6144u

enum xp_state { XP_IDLE, XP_REACHING, XP_CONNECTED, XP_FAILED };
enum xp_failure { XP_FAIL_NONE, XP_FAIL_INVITE, XP_FAIL_MEMORY, XP_FAIL_SOCKET,
    XP_FAIL_NO_BROKER, XP_FAIL_NO_ANSWER, XP_FAIL_NAT, XP_FAIL_LOST, XP_FAIL_HOST_LEFT, XP_FAIL_ENTROPY };

/* Addresses and ports are network order, as in sockaddr_in. All non-blocking.
 * udp_recv/tcp_recv/tcp_send: -2 would block, -1 failed, >=0 bytes. tcp_ready: 1, 0, -1. */
typedef struct {
    uint32_t (*now_ms)(void *);
    void (*random)(void *, void *, size_t);
    uint32_t (*local_ip)(void *);
    int (*udp_open)(void *, uint16_t *port);
    int (*udp_send)(void *, int fd, uint32_t ip, uint16_t port, const void *, size_t);
    int (*udp_recv)(void *, int fd, void *, size_t, uint32_t *ip, uint16_t *port);
    int (*tcp_open)(void *, uint32_t ip, uint16_t port);
    int (*tcp_ready)(void *, int fd);
    int (*tcp_send)(void *, int fd, const void *, size_t);
    int (*tcp_recv)(void *, int fd, void *, size_t);
    void (*close)(void *, int fd);
} xp_io_t;

typedef struct { uint32_t ip; uint16_t port; } xp_endpoint_t;
/* Fixed lists, resolved beforehand by the caller. Never from a catalog row. */
typedef struct {
    xp_endpoint_t brokers[XP_MAX_ENDPOINTS], stun[XP_MAX_STUN];
    uint8_t broker_count, stun_count;
} xp_servers_t;

typedef struct xp_signal xp_signal_t;
struct IKCPCB;
typedef struct {
    const xp_io_t *io;
    void *ctx;
    xp_signal_t *signal;            /* heap, freed once connected */
    struct IKCPCB *kcp;             /* heap, grows with traffic */
    uint8_t host_hash[XP_HASH_BYTES], host_id[6], id[6];
    uint8_t send_key[32], receive_key[32];
    uint64_t send_counter, receive_highest, receive_window;
    xp_endpoint_t candidates[XP_MAX_CANDIDATES], endpoint;
    uint8_t lan_class, mapped_class;   /* xp_address_class of this console's own address and of the first STUN-mapped one (the XPROUTE rows: no address is printed) */
    uint8_t broker_n, broker_bad, stun_n, stun_ok;   /* the XPROUTE rows (D4): brokers / STUN servers resolved, broker connects that failed (saturating), STUN answers with a usable address */
    uint32_t started, offered, heard, sent, endpoint_heard, kcp_conv, packets_in, packets_out;
    uint32_t stream_head, stream_used, gram_head, gram_used, bytes_in, bytes_out;
    uint32_t stat_recv_calls, stat_recv_bytes, stat_kcp_in, stat_kcp_bad, stat_flow_break, stat_gram_drop; /* DCESTREAM diagnostics */
    uint16_t local_port, game_port_be;
    int udp_fd;
    uint8_t candidate_count, state, failure, answered, stream_window;
    uint8_t stream_open, stream_remote_closed, stream_local_closed, udp_open;
    uint8_t stream[XP_STREAM_RING], gram[XP_DATAGRAM_RING];
} xp_tunnel_t;

/* 1 = lower-case 64 hex: 16 B key hash, 16 B token. Locked or other forms refused. */
size_t xp_dns_query(uint8_t *out, size_t cap, const char *host, uint16_t id);
int xp_dns_answer(const uint8_t *reply, size_t size, const uint8_t *query, size_t query_size, uint32_t *ip);
int xp_invite_parse(const char *text, uint8_t hash[XP_HASH_BYTES], uint8_t token[XP_TOKEN_BYTES]);
int xp_begin(xp_tunnel_t *, const xp_io_t *, void *ctx, const char *invite, const xp_servers_t *);
/* One bounded pass; call about every 10 ms. Returns xp_state. */
int xp_step(xp_tunnel_t *);
/* Says goodbye if connected, closes all sockets, frees all heap. Safe to repeat. */
void xp_end(xp_tunnel_t *);

/* opence_transport_io_t shape. fd 1 = stream, 2 = datagrams. */
int xp_open_udp(xp_tunnel_t *, uint32_t ip, uint16_t port, uint16_t local_port, uint16_t *bound);
int xp_open_tcp(xp_tunnel_t *, uint32_t ip, uint16_t port);
int xp_ready(xp_tunnel_t *, int fd);
int xp_send(xp_tunnel_t *, int fd, const void *, size_t);
int xp_recv(xp_tunnel_t *, int fd, void *, size_t);
void xp_close_fd(xp_tunnel_t *, int fd);
/* One text row of the stream's state (KCP and rings): the console's DCESTREAM diagnostic. Returns the bytes written. */
size_t xp_stream_diag(const xp_tunnel_t *, char *out, size_t cap);

/* Primitives, shared with host tests. */
void xp_sha256(const void *, size_t, uint8_t out[32]);
void xp_hmac(const uint8_t *key, size_t key_size, const void *, size_t, uint8_t out[32]);
size_t xp_aead_seal(const uint8_t key[32], const uint8_t nonce[12], const void *ad, size_t ad_size,
                    const void *plain, size_t size, uint8_t *sealed);
int xp_aead_open(const uint8_t key[32], const uint8_t nonce[12], const void *ad, size_t ad_size,
                 const uint8_t *sealed, size_t size, uint8_t *plain);
const char *xp_failure_text(unsigned failure);
/* What kind of IPv4 address (network order) this is, for the serial rows: no number leaves the console. A carrier's NAT (100.64.0.0/10) reads as a data-centre / VPN address to
 * some hosts' filters (OpenCE dedicated servers refuse them, halo_join_reasons.h JOIN_REASON_NO_VPN); a hotspot's own LAN address is private. */
enum { XP_ADDR_NONE, XP_ADDR_PRIVATE, XP_ADDR_CARRIER, XP_ADDR_PUBLIC, XP_ADDR_OTHER };
unsigned xp_address_class(uint32_t ip);
const char *xp_address_class_name(unsigned address_class);
#endif
