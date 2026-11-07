/* Menu-only request staging. Not a TLS client, verifier, parser or game link.
 * Caller owns storage and serializes all calls on its menu thread. Workers
 * must queue completions, never retain/write this object after cancellation.
 * Provider must validate HTTPS hostname/certificate before finish; finish
 * verifies exact body, host signatures, expiry, schema and network version.
 * No provider is installed by this module; unavailable is the default. */
#ifndef DCE_DIRECTORY_REQUEST_H
#define DCE_DIRECTORY_REQUEST_H
#include "directory_response.h"
#define DIRECTORY_TIMEOUT_MS 10000u
#define DIRECTORY_TLS_TIMEOUT_MS 30000u /* whole TLS fetch, search and publish: SH-4 crypto on a shared CPU */
typedef enum {
    DIRECTORY_UNAVAILABLE, DIRECTORY_PENDING, DIRECTORY_READY,
    DIRECTORY_FAILED, DIRECTORY_CANCELLED
} directory_status_t;
typedef struct {
    uint8_t response[DIRECTORY_RESPONSE_MAX];
    directory_response_t result;
    uint32_t generation, started_ms;
    size_t length;
    directory_status_t status;
} directory_request_t;
/* Zero-initialize once. Generation never wraps; exhausted object cannot start.
 * provider_available means audited secure provider exists, not network up.
 * Starting replaces old request. Returned 0 means no request dispatched. */
uint32_t directory_request_begin(directory_request_t *, uint32_t now_ms,
                                 int provider_available);
int directory_request_append(directory_request_t *, uint32_t generation,
                             const void *, size_t);
/* Complete only after HTTPS checks; absent crypto/clock refuses all data.
 * Exact raw response retained through verification, cleared after completion.
 * No caller-trusted verified flag or fabricated direct-join address rows. */
int directory_request_finish(directory_request_t *, uint32_t generation,
    const directory_headers_t *, const directory_trust_t *, const directory_crypto_t *);
void directory_request_cancel(directory_request_t *);
void directory_request_tick(directory_request_t *, uint32_t now_ms);
#endif
