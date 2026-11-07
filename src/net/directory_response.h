/* OpenCE-Master-v1: exact signed response -> bounded typed host entries.
 * No TLS, DNS, socket, trust-store, clock source or game admission here. */
#ifndef DCE_DIRECTORY_RESPONSE_H
#define DCE_DIRECTORY_RESPONSE_H
#include "directory_listing.h"
#define DIRECTORY_RESPONSE_MAX 16384u
#define DIRECTORY_ROWS_MAX 16u
typedef struct { const char *data; size_t size; } directory_text_t;
typedef struct {
    directory_text_t signature;     /* exact single Signature header value */
    directory_text_t signature_key; /* exact single Signature-Key value */
} directory_headers_t;
typedef int (*directory_sha256_fn)(void *, const uint8_t *, size_t, uint8_t[32]);
typedef struct {
    directory_verify_fn verify; /* includes native small-order-key rejection */
    directory_sha256_fn sha256;
    void *context;
} directory_crypto_t;
typedef struct {
    uint8_t key[32];            /* explicitly provisioned pinned master key */
    uint32_t now;              /* trusted UTC Unix seconds, not uptime */
    uint16_t network_version;
    uint8_t time_trusted;       /* must equal 1; absent/bad clock refuses list */
    const char *nonce;          /* NULL, or 32 hex the signed body must echo */
} directory_trust_t;
typedef struct {
    directory_listing_t listing; /* authoritative host-signed display fields */
    uint32_t updated;             /* master-signed publish time */
    char id[17];                  /* protocol's 16 lowercase hex server ID */
    uint8_t reachable;            /* master's probe report, not local proof */
} directory_entry_t;
typedef struct {
    directory_entry_t entries[DIRECTORY_ROWS_MAX];
    uint32_t master_time;
    unsigned count;
} directory_response_t;
/* Inputs/output must not overlap; exclusive caller ownership until return.
 * Crypto callbacks must not re-enter or mutate request/input/output storage.
 * Signature verification sees exact untouched JSON BEFORE parsing. Provider
 * absence, oversized body, malformed envelope, duplicate envelope fields, >16
 * raw entries or untrusted clock clears ALL output and returns 0. Individual
 * bad/stale/incompatible listings (including duplicate known entry fields)
 * are skipped; authenticated empty list is OK.
 * No default master, unsigned fallback, IP synthesis or gameplay claim.
 * HTTP adapter must reject duplicate signature/framing/encoding headers,
 * redirects and non-identity content encoding
 * and establish validated HTTPS before invoking this function. */
int directory_response_read(directory_response_t *, const uint8_t *, size_t,
    const directory_headers_t *, const directory_trust_t *, const directory_crypto_t *);
/* Exact-body authentication only. Caller MUST validate its namespace/schema,
 * trusted time and expiry separately before using any authenticated fields. */
int directory_response_authenticate(const uint8_t *,size_t,const directory_headers_t *,
    const uint8_t master_key[32],const directory_crypto_t *,char key_id[17]);
#endif
