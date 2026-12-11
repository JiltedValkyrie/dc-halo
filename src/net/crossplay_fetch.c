/* See crossplay_fetch.h. Same TLS profile and socket discipline as directory_https,
 * without its signed-reply parts. Certificate time is always checked here. */
#define _POSIX_C_SOURCE 200809L
#include "crossplay_fetch.h"
#include "directory_browser.h"
#include "net_dns_retry.h"
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "../dce_mem.h"
#if defined(_arch_dreamcast)
#include <kos/thread.h>
#endif
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/platform.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"

typedef struct {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
    mbedtls_x509_crt ca;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    crossplay_http_t http;
    uint8_t seed[64], input[1024];
    unsigned seed_available;
    uint32_t bytes;
    crossplay_sink_fn sink;
    void *sink_user;
} session_t;

/* Peak of what TLS holds; the session itself is added by the caller. No other
 * worker runs while CROSSPLAY is on (one provider, one job), so the hook is private. */
static uint32_t tls_live, tls_peak;
static void *counted_calloc(size_t n, size_t size) {
    void *p = calloc(n, size);
    if (p) { tls_live += (uint32_t)malloc_usable_size(p); if (tls_live > tls_peak) tls_peak = tls_live; }
    return p;
}
static void counted_free(void *p) {
    if (p) tls_live -= (uint32_t)malloc_usable_size(p);
    free(p);
}

static int entropy_source(void *context, unsigned char *out, size_t n, size_t *written) {
    session_t *s = context;
    *written = 0;
    if (!s->seed_available || n < sizeof s->seed) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    dce_memcpy(out, s->seed, sizeof s->seed);
    *written = sizeof s->seed;
    s->seed_available = 0;
    mbedtls_platform_zeroize(s->seed, sizeof s->seed);
    return 0;
}
static int send_bytes(void *context, const unsigned char *p, size_t n) {
    ssize_t r = send(*(int *)context, p, n, 0);
    if (r >= 0) return (int)r;
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}
static int recv_bytes(void *context, unsigned char *p, size_t n) {
    ssize_t r = recv(*(int *)context, p, n, 0);
    if (r >= 0) return (int)r;
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? MBEDTLS_ERR_SSL_WANT_READ : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}
static int active(const crossplay_fetch_t *f, uint32_t started) {
    return !f->cancelled(f->context) && (uint32_t)(f->milliseconds(f->context) - started) < CROSSPLAY_FETCH_TIMEOUT_MS;
}
/* The DNS retry's wait (net_dns_retry.h): this worker sleeps, the game thread never runs a fetch. */
typedef struct { const crossplay_fetch_t *f; uint32_t started; } dns_wait_t;
static int dns_go(void *context) { const dns_wait_t *d = context; return active(d->f, d->started); }
static void dns_nap(unsigned ms) {
#if defined(_arch_dreamcast)
    thd_sleep((int)ms);
#else
    const struct timespec t = { (time_t)(ms / 1000u), (long)(ms % 1000u) * 1000000L };
    nanosleep(&t, NULL);
#endif
}
static int wait_io(int fd, int code, const crossplay_fetch_t *f, uint32_t started) {
    if (code != MBEDTLS_ERR_SSL_WANT_READ && code != MBEDTLS_ERR_SSL_WANT_WRITE) return 0;
    struct pollfd p = { fd, code == MBEDTLS_ERR_SSL_WANT_READ ? POLLIN : POLLOUT, 0 };
    return active(f, started) && poll(&p, 1, 100) >= 0;
}
static int counted_sink(void *user, const void *data, size_t size) {
    session_t *s = user;
    s->bytes += (uint32_t)size;
    return s->sink(s->sink_user, data, size);
}

int crossplay_https_get(const crossplay_fetch_t *f, crossplay_fetch_stats_t *stats) {
    if (!f || !stats || !f->cancelled || !f->milliseconds || !f->seed || !f->sink || !f->host || !f->path) return DB_ERR_CONFIG;
    dce_memset(stats, 0, sizeof *stats);
    if (!f->ca || !f->ca_size) return DB_ERR_CA;
    tls_live = tls_peak = 0;
    mbedtls_platform_set_calloc_free(counted_calloc, counted_free);
    session_t *s = calloc(1, sizeof *s);
    if (!s) { mbedtls_platform_set_calloc_free(calloc, free); return DB_ERR_MEMORY; }
    mbedtls_ssl_init(&s->ssl); mbedtls_ssl_config_init(&s->config); mbedtls_x509_crt_init(&s->ca);
    mbedtls_entropy_init(&s->entropy); mbedtls_ctr_drbg_init(&s->drbg);
    s->sink = f->sink; s->sink_user = f->sink_user;
    crossplay_http_init(&s->http, counted_sink, s);
    int error, fd = -1, r = 0;
    struct addrinfo *addresses = NULL;
    uint32_t utc = 0, t;
    const uint32_t started = f->milliseconds(f->context);

    error = f->seed(f->context, s->seed, &utc);
    if (error) goto done;
    if (!utc) { error = DB_ERR_CLOCK; goto done; }
    s->seed_available = 1;
    error = DB_ERR_CA;
    if ((r = mbedtls_x509_crt_parse_der(&s->ca, f->ca, f->ca_size))) goto done;
    error = DB_ERR_ENTROPY;
    if ((r = mbedtls_entropy_add_source(&s->entropy, entropy_source, s, 32, MBEDTLS_ENTROPY_SOURCE_STRONG))) goto done;
    if ((r = mbedtls_ctr_drbg_seed(&s->drbg, mbedtls_entropy_func, &s->entropy, (const unsigned char *)"HaloDCE public list", 19))) goto done;
    error = DB_ERR_CONFIG;
    if ((r = mbedtls_ssl_config_defaults(&s->config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT))) goto done;
    mbedtls_ssl_conf_authmode(&s->config, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&s->config, &s->ca, NULL);
    mbedtls_ssl_conf_rng(&s->config, mbedtls_ctr_drbg_random, &s->drbg);
    if ((r = mbedtls_ssl_setup(&s->ssl, &s->config)) || (r = mbedtls_ssl_set_hostname(&s->ssl, f->host))) goto done;

    error = DB_ERR_NETWORK;
    if (!active(f, started)) goto done;
    {
        struct addrinfo hints = {0};
        char port[8];
        snprintf(port, sizeof port, "%u", f->port ? f->port : 443u);
        hints.ai_socktype = SOCK_STREAM; hints.ai_family = AF_INET;
        t = f->milliseconds(f->context);
        dns_wait_t wait = { f, started };   /* a link that just came up may not resolve yet: tried again, bounded; #338: blocking, it cannot be cut off at the budget (each try is the stack's own resolver); this is the worker thread, the budget is checked again right after, stats->ms_dns says what it took */
        r = net_dns_lookup(getaddrinfo, f->host, port, &hints, &addresses, dns_go, &wait, dns_nap, NULL);
        stats->ms_dns = f->milliseconds(f->context) - t;
        if (r || !active(f, started)) goto done;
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
        while (active(f, started)) {
            struct pollfd p = { fd, POLLOUT, 0 };
            r = poll(&p, 1, 100);
            if (r < 0 && errno == EINTR) continue;
            if (r < 0) goto done;
            if (r) break;
        }
        if (!active(f, started) || getsockopt(fd, SOL_SOCKET, SO_ERROR, &socket_error, &length) || socket_error) goto done;
    }
    mbedtls_ssl_set_bio(&s->ssl, &fd, send_bytes, recv_bytes, NULL);
    t = f->milliseconds(f->context);
    while ((r = mbedtls_ssl_handshake(&s->ssl)) != 0) {
        if (wait_io(fd, r, f, started)) continue;
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) { error = DB_ERR_NETWORK; goto done; }
        error = DB_ERR_VERIFY;
        if (r == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) {
            const uint32_t flags = mbedtls_ssl_get_verify_result(&s->ssl);
            /* Only a time complaint: the clock is the thing to fix. The chain still failed. */
            if (flags && !(flags & ~(uint32_t)(MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE))) error = DB_ERR_CLOCK;
        }
        goto done;
    }
    stats->ms_handshake = f->milliseconds(f->context) - t;
    error = DB_ERR_VERIFY;
    if (mbedtls_ssl_get_verify_result(&s->ssl)) goto done;

    {   /* Host and a fixed path only. No Connection: close: KOS can take an early FIN as the end of the stream. */
        char message[256];
        const int length = snprintf(message, sizeof message,
            "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: HaloDCE\r\nAccept-Encoding: identity\r\n\r\n", f->path, f->host);
        error = DB_ERR_CONFIG;
        if (length < 0 || (size_t)length >= sizeof message) goto done;
        error = DB_ERR_NETWORK;
        for (size_t sent = 0; sent < (size_t)length;) {
            if (!active(f, started)) goto done;
            r = mbedtls_ssl_write(&s->ssl, (const unsigned char *)message + sent, (size_t)length - sent);
            if (r > 0) sent += (size_t)r;
            else if (!wait_io(fd, r, f, started)) goto done;
        }
    }
    while (!crossplay_http_complete(&s->http)) {
        error = DB_ERR_NETWORK;
        if (!active(f, started)) goto done;
        r = mbedtls_ssl_read(&s->ssl, s->input, sizeof s->input);
        if (r > 0) {
            const int http = crossplay_http_feed(&s->http, s->input, (size_t)r);
            if (http) { error = http == CH_ERR_STATUS ? DB_ERR_NETWORK : DB_ERR_PROTOCOL; goto done; }
        } else if (!wait_io(fd, r, f, started)) goto done; /* includes close before the framed end */
    }
    error = DB_ERR_NONE;
done:
    stats->ms_total = f->milliseconds(f->context) - started;
    stats->tls = r;
    stats->status = s->http.status;
    stats->bytes = s->bytes;
    if (fd >= 0) close(fd);
    if (addresses) freeaddrinfo(addresses);
    mbedtls_ssl_free(&s->ssl); mbedtls_ssl_config_free(&s->config); mbedtls_x509_crt_free(&s->ca);
    mbedtls_ctr_drbg_free(&s->drbg); mbedtls_entropy_free(&s->entropy);
    stats->tls_peak = tls_peak + (uint32_t)sizeof *s;
    mbedtls_platform_set_calloc_free(calloc, free);
    mbedtls_platform_zeroize(s, sizeof *s);
    free(s);
    return error;
}
