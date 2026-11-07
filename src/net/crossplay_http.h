/* Bounded streaming reader of one public HTTP/1.1 reply. Headers are read through a
 * small line buffer and dropped; body bytes go straight to the sink, never stored.
 * Trust comes from TLS only. Nothing here touches signed directory replies. */
#ifndef DCE_CROSSPLAY_HTTP_H
#define DCE_CROSSPLAY_HTTP_H
#include <stddef.h>
#include <stdint.h>
#define CROSSPLAY_HTTP_LINE 512u
#define CROSSPLAY_HTTP_HEADERS 8192u
enum { CH_OK, CH_ERR_STATUS, CH_ERR_FORMAT, CH_ERR_ENCODING, CH_ERR_SINK };
typedef int (*crossplay_sink_fn)(void *, const void *, size_t); /* 0 = keep going */
typedef struct {
    crossplay_sink_fn sink;
    void *user;
    size_t line_size, header_bytes;
    uint64_t remaining;
    unsigned status;
    char line[CROSSPLAY_HTTP_LINE];
    uint8_t state, have_length, chunked, line_long, have_status;
} crossplay_http_t;
void crossplay_http_init(crossplay_http_t *, crossplay_sink_fn, void *);
int crossplay_http_feed(crossplay_http_t *, const uint8_t *, size_t); /* CH_* */
/* Nonzero when the whole framed body has arrived; a cut reply is never complete. */
int crossplay_http_complete(const crossplay_http_t *);
#endif
