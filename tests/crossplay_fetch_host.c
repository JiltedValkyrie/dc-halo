/* Host driver of the real HTTPS path: mbed TLS, sockets, certificate checks.
 * usage: crossplay_fetch_host HOST PORT PATH CA.der [noseed|noclock]
 * Prints error number and body size; the list reader is fed when the body parses. */
#include "net/crossplay_catalog.h"
#include "net/crossplay_fetch.h"
#include "net/directory_browser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef DNS_FLAKY
/* Built with -Dgetaddrinfo=flaky_getaddrinfo: the fetch's lookup fails DNS_FLAKY times (as on a link that just came up, hardware
 * 2026-11-10), then the real resolver answers. */
#include <netdb.h>
#undef getaddrinfo
extern int getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **);
static unsigned dns_calls, dns_fail_left = DNS_FLAKY;
int flaky_getaddrinfo(const char *host, const char *port, const struct addrinfo *hints, struct addrinfo **out) {
    dns_calls++;
    if (dns_fail_left) { dns_fail_left--; return EAI_AGAIN; }
    return getaddrinfo(host, port, hints, out);
}
#endif

static const char *mode = "";
static int never(void *c) { (void)c; return 0; }
static uint32_t ms(void *c) {
    struct timespec t;
    (void)c;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u);
}
static int seed(void *c, uint8_t out[64], uint32_t *utc) {
    (void)c;
    if (!strcmp(mode, "noseed")) return DB_ERR_ENTROPY;
    if (!strcmp(mode, "noclock")) { *utc = 0; return DB_ERR_NONE; }
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f || fread(out, 1, 64, f) != 64) return DB_ERR_ENTROPY;
    fclose(f);
    *utc = (uint32_t)time(NULL);
    return DB_ERR_NONE;
}
static crossplay_catalog_t catalog;
static crossplay_row_t rows[CROSSPLAY_SCAN_MAX];
static int sink(void *u, const void *d, size_t n) { (void)u; return crossplay_catalog_feed(&catalog, d, n) != CP_OK; }
int main(int argc, char **argv) {
    if (argc < 5) return 2;
    if (argc > 5) mode = argv[5];
    static uint8_t ca[4096];
    size_t ca_size = 0;
    FILE *f = fopen(argv[4], "rb");
    if (f) { ca_size = fread(ca, 1, sizeof ca, f); fclose(f); }
    crossplay_catalog_init(&catalog, rows, CROSSPLAY_SCAN_MAX, 0, crossplay_limits());
    const crossplay_fetch_t fetch = { NULL, never, ms, seed, argv[1], argv[3], (uint16_t)atoi(argv[2]), ca, ca_size, sink, NULL };
    crossplay_fetch_stats_t s;
    const int error = crossplay_https_get(&fetch, &s);
    printf("error=%d http=%u tls=%d bytes=%u ms_hs=%u ms_total=%u tls_peak=%u lines=%u kept=%u\n",
           error, s.status, s.tls, s.bytes, s.ms_handshake, s.ms_total, s.tls_peak, catalog.lines, catalog.count);
#ifdef DNS_FLAKY
    printf("dns_calls=%u ms_dns=%u\n", dns_calls, s.ms_dns);
#endif
    return 0;
}
