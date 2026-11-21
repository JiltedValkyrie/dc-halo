/* Worker only. One anonymous HTTPS GET of the public game list. Authenticated by
 * the certificate chain and hostname only; no fallback. This is a separate path from
 * directory_https: a signed directory reply never passes through here, and no key,
 * token or account is ever sent. Returns DB_ERR_*. */
#ifndef DCE_CROSSPLAY_FETCH_H
#define DCE_CROSSPLAY_FETCH_H
#include <stddef.h>
#include <stdint.h>
#include "crossplay_http.h"
#define CROSSPLAY_LIST_HOST "stats.chupathingy.org"
#define CROSSPLAY_LIST_PATH "/v1/games.txt?fields=24&coop=1"
#define CROSSPLAY_FETCH_TIMEOUT_MS 60000u /* whole fetch; a 33.6k modem needs well over DCE's 30 s budget's margin */
typedef struct {
    void *context;
    int (*cancelled)(void *);
    uint32_t (*milliseconds)(void *);
    int (*seed)(void *, uint8_t[64], uint32_t *utc);
    const char *host, *path; /* CROSSPLAY_LIST_*; tests aim at a local host */
    uint16_t port;
    const uint8_t *ca;       /* DER trust anchor; NULL or empty is DB_ERR_CA */
    size_t ca_size;
    crossplay_sink_fn sink;
    void *sink_user;
} crossplay_fetch_t;
typedef struct { /* numbers only; never reply bytes */
    uint32_t ms_dns, ms_handshake, ms_total, tls_peak, bytes;
    unsigned status;
    int tls;
    uint16_t err_no;        /* the plain fetch (#462): errno of the last failed socket / connect call, 0 none (the XPLIST row) */
    uint8_t dns_fallback;   /* the plain fetch: the name did not resolve and the session's last good address was used */
} crossplay_fetch_stats_t;
int crossplay_https_get(const crossplay_fetch_t *, crossplay_fetch_stats_t *);
#endif
