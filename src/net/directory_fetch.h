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
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    uint8_t clock_unknown,unsigned_reply; /* CONSOLE_IDENTITY.md (b), (c) */
#endif
} directory_http_request_t;
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
/* #271: set by the console setup worker around its first TLS request only: called at every socket send (0 bytes) and receive (the bytes the server sent,
 * its handshake random among them) so the key pool takes the timing and the server's bytes. NULL otherwise. */
extern void (*directory_fetch_tap)(const void *bytes,size_t size);
#endif
typedef struct {
    uint32_t utc;
    unsigned http_status; /* set on every path that got a status line, 0 otherwise */
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    unsigned diagnostic_http_status; /* Numeric status only; never response bytes. */
#endif
    char signature_time[16], signature[192], key[128];
} directory_http_reply_t;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
/* Worker diagnostics only; numeric fields, eight rows across all callers. */
enum {
    DF_REQUEST=1, DF_SEED, DF_CERT, DF_ENTROPY, DF_DRBG, DF_CONFIG,
    DF_SETUP, DF_HOSTNAME, DF_DNS, DF_SOCKET, DF_FLAGS, DF_CONNECT,
    DF_CONNECT_WAIT, DF_CONNECT_CHECK, DF_HANDSHAKE, DF_CERT_VERIFY,
    DF_FORMAT, DF_WRITE_HEADER, DF_WRITE_BODY, DF_READ, DF_HTTP,
    DF_AUTH, DF_SCHEMA
};
void directory_fetch_diagnostic(unsigned phase,int error,int result,uint32_t verify,
                                unsigned status,uint32_t elapsed,uint32_t dns_ms,
                                uint32_t handshake_ms,int is_active,int system_error,
                                uint32_t setup_ms,uint32_t auth_ms);
void directory_read_diagnostic(int read,uint32_t now,const char *signature_time,
                               size_t bytes,unsigned rows);
#endif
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
