/* See crossplay_warthog.h: one plain HTTP GET of the console game list. The socket discipline of crossplay_fetch.c (non-blocking connect, poll in 100 ms steps so a
 * cancel or the budget ends it, the DNS retry of net_dns_retry.h) without TLS: no mbedtls, no certificate, no seed, no clock. The reply goes through crossplay_http.c
 * (bounded headers, Content-Length or chunked) straight to the sink. KOS: its BSD socket layer (getaddrinfo, socket, connect, poll, send, recv), nothing by hand. */
#define _POSIX_C_SOURCE 200809L
#include "crossplay_warthog.h"
#include "directory_browser.h"
#include "net_dns_retry.h"
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#if defined(_arch_dreamcast)
#include <kos/thread.h>
#endif

typedef struct {
    const crossplay_fetch_t *f;
    uint32_t started, bytes;
} plain_t;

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
    memset(stats, 0, sizeof *stats);
    plain_t s = { f, f->milliseconds(f->context), 0 };
    crossplay_http_t http;
    uint8_t input[1024];
    struct addrinfo *addresses = NULL;
    int error = DB_ERR_NETWORK, fd = -1, r = 0;
    crossplay_http_init(&http, counted_sink, &s);
    if (!active(&s)) goto done;
    {
        struct addrinfo hints = {0};
        char port[8];
        snprintf(port, sizeof port, "%u", f->port ? f->port : WARTHOG_LIST_PORT);
        hints.ai_socktype = SOCK_STREAM; hints.ai_family = AF_INET;
        const uint32_t t = f->milliseconds(f->context);
        r = net_dns_lookup(getaddrinfo, f->host, port, &hints, &addresses, dns_go, &s, dns_nap, NULL);   /* by name, every fetch: never a stored address */
        stats->ms_dns = f->milliseconds(f->context) - t;
        if (r || !addresses || !active(&s)) goto done;
    }
    fd = socket(addresses->ai_family, addresses->ai_socktype, addresses->ai_protocol);
    if (fd < 0) goto done;
    {
        const int flags = fcntl(fd, F_GETFL, 0);
        if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) goto done;
    }
    r = connect(fd, addresses->ai_addr, addresses->ai_addrlen);
    if (r && errno != EINPROGRESS) goto done;
    if (r) {
        int socket_error = 0;
        socklen_t length = sizeof socket_error;
        if (!wait_io(fd, POLLOUT, &s) || getsockopt(fd, SOL_SOCKET, SO_ERROR, &socket_error, &length) || socket_error) goto done;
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
