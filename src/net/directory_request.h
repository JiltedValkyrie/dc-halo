/* Menu-only request staging. Not a TLS client, verifier, parser or game link.
 * Caller owns storage and serializes all calls on its menu thread. Workers
 * must queue completions, never retain/write this object after cancellation.
 * Provider must validate HTTPS hostname/certificate AND Ed25519 over exact
 * response bytes, host signatures, expiry, schema and compatibility before
 * passing parsed rows to directory_request_finish. The verified flag is an
 * internal provider contract, never a value accepted from network JSON.
 * No provider is installed by this module; unavailable is the default. */
#ifndef DCE_DIRECTORY_REQUEST_H
#define DCE_DIRECTORY_REQUEST_H
#include <stddef.h>
#include <stdint.h>
#define DIRECTORY_RESPONSE_MAX 16384u
#define DIRECTORY_ROWS_MAX 16u
#define DIRECTORY_TIMEOUT_MS 10000u
typedef enum {
    DIRECTORY_UNAVAILABLE, DIRECTORY_PENDING, DIRECTORY_READY,
    DIRECTORY_FAILED, DIRECTORY_CANCELLED
} directory_status_t;
typedef struct {
    uint8_t address[4];
    uint16_t port;
    uint8_t players, capacity;
    char name[48], map[32];
} directory_row_t;
typedef struct {
    uint8_t response[DIRECTORY_RESPONSE_MAX];
    directory_row_t rows[DIRECTORY_ROWS_MAX];
    uint32_t generation, started_ms;
    size_t length;
    unsigned count;
    directory_status_t status;
} directory_request_t;
/* Zero-initialize once. Generation never wraps; exhausted object cannot start.
 * provider_available means audited secure provider exists, not network up.
 * Starting replaces old request. Returned 0 means no request dispatched. */
uint32_t directory_request_begin(directory_request_t *, uint32_t now_ms,
                                 int provider_available);
int directory_request_append(directory_request_t *, uint32_t generation,
                             const void *, size_t);
/* Complete only after secure provider verifies entire response and schema.
 * verified=0 discards all data. Rows must be bounded, sanitized and compatible
 * with existing native direct-join admission, never imply gameplay admission. */
int directory_request_finish(directory_request_t *, uint32_t generation,
                             int verified, const directory_row_t *, unsigned);
void directory_request_cancel(directory_request_t *);
void directory_request_tick(directory_request_t *, uint32_t now_ms);
#endif
