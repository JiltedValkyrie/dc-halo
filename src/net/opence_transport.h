/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Native OpenCE v42 socket owner, linked only by explicit MP_OPENCE=1.
 * Wire contract: Chupathingy (pin 93e5a61c) source/networking/network_client_manager.c (search/join: add_advertised_game :2902, idle_searching :3205,
 * send_join_request :3376), network_server_message_handler.c (advertisement and UDP return address: handle_message_client_broadcast_game_search :2119),
 * network_connection.c (nonblocking reliable/datagram connection).
 * Uses an already-up link; never initializes/dials/stops the shared network.
 */
#ifndef DCE_OPENCE_TRANSPORT_H
#define DCE_OPENCE_TRANSPORT_H
#include "opence_session.h"
#include "../dce_mem.h"

#define OPENCE_TRANSPORT_TX_BYTES 760u /* the client build message: 756 B */
#define OPENCE_TRANSPORT_UDP_BYTES 1201u /* native 1200 B cap + truncation sentinel */
#define OPENCE_TRANSPORT_STORAGE_MAX 1050u
#define OPENCE_TRANSPORT_IO_BUDGET 16u
#define OPENCE_TRANSPORT_BYTE_BUDGET 2048u /* receive bytes per poll */
#define OPENCE_TRANSPORT_EVENT_BUDGET 4u
#define OPENCE_TRANSPORT_TIME_BUDGET_MS 2u

enum opence_transport_phase { OPENCE_TRANSPORT_IDLE, OPENCE_TRANSPORT_SEARCH,
    OPENCE_TRANSPORT_CONNECT, OPENCE_TRANSPORT_STREAM, OPENCE_TRANSPORT_CLOSED,
    OPENCE_TRANSPORT_FAILED };
enum opence_transport_error { OPENCE_TRANSPORT_OK, OPENCE_TRANSPORT_ARGUMENT,
    OPENCE_TRANSPORT_SOCKET, OPENCE_TRANSPORT_TIMEOUT, OPENCE_TRANSPORT_PROTOCOL,
    OPENCE_TRANSPORT_SESSION, OPENCE_TRANSPORT_STALE, OPENCE_TRANSPORT_PEER_CLOSED, OPENCE_TRANSPORT_IN_GAME,
    OPENCE_TRANSPORT_VERSION /* v42: the host answers in another network version */ };
enum opence_transport_medium { OPENCE_TRANSPORT_TCP, OPENCE_TRANSPORT_UDP };

/* Explicit POSIX test seam, also used by the real KOS/POSIX backend below.
 * open_udp binds local_port (zero allowed), then connects to exactly ip:port;
 * it returns the actual bound port. open_tcp starts a NONBLOCKING connect.
 * ready: 1 connected, 0 pending, -1 failed. send/recv: -2 would-block/interrupted,
 * -1 failure, >=0 byte count. recv zero means EOF for TCP, empty packet for UDP.
 * Backend operations must not wait. IP is host-order IPv4; no DNS/broadcast.
 * Caller keeps ops and context alive until close. No callback re-entry.
 */
typedef struct {
    uint32_t (*now_ms)(void *context);
    int (*open_udp)(void *context, uint32_t ip, uint16_t port,
                    uint16_t local_port, uint16_t *bound_port);
    int (*open_tcp)(void *context, uint32_t ip, uint16_t port);
    int (*ready)(void *context, int fd);
    int (*send)(void *context, int fd, const void *data, size_t size);
    int (*recv)(void *context, int fd, void *data, size_t size);
    void (*close)(void *context, int fd);
} opence_transport_io_t;

typedef struct {
    opence_session_t *session;
    const opence_transport_io_t *io;
    void *io_context;
    uint8_t *udp_workspace;
    size_t udp_capacity;
    uint8_t tx[OPENCE_TRANSPORT_TX_BYTES], nonce[8];
    uint32_t server_ip, started, next_search, tx_started, last_receive, frame_started, tx_revision;
    uint32_t received_bytes, sent_bytes, ignored_datagrams;
    uint32_t connection_generation; /* caller-owned monotonic admission identity */
    uint16_t server_port, local_port, tx_size, tx_used;
    int tcp_fd, udp_fd;
    uint8_t phase, error, searches, tx_session, polling, session_error, slow_line, leave;   /* leave: 0 not asked, 1 packet 18 queued (opence_transport_leave) */
} opence_transport_t;

typedef void (*opence_transport_callback_t)(void *context, unsigned medium,
                                           const opence_session_event_t *event);
/* All event bytes are borrowed until callback return. Callback must not poll,
 * reset, free state, or close it. It may queue a session request. No tick filter
 * lives here: equal host ticks and full salted IDs remain visible to consumers.
 * Initialize fresh storage or a previously closed instance, never a live one.
 * External session and optional UDP workspace must outlive the transport.
 * Nonce is caller-generated per attempt; not a host-authentication credential.
 */
int opence_transport_init(opence_transport_t *t, opence_session_t *session,
                          const opence_transport_io_t *io, void *io_context,
                          const char *machine, const char *player,
                          void *udp_workspace, size_t udp_capacity);
int opence_transport_start(opence_transport_t *t, uint32_t ip, uint16_t port,
                           uint16_t local_udp_port, const uint8_t nonce[8],
                           uint32_t connection_generation);
/* Caller advances nonzero connection_generation for EACH new admission and
 * retains its counter outside resettable session/transport storage. Revision
 * alone cannot distinguish a stale load ticket from a different connection.
 */
/* Cooperative budget excludes callback/backend execution time. Caller invokes
 * during lobby, loading and match; no timer thread or blocking wait is owned.
 * Policy: discovery3 s/3 sends, admission10 s, partial frame/write3 s, idle30 s.
 * These deliberately bounded spike deadlines are not native gameplay timers.
 */
int opence_transport_poll(opence_transport_t *t, opence_transport_callback_t callback,
                          void *callback_context);
int opence_transport_request(opence_transport_t *t, unsigned request);
/* These accept already-encoded native type-2 frames (header type bits 0b10,
 * shifted into low nibble 8 with flags0) only after real LOADED. Caller first
 * validates direction/transport/kind using the distributed codec; this layer
 * checks outer framing only and does not accept/apply gameplay semantics.
 * Reliable bytes are retained across partial writes; UDP is one bounded attempt
 * (1 sent, 0 backpressure, -1 failure). Neither API invents ready/input/ticks.
 */
int opence_transport_reliable(opence_transport_t *t, const void *frame, size_t size);
int opence_transport_datagram(opence_transport_t *t, const void *frame, size_t size);
void opence_transport_close(opence_transport_t *t);
/* D1/O4 (legacy lobby wire packet 18, graceful exit from the pregame lobby): queues the exit once and pushes it out, bounded by the caller's own wait. Source: Chupathingy's server
 * handler names the message (network_server_message_handler.c:471-474 payload, :3070-3122 handler, in the port copy); docs/archive/multiplayer/DELTA_SPEC_PIN.md:14 lists "18 exit" but
 * gives no source for the number; the number 18 and the 8-byte frame are Chupathingy's: port/linux/network_format.txt "enum _message_client_graceful_game_exit_pregame 18" and "size
 * message_client_graceful_game_exit_pregame 0x04" (pin 93e5a61c), 4 payload bytes + 4 of frame; checked by tests/test_delta_wire.py. Returns 1 = done, nothing more to wait for: the exit is out, or there is none to send (the transport is not in the stream: idle, searching,
 * connecting, closed, failed; the session is not admitted / in the lobby; or this is called from inside a poll). 0 = still writing: an earlier write is still draining (the exit is
 * queued once it is out) or the exit is going out; call again, then close. The close itself still sends nothing. */
int opence_transport_leave(opence_transport_t *t);
const opence_transport_io_t *opence_transport_socket_io(void);

/* Adapter storage is bounded; kernel socket queues are NOT included here.
 * Current KOS TCP connect peak: 2*65535 B, then 4096+2048 B after connection.
 * KOS UDP queue is currently uncapped. Neither figure is a SH4 heap acceptance.
 */
/* Modem crossplay profile, kept in macros so the .c files stay line-for-line the same and the
 * off build is identical. A modem tells the host once per match, as soon as the session is
 * loaded and its object-set request (ready) has gone, as a stock client does: the host forgets
 * a machine's build when its first ready arrives. A client build record whose mods name dce-modem,
 * which only the official server reads (an unmodified host stores and logs the text).
 * 12+16+144+64+512 B, all fixed. The flag clears whenever the session leaves LOADED, so the
 * next match on the same lobby tells the host again (it forgets builds between games). */
#if defined(DCE_XP_MODEM_PROFILE) && DCE_XP_MODEM_PROFILE
#define OPENCE_XP_MODEM_LOBBY_FIELDS uint8_t modem_told;
#define OPENCE_XP_MODEM_LOBBY_TELL(l) do { \
    if ((l)->session.phase != OPENCE_LOADED) (l)->modem_told = 0; \
    else if ((l)->transport.slow_line && (l)->probe_ready && !(l)->modem_told) { \
        uint8_t told_[8 + 748] = {0}; \
        dce_memcpy(told_ + 8, "15", 2); dce_memcpy(told_ + 8 + 12, "dce", 3); \
        dce_memcpy(told_ + 8 + 12 + 16 + 144 + 64, "dce-modem", 9); \
        size_t n_ = opence_dist_frame(told_, sizeof told_, OPENCE_DIST_CLIENT_BUILD, 1, (l)->probe_tick, told_ + 8, 748, \
            OPENCE_DIST_TCP, OPENCE_DIST_FROM_CLIENT); \
        if (n_ && opence_transport_reliable(&(l)->transport, told_, n_) > 0) (l)->modem_told = 1; \
    } } while (0)
#else
#define OPENCE_XP_MODEM_LOBBY_FIELDS
#define OPENCE_XP_MODEM_LOBBY_TELL(l) do { } while (0)
#endif
_Static_assert(sizeof(opence_transport_t) <= OPENCE_TRANSPORT_STORAGE_MAX,
               "OpenCE transport exceeds reserved control budget");
#endif
