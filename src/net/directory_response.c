#include "directory_response.h"
#include "directory_json.h"
#include <string.h>
#include "../dce_mem.h"

/* Bounded recursive validation, no token array/heap. Unknown JSON fields are
 * validated then ignored. Protocol-defined strings must fit printable ASCII. */
#define JSON_DEPTH_MAX 12u
typedef directory_json_cursor_t json_t;
typedef directory_json_span_t span_t;
typedef directory_json_iter_t iter_t;
static void space(json_t *j) {
    while (j->p < j->end && (*j->p == ' ' || *j->p == '\n' ||
           *j->p == '\r' || *j->p == '\t')) ++j->p;
}
static int hex(unsigned c) {
    if (c >= '0' && c <= '9') return (int)c - '0';
    if (c >= 'a' && c <= 'f') return (int)c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return (int)c - 'A' + 10;
    return -1;
}
static int hex4(json_t *j, unsigned *out) {
    if ((size_t)(j->end - j->p) < 4) return 0;
    unsigned n = 0;
    for (unsigned i = 0; i < 4; ++i) {
        int d = hex(*j->p++); if (d < 0) return 0;
        n = n * 16u + (unsigned)d;
    }
    *out = n; return 1;
}
static int string(json_t *j, char *out, size_t cap, int *fits) {
    size_t count = 0; int good = 1;
    if (j->p == j->end || *j->p++ != '"') return 0;
    while (j->p < j->end) {
        unsigned c = *j->p++;
        if (c == '"') {
            if (out && cap) out[count < cap ? count : cap - 1] = 0;
            if (fits) *fits = good;
            return 1;
        }
        if (c < 0x20) return 0;
        if (c == '\\') {
            if (j->p == j->end) return 0;
            c = *j->p++;
            switch (c) {
            case '"': case '\\': case '/': break;
            case 'b': c = 8; break; case 'f': c = 12; break;
            case 'n': c = 10; break; case 'r': c = 13; break; case 't': c = 9; break;
            case 'u':
                if (!hex4(j, &c)) return 0;
                if (c >= 0xd800 && c <= 0xdbff) {
                    unsigned low;
                    if ((size_t)(j->end - j->p) < 6 || j->p[0] != '\\' || j->p[1] != 'u') return 0;
                    j->p += 2;
                    if (!hex4(j, &low) || low < 0xdc00 || low > 0xdfff) return 0;
                    c = 0x10000 + ((c - 0xd800) << 10) + low - 0xdc00;
                } else if (c >= 0xdc00 && c <= 0xdfff) return 0;
                break;
            default: return 0;
            }
        } else if (c >= 0x80) {
            unsigned extra, minimum;
            if (c >= 0xc2 && c <= 0xdf) { extra = 1; minimum = 0x80; c &= 31; }
            else if (c >= 0xe0 && c <= 0xef) { extra = 2; minimum = 0x800; c &= 15; }
            else if (c >= 0xf0 && c <= 0xf4) { extra = 3; minimum = 0x10000; c &= 7; }
            else return 0;
            if ((size_t)(j->end - j->p) < extra) return 0;
            while (extra--) {
                unsigned d = *j->p++;
                if ((d & 0xc0) != 0x80) return 0;
                c = (c << 6) | (d & 63);
            }
            if (c < minimum || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) return 0;
        }
        if (c < 0x20 || c > 0x7e || count + 1 >= cap) good = 0;
        if (out && count + 1 < cap) out[count] = c <= 0x7f ? (char)c : '?';
        ++count;
    }
    return 0;
}
static int value(json_t *j, unsigned depth) {
    space(j);
    if (j->p == j->end || depth > JSON_DEPTH_MAX) return 0;
    unsigned c = *j->p;
    if (c == '"') return string(j, NULL, 0, NULL);
    if (c == '{' || c == '[') {
        unsigned close = c == '{' ? '}' : ']'; ++j->p; space(j);
        if (j->p < j->end && *j->p == close) { ++j->p; return 1; }
        for (;;) {
            if (c == '{') {
                if (!string(j, NULL, 0, NULL)) return 0;
                space(j); if (j->p == j->end || *j->p++ != ':') return 0;
            }
            if (!value(j, depth + 1)) return 0;
            space(j); if (j->p == j->end) return 0;
            if (*j->p == close) { ++j->p; return 1; }
            if (*j->p++ != ',') return 0;
            space(j);
        }
    }
    const char *literal = c == 't' ? "true" : c == 'f' ? "false" : c == 'n' ? "null" : NULL;
    if (literal) {
        size_t n = strlen(literal);
        if ((size_t)(j->end - j->p) < n || memcmp(j->p, literal, n)) return 0;
        j->p += n; return 1;
    }
    if (c == '-') { if (++j->p == j->end) return 0; }
    if (*j->p == '0') ++j->p;
    else {
        if (*j->p < '1' || *j->p > '9') return 0;
        do { ++j->p; } while (j->p < j->end && *j->p >= '0' && *j->p <= '9');
    }
    if (j->p < j->end && *j->p == '.') {
        ++j->p; const uint8_t *start = j->p;
        while (j->p < j->end && *j->p >= '0' && *j->p <= '9') ++j->p;
        if (start == j->p) return 0;
    }
    if (j->p < j->end && (*j->p == 'e' || *j->p == 'E')) {
        ++j->p;
        if (j->p < j->end && (*j->p == '-' || *j->p == '+')) ++j->p;
        const uint8_t *start = j->p;
        while (j->p < j->end && *j->p >= '0' && *j->p <= '9') ++j->p;
        if (start == j->p) return 0;
    }
    return 1;
}
static int iter_start(iter_t *it, span_t s, unsigned open) {
    it->j = (json_t){s.p, s.p + s.n}; it->first = 1;
    it->close = open == '{' ? '}' : ']'; space(&it->j);
    return it->j.p < it->j.end && *it->j.p++ == open;
}
/* 1 field/item, 0 end, -1 invalid. key NULL for arrays. */
static int next(iter_t *it, char key[32], span_t *s) {
    json_t *j = &it->j; space(j);
    if (j->p == j->end) return -1;
    if (*j->p == it->close) {
        ++j->p; space(j); return j->p == j->end ? 0 : -1;
    }
    if (!it->first) { if (*j->p++ != ',') return -1; space(j); }
    it->first = 0;
    if (key) {
        int fits;
        if (!string(j, key, 32, &fits)) return -1;
        if (!fits) key[0] = 0; /* unknown long/non-ASCII extension key */
        space(j); if (j->p == j->end || *j->p++ != ':') return -1;
    }
    space(j); s->p = j->p;
    if (!value(j, 0)) return -1;
    s->n = (size_t)(j->p - s->p); return 1;
}
static int text(span_t s, char *out, size_t cap) {
    json_t j = {s.p, s.p + s.n}; int fits;
    return string(&j, out, cap, &fits) && fits && j.p == j.end;
}
static int uint_value(span_t s, uint32_t *out) {
    uint32_t n = 0;
    if (!s.n || (s.n > 1 && s.p[0] == '0')) return 0;
    for (size_t i = 0; i < s.n; ++i) {
        unsigned d = s.p[i] - '0';
        if (d > 9 || n > (UINT32_MAX - d) / 10) return 0;
        n = n * 10 + d;
    }
    *out = n; return 1;
}
static int lower_hex(const char *p, size_t n) {
    for (size_t i = 0; i < n; ++i)
        if (!((p[i] >= '0' && p[i] <= '9') || (p[i] >= 'a' && p[i] <= 'f'))) return 0;
    return 1;
}
static int b64_digit(unsigned c) {
    if (c >= 'A' && c <= 'Z') return (int)c - 'A';
    if (c >= 'a' && c <= 'z') return (int)c - 'a' + 26;
    if (c >= '0' && c <= '9') return (int)c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
static size_t base64(const char *p, size_t n, uint8_t *out, size_t cap) {
    size_t used = 0;
    if (!n || n % 4) return 0;
    for (size_t i = 0; i < n; i += 4) {
        int a = b64_digit((unsigned char)p[i]), b = b64_digit((unsigned char)p[i + 1]);
        int c = b64_digit((unsigned char)p[i + 2]), d = b64_digit((unsigned char)p[i + 3]);
        unsigned count = p[i + 2] == '=' ? 1 : p[i + 3] == '=' ? 2 : 3;
        if (a < 0 || b < 0 || (count >= 2 && c < 0) || (count == 3 && d < 0) ||
            (count == 1 && (p[i + 3] != '=' || (b & 15))) ||
            (count == 2 && (c & 3)) || (count != 3 && i + 4 != n) ||
            count > cap - used) return 0;
        out[used++] = (uint8_t)(a << 2 | b >> 4);
        if (count >= 2) out[used++] = (uint8_t)(b << 4 | c >> 2);
        if (count == 3) out[used++] = (uint8_t)(c << 6 | d);
    }
    return used;
}
static int master(span_t s, const char key_id[17], uint32_t now, uint32_t *time) {
    iter_t it; span_t field; char key[32], id[17]; unsigned seen = 0; int more;
    if (!iter_start(&it, s, '{')) return 0;
    while ((more = next(&it, key, &field)) > 0) {
        unsigned bit = !strcmp(key, "key_id") ? 1u : !strcmp(key, "time") ? 2u : 0u;
        if (seen & bit) return 0;
        seen |= bit;
        if (bit == 1 && (!text(field, id, sizeof id) || strcmp(id, key_id))) return 0;
        if (bit == 2 && !uint_value(field, time)) return 0;
    }
    return more == 0 && seen == 3 &&
        (*time > now ? *time - now <= 300 : now - *time <= 300);
}
static int entry(directory_entry_t *out, span_t s, const directory_trust_t *trust,
                 const directory_crypto_t *crypto) {
    iter_t it; span_t field; char key[32], listing[361];
    unsigned seen = 0; uint32_t players = 0, capacity = 0; int more;
    dce_memset(out, 0, sizeof *out);
    if (!iter_start(&it, s, '{')) return 0;
    while ((more = next(&it, key, &field)) > 0) {
        unsigned bit = !strcmp(key, "id") ? 1u : !strcmp(key, "updated") ? 2u :
            !strcmp(key, "listing") ? 4u : !strcmp(key, "players") ? 8u :
            !strcmp(key, "max_players") ? 16u : !strcmp(key, "reachable") ? 32u : 0u;
        if (seen & bit) return 0;
        seen |= bit;
        if (bit == 1 && (!text(field, out->id, sizeof out->id) ||
            strlen(out->id) != 16 || !lower_hex(out->id, 16))) return 0;
        if (bit == 2 && !uint_value(field, &out->updated)) return 0;
        if (bit == 4 && !text(field, listing, sizeof listing)) return 0;
        if (bit == 8 && (!uint_value(field, &players) || players > 255)) return 0;
        if (bit == 16 && (!uint_value(field, &capacity) || capacity > 255)) return 0;
        if (bit == 32) out->reachable = field.n == 4 && !memcmp(field.p, "true", 4);
    }
    if (more < 0 || (seen & 31u) != 31u ||
        (out->updated > trust->now ? out->updated - trust->now > 300 : trust->now - out->updated >= 90)) return 0;
    uint8_t decoded[DIRECTORY_LISTING_MAX];
    size_t n = base64(listing, strlen(listing), decoded, sizeof decoded);
    return directory_listing_read(&out->listing, decoded, n, trust->network_version,
                                  crypto->verify, crypto->context);
}
static int servers(directory_response_t *out, span_t s, const directory_trust_t *trust,
                   const directory_crypto_t *crypto) {
    iter_t it; span_t field; unsigned raw_count = 0; int more;
    if (!iter_start(&it, s, '[')) return 0;
    while ((more = next(&it, NULL, &field)) > 0) {
        directory_entry_t candidate;
        if (++raw_count > DIRECTORY_ROWS_MAX) return 0;
        if (!entry(&candidate, field, trust, crypto)) continue;
        unsigned i;
        for (i = 0; i < out->count; ++i) {
            if (!memcmp(out->entries[i].listing.key, candidate.listing.key, 32)) break;
        }
        if (i == out->count) ++out->count;
        else if (out->entries[i].updated >= candidate.updated) continue;
        out->entries[i] = candidate;
    }
    return more == 0;
}
int directory_response_authenticate(const uint8_t *body,size_t n,const directory_headers_t *headers,
    const uint8_t master_key[32],const directory_crypto_t *crypto,char key_id[17]) {
    if (!body || !n || n > DIRECTORY_RESPONSE_MAX || !headers || !master_key || !crypto || !key_id ||
        !crypto->verify || !crypto->sha256 ||
        !headers->signature.data || !headers->signature_key.data ||
        headers->signature_key.size != 16 || headers->signature.size != 96 ||
        memcmp(headers->signature.data, "ed25519=", 8)) return 0;
    uint8_t signature[64], digest[32];
    static const char digits[] = "0123456789abcdef";
    if (base64(headers->signature.data + 8, 88, signature, sizeof signature) != 64 ||
        crypto->sha256(crypto->context, master_key, 32, digest) != 1) return 0;
    for (unsigned i = 0; i < 8; ++i) {
        key_id[i * 2] = digits[digest[i] >> 4]; key_id[i * 2 + 1] = digits[digest[i] & 15];
    }
    key_id[16] = 0;
    if (memcmp(headers->signature_key.data, key_id, 16) ||
        crypto->verify(crypto->context, master_key, body, n, signature) != 1) return 0;
    return 1;
}
int directory_response_read(directory_response_t *out, const uint8_t *body, size_t n,
    const directory_headers_t *headers, const directory_trust_t *trust, const directory_crypto_t *crypto) {
    if (!out) return 0;
    dce_memset(out, 0, sizeof *out);
    char key_id[17];
    if(!trust||trust->time_trusted!=1||!trust->network_version||
       !directory_response_authenticate(body,n,headers,trust->key,crypto,key_id))return 0;
    /* Parsing starts only after authentication of exact caller-owned bytes. */
    json_t check = {body, body + n};
    if (!value(&check, 0)) return 0;
    space(&check); if (check.p != check.end) return 0;
    iter_t it; span_t field; char key[32]; unsigned seen = 0; int more;
    if (!iter_start(&it, (span_t){body, n}, '{')) return 0;
    while ((more = next(&it, key, &field)) > 0) {
        unsigned bit = !strcmp(key, "protocol") ? 1u : !strcmp(key, "master") ? 2u :
            !strcmp(key, "servers") ? 4u : 0u;
        uint32_t protocol;
        if (seen & bit) goto fail;
        seen |= bit;
        if (bit == 1 && (!uint_value(field, &protocol) || protocol != 1)) goto fail;
        if (bit == 2 && !master(field, key_id, trust->now, &out->master_time)) goto fail;
        if (bit == 4 && !servers(out, field, trust, crypto)) goto fail;
    }
    if (more < 0 || seen != 7) goto fail;
    return 1;
fail:
    dce_memset(out, 0, sizeof *out); return 0;
}

int directory_json_valid(const uint8_t *body,size_t n) {
    if(!body||!n||n>DIRECTORY_RESPONSE_MAX)return 0;
    json_t j={body,body+n};if(!value(&j,0))return 0;space(&j);return j.p==j.end;
}
int directory_json_begin(directory_json_iter_t *it,directory_json_span_t s,unsigned char opening) { return iter_start(it,s,opening); }
int directory_json_next(directory_json_iter_t *it,char key[32],directory_json_span_t *s) { return next(it,key,s); }
int directory_json_text(directory_json_span_t s,char *out,size_t size) { return text(s,out,size); }
int directory_json_uint(directory_json_span_t s,uint32_t *out) { return uint_value(s,out); }
int directory_json_lower_hex(const char *text_bytes,size_t n) { return lower_hex(text_bytes,n); }
int directory_json_master(directory_json_span_t s,const char key_id[17],uint32_t now,uint32_t *time) { return master(s,key_id,now,time); }
