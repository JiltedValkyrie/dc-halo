#ifndef DCE_DIRECTORY_FETCH_H
#define DCE_DIRECTORY_FETCH_H
#include "directory_browser.h"
#include "directory_request.h"
typedef struct {
    char hostname[254];
    uint8_t master_key[32], certificate[2048];
    size_t certificate_size;
    uint16_t network_version;
    uint16_t advertised_port; /* public operator mapping; zero uses game socket port */
} directory_endpoint_t;
typedef struct {
    void *context;
    int (*cancelled)(void *);
    uint32_t (*milliseconds)(void *);
    /* Returns DB_ERR_NONE ONLY after real secret entropy and trusted UTC
     * policy are available. Output64 seeded by private OS random VMU state. */
    int (*seed)(void *, uint8_t[64], uint32_t *utc);
} directory_fetch_ops_t;
typedef struct {
    const char *method,*path,*authorization;
    const uint8_t *body;
    size_t body_size;
    unsigned expected_status;
} directory_http_request_t;
typedef struct {
    uint32_t utc;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    unsigned diagnostic_http_status; /* Numeric status only; never response bytes. */
#endif
    char signature_time[16], signature[192], key[128];
} directory_http_reply_t;
/* Exact raw response is authenticated with pinned master before success;
 * request stays PENDING with body bytes intact for namespace/schema parsing. */
int directory_https(directory_request_t *,const directory_endpoint_t *,const directory_fetch_ops_t *,
                    const directory_http_request_t *,directory_http_reply_t *);
/* Worker only, owns request until return; never touches menu state. Returns
 * DB_ERR_*. Socket/contexts/secrets cleaned on all outcomes including cancel.
 * DNS is KOS's bounded blocking resolver; caller MUST drain worker before free. */
int directory_fetch(directory_request_t *, const directory_endpoint_t *,
                    const directory_fetch_ops_t *);
#endif
