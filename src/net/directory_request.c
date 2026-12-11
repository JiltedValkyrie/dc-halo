#include "directory_request.h"
#include <string.h>
#include "../dce_mem.h"
_Static_assert(sizeof(directory_request_t) < 20u * 1024u,
               "menu directory staging must stay below 20 KiB");
static void clear(directory_request_t *r, directory_status_t status) {
    dce_memset(r->response, 0, sizeof r->response);
    dce_memset(&r->result, 0, sizeof r->result);
    r->length = 0; r->status = status;
}
static int current(const directory_request_t *r, uint32_t g) {
    return r && g && r->generation == g && r->status == DIRECTORY_PENDING;
}
uint32_t directory_request_begin(directory_request_t *r, uint32_t now, int available) {
    if (!r) return 0;
    clear(r, DIRECTORY_UNAVAILABLE);
    if (r->generation == UINT32_MAX) return 0;
    ++r->generation;
    if (!available) return 0;
    r->started_ms = now; r->status = DIRECTORY_PENDING;
    return r->generation;
}
int directory_request_append(directory_request_t *r, uint32_t g,
                             const void *bytes, size_t n) {
    if (!current(r, g)) return 0;
    /* Reject entire oversized signed document, never a truncated prefix. */
    if ((!bytes && n) || n > sizeof r->response - r->length) {
        clear(r, DIRECTORY_FAILED); return 0;
    }
    if (n) dce_memcpy(r->response + r->length, bytes, n);
    r->length += n; return 1;
}
int directory_request_finish(directory_request_t *r, uint32_t g,
    const directory_headers_t *headers, const directory_trust_t *trust, const directory_crypto_t *crypto) {
    if (!current(r, g)) return 0;
    if (!directory_response_read(&r->result, r->response, r->length, headers, trust, crypto)) {
        clear(r, DIRECTORY_FAILED); return 0;
    }
    dce_memset(r->response, 0, sizeof r->response);
    r->length = 0; r->status = DIRECTORY_READY; return 1;
}
void directory_request_cancel(directory_request_t *r) {
    if (r) clear(r, DIRECTORY_CANCELLED);
}
void directory_request_tick(directory_request_t *r, uint32_t now) {
    if (r && r->status == DIRECTORY_PENDING &&
        (uint32_t)(now - r->started_ms) >= DIRECTORY_TIMEOUT_MS)
        clear(r, DIRECTORY_FAILED);
}
