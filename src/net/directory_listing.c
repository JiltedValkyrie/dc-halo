#include "directory_listing.h"
#include <string.h>
#include "../dce_mem.h"

static uint32_t big32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 |
           (uint32_t)p[2] << 8 | p[3];
}
static int read_text(const uint8_t *p, size_t end, size_t *offset,
                     char *out, size_t maximum) {
    if (*offset >= end) return 0;
    size_t n = p[(*offset)++];
    if (n > maximum || n > end - *offset) return 0;
    /* Native sanitize: NUL ends display, non-printable becomes '?'. Still
     * consume entire encoded string, preserving exact signature input. */
    for (size_t i = 0; i < n && p[*offset + i]; ++i) {
        unsigned c = p[*offset + i];
        out[i] = c >= 0x20 && c <= 0x7e ? (char)c : '?';
    }
    *offset += n; return 1;
}
int directory_listing_read(directory_listing_t *out, const uint8_t *p, size_t n,
    uint16_t version, directory_verify_fn verify, void *context) {
    if (!out) return 0;
    dce_memset(out, 0, sizeof *out);
    if (!p || !verify || !version || n < DIRECTORY_LISTING_MIN ||
        n > DIRECTORY_LISTING_MAX || p[0] != 'H' || p[1] != 'L' || p[2] != 1)
        return 0;
    unsigned wire_version = (unsigned)p[3] << 8 | p[4];
    if (wire_version != version || (p[5] & 8u)) return 0;
    directory_listing_t parsed = {0};
    parsed.network_version = (uint16_t)wire_version;
    parsed.flags = p[5]; parsed.sequence = big32(p + 6); parsed.time = big32(p + 10);
    dce_memcpy(parsed.key, p + 14, 32);
    size_t offset = 46, signed_size = n - 64;
    size_t token_size = (parsed.flags & 16u) ? 56 : 16;
    if (offset + token_size + 3 > signed_size) return 0;
    dce_memcpy((parsed.flags & 16u) ? parsed.sealed_token : parsed.token, p + offset, token_size);
    offset += token_size;
    parsed.players = p[offset++]; parsed.capacity = p[offset++]; parsed.engine = p[offset++];
    if (!parsed.capacity || parsed.players > parsed.capacity) return 0;
    if (!read_text(p, signed_size, &offset, parsed.name, 32) ||
        !read_text(p, signed_size, &offset, parsed.map, 32) ||
        !read_text(p, signed_size, &offset, parsed.gametype, 24) ||
        offset + 8 != signed_size) return 0;
    parsed.kind = p[offset]; /* Native reader ignores remaining stamp bytes. */
    /* Source and fixed vectors use eleven bytes, NOT NUL-terminated label;
     * docs/master_protocol.md currently describes its length as twelve. */
    static const char label[] = "hceu-lobby-1";
    uint8_t message[sizeof label - 1 + DIRECTORY_LISTING_MAX - 64];
    dce_memcpy(message, label, sizeof label - 1);
    dce_memcpy(message + sizeof label - 1, p, signed_size);
    if (verify(context, parsed.key, message, sizeof label - 1 + signed_size,
               p + signed_size) != 1) return 0;
    *out = parsed;
    return 1;
}
