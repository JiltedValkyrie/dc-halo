#include "directory_request.h"
#include <string.h>
_Static_assert(sizeof(directory_request_t) < 20u * 1024u,
               "menu directory staging must stay below 20 KiB");
static void clear(directory_request_t *r, directory_status_t status) {
    memset(r->response, 0, sizeof r->response);
    memset(r->rows, 0, sizeof r->rows);
    r->length = 0; r->count = 0; r->status = status;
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
    if (n) memcpy(r->response + r->length, bytes, n);
    r->length += n; return 1;
}
int directory_request_finish(directory_request_t *r, uint32_t g, int verified,
                             const directory_row_t *rows, unsigned n) {
    if (!current(r, g)) return 0;
    if (!verified || !r->length || n > DIRECTORY_ROWS_MAX || (!rows && n)) {
        clear(r, DIRECTORY_FAILED); return 0;
    }
    for (unsigned i = 0; i < n; ++i) {
        if (!rows[i].port || !rows[i].capacity || rows[i].players > rows[i].capacity ||
            !memchr(rows[i].name, 0, sizeof rows[i].name) ||
            !memchr(rows[i].map, 0, sizeof rows[i].map)) {
            clear(r, DIRECTORY_FAILED); return 0;
        }
    }
    if (n) memmove(r->rows, rows, n * sizeof *rows);
    memset(r->response, 0, sizeof r->response);
    r->length = 0; r->count = n; r->status = DIRECTORY_READY; return 1;
}
void directory_request_cancel(directory_request_t *r) {
    if (r) clear(r, DIRECTORY_CANCELLED);
}
void directory_request_tick(directory_request_t *r, uint32_t now) {
    if (r && r->status == DIRECTORY_PENDING &&
        (uint32_t)(now - r->started_ms) >= DIRECTORY_TIMEOUT_MS)
        clear(r, DIRECTORY_FAILED);
}
