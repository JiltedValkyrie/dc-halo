/* Host driver of the console game list's real fetch: plain sockets (src/net/crossplay_plain.c) into the list reader (src/net/crossplay_warthog.c).
 * usage: crossplay_plain_host HOST PORT PATH [FETCHES]
 * One line a fetch: the fetch's error number, the HTTP status, the body size, what the reader made of it, whether the session's last good address stood in for the name.
 * Local servers only (tests/test_crossplay_public.py PlainHttp). */
#include "net/crossplay_warthog.h"
#include "net/crossplay_limits.h"
#include "net/directory_browser.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#ifdef DNS_GOOD
/* Built with -Dgetaddrinfo=flaky_getaddrinfo: the name resolves DNS_GOOD times, then every lookup fails (her setup, b11 serial 2026-11-19: the refetches died in
 * getaddrinfo after the first success). */
#include <netdb.h>
#undef getaddrinfo
extern int getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **);
static unsigned dns_calls, dns_good_left = DNS_GOOD;
int flaky_getaddrinfo(const char *host, const char *port, const struct addrinfo *hints, struct addrinfo **out) {
    dns_calls++;
    if (!dns_good_left) { *out = NULL; return EAI_AGAIN; }
    dns_good_left--;
    return getaddrinfo(host, port, hints, out);
}
#endif

static int never(void *c) { (void)c; return 0; }
static uint32_t ms(void *c) {
    struct timespec t;
    (void)c;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u);
}
static crossplay_warthog_t list;
static crossplay_row_t rows[WARTHOG_GAMES_MAX];
static int sink(void *u, const void *d, size_t n) { (void)u; return crossplay_warthog_feed(&list, d, n) != CP_OK; }
int main(int argc, char **argv) {
    if (argc < 4) return 2;
    const int fetches = argc > 4 ? atoi(argv[4]) : 1;
    for (int k = 0; k < fetches; k++) {
        crossplay_warthog_init(&list, rows, WARTHOG_GAMES_MAX, 1, crossplay_limits());
        const crossplay_fetch_t fetch = { NULL, never, ms, NULL, argv[1], argv[3], (uint16_t)atoi(argv[2]), NULL, 0, sink, NULL };
        crossplay_fetch_stats_t s;
        const int error = crossplay_http_get(&fetch, &s);
        printf("error=%d http=%u bytes=%u finish=%d lines=%u kept=%u dns_fallback=%u\n", error, s.status, (unsigned)s.bytes, crossplay_warthog_finish(&list), list.c.lines, list.c.count,
               (unsigned)s.dns_fallback);
    }
#ifdef DNS_GOOD
    printf("dns_calls=%u\n", dns_calls);
#endif
    return 0;
}
