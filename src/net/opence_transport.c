/* SPDX-License-Identifier: AGPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "opence_transport.h"
#include "opence_distributed.h"
#include <errno.h>
#include <stdio.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include "../dce_mem.h"
#if defined(__DREAMCAST__)
#include <arch/timer.h>
#else
#include <time.h>
#endif

/* All wire offsets below: Chupathingy (pin 93e5a61c) source/networking/network_messages.c,
 * network_game_manager.h, network_client_manager.c:2902-2990 (add_advertised_game), :3205-3300 (idle_searching), :3376 (send_join_request) and
 * network_server_message_handler.c:2119-2200 (the advertisement answer). Search fields use data_encode -2;
 * advertisement is the native 276 B little-endian struct inside codec v1.
 */
static unsigned be16(const uint8_t *p) { return (unsigned)p[0] << 8 | p[1]; }
static unsigned le16(const uint8_t *p) { return (unsigned)p[1] << 8 | p[0]; }
static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static int elapsed(uint32_t now, uint32_t then, uint32_t duration) {
    return (uint32_t)(now - then) >= duration;
}
static int due(uint32_t now, uint32_t when) { return (int32_t)(now - when) >= 0; }
static void sockets_close(opence_transport_t *t) {
    if (t->tcp_fd >= 0) t->io->close(t->io_context, t->tcp_fd);
    if (t->udp_fd >= 0) t->io->close(t->io_context, t->udp_fd);
    t->tcp_fd = t->udp_fd = -1;
    dce_memset(t->tx, 0, sizeof t->tx); dce_memset(t->nonce, 0, sizeof t->nonce);
    t->tx_size = t->tx_used = 0;
    opence_dist_set_delta(0);   /* the unit-part layout of the host that was */
}
static int failed(opence_transport_t *t, unsigned error) {
    t->session_error = t->session->error;
    sockets_close(t); opence_session_close(t->session);
    t->phase = OPENCE_TRANSPORT_FAILED; t->error = (uint8_t)error; return -1;
}
void opence_transport_close(opence_transport_t *t) {
    if (!t || !t->io || t->polling) return;
    sockets_close(t); opence_session_close(t->session); t->phase = OPENCE_TRANSPORT_CLOSED;
}
int opence_transport_leave(opence_transport_t *t) {
    if (!t || !t->io || t->polling || t->phase != OPENCE_TRANSPORT_STREAM) return 1;
    if (!t->leave) {
        if (t->tx_size) {   /* a write still in the buffer (PRECACHE, SETTINGS, a slow line): drain it first, the lobby bounds the wait */
            (void)opence_transport_poll(t, NULL, NULL);
            if (t->phase != OPENCE_TRANSPORT_STREAM) return 1;
            if (t->tx_size) return 0;
        }
        if (!opence_transport_request(t, OPENCE_REQUEST_EXIT)) return 1;   /* the session refuses outside ADMITTED / LOBBY: nothing to send */
        t->leave = 1;
    }
    (void)opence_transport_poll(t, NULL, NULL);   /* writes the 8 bytes; a failed stream is a stream with nothing left to write */
    return t->phase != OPENCE_TRANSPORT_STREAM || !t->tx_size;
}
int opence_transport_init(opence_transport_t *t, opence_session_t *s,
                          const opence_transport_io_t *io, void *context,
                          const char *machine, const char *player,
                          void *workspace, size_t capacity) {
    const uint8_t empty_token[16] = {0};
    if (!t || !s || !io || !io->now_ms || !io->open_udp || !io->open_tcp ||
        !io->ready || !io->send || !io->recv || !io->close ||
        (!!workspace != !!capacity) || (workspace && capacity < OPENCE_TRANSPORT_UDP_BYTES)) return 0;
    dce_memset(t, 0, sizeof *t); t->tcp_fd = t->udp_fd = -1;
    t->session = s; t->io = io; t->io_context = context;
    t->udp_workspace = workspace; t->udp_capacity = capacity;
    if (!opence_session_init(s, machine, player, empty_token)) {
        t->phase = OPENCE_TRANSPORT_FAILED; t->error = OPENCE_TRANSPORT_ARGUMENT; return 0;
    }
    return 1;
}
int opence_transport_start(opence_transport_t *t, uint32_t ip, uint16_t port,
                           uint16_t local_port, const uint8_t nonce[8], uint32_t generation) {
    if (!t || !t->io || !nonce || t->phase != OPENCE_TRANSPORT_IDLE || !port ||
        !generation || !ip || ip == UINT32_MAX || (ip >> 28) >= 14) return 0;
    t->connection_generation = generation;
    t->server_ip = ip; t->server_port = port; dce_memcpy(t->nonce, nonce, 8);
    t->started = t->next_search = t->io->now_ms(t->io_context);
    t->udp_fd = t->io->open_udp(t->io_context, ip, port, local_port, &t->local_port);
    if (t->udp_fd < 0 || !t->local_port) return failed(t, OPENCE_TRANSPORT_SOCKET);
    t->phase = OPENCE_TRANSPORT_SEARCH; return 1;
}
static int terminated(const uint8_t *p, unsigned count, unsigned step) {
    for (unsigned i = 0; i < count; i += step)
        if (!p[i] && (step == 1 || !p[i + 1])) return 1;
    return 0;
}
static int advertisement(opence_transport_t *t, const uint8_t *p, unsigned n) {
    if (n != 280 || be16(p) != (280u << 4 | 12u) || p[2] != 1 || p[279] != 2 ||
        memcmp(p + 3, t->nonce, 8)) return 0;
    const uint8_t *a = p + 3;
    if (le16(a + 54) != 2 || /* the nonce proves the answer; a forwarded port may differ (Chupathingy network_client_message_handler.c:828-905, handle_message_server_game_advertise) */
        !(a[92] & 1) ||
        (a[92] & ~7u) || !(le16(a + 258) & 2) ||
        (le16(a + 248) != 0 && le16(a + 248) != 2) ||
        le16(a + 250) > 128 || le16(a + 252) > le16(a + 254) ||
        le16(a + 254) > 128 || /* the session holds the real roster to its own limit */
        !terminated(a + 58, 32, 2) || !terminated(a + 120, 128, 1)) return -1;
    /* A well formed answer from a host of another network version: its own refusal, so the screen can say whose disc to update.
     * 41 (stock OpenCE, legacy forms) is joined on broadband; a modem needs 42's compact forms. */
    const unsigned version = le16(a + 90);
    /* Chupathingy's Delta tag (docs/delta: the advertisement; DELTA_ADVERTISED_TAG_OFFSET 17 of the 26 reserved bytes, which start at a+90): 'D' 'L', 6 bytes,
     * a check 0xA5 xor the 8 before. A 42 WITH the tag is Chupathingy's 42 (12-byte header, 13,200 record); a 42 without it is the DCE fork (the official servers,
     * compact kinds 96..101, OPENCE_SESSION_NETWORK_DCE). 43 and 44 are Chupathingy's whatever they say. */
    uint8_t check = 0xA5u; for (unsigned i = 17; i < 25; i++) check ^= a[90 + i];
    const int tagged = a[90 + 17] == 'D' && a[90 + 18] == 'L' && a[90 + 25] == check;
    const int delta = (version >= OPENCE_SESSION_NETWORK_DELTA_FIRST && version <= OPENCE_SESSION_NETWORK_DELTA_NEWEST) ||
                      (version == OPENCE_SESSION_NETWORK_DCE && tagged);   /* broadband, like 41 */
    if (!delta && version != OPENCE_SESSION_NETWORK_DCE && version != OPENCE_SESSION_NETWORK_LEGACY) return -3;
    if ((delta || version == OPENCE_SESSION_NETWORK_LEGACY) && t->slow_line) return -3;   /* a modem needs the DCE compact forms */
    t->session->legacy = version == OPENCE_SESSION_NETWORK_LEGACY || delta; /* per connection: the world reads the forms this host sends */
    t->session->delta_version = delta ? (uint8_t)version : 0u;
    opence_dist_set_delta(delta ? version : 0u);
    t->session->epoch = 0;   /* a Delta client takes nothing of a host until its first boundary */
    t->session->host_version = (uint16_t)version; t->session->host_tagged = (uint8_t)tagged;
    t->session->host_dedicated = (uint8_t)((t->session->host_dedicated & 2u) | (version >= 39u && (a[92] & 4u) ? 1u : 0u));   /* L4: 0x04 means dedicated only from version 39 on; an older host's 0x04 is its old-layout Delta flag (Delta peer.md), never read as dedicated */
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    printf("XPADVERT version=%u flags=0x%02x tagged=%u delta=%u dedicated=%u\n", version, (unsigned)a[92], (unsigned)tagged, (unsigned)delta, (unsigned)(t->session->host_dedicated & 1u));   /* once per adopted advertisement: what E2 would read */
#endif
    t->session->player_cap = t->slow_line ? (uint8_t)OPENCE_XP_MODEM_PLAYERS : 0; /* a modem line carries two players */
    if (le16(a + 56) != 0) return -2; /* a well formed answer from a host whose game is already running */
    dce_memcpy(t->session->token, a + 260, 16); return 1;
}
int opence_transport_request(opence_transport_t *t, unsigned request) {
    if (!t || t->phase != OPENCE_TRANSPORT_STREAM || t->tx_size) return 0;
    size_t n = opence_session_prepare(t->session, request, t->tx, sizeof t->tx);
    if (!n) return 0;
    t->tx_size = (uint16_t)n; t->tx_used = 0; t->tx_session = 1;
    t->tx_started = t->io->now_ms(t->io_context); return 1;
}
/* Delta 42..44 receive: the host's 12-byte-header frame to the 8-byte one the world reads, in place (opence_dist_epoch_strip); 0 = nothing to hand on */
static int delta_take(opence_transport_t *t, opence_session_event_t *event, int stream) {
    int what = 0;
    const size_t n = opence_dist_epoch_strip((uint8_t *)(uintptr_t)event->frame, event->size, stream, &t->session->epoch, &what);
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    if (what == OPENCE_EPOCH_TAKEN) printf("XPEPOCH boundary taken epoch=%lu ver=%u\n", (unsigned long)t->session->epoch, (unsigned)t->session->delta_version);
#endif
    event->size = n;
    return n != 0;
}
static int game_frame(const void *frame, size_t n, size_t maximum) {
    if (!frame || n < 8 || n > maximum) return 0;
    unsigned header = be16(frame);
    return (header >> 4) == n && (header & 15u) == 8;
}
int opence_transport_reliable(opence_transport_t *t, const void *frame, size_t size) {
    if (!t || t->phase != OPENCE_TRANSPORT_STREAM || t->session->phase != OPENCE_LOADED ||
        t->tx_size || !game_frame(frame, size, sizeof t->tx)) return 0;
    if (t->session->delta_version) {   /* the 12-byte header with the client's epoch */
        size = opence_dist_epoch_stamp(frame, size, t->tx, sizeof t->tx, t->session->epoch);
        if (!size) return 0;
    } else dce_memcpy(t->tx, frame, size);
    t->tx_size = (uint16_t)size; t->tx_used = 0;
    t->tx_session = 0; t->tx_revision = t->session->revision;
    t->tx_started = t->io->now_ms(t->io_context); return 1;
}
/* A Delta client's datagram: the 12-byte header's own copy. Out of line, so the 1.2 KB sits on the stack only while a Delta host is joined (a stock / DCE datagram's frame stays as it was). */
static int __attribute__((noinline)) datagram_stamped(opence_transport_t *t, const void *frame, size_t size) {
    uint8_t wide[OPENCE_TRANSPORT_UDP_BYTES + 4];
    size = opence_dist_epoch_stamp(frame, size, wide, sizeof wide, t->session->epoch);
    if (!size) return 0;
    int n = t->io->send(t->io_context, t->udp_fd, wide, size);
    if (n == -2) return 0;
    if (n < 0 || (size_t)n != size) return failed(t, OPENCE_TRANSPORT_SOCKET);
    t->sent_bytes += (uint32_t)n; return 1;
}
int opence_transport_datagram(opence_transport_t *t, const void *frame, size_t size) {
    if (!t || t->polling || t->phase != OPENCE_TRANSPORT_STREAM ||
        t->session->phase != OPENCE_LOADED || !game_frame(frame, size, 1200)) return 0;
    if (t->session->delta_version) return datagram_stamped(t, frame, size);
    int n = t->io->send(t->io_context, t->udp_fd, frame, size);
    if (n == -2) return 0;
    if (n < 0 || (size_t)n != size) return failed(t, OPENCE_TRANSPORT_SOCKET);
    t->sent_bytes += (uint32_t)n; return 1;
}

static int poll_inner(opence_transport_t *t, opence_transport_callback_t callback, void *context) {
    uint32_t poll_start = t->io->now_ms(t->io_context);
    unsigned calls = 0, bytes = 0, events = 0;
    while (calls < OPENCE_TRANSPORT_IO_BUDGET && bytes < OPENCE_TRANSPORT_BYTE_BUDGET &&
           events < OPENCE_TRANSPORT_EVENT_BUDGET) {
        const uint32_t slow = t->slow_line ? 4u : 1u; /* a modem carries the same stream at about 3 KB/s */
        uint32_t now = t->io->now_ms(t->io_context);
        if (elapsed(now, poll_start, OPENCE_TRANSPORT_TIME_BUDGET_MS)) break;
        if (!t->session->settings_valid && elapsed(now, t->started, 10000u * slow))
            return failed(t, OPENCE_TRANSPORT_TIMEOUT);
        if (t->phase == OPENCE_TRANSPORT_SEARCH) {
            if (elapsed(now, t->started, 3000u * slow)) return failed(t, OPENCE_TRANSPORT_TIMEOUT);
            if (t->searches < 3 && due(now, t->next_search)) {
                uint8_t search[16] = {0};
                put16(search, 16u << 4 | 12u); search[2] = 1;
                put16(search + 3, t->local_port); put16(search + 5, 2);
                dce_memcpy(search + 7, t->nonce, 8);
                int n = t->io->send(t->io_context, t->udp_fd, search, sizeof search); calls++;
                if (n == -2) break;
                if (n != 16) return failed(t, OPENCE_TRANSPORT_SOCKET);
                t->sent_bytes += 16; t->searches++; t->next_search = now + 500;
                if (calls >= OPENCE_TRANSPORT_IO_BUDGET) break;
            }
            /* No TCP exists yet, so borrowing frame cannot invalidate session data. */
            int n = t->io->recv(t->io_context, t->udp_fd, t->session->frame, 281); calls++;
            if (n == -2) break;
            if (n < 0) return failed(t, OPENCE_TRANSPORT_SOCKET);
            bytes += (unsigned)n; t->received_bytes += (unsigned)n;
            int valid = advertisement(t, t->session->frame, (unsigned)n);
            if (valid == -2) return failed(t, OPENCE_TRANSPORT_IN_GAME);
            if (valid == -3) return failed(t, OPENCE_TRANSPORT_VERSION);
            if (valid < 0) return failed(t, OPENCE_TRANSPORT_PROTOCOL);
            if (!valid) { t->ignored_datagrams++; continue; }
            t->tcp_fd = t->io->open_tcp(t->io_context, t->server_ip, t->server_port);
            if (t->tcp_fd < 0) return failed(t, OPENCE_TRANSPORT_SOCKET);
            t->phase = OPENCE_TRANSPORT_CONNECT; break;
        }
        if (t->phase == OPENCE_TRANSPORT_CONNECT) {
            int ready = t->io->ready(t->io_context, t->tcp_fd); calls++;
            if (ready < 0) return failed(t, OPENCE_TRANSPORT_SOCKET);
            if (!ready) break;
            t->phase = OPENCE_TRANSPORT_STREAM; t->last_receive = now;
            if (!opence_transport_request(t, OPENCE_REQUEST_JOIN)) return failed(t, OPENCE_TRANSPORT_SESSION);
            continue;
        }
        if (t->phase != OPENCE_TRANSPORT_STREAM) break;
        if (elapsed(now, t->last_receive, 30000)) return failed(t, OPENCE_TRANSPORT_TIMEOUT);
        if (t->session->used && elapsed(now, t->frame_started, 3000u * slow)) return failed(t, OPENCE_TRANSPORT_TIMEOUT);
        if (t->tx_size) {
            if (elapsed(now, t->tx_started, 3000u * slow)) return failed(t, OPENCE_TRANSPORT_TIMEOUT);
            if (!t->tx_session && (t->session->phase != OPENCE_LOADED ||
                t->tx_revision != t->session->revision)) return failed(t, OPENCE_TRANSPORT_STALE);
            if (t->tx_session && t->session->prepared != OPENCE_REQUEST_JOIN + 1 &&
                t->session->prepared != OPENCE_REQUEST_EXIT + 1 &&
                t->session->prepared_revision != t->session->revision) return failed(t, OPENCE_TRANSPORT_STALE);
            int n = t->io->send(t->io_context, t->tcp_fd, t->tx + t->tx_used, t->tx_size - t->tx_used);
            calls++;
            if (n != -2) {
                if (n <= 0 || (unsigned)n > (unsigned)(t->tx_size - t->tx_used)) return failed(t, OPENCE_TRANSPORT_SOCKET);
                t->tx_used += (uint16_t)n; t->sent_bytes += (unsigned)n;
                if (t->tx_used == t->tx_size) {
                    if (t->tx_session && !opence_session_sent(t->session)) return failed(t, OPENCE_TRANSPORT_STALE);
                    dce_memset(t->tx, 0, sizeof t->tx); t->tx_size = t->tx_used = 0;
                }
            }
            if (calls >= OPENCE_TRANSPORT_IO_BUDGET) break;
        }
        uint8_t read_buffer[128];
        unsigned need = t->session->used < 2 ? 2u - t->session->used :
            (unsigned)t->session->frame_size - t->session->used;
        if (need > sizeof read_buffer) need = sizeof read_buffer;
        if (need > OPENCE_TRANSPORT_BYTE_BUDGET - bytes) need = OPENCE_TRANSPORT_BYTE_BUDGET - bytes;
        int n = t->io->recv(t->io_context, t->tcp_fd, read_buffer, need); calls++;
        if (n < 0 && n != -2) return failed(t, OPENCE_TRANSPORT_SOCKET);
        if (!n) return failed(t, OPENCE_TRANSPORT_PEER_CLOSED);
        if (n > 0) {
            if ((unsigned)n > need) return failed(t, OPENCE_TRANSPORT_SOCKET);
            if (!t->session->used) t->frame_started = now;
            bytes += (unsigned)n; t->received_bytes += (unsigned)n; t->last_receive = now;
            size_t consumed = 0; opence_session_event_t event;
            int result = opence_session_feed(t->session, read_buffer, (size_t)n, &consumed, &event);
            if (result < 0 || consumed != (size_t)n) return failed(t, OPENCE_TRANSPORT_SESSION);
            if (result) {
                if (event.kind == OPENCE_EVENT_ACCEPTED && !opence_transport_request(t, OPENCE_REQUEST_SETTINGS))
                    return failed(t, OPENCE_TRANSPORT_SESSION);
                if (event.kind == OPENCE_EVENT_DISTRIBUTED && t->session->delta_version && !delta_take(t, &event, 1)) {
                    t->ignored_datagrams++; continue;   /* a boundary, another epoch, a kind not played */
                }
                if (callback) callback(context, OPENCE_TRANSPORT_TCP, &event);
                events++;
                if (event.kind == OPENCE_EVENT_REJECTED || event.kind == OPENCE_EVENT_CLOSED) {
                    sockets_close(t); t->phase = OPENCE_TRANSPORT_CLOSED; break;
                }
            }
        }
        /* Keep partial TCP independent from UDP. Shared caller scratch is never
         * session.frame. No UDP input/output before actual load acknowledgement.
         * Native host learns client UDP return port from the first real loaded
         * input (server_message_handler.c:1560-1682); do not invent one here. */
        if (t->session->phase == OPENCE_LOADED && t->udp_workspace &&
            calls < OPENCE_TRANSPORT_IO_BUDGET && events < OPENCE_TRANSPORT_EVENT_BUDGET &&
            bytes + OPENCE_TRANSPORT_UDP_BYTES <= OPENCE_TRANSPORT_BYTE_BUDGET) {
            int count = t->io->recv(t->io_context, t->udp_fd, t->udp_workspace, OPENCE_TRANSPORT_UDP_BYTES); calls++;
            if (count < 0 && count != -2) return failed(t, OPENCE_TRANSPORT_SOCKET);
            if (count >= 0) {
                bytes += (unsigned)count; t->received_bytes += (unsigned)count;
                if (game_frame(t->udp_workspace, (size_t)count, 1200)) {
                    opence_session_event_t event = {OPENCE_EVENT_DISTRIBUTED, 0, t->udp_workspace, (size_t)count};
                    t->last_receive = now;
                    if (!t->session->delta_version || delta_take(t, &event, 0)) {
                        if (callback) callback(context, OPENCE_TRANSPORT_UDP, &event);
                        events++;
                    } else t->ignored_datagrams++;
                } else t->ignored_datagrams++;
            }
            if (n == -2 && count == -2) break;
        } else if (n == -2) break;
    }
    return (int)events;
}
int opence_transport_poll(opence_transport_t *t, opence_transport_callback_t callback, void *context) {
    if (!t || !t->io || t->polling) return -1;
    if (t->phase == OPENCE_TRANSPORT_FAILED) return -1;
    if (t->phase == OPENCE_TRANSPORT_IDLE || t->phase == OPENCE_TRANSPORT_CLOSED) return 0;
    t->polling = 1; int result = poll_inner(t, callback, context); t->polling = 0; return result;
}

/* KOS pattern: src/net/net_kos.c socket/bind/fcntl; existing link owns init/PPP.
 * KOS kernel/net/net_tcp.c allocates 2*65535 on connect. Setting buffers BEFORE
 * connect leaks preallocated buffers in that implementation; only shrink after
 * POLLOUT + getpeername was tried and broke the stream; buffers stay at default.
 * KOS SO_ERROR is unimplemented: use peer address and writable/reset poll flags.
 * UDP kernel queues and TCP close/TIME_WAIT lifetime remain external RAM costs.
 */
static uint32_t socket_now(void *context) {
    (void)context;
#if defined(__DREAMCAST__)
    return (uint32_t)(timer_us_gettime64() / 1000u);
#else
    struct timespec ts; if (clock_gettime(CLOCK_MONOTONIC, &ts)) return 0;
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (unsigned long)ts.tv_nsec / 1000000u);
#endif
}
static int nonblock(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    return flags < 0 ? -1 : fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}
static struct sockaddr_in address(uint32_t ip, uint16_t port) {
    struct sockaddr_in a; dce_memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(ip); a.sin_port = htons(port); return a;
}
static int socket_udp(void *context, uint32_t ip, uint16_t port, uint16_t local_port, uint16_t *bound) {
    (void)context;
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (fd < 0) return -1;
    struct sockaddr_in a = address(INADDR_ANY, local_port); socklen_t len = sizeof a;
    if (nonblock(fd) || bind(fd, (struct sockaddr *)&a, sizeof a) ||
        getsockname(fd, (struct sockaddr *)&a, &len)) { close(fd); return -1; }
    *bound = ntohs(a.sin_port); a = address(ip, port);
    if (connect(fd, (struct sockaddr *)&a, sizeof a)) { close(fd); return -1; }
    return fd;
}
static int socket_tcp(void *context, uint32_t ip, uint16_t port) {
    (void)context;
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); if (fd < 0) return -1;
    if (nonblock(fd)) { close(fd); return -1; }
    struct sockaddr_in a = address(ip, port);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) && errno != EINPROGRESS && errno != EWOULDBLOCK) {
        close(fd); return -1;
    }
    return fd;
}
static int socket_ready(void *context, int fd) {
    (void)context;
    struct pollfd p = {fd, POLLOUT, 0}; int n = poll(&p, 1, 0);
    if (n < 0) return errno == EINTR ? 0 : -1;
    if (!n) return 0;
    if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) return -1;
    if (!(p.revents & POLLOUT)) return 0;
    /* KOS getpeername truncates and fails unless the buffer is larger than sockaddr_in. */
    struct sockaddr_storage peer; socklen_t length = sizeof peer;
    if (getpeername(fd, (struct sockaddr *)&peer, &length)) return -1;
    /* No buffer shrink here: on KOS, shrinking after connect fed the session zero bytes (Flycast, direct join). Default buffers cost about 131 KB while the socket lives. */
    return 1;
}
static int socket_send(void *context, int fd, const void *data, size_t size) {
    (void)context;
#if defined(MSG_NOSIGNAL)
    int flags = MSG_NOSIGNAL;
#else
    int flags = 0; /* KOS does not deliver SIGPIPE for TCP writes. */
#endif
    int n = (int)send(fd, data, size, flags);
    return n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? -2 : n;
}
static int socket_recv(void *context, int fd, void *data, size_t size) {
    (void)context; int n = (int)recv(fd, data, size, 0);
    return n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? -2 : n;
}
static void socket_close(void *context, int fd) { (void)context; close(fd); }
const opence_transport_io_t *opence_transport_socket_io(void) {
    static const opence_transport_io_t io = {socket_now, socket_udp, socket_tcp,
        socket_ready, socket_send, socket_recv, socket_close};
    return &io;
}
