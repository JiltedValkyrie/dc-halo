/* SPDX-License-Identifier: GPL-3.0-or-later */
/* KOS owner of the invite tunnel: one worker, one mutex, heap only while a route lives.
 * The worker resolves fixed servers, then steps xp_tunnel every 10 ms until stopped. Signalling
 * drains inside xp_step once the host is reached, before any match load. Never through the DCE relay. */
#include "xp_route.h"
#include "../net.h"
#include "directory_platform.h"
#include "crossplay_provider.h"
#include "monocypher.h"
#include <kos.h>
#include <arch/timer.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../dce_mem.h"

typedef struct {
    xp_tunnel_t tunnel;
    mutex_t lock;
    kthread_t *thread;
    uint8_t seed[64];
    uint32_t counter;
    volatile uint8_t stop, done, state, failure;
    uint8_t brokers_listed;   /* the XPROUTE rows: how many brokers the worker tried to resolve */
    char invite[XP_INVITE_TEXT + 1];
} route_t;
static route_t *route;

static uint32_t k_now(void *c) { (void)c; return (uint32_t)timer_ms_gettime64(); }
/* VMU-seeded local entropy, stretched by HMAC with a counter. */
static void k_random(void *c, void *out, size_t n) {
    route_t *r = c; uint8_t *p = out;
    while (n) {
        uint8_t block[32]; size_t take = n < 32 ? n : 32; uint32_t k = ++r->counter;
        xp_hmac(r->seed, sizeof r->seed, &k, sizeof k, block);
        dce_memcpy(p, block, take); p += take; n -= take;
    }
}
static uint32_t k_lan(void *c) {
    netif_t *d = net_default_dev; uint32_t ip; (void)c;
    if (!d) return 0;
    dce_memcpy(&ip, d->ip_addr, 4);
    return ip;
}
static int nonblock(int fd) { int f = fcntl(fd, F_GETFL, 0); return f < 0 ? -1 : fcntl(fd, F_SETFL, f | O_NONBLOCK); }
static int k_uopen(void *c, uint16_t *port) {
    route_t *r = c; int s = socket(AF_INET, SOCK_DGRAM, 0), tries;
    if (s < 0) return -1;
    for (tries = 0; tries < 8; tries++) {
        struct sockaddr_in a; uint16_t pick; socklen_t l = sizeof a;
        k_random(r, &pick, 2);
        dce_memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((uint16_t)(20000u + pick % 40000u));
        if (!bind(s, (struct sockaddr *)&a, sizeof a) && !getsockname(s, (struct sockaddr *)&a, &l) && !nonblock(s)) { *port = a.sin_port; return s; }
    }
    close(s);
    return -1;
}
static int k_usend(void *c, int fd, uint32_t ip, uint16_t port, const void *d, size_t n) {
    struct sockaddr_in a; (void)c;
    dce_memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_addr.s_addr = ip; a.sin_port = port;
    return (int)sendto(fd, d, n, 0, (struct sockaddr *)&a, sizeof a);
}
static int k_urecv(void *c, int fd, void *d, size_t cap, uint32_t *ip, uint16_t *port) {
    struct sockaddr_in a; socklen_t l = sizeof a; int n = (int)recvfrom(fd, d, cap, 0, (struct sockaddr *)&a, &l); (void)c;
    if (n < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? -2 : -1;
    *ip = a.sin_addr.s_addr; *port = a.sin_port;
    return n;
}
static int k_topen(void *c, uint32_t ip, uint16_t port) {
    struct sockaddr_in a; int s = socket(AF_INET, SOCK_STREAM, 0), receive = 2048, sending = 1024; (void)c;
    if (s < 0) return -1;
    /* Small buffers before connect: the default peak is 2 x 65,535 B a socket. */
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, &receive, sizeof receive);
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, &sending, sizeof sending);
    dce_memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_addr.s_addr = ip; a.sin_port = port;
    if (nonblock(s) || (connect(s, (struct sockaddr *)&a, sizeof a) && errno != EINPROGRESS && errno != EAGAIN)) { close(s); return -1; }
    return s;
}
static int k_tready(void *c, int fd) {
    struct pollfd p = {fd, POLLOUT, 0}; int n = poll(&p, 1, 0); (void)c;
    if (n < 0) return errno == EINTR ? 0 : -1;
    if (!n) return 0;
    if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) return -1;
    /* KOS poll reports no write space until the connection is up; its getpeername refuses a buffer of exactly sockaddr_in. */
    return (p.revents & POLLOUT) ? 1 : 0;
}
static int k_tsend(void *c, int fd, const void *d, size_t n) { int r = (int)send(fd, d, n, 0); (void)c; return r < 0 ? (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? -2 : -1) : r; }
static int k_trecv(void *c, int fd, void *d, size_t n) { int r = (int)recv(fd, d, n, 0); (void)c; return r < 0 ? (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? -2 : -1) : r; }
static void k_close(void *c, int fd) { (void)c; close(fd); }
static const xp_io_t k_io = {k_now, k_random, k_lan, k_uopen, k_usend, k_urecv, k_topen, k_tready, k_tsend, k_trecv, k_close};

/* Fixed public services; never from a list row. Worker only. Our own query:
 * on Flycast getaddrinfo handed each name the previous name's address (seen 2026-11-06),
 * and it has no id check. A reply counts only with this query's id and name. */
static int lookup(route_t *r, const char *host, uint16_t port, xp_endpoint_t *out) {
    uint8_t q[128], a[512]; size_t size; int s, tries, ok = 0; struct sockaddr_in to; uint32_t ip = 0, id = 0;
    netif_t *nif = net_default_dev;
    if (r->stop || !nif) return 0;
    k_random(r, &id, sizeof id);
    if (!(size = xp_dns_query(q, sizeof q, host, (uint16_t)id))) return 0;
    if ((s = socket(AF_INET, SOCK_DGRAM, 0)) < 0) return 0;
    dce_memset(&to, 0, sizeof to); to.sin_family = AF_INET; to.sin_port = htons(53);
    dce_memcpy(&to.sin_addr.s_addr, nif->dns, 4);
    if (nonblock(s)) { close(s); return 0; }
    for (tries = 0; tries < 3 && !ok && !r->stop; tries++) {
        uint32_t t0 = k_now(NULL);
        sendto(s, q, size, 0, (struct sockaddr *)&to, sizeof to);
        while (!ok && !r->stop && k_now(NULL) - t0 < 1000u) {
            int n = (int)recv(s, a, sizeof a, 0);
            if (n > 0) ok = xp_dns_answer(a, (size_t)n, q, size, &ip);
            else thd_sleep(10);
        }
    }
    close(s);
    if (ok) { out->ip = ip; out->port = htons(port); }
    return ok;
}
static void report(const route_t *r, const char *what) {
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    printf("XPROUTE %s state=%u fail=%s in=%lu out=%lu in_b=%lu out_b=%lu heap=%lu ms=%lu lan=%s mapped=%s brokers=%u/%u bfail=%u stun=%u/%u answered=%u\n", what, (unsigned)r->state, xp_failure_text(r->failure),
        (unsigned long)r->tunnel.packets_in, (unsigned long)r->tunnel.packets_out, (unsigned long)r->tunnel.bytes_in, (unsigned long)r->tunnel.bytes_out,
        (unsigned long)directory_platform_heap_free(), (unsigned long)k_now(NULL), xp_address_class_name(r->tunnel.lan_class), xp_address_class_name(r->tunnel.mapped_class),
        (unsigned)r->tunnel.broker_n, (unsigned)r->brokers_listed, (unsigned)r->tunnel.broker_bad, (unsigned)r->tunnel.stun_ok, (unsigned)r->tunnel.stun_n, (unsigned)r->tunnel.answered);
#else
    (void)r; (void)what;
#endif
}
/* Segments of 1,200 B: about a second of a 33.6k line. The one rate an unmodified host obeys. */
#define XP_MODEM_RECEIVE_WINDOW 3
static void *worker(void *arg) {
    route_t *r = arg; xp_servers_t s; uint32_t utc; unsigned reported = XP_IDLE;
    /* Web image: our broker only, which the gateway answers for; the public ones stay out of a guest's reach there (no lookup, no link). */
#ifdef XP_OWN_BROKER_HOST
    static const char *const brokers[] = {XP_OWN_BROKER_HOST};
#else
    static const char *const brokers[XP_MAX_ENDPOINTS] = {"mqtt.chupathingy.org", "broker.emqx.io", "test.mosquitto.org"};
#endif
    unsigned i;
    dce_memset(&s, 0, sizeof s);
    r->brokers_listed = (uint8_t)(sizeof brokers / sizeof *brokers);
    /* #423: the VMU seed when there is one, else the list's local HKDF seed (a console with no DCE enrollment can join too): the session's ephemeral key and nonces come from it. */
    if (crossplay_platform_seed(NULL, r->seed, &utc)) { r->failure = XP_FAIL_ENTROPY; r->state = XP_FAILED; report(r, "seed"); goto wait; }
    {   /* #423 (Parity): key the stretch with the invite (it carries the host's key hash), so two sessions never share a stream and a table made ahead does not fit */
        uint8_t msg[XP_INVITE_TEXT + 1], fresh[64];
        dce_memcpy(msg, r->invite, XP_INVITE_TEXT);
        for (i = 0; i < 2; i++) { msg[XP_INVITE_TEXT] = (uint8_t)i; xp_hmac(r->seed, sizeof r->seed, msg, sizeof msg, fresh + 32 * i); }
        dce_memcpy(r->seed, fresh, sizeof r->seed);
        crypto_wipe(fresh, sizeof fresh);
    }
    for (i = 0; i < sizeof brokers / sizeof *brokers && i < XP_MAX_ENDPOINTS; i++) if (lookup(r, brokers[i], 1883, &s.brokers[s.broker_count])) s.broker_count++;
    if (lookup(r, "stun.cloudflare.com", 3478, &s.stun[s.stun_count])) s.stun_count++;
    if (lookup(r, "stun.l.google.com", 19302, &s.stun[s.stun_count])) s.stun_count++;
    if (r->stop) goto wait;
    /* XP_TEST_INVITE_HOOK */
    mutex_lock(&r->lock);
    if (xp_begin(&r->tunnel, &k_io, r, r->invite, &s)) { r->failure = r->tunnel.failure; r->state = XP_FAILED; }
    else if (net_link_type() == NET_LINK_MODEM) r->tunnel.stream_window = XP_MODEM_RECEIVE_WINDOW;
    mutex_unlock(&r->lock);
    report(r, "begin");
    while (!r->stop && r->state != XP_FAILED) {
        mutex_lock(&r->lock);
        r->state = (uint8_t)xp_step(&r->tunnel); r->failure = r->tunnel.failure;
        mutex_unlock(&r->lock);
        if (r->state != reported) { reported = r->state; report(r, "state"); }
        thd_sleep(10);
    }
wait:
    while (!r->stop) thd_sleep(20);
    mutex_lock(&r->lock);
    report(r, "end");
    if (r->tunnel.io) xp_end(&r->tunnel);
    mutex_unlock(&r->lock);
    crypto_wipe(r->seed, sizeof r->seed);
    r->done = 1;
    return NULL;
}
int xp_route_start(const char *invite) {
    uint8_t h[XP_HASH_BYTES], t[XP_TOKEN_BYTES]; route_t *r;
    kthread_attr_t attr = { .create_detached = false, .stack_size = 16 * 1024, .prio = PRIO_DEFAULT, .label = "xproute" };
    if (route && !xp_route_drained()) return -1;   /* a route abandoned by a forced close is reaped here once its worker has ended */
    if (route || !xp_invite_parse(invite, h, t)) return -1;
    if (!(r = calloc(1, sizeof *r))) return -1;
    mutex_init(&r->lock, MUTEX_TYPE_NORMAL);
    dce_memcpy(r->invite, invite, XP_INVITE_TEXT);
    crossplay_platform_entropy_note();   /* #423: the player's JOIN press is a point in time the local seed folds in */
    r->state = XP_REACHING;
    r->tunnel.udp_fd = -1;
    r->thread = thd_create_ex(&attr, worker, r);
    if (!r->thread) { mutex_destroy(&r->lock); free(r); return -1; }
    route = r;
    return 0;
}
int xp_route_state(void) { return route ? route->state : XP_IDLE; }
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
size_t xp_route_stream_diag(char *out, size_t cap) {
    route_t *r = route; size_t n;
    if (!r || !out || !cap) return 0;
    mutex_lock(&r->lock); n = xp_stream_diag(&r->tunnel, out, cap); mutex_unlock(&r->lock);
    return n;
}
#endif
unsigned xp_route_failure(void) { return route ? route->failure : XP_FAIL_NONE; }
void xp_route_stop(void) { if (route) route->stop = 1; }
int xp_route_drained(void) {
    if (!route) return 1;
    if (!route->done) { route->stop = 1; return 0; }
    thd_join(route->thread, NULL);
    mutex_destroy(&route->lock);
    crypto_wipe(route->invite, sizeof route->invite);
    free(route); route = NULL;
    return 1;
}
/* Transport side. Game thread; each call holds the lock briefly. */
#define LOCKED(failed, expr) do { route_t *r = route; int v_; if (!r) return failed; mutex_lock(&r->lock); v_ = (expr); mutex_unlock(&r->lock); return v_; } while (0)
static uint32_t t_now(void *c) { (void)c; return k_now(NULL); }
static int t_udp(void *c, uint32_t ip, uint16_t port, uint16_t local, uint16_t *bound) { (void)c; LOCKED(-1, xp_open_udp(&r->tunnel, ip, port, local, bound)); }
static int t_tcp(void *c, uint32_t ip, uint16_t port) { (void)c; LOCKED(-1, xp_open_tcp(&r->tunnel, ip, port)); }
static int t_ready(void *c, int fd) { (void)c; LOCKED(-1, xp_ready(&r->tunnel, fd)); }
static int t_send(void *c, int fd, const void *d, size_t n) { (void)c; LOCKED(-1, xp_send(&r->tunnel, fd, d, n)); }
static int t_recv(void *c, int fd, void *d, size_t n) { (void)c; LOCKED(-1, xp_recv(&r->tunnel, fd, d, n)); }
static void t_close(void *c, int fd) { route_t *r = route; (void)c; if (!r) return; mutex_lock(&r->lock); xp_close_fd(&r->tunnel, fd); mutex_unlock(&r->lock); }
const opence_transport_io_t *xp_route_io(void) {
    static const opence_transport_io_t io = {t_now, t_udp, t_tcp, t_ready, t_send, t_recv, t_close};
    return &io;
}
