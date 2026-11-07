/* Bounded streaming HTTP response framing for signed directories. Based on
 * OpenCE posix_update.c:read_memory_body/update_https_request, stricter duplicate
 * and encoding refusal. HTTPS authenticity belongs to TLS before any feed. */
#ifndef DCE_DIRECTORY_HTTP_H
#define DCE_DIRECTORY_HTTP_H
#include "directory_request.h"
typedef struct {
    directory_request_t *request;
    uint32_t generation;
    char line[1024], signature[192], key[128], signature_time[16];
    size_t line_size, header_bytes, remaining;
    uint32_t header_names[6]; /* duplicate security/framing fields refuse */
    unsigned header_count;
    unsigned expected_status, status;
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    uint8_t unsigned_reply; /* console enrollment only: reply trusted through TLS */
#endif
    uint8_t state, have_length, chunked, have_signature, have_key, cr;
} directory_http_t;
void directory_http_init(directory_http_t *, directory_request_t *, uint32_t);
void directory_http_expect(directory_http_t *,unsigned status);
int directory_http_feed(directory_http_t *, const void *, size_t);
int directory_http_complete(const directory_http_t *);
void directory_http_headers(const directory_http_t *, directory_headers_t *);
#endif
