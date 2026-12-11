/* See crossplay_warthog.h: one plain HTTP GET of the console game list. The socket discipline of crossplay_fetch.c (non-blocking connect, poll in 100 ms steps so a
 * cancel or the budget ends it, the DNS retry of net_dns_retry.h) without TLS: no mbedtls, no certificate, no seed, no clock. The reply goes through crossplay_http.c
 * (bounded headers, Content-Length or chunked) straight to the sink. KOS: its BSD socket layer (getaddrinfo, socket, connect, poll, send, recv), nothing by hand. */
#define _POSIX_C_SOURCE 200809L
#include "crossplay_warthog.h"
#include "directory_browser.h"
#include "net_dns_retry.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "../dce_mem.h"
#if defined(_arch_dreamcast)
#include <kos/thread.h>
#endif

typedef struct {
    const crossplay_fetch_t *f;
    uint32_t started, bytes;
} plain_t;

/* Halo: DCE DEPARTURE (her setup, b11 serial 2026-11-19: the list's refetches died in getaddrinfo, four tries, ms_dns about 1,790, after the first one had resolved): the
 * IPv4 address the host's NAME last resolved to in this session. Never a built-in address, never stored on a card or the disc: it exists only after a lookup by name has
 * worked, and every fetch still asks the name first (one try once an address is known: the lookup itself adds no retry wait; #462: a connect that fails at once is tried
 * again, the name asked again before each try, so with a dead resolver the worst case is about 3 x 1.79 s + 1.75 s = 7 s, inside the 30 s budget). The Host header stays the name.
 * A fetch that reaches no server at the kept address fails as before; the next lookup that works replaces it. One list worker at a time (crossplay_provider.c): no lock. */
static struct in_addr last_good;
static uint8_t have_last_good;

/* The one place the kept address is written: the first IPv4 result of a lookup that worked. 1 when `a` held one. */
static int keep_address(const struct addrinfo *a, struct sockaddr_in *to) {
    if (!a || a->ai_family != AF_INET || a->ai_addrlen < sizeof *to) return 0;
    struct sockaddr_in found;
    dce_memcpy(&found, a->ai_addr, sizeof found);   /* the resolver's buffer: copied, not cast (alignment) */
    last_good = found.sin_addr; have_last_good = 1;
    if (to) to->sin_addr = last_good;
    return 1;
}

static int active(const plain_t *s) {
    return !s->f->cancelled(s->f->context) && (uint32_t)(s->f->milliseconds(s->f->context) - s->started) < WARTHOG_FETCH_TIMEOUT_MS;
}
static int dns_go(void *context) { return active(context); }
static void dns_nap(unsigned ms) {
#if defined(_arch_dreamcast)
    thd_sleep((int)ms);
#else
    const struct timespec t = { (time_t)(ms / 1000u), (long)(ms % 1000u) * 1000000L };
    nanosleep(&t, NULL);
#endif
}
/* Waits until the socket is ready for `events`, in steps the cancel and the budget can end. 1 ready, 0 gave up. */
static int wait_io(int fd, short events, const plain_t *s) {
    while (active(s)) {
        struct pollfd p = { fd, events, 0 };
        const int r = poll(&p, 1, 100);
        if (r > 0) return 1;
        if (r < 0 && errno != EINTR) return 0;
    }
    return 0;
}
static int counted_sink(void *user, const void *data, size_t size) {
    plain_t *s = user;
    s->bytes += (uint32_t)size;
    return s->f->sink(s->f->sink_user, data, size);
}

int crossplay_http_get(const crossplay_fetch_t *f, crossplay_fetch_stats_t *stats) {
    if (!f || !stats || !f->cancelled || !f->milliseconds || !f->sink || !f->host || !f->path) return DB_ERR_CONFIG;
    dce_memset(stats, 0, sizeof *stats);
    plain_t s = { f, f->milliseconds(f->context), 0 };
    crossplay_http_t http;
    uint8_t input[1024];
    struct addrinfo *addresses = NULL;
    struct sockaddr_in to;
    int error = DB_ERR_NETWORK, fd = -1, r = 0;
    crossplay_http_init(&http, counted_sink, &s);
    if (!active(&s)) goto done;
    {
        struct addrinfo hints = {0};
        char port[8];
        snprintf(port, sizeof port, "%u", f->port ? f->port : WARTHOG_LIST_PORT);
        hints.ai_socktype = SOCK_STREAM; hints.ai_family = AF_INET;
        const uint32_t t = f->milliseconds(f->context);
        /* by name, every fetch; the retry wait of a fresh link (net_dns_retry.h) only while no address is known yet */
        r = have_last_good ? getaddrinfo(f->host, port, &hints, &addresses) : net_dns_lookup(getaddrinfo, f->host, port, &hints, &addresses, dns_go, &s, dns_nap, NULL);
        stats->ms_dns = f->milliseconds(f->context) - t;
        if (!active(&s)) goto done;
        dce_memset(&to, 0, sizeof to);
        to.sin_family = AF_INET;
        to.sin_port = htons((uint16_t)(f->port ? f->port : WARTHOG_LIST_PORT));
        if (!r && keep_address(addresses, &to)) {}
        else if (have_last_good) { stats->dns_fallback = 1; to.sin_addr = last_good; }
        else { error = DB_ERR_DNS; goto done; }   /* the name never resolved in this session: its own error number for the serial row */
    }
    /* #462 (b17, Flycast BBA 2026-11-21: link re-opened "up after 23 ms", XPLIST error=1 ms_dns=0 dns_fallback=1 ms_total=0): on a link that has just come up the first
     * connect can fail at once (no route / ARP yet) and the one lookup that stands in for the retry wait (last_good) cannot help. The connect is tried again on the same schedule
     * as the lookup (net_dns_retry.h: 250 / 500 / 1000 ms, NET_DNS_TRIES in all), the name is asked again between tries, cancel and the budget end the wait at once. Only a
     * failure before any byte was sent: a refused port costs the same 1.75 s. */
    static const unsigned short connect_backoff_ms[NET_DNS_TRIES - 1u] = { 250, 500, 1000 };
    for (unsigned attempt = 0;; attempt++) {
        int failed = 0;
        fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) { stats->err_no = (uint16_t)errno; goto done; }
        const int flags = fcntl(fd, F_GETFL, 0);
        if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) { stats->err_no = (uint16_t)errno; goto done; }
        r = connect(fd, (const struct sockaddr *)&to, sizeof to);
        if (r && errno != EINPROGRESS) { stats->err_no = (uint16_t)errno; failed = 1; }
        else if (r) {
            int socket_error = 0;
            socklen_t length = sizeof socket_error;
            if (!wait_io(fd, POLLOUT, &s)) goto done;
            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &socket_error, &length) || socket_error) { stats->err_no = (uint16_t)(socket_error ? socket_error : errno); failed = 1; }
        }
        if (!failed) break;
        close(fd); fd = -1;
        if (attempt + 1u >= NET_DNS_TRIES) goto done;
        for (unsigned waited = 0; waited < connect_backoff_ms[attempt]; waited += NET_DNS_NAP_MS) {
            if (!active(&s)) goto done;
            dns_nap(NET_DNS_NAP_MS);
        }
        if (!active(&s)) goto done;
        if (addresses) { freeaddrinfo(addresses); addresses = NULL; }
        {   /* the name again (a link that was not ready may resolve now): a new address replaces last_good, a failure keeps it */
            struct addrinfo hints = {0};
            char port[8];
            snprintf(port, sizeof port, "%u", f->port ? f->port : WARTHOG_LIST_PORT);
            hints.ai_socktype = SOCK_STREAM; hints.ai_family = AF_INET;
            if (!getaddrinfo(f->host, port, &hints, &addresses)) keep_address(addresses, &to);   /* dns_fallback stays as the first lookup set it: her row keeps the failed first lookup */
        }
    }
    {   /* Host and a fixed path only. No Connection: close: KOS can take an early FIN as the end of the stream (crossplay_fetch.c). */
        char message[192];
        const int length = snprintf(message, sizeof message,
            "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: HaloDCE\r\nAccept-Encoding: identity\r\n\r\n", f->path, f->host);
        error = DB_ERR_CONFIG;
        if (length < 0 || (size_t)length >= sizeof message) goto done;
        error = DB_ERR_NETWORK;
        for (size_t sent = 0; sent < (size_t)length;) {
            const ssize_t n = send(fd, message + sent, (size_t)length - sent, 0);
            if (n > 0) sent += (size_t)n;
            else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) { if (!wait_io(fd, POLLOUT, &s)) goto done; }
            else goto done;
        }
    }
    while (!crossplay_http_complete(&http)) {
        error = DB_ERR_NETWORK;
        if (!wait_io(fd, POLLIN, &s)) goto done;
        const ssize_t n = recv(fd, input, sizeof input, 0);
        if (n > 0) {
            const int code = crossplay_http_feed(&http, input, (size_t)n);
            if (code) { error = code == CH_ERR_STATUS ? DB_ERR_NETWORK : DB_ERR_PROTOCOL; goto done; }
        } else if (n == 0) goto done;   /* closed before the framed end */
        else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) goto done;
    }
    error = DB_ERR_NONE;
done:
    stats->ms_total = f->milliseconds(f->context) - s.started;
    stats->tls = r;   /* no TLS: the last socket call's result, for the XPLIST row */
    stats->status = http.status;
    stats->bytes = s.bytes;
    if (fd >= 0) close(fd);
    if (addresses) freeaddrinfo(addresses);
    return error;
}
