/* See crossplay_http.h. Length framed or chunked; one framing only; no compression. */
#include "crossplay_http.h"
#include <string.h>
#include "../dce_mem.h"

enum { S_STATUS, S_HEADERS, S_BODY, S_CHUNK_SIZE, S_CHUNK_DATA, S_CHUNK_END, S_TRAILER, S_DONE };

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static const char *header_value(const char *line, const char *name) {
    size_t i = 0;
    for (; name[i]; i++) if (lower((unsigned char)line[i]) != name[i]) return NULL;
    if (line[i] != ':') return NULL;
    i++;
    while (line[i] == ' ' || line[i] == '\t') i++;
    return line + i;
}
static int word_is(const char *v, const char *word) {
    size_t i = 0;
    for (; word[i]; i++) if (lower((unsigned char)v[i]) != word[i]) return 0;
    while (v[i] == ' ' || v[i] == '\t') i++;
    return !v[i];
}

void crossplay_http_init(crossplay_http_t *h, crossplay_sink_fn sink, void *user) {
    dce_memset(h, 0, sizeof *h);
    h->sink = sink; h->user = user;
}

static int status_line(crossplay_http_t *h) {
    const char *l = h->line;
    if (strncmp(l, "HTTP/1.1 ", 9) && strncmp(l, "HTTP/1.0 ", 9)) return CH_ERR_FORMAT;
    if (l[9] < '1' || l[9] > '5' || l[10] < '0' || l[10] > '9' || l[11] < '0' || l[11] > '9') return CH_ERR_FORMAT;
    h->status = (unsigned)(l[9] - '0') * 100u + (unsigned)(l[10] - '0') * 10u + (unsigned)(l[11] - '0');
    if (h->status != 200) return CH_ERR_STATUS;
    h->state = S_HEADERS;
    return CH_OK;
}
static int header_line(crossplay_http_t *h) {
    const char *v;
    if (!h->line_size) {
        if (h->chunked) { h->state = S_CHUNK_SIZE; return CH_OK; }
        if (!h->have_length) return CH_ERR_FORMAT; /* an end by close cannot be told from a cut */
        h->state = h->remaining ? S_BODY : S_DONE;
        return CH_OK;
    }
    if ((v = header_value(h->line, "content-length"))) {
        uint64_t n = 0; int digits = 0;
        if (h->have_length || h->chunked) return CH_ERR_FORMAT;
        for (; *v >= '0' && *v <= '9'; v++, digits++) {
            if (digits >= 9) return CH_ERR_FORMAT;
            n = n * 10u + (uint64_t)(*v - '0');
        }
        if (!digits || *v) return CH_ERR_FORMAT;
        h->remaining = n; h->have_length = 1;
    } else if ((v = header_value(h->line, "transfer-encoding"))) {
        if (h->have_length || h->chunked || !word_is(v, "chunked")) return CH_ERR_FORMAT;
        h->chunked = 1;
    } else if ((v = header_value(h->line, "content-encoding"))) {
        if (!word_is(v, "identity")) return CH_ERR_ENCODING;
    }
    return CH_OK;
}
static int chunk_size_line(crossplay_http_t *h) {
    uint64_t n = 0; int digits = 0;
    for (const char *p = h->line; ; p++, digits++) {
        const int c = lower((unsigned char)*p);
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) { if (*p && *p != ';') return CH_ERR_FORMAT; break; }
        if (digits >= 7) return CH_ERR_FORMAT;
        n = n * 16u + (uint64_t)d;
    }
    if (!digits) return CH_ERR_FORMAT;
    h->remaining = n;
    h->state = n ? S_CHUNK_DATA : S_TRAILER;
    return CH_OK;
}
static int line_done(crossplay_http_t *h) {
    int r = CH_ERR_FORMAT;
    if (h->line_long) { /* a long unknown header is dropped; anything else long is wrong */
        h->line_long = 0; h->line_size = 0;
        return h->state == S_HEADERS || h->state == S_TRAILER ? CH_OK : CH_ERR_FORMAT;
    }
    h->line[h->line_size] = 0;
    switch (h->state) {
    case S_STATUS: r = status_line(h); break;
    case S_HEADERS: r = header_line(h); break;
    case S_CHUNK_SIZE: r = chunk_size_line(h); break;
    case S_CHUNK_END: r = h->line_size ? CH_ERR_FORMAT : CH_OK; h->state = S_CHUNK_SIZE; break;
    case S_TRAILER: r = CH_OK; if (!h->line_size) h->state = S_DONE; break;
    default: break;
    }
    h->line_size = 0;
    return r;
}

int crossplay_http_feed(crossplay_http_t *h, const uint8_t *p, size_t n) {
    while (n) {
        if (h->state == S_DONE) return CH_ERR_FORMAT; /* bytes past the framed end */
        if (h->state == S_BODY || h->state == S_CHUNK_DATA) {
            size_t take = n < h->remaining ? n : (size_t)h->remaining;
            if (h->sink(h->user, p, take)) return CH_ERR_SINK;
            p += take; n -= take; h->remaining -= take;
            if (!h->remaining) h->state = h->state == S_BODY ? S_DONE : S_CHUNK_END;
            continue;
        }
        const uint8_t b = *p++; n--;
        if (h->state == S_STATUS || h->state == S_HEADERS || h->state == S_TRAILER)
            if (++h->header_bytes > CROSSPLAY_HTTP_HEADERS) return CH_ERR_FORMAT;
        if (b == '\n') {
            const int r = line_done(h);
            if (r) return r;
            continue;
        }
        if (b == '\r') continue;
        if (b == 0) return CH_ERR_FORMAT;
        if (h->line_size + 1 >= sizeof h->line) { h->line_long = 1; continue; }
        h->line[h->line_size++] = (char)b;
    }
    return CH_OK;
}
int crossplay_http_complete(const crossplay_http_t *h) { return h->state == S_DONE; }
