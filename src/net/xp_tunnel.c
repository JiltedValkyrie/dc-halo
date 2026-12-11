/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See xp_tunnel.h. Wire format from ChupathingyCE a693af69 (GPL-3.0-or-later). */
#include "xp_tunnel.h"
#include "ikcp.h"
#include "monocypher.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../dce_mem.h"

enum {
    MAGIC = 0x69, HEADER = 15, TAG = 16, MAX_INNER = 1400,
    P_PING = 1, P_PONG, P_DATAGRAM, P_STREAM, P_BYE,
    S_OPEN = 'O', S_DATA = 'D', S_CLOSE = 'C', CHUNK = 1024, STREAM_WINDOW = 64,
    KCP_WINDOW = 32, KCP_MTU = 1200,
    PUNCH_MS = 200, PING_MS = 1000, SWITCH_MS = 3000, PEER_MS = 30000, PUNCH_LIMIT_MS = 30000,
    JOIN_LIMIT_MS = 90000, JOIN_MS = 2000, RENONCE_MS = 20000, STUN_RETRY_MS = 500, STUN_TRIES = 6,
    BROKER_CONNECT_MS = 10000, BROKER_RETRY_MS = 5000, BROKER_PING_MS = 30000,
    BROKER_FAILS = 3,   /* failed connects per listed broker, none ever ready: XP_FAIL_NO_BROKER */
    BROKERS = 2, IN_BYTES = 1024, OUT_BYTES = 768, TOPIC = 40, MAX_MESSAGE = 512,
    V_ADDR = 3, V_WEBRTC = 4, UDP_READS = 16, READ_BUDGET = 8
};
enum { B_IDLE, B_CONNECTING, B_ACK, B_READY };

typedef struct {
    int fd; uint32_t since, sent; uint8_t state, entry;
    uint16_t in_used, out_used, packet_id;
    uint8_t in[IN_BYTES], out[OUT_BYTES];
} broker_t;

struct xp_signal {
    uint8_t secret[32], public_key[32], join_key[32], nonce[8], host_nonce[8], base[32], host_public[32];
    char host_topic[TOPIC], my_topic[TOPIC], client_id[24];
    uint32_t join_sent, nonce_time;
    xp_servers_t servers;
    struct { uint8_t transaction[12], tries, mapped; uint32_t sent; xp_endpoint_t address; } stun[XP_MAX_STUN];
    broker_t brokers[BROKERS];
    uint8_t next_entry, version;
    uint8_t broker_fails, broker_seen;   /* failed broker connects since begin; a broker has reached ready once */
};

/* ---- SHA-256 (FIPS 180-4), HMAC (RFC 2104), ChaCha20-Poly1305 (RFC 8439) ---- */
static const uint32_t K[64] = {
0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
typedef struct { uint32_t h[8]; uint8_t block[64]; uint64_t size; } sha_t;
static void sha_block(uint32_t *h, const uint8_t *p) {
    uint32_t w[64], v[8]; int t;
    for (t = 0; t < 16; t++) w[t] = (uint32_t)p[t*4] << 24 | (uint32_t)p[t*4+1] << 16 | (uint32_t)p[t*4+2] << 8 | p[t*4+3];
    for (t = 16; t < 64; t++) w[t] = w[t-16] + (ROR(w[t-15],7) ^ ROR(w[t-15],18) ^ (w[t-15] >> 3)) + w[t-7] + (ROR(w[t-2],17) ^ ROR(w[t-2],19) ^ (w[t-2] >> 10));
    dce_memcpy(v, h, sizeof v);
    for (t = 0; t < 64; t++) {
        uint32_t a = v[7] + (ROR(v[4],6) ^ ROR(v[4],11) ^ ROR(v[4],25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[t] + w[t];
        uint32_t b = (ROR(v[0],2) ^ ROR(v[0],13) ^ ROR(v[0],22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        v[7]=v[6]; v[6]=v[5]; v[5]=v[4]; v[4]=v[3]+a; v[3]=v[2]; v[2]=v[1]; v[1]=v[0]; v[0]=a+b;
    }
    for (t = 0; t < 8; t++) h[t] += v[t];
}
static void sha_begin(sha_t *s) {
    static const uint32_t I[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    dce_memcpy(s->h, I, sizeof I); s->size = 0;
}
static void sha_add(sha_t *s, const void *data, size_t n) {
    const uint8_t *p = data;
    while (n) {
        size_t at = (size_t)(s->size % 64), take = 64 - at < n ? 64 - at : n;
        dce_memcpy(s->block + at, p, take); s->size += take; p += take; n -= take;
        if (at + take == 64) sha_block(s->h, s->block);
    }
}
static void sha_end(sha_t *s, uint8_t *out) {
    uint64_t bits = s->size * 8; uint8_t pad = 0x80, zero = 0, len[8]; int i;
    sha_add(s, &pad, 1);
    while (s->size % 64 != 56) sha_add(s, &zero, 1);
    for (i = 0; i < 8; i++) len[i] = (uint8_t)(bits >> (56 - 8*i));
    sha_add(s, len, 8);
    for (i = 0; i < 8; i++) { out[i*4]=(uint8_t)(s->h[i]>>24); out[i*4+1]=(uint8_t)(s->h[i]>>16); out[i*4+2]=(uint8_t)(s->h[i]>>8); out[i*4+3]=(uint8_t)s->h[i]; }
}
void xp_sha256(const void *d, size_t n, uint8_t out[32]) { sha_t s; sha_begin(&s); sha_add(&s, d, n); sha_end(&s, out); }
void xp_hmac(const uint8_t *key, size_t ks, const void *d, size_t n, uint8_t out[32]) {
    uint8_t b[64], inner[32]; sha_t s; int i;
    dce_memset(b, 0, 64);
    if (ks > 64) xp_sha256(key, ks, b); else dce_memcpy(b, key, ks);
    for (i = 0; i < 64; i++) b[i] ^= 0x36;
    sha_begin(&s); sha_add(&s, b, 64); sha_add(&s, d, n); sha_end(&s, inner);
    for (i = 0; i < 64; i++) b[i] ^= 0x36 ^ 0x5c;
    sha_begin(&s); sha_add(&s, b, 64); sha_add(&s, inner, 32); sha_end(&s, out);
}
static void aead_tag(const uint8_t *key, const uint8_t *nonce, const void *ad, size_t ad_size, const uint8_t *ct, size_t size, uint8_t *tag) {
    static const uint8_t zero[64];
    uint8_t block[64], lengths[16]; crypto_poly1305_ctx c; int i;
    crypto_chacha20_ietf(block, zero, 64, key, nonce, 0);
    crypto_poly1305_init(&c, block);
    if (ad_size) crypto_poly1305_update(&c, ad, ad_size);
    if (ad_size % 16) crypto_poly1305_update(&c, zero, 16 - ad_size % 16);
    if (size) crypto_poly1305_update(&c, ct, size);
    if (size % 16) crypto_poly1305_update(&c, zero, 16 - size % 16);
    dce_memset(lengths, 0, 16);
    for (i = 0; i < 4; i++) { lengths[i] = (uint8_t)((uint32_t)ad_size >> (8*i)); lengths[8+i] = (uint8_t)((uint32_t)size >> (8*i)); }
    crypto_poly1305_update(&c, lengths, 16);
    crypto_poly1305_final(&c, tag);
}
size_t xp_aead_seal(const uint8_t key[32], const uint8_t nonce[12], const void *ad, size_t ad_size, const void *plain, size_t size, uint8_t *sealed) {
    crypto_chacha20_ietf(sealed, plain, size, key, nonce, 1);
    aead_tag(key, nonce, ad, ad_size, sealed, size, sealed + size);
    return size + TAG;
}
static int same(const uint8_t *a, const uint8_t *b, size_t n) { uint8_t d = 0; while (n--) d |= *a++ ^ *b++; return d == 0; }
int xp_aead_open(const uint8_t key[32], const uint8_t nonce[12], const void *ad, size_t ad_size, const uint8_t *sealed, size_t size, uint8_t *plain) {
    uint8_t tag[TAG];
    if (size < TAG) return -1;
    size -= TAG;
    aead_tag(key, nonce, ad, ad_size, sealed, size, tag);
    if (!same(tag, sealed + size, TAG)) return -1;
    crypto_chacha20_ietf(plain, sealed, size, key, nonce, 1);
    return (int)size;
}

const char *xp_failure_text(unsigned f) {
    static const char *const t[] = {"none","invite refused","no memory","no socket","no signalling broker","host did not answer","could not reach host, strict NAT","connection lost","host left","no entropy"};
    return f < sizeof t / sizeof *t ? t[f] : "?";
}

/* ---- invite and keys ---- */
static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
int xp_invite_parse(const char *text, uint8_t hash[XP_HASH_BYTES], uint8_t token[XP_TOKEN_BYTES]) {
    uint8_t all[32]; unsigned i;
    if (!text) return 0;
    for (i = 0; i < 64; i++) if (hex(text[i]) < 0) return 0; /* stops at the terminator too */
    if (text[64]) return 0;
    for (i = 0; i < 32; i++) all[i] = (uint8_t)(hex(text[i*2]) << 4 | hex(text[i*2+1]));
    dce_memcpy(hash, all, 16); dce_memcpy(token, all + 16, 16);
    return 1;
}
static void id_from_hash(const uint8_t *hash, uint8_t *id) { dce_memcpy(id, hash, 6); id[0] = (uint8_t)((id[0] & 0xFC) | 2); }
static void derive(const uint8_t *token, const char *label, const uint8_t *id, uint8_t *digest) {
    uint8_t data[22]; size_t n = strlen(label);
    dce_memcpy(data, label, n);
    if (id) { dce_memcpy(data + n, id, 6); n += 6; }
    xp_hmac(token, XP_TOKEN_BYTES, data, n, digest);
}
static void make_topic(const uint8_t *token, const char *label, const uint8_t *id, char *topic) {
    static const char d[] = "0123456789abcdef"; uint8_t digest[32]; int i;
    derive(token, label, id, digest);
    dce_memcpy(topic, "hceu/3/", 7);
    for (i = 0; i < 16; i++) { topic[7+i*2] = d[digest[i] >> 4]; topic[8+i*2] = d[digest[i] & 15]; }
    topic[39] = 0;
}
static uint32_t now(const xp_tunnel_t *t) { return t->io->now_ms(t->ctx); }
static int over(const xp_tunnel_t *t, uint32_t since, uint32_t ms) { return (uint32_t)(now(t) - since) >= ms; }
static void fail(xp_tunnel_t *t, unsigned why) { if (t->state != XP_FAILED) { t->state = XP_FAILED; t->failure = (uint8_t)why; } }

/* ---- Minimal DNS A lookup: the reply must carry this query's id and name ---- */
size_t xp_dns_query(uint8_t *out, size_t cap, const char *host, uint16_t id) {
    size_t n = 12, at = 12; const char *p = host;
    if (cap < 12 + 2 + 4 || !*host) return 0;
    dce_memset(out, 0,
        12); out[0] = (uint8_t)(id >> 8); out[1] = (uint8_t)id; out[2] = 1; out[5] = 1;
    n = 13;
    for (;; p++) {
        if (*p == '.' || !*p) {
            size_t len = n - at - 1;
            if (!len || len > 63) return 0;
            out[at] = (uint8_t)len; at = n;
            if (!*p) break;
            if (n + 1 + 5 > cap) return 0;
            n++;
        } else {
            if (n + 1 + 5 > cap) return 0;
            out[n++] = (uint8_t)*p;
        }
    }
    out[n++] = 0; out[n++] = 0; out[n++] = 1; out[n++] = 0; out[n++] = 1;
    return n;
}
static size_t dns_skip(const uint8_t *m, size_t n, size_t at) {
    while (at < n) {
        unsigned l = m[at];
        if ((l & 0xC0) == 0xC0) return at + 2 <= n ? at + 2 : 0;
        if (l & 0xC0) return 0;
        at += 1u + l;
        if (!l) return at <= n ? at : 0;
    }
    return 0;
}
int xp_dns_answer(const uint8_t *m, size_t n, const uint8_t *query, size_t query_size, uint32_t *ip) {
    size_t at; unsigned answers, i;
    if (n < query_size || query_size < 17 || m[0] != query[0] || m[1] != query[1] || !(m[2] & 0x80) || (m[3] & 15)) return 0;
    if (m[4] != 0 || m[5] != 1 || memcmp(m + 12, query + 12, query_size - 12)) return 0;
    answers = (unsigned)m[6] << 8 | m[7]; at = query_size;
    for (i = 0; i < answers; i++) {
        unsigned type, size;
        if (!(at = dns_skip(m, n, at)) || at + 10 > n) return 0;
        type = (unsigned)m[at] << 8 | m[at + 1]; size = (unsigned)m[at + 8] << 8 | m[at + 9]; at += 10;
        if (size > n - at) return 0;
        if (type == 1 && size == 4 && m[at - 8] == 0 && m[at - 7] == 1) { dce_memcpy(ip, m + at, 4); return 1; }
        at += size;
    }
    return 0;
}
/* ---- MQTT 3.1.1, QoS 0 ---- */
static void broker_close(xp_tunnel_t *t, broker_t *b) {
    if (b->fd >= 0) t->io->close(t->ctx, b->fd);
    /* a connect that never became ready counts as a failure (saturating at 255) */
    if (t->signal && (b->state == B_CONNECTING || b->state == B_ACK) && t->signal->broker_fails < 255) { t->signal->broker_fails++; if (t->broker_bad < 255) t->broker_bad++; }
    b->fd = -1; b->state = B_IDLE; b->since = now(t) | 1; b->in_used = b->out_used = 0;
}
static void broker_flush(xp_tunnel_t *t, broker_t *b) {
    while (b->out_used) {
        int n = t->io->tcp_send(t->ctx, b->fd, b->out, b->out_used);
        if (n == -2) return;
        if (n <= 0) { broker_close(t, b); return; }
        dce_memmove(b->out, b->out + n, b->out_used - (size_t)n); b->out_used = (uint16_t)(b->out_used - n);
    }
}
/* Whole packet or nothing: signalling repeats anyway. */
static void broker_send(xp_tunnel_t *t, broker_t *b, uint8_t type, const uint8_t *body, size_t size) {
    uint8_t h[4]; size_t hs = 1, v = size;
    if (b->fd < 0) return;
    h[0] = type;
    do { uint8_t c = v & 127; v >>= 7; h[hs++] = (uint8_t)(v ? c | 128 : c); } while (v);
    if (b->out_used + hs + size > OUT_BYTES) return;
    dce_memcpy(b->out + b->out_used, h, hs);
    if (size) dce_memcpy(b->out + b->out_used + hs, body, size);
    b->out_used = (uint16_t)(b->out_used + hs + size); b->sent = now(t);
    broker_flush(t, b);
}
static size_t put_string(uint8_t *o, const char *s) { size_t n = strlen(s); o[0] = (uint8_t)(n >> 8); o[1] = (uint8_t)n; dce_memcpy(o + 2, s, n); return n + 2; }
static void publish(xp_tunnel_t *t, const char *topic, const uint8_t *data, size_t size) {
    uint8_t body[2 + TOPIC + MAX_MESSAGE + 28]; int i;
    size_t n = put_string(body, topic);
    if (n + size > sizeof body) return;
    dce_memcpy(body + n, data, size);
    for (i = 0; i < BROKERS; i++) if (t->signal->brokers[i].state == B_READY) broker_send(t, &t->signal->brokers[i], 0x30, body, n + size);
}
static size_t put_candidates(xp_tunnel_t *t, uint8_t *m, int version) {
    xp_signal_t *s = t->signal; xp_endpoint_t c[XP_MAX_CANDIDATES]; unsigned n = 0, i, k;
    uint32_t lan = t->io->local_ip(t->ctx);
    if (lan) { c[n].ip = lan; c[n++].port = t->local_port; }
    for (i = 0; i < s->servers.stun_count && n < XP_MAX_CANDIDATES; i++) {
        if (!s->stun[i].mapped) continue;
        for (k = 0; k < n; k++) if (c[k].ip == s->stun[i].address.ip && c[k].port == s->stun[i].address.port) break;
        if (k == n) c[n++] = s->stun[i].address;
    }
    m[0] = (uint8_t)n;
    for (i = 0; i < n; i++) { dce_memcpy(m + 1 + i*6, &c[i].ip, 4); dce_memcpy(m + 5 + i*6, &c[i].port, 2); }
    k = 1 + n*6;
    if (version == V_WEBRTC) m[k++] = 0;
    return k;
}
static void send_join_version(xp_tunnel_t *t, int version) {
    xp_signal_t *s = t->signal; uint8_t m[MAX_MESSAGE], sealed[MAX_MESSAGE + 28]; size_t n = 0;
    m[n++] = 'J'; m[n++] = (uint8_t)version;
    dce_memcpy(m + n, s->public_key, 32); n += 32;
    dce_memcpy(m + n, s->nonce, 8); n += 8;
    n += put_candidates(t, m + n, version);
    if (t->answered) {
        uint8_t data[6 + MAX_MESSAGE], digest[32];
        dce_memcpy(m + n, s->host_nonce, 8); n += 8;
        dce_memcpy(data, "join", 4); dce_memcpy(data + 4, m, n);
        xp_hmac(s->base, 32, data, 4 + n, digest);
        dce_memcpy(m + n, digest, 16); n += 16;
    }
    t->io->random(t->ctx, sealed, 12);
    n = 12 + xp_aead_seal(s->join_key, sealed, NULL, 0, m, n, sealed + 12);
    publish(t, s->host_topic, sealed, n);
}
static void send_join(xp_tunnel_t *t) {
    xp_signal_t *s = t->signal;
    if (s->version) send_join_version(t, s->version);
    else { send_join_version(t, V_WEBRTC); send_join_version(t, V_ADDR); }
    s->join_sent = now(t) | 1;
}
/* Untrusted addresses: no zero, loopback, link-local, multicast or broadcast. */
unsigned xp_address_class(uint32_t ip) {
    const uint8_t *b = (const uint8_t *)&ip;
    if (!ip) return XP_ADDR_NONE;
    if (b[0] == 10 || (b[0] == 172 && (b[1] & 0xF0) == 16) || (b[0] == 192 && b[1] == 168)) return XP_ADDR_PRIVATE;
    if (b[0] == 100 && (b[1] & 0xC0) == 64) return XP_ADDR_CARRIER;
    if (b[0] == 127 || b[0] >= 224 || (b[0] == 169 && b[1] == 254)) return XP_ADDR_OTHER;
    return XP_ADDR_PUBLIC;
}
const char *xp_address_class_name(unsigned address_class) {
    static const char *const n[] = { "none", "private", "carrier", "public", "other" };
    return n[address_class < sizeof n / sizeof n[0] ? address_class : XP_ADDR_OTHER];
}
static int usable(uint32_t ip, uint16_t port) {
    const uint8_t *b = (const uint8_t *)&ip;
    return b[0] != 0 && b[0] < 224 && b[0] != 127 && !(b[0] == 169 && b[1] == 254) && port != 0;
}
static void add_candidates(xp_tunnel_t *t, const uint8_t *m, unsigned count) {
    unsigned i, k;
    for (i = 0; i < count; i++) {
        uint32_t ip; uint16_t port;
        dce_memcpy(&ip, m + i*6, 4); dce_memcpy(&port, m + 4 + i*6, 2);
        if (!usable(ip, port)) continue;
        for (k = 0; k < t->candidate_count; k++) if (t->candidates[k].ip == ip && t->candidates[k].port == port) break;
        if (k < t->candidate_count) continue;
        k = t->candidate_count < XP_MAX_CANDIDATES ? t->candidate_count++ : XP_MAX_CANDIDATES - 1u;
        t->candidates[k].ip = ip; t->candidates[k].port = port;
    }
}
static void accept_received(xp_tunnel_t *t, const uint8_t *m, size_t size) {
    xp_signal_t *s = t->signal; const uint8_t *host_public = m + 2, *nonce = m + 34, *host_nonce = m + 42;
    const size_t fixed = 50; uint8_t digest[32], base[32], data[6 + MAX_MESSAGE]; int version = m[1]; unsigned count; size_t after;
    if (size < fixed + 1 + 16 || size > MAX_MESSAGE || !same(nonce, s->nonce, 8)) return; /* stale request */
    if (s->version && version != s->version) return;
    if (t->answered && (!same(host_public, s->host_public, 32) || !same(host_nonce, s->host_nonce, 8))) return;
    xp_sha256(host_public, 32, digest);
    if (!same(digest, t->host_hash, XP_HASH_BYTES)) return; /* wrong peer */
    if (t->answered) dce_memcpy(base, s->base, 32);
    else {
        uint8_t shared[32], in[6 + 64]; static const uint8_t zero[32];
        crypto_x25519(shared, s->secret, host_public);
        if (same(shared, zero, 32)) return;
        dce_memcpy(in, "hceu/2", 6); dce_memcpy(in + 6, s->public_key, 32); dce_memcpy(in + 38, host_public, 32);
        xp_hmac(shared, 32, in, sizeof in, base);
    }
    dce_memcpy(data, "accept", 6); dce_memcpy(data + 6, m, size - 16);
    xp_hmac(base, 32, data, 6 + size - 16, digest);
    if (!same(digest, m + size - 16, 16)) return; /* not the host's */
    count = m[fixed];
    if (count > XP_MAX_CANDIDATES || fixed + 1 + count*6 > size - 16) return;
    after = fixed + 1 + count*6;
    if (version == V_WEBRTC) {
        if (after >= size - 16) return;
        if (m[after] == 2) return; /* browser host: WebRTC only */
        if (m[after] == 0 && after + 1 != size - 16) return;
    }
    add_candidates(t, m + fixed + 1, count);
    if (t->answered) return;
    { uint8_t in[7 + 16], secret[32];
      dce_memcpy(in, "session", 7); dce_memcpy(in + 7, nonce, 8); dce_memcpy(in + 15, host_nonce,
          8);
      xp_hmac(base, 32, in, sizeof in, secret);
      /* a host peer: upstream sends with the "joiner" key, receives with "host" */
      xp_hmac(secret, 32, "joiner", 6, t->send_key);
      xp_hmac(secret, 32, "host", 4, t->receive_key); }
    dce_memcpy(s->base, base, 32); dce_memcpy(s->host_public, host_public, 32); dce_memcpy(s->host_nonce, host_nonce, 8);
    s->version = (uint8_t)version;
    t->answered = 1; t->offered = now(t); t->sent = 0; t->receive_window = 1;
    send_join(t);
}
static void broker_packet(xp_tunnel_t *t, broker_t *b, uint8_t type, const uint8_t *body, size_t size) {
    xp_signal_t *s = t->signal;
    if ((type & 0xF0) == 0x20 && size >= 2) {
        if (body[1]) { broker_close(t, b); return; }
        { uint8_t sub[2 + 2 + TOPIC + 1]; size_t n = 0;
          if (++b->packet_id == 0) b->packet_id = 1;
          sub[n++] = (uint8_t)(b->packet_id >> 8); sub[n++] = (uint8_t)b->packet_id;
          n += put_string(sub + n, s->my_topic); sub[n++] = 0;
          b->state = B_READY; s->broker_seen = 1; broker_send(t, b, 0x82, sub, n); s->join_sent = 0; }
    } else if ((type & 0xF0) == 0x30 && size >= 2) {
        size_t ts = (size_t)body[0] << 8 | body[1], off = 2 + ts; unsigned q = (type >> 1) & 3u;
        if (q > 1 || off + (q ? 2u : 0u) > size || ts != strlen(s->my_topic) || memcmp(body + 2, s->my_topic, ts)) return;
        if (q) { broker_send(t, b, 0x40, body + off, 2); off += 2; }
        if (size - off >= 12u + TAG + 2u && size - off <= MAX_MESSAGE + 28u) {
            uint8_t m[MAX_MESSAGE]; int n = xp_aead_open(s->join_key, body + off, NULL, 0, body + off + 12, size - off - 12, m);
            if (n >= 2 && m[0] == 'A' && (m[1] == V_ADDR || m[1] == V_WEBRTC)) accept_received(t, m, (size_t)n);
        }
    }
}
static void broker_read(xp_tunnel_t *t, broker_t *b) {
    int reads;
    for (reads = 0; reads < READ_BUDGET && b->fd >= 0; reads++) {
        size_t used = 0;
        int n = t->io->tcp_recv(t->ctx, b->fd, b->in + b->in_used, (size_t)(IN_BYTES - b->in_used));
        if (n == -2) return;
        if (n <= 0) { broker_close(t, b); return; }
        b->in_used = (uint16_t)(b->in_used + n);
        while (b->fd >= 0 && b->in_used - used >= 2) {
            size_t rem = 0, hs = 1; unsigned shift = 0; int whole = 0;
            while (hs < (size_t)(b->in_used - used) && shift <= 21) {
                uint8_t c = b->in[used + hs++]; rem |= (size_t)(c & 127) << shift; shift += 7;
                if (!(c & 128)) { whole = 1; break; }
            }
            if (shift > 21 && !whole) { broker_close(t, b); return; }
            if (!whole) break;
            if (hs + rem > IN_BYTES) { broker_close(t, b); return; } /* oversized: refuse */
            if (hs + rem > (size_t)(b->in_used - used)) break;
            broker_packet(t, b, b->in[used], b->in + used + hs, rem);
            if (t->state != XP_REACHING || b->fd < 0) return;
            used += hs + rem;
        }
        if (b->fd >= 0 && used) { dce_memmove(b->in, b->in + used, b->in_used - used); b->in_used = (uint16_t)(b->in_used - used); }
    }
}
static void broker_update(xp_tunnel_t *t, broker_t *b) {
    xp_signal_t *s = t->signal;
    if (b->state == B_IDLE) {
        if (b->since && !over(t, b->since, BROKER_RETRY_MS)) return;
        b->entry = s->next_entry; s->next_entry = (uint8_t)((s->next_entry + 1) % s->servers.broker_count);
        b->fd = t->io->tcp_open(t->ctx, s->servers.brokers[b->entry].ip, s->servers.brokers[b->entry].port);
        b->since = now(t) | 1;
        if (b->fd >= 0) b->state = B_CONNECTING;
        else if (s->broker_fails < 255) { s->broker_fails++; if (t->broker_bad < 255) t->broker_bad++; }
        return;
    }
    if (b->state == B_CONNECTING) {
        int r = t->io->tcp_ready(t->ctx, b->fd);
        if (r < 0 || (!r && over(t, b->since, BROKER_CONNECT_MS))) { broker_close(t, b); return; }
        if (r) {
            uint8_t body[64]; size_t n;
            static const uint8_t head[] = {0,4,'M','Q','T','T',4,2,0,60};
            dce_memcpy(body, head, sizeof head); n = sizeof head;
            n += put_string(body + n, s->client_id);
            broker_send(t, b, 0x10, body, n);
            b->state = B_ACK; b->since = now(t) | 1;
        }
        return;
    }
    broker_flush(t, b);
    if (b->fd >= 0) broker_read(t, b);
    if (b->fd < 0 || t->state != XP_REACHING) return;
    if (b->state == B_ACK && over(t, b->since, BROKER_CONNECT_MS)) { broker_close(t, b); return; }
    if (b->state == B_READY && over(t, b->sent, BROKER_PING_MS)) broker_send(t, b, 0xC0, NULL, 0);
}

/* ---- tunnel packets ---- */
static void seal_to(xp_tunnel_t *t, xp_endpoint_t to, const uint8_t *inner, size_t size) {
    uint8_t packet[HEADER + MAX_INNER + TAG], nonce[12]; uint64_t c = ++t->send_counter; int i;
    if (size > MAX_INNER) return;
    packet[0] = MAGIC; dce_memcpy(packet + 1, t->id, 6);
    for (i = 0; i < 8; i++) packet[7 + i] = (uint8_t)(c >> (i * 8));
    dce_memset(nonce, 0, 4); dce_memcpy(nonce + 4, packet + 7, 8);
    size = xp_aead_seal(t->send_key, nonce, packet, HEADER, inner, size, packet + HEADER);
    t->io->udp_send(t->ctx, t->udp_fd, to.ip, to.port, packet, HEADER + size);
    t->packets_out++; t->bytes_out += (uint32_t)(HEADER + size);
}
static void send_inner(xp_tunnel_t *t, const uint8_t *inner, size_t size) { if (t->state == XP_CONNECTED) seal_to(t, t->endpoint, inner, size); }
static void ping(xp_tunnel_t *t, xp_endpoint_t to) {
    uint8_t inner[5]; uint32_t n = now(t);
    inner[0] = P_PING; dce_memcpy(inner + 1, &n, 4);
    seal_to(t, to, inner, 5);
}
static int kcp_output(const char *buffer, int size, ikcpcb *kcp, void *user) {
    xp_tunnel_t *t = user; uint8_t inner[MAX_INNER]; (void)kcp;
    if (size + 1 > MAX_INNER) return -1;
    inner[0] = P_STREAM; dce_memcpy(inner + 1, buffer, (size_t)size);
    send_inner(t, inner, (size_t)size + 1);
    return 0;
}
static void ring_put(uint8_t *ring, uint32_t cap, uint32_t head, uint32_t used, const uint8_t *data, uint32_t n) {
    uint32_t at = (head + used) % cap, first = cap - at < n ? cap - at : n;
    dce_memcpy(ring + at, data, first); dce_memcpy(ring, data + first, n - first);
}
static void ring_get(const uint8_t *ring, uint32_t cap, uint32_t head, uint8_t *data, uint32_t n) {
    uint32_t first = cap - head < n ? cap - head : n;
    dce_memcpy(data, ring + head, first); dce_memcpy(data + first, ring, n - first);
}
static void datagram_received(xp_tunnel_t *t, const uint8_t *inner, size_t size) {
    uint16_t port; uint8_t len[2]; uint32_t n;
    if (size < 5 || !t->udp_open) return;
    dce_memcpy(&port, inner + 3, 2);
    if (port != t->game_port_be) return; /* only our game port */
    n = (uint32_t)size - 5;
    if (n + 2 > XP_DATAGRAM_RING - t->gram_used) return; /* full: unreliable, dropped */
    len[0] = (uint8_t)(n >> 8); len[1] = (uint8_t)n;
    ring_put(t->gram, XP_DATAGRAM_RING, t->gram_head, t->gram_used, len, 2); t->gram_used += 2;
    ring_put(t->gram, XP_DATAGRAM_RING, t->gram_head, t->gram_used, inner + 5, n); t->gram_used += n;
}
static void packet_received(xp_tunnel_t *t, const uint8_t *p, size_t size, uint32_t ip, uint16_t port) {
    uint8_t inner[MAX_INNER], nonce[12]; uint64_t c = 0, behind; int i, n, newest;
    if (size < HEADER + TAG + 1 || size - HEADER - TAG > MAX_INNER || !t->answered) return;
    if (!same(p + 1, t->host_id, 6)) return;
    for (i = 7; i >= 0; i--) c = c << 8 | p[7 + i];
    if (c <= t->receive_highest) {
        behind = t->receive_highest - c;
        if (behind >= 64 || ((t->receive_window >> behind) & 1)) return; /* replay */
    }
    dce_memset(nonce, 0, 4); dce_memcpy(nonce + 4, p + 7, 8);
    n = xp_aead_open(t->receive_key, nonce, p, HEADER, p + HEADER, size - HEADER, inner);
    if (n < 1) return;
    newest = c > t->receive_highest;
    if (newest) { uint64_t a = c - t->receive_highest; t->receive_window = a >= 64 ? 0 : t->receive_window << a; t->receive_highest = c; }
    t->receive_window |= 1ULL << (t->receive_highest - c);
    t->heard = now(t); t->packets_in++; t->bytes_in += (uint32_t)size;
    if (t->state == XP_REACHING) {
        t->state = XP_CONNECTED; t->endpoint.ip = ip; t->endpoint.port = port; t->endpoint_heard = t->heard; t->sent = 0;
    } else if (t->endpoint.ip == ip && t->endpoint.port == port) t->endpoint_heard = t->heard;
    else if (newest && over(t, t->endpoint_heard, SWITCH_MS)) { t->endpoint.ip = ip; t->endpoint.port = port; t->endpoint_heard = t->heard; }
    switch (inner[0]) {
    case P_PING: if (n >= 5) { xp_endpoint_t to; to.ip = ip; to.port = port; inner[0] = P_PONG; seal_to(t, to, inner, 5); } break;
    case P_DATAGRAM: datagram_received(t, inner, (size_t)n); break;
    case P_STREAM:
        if (t->kcp && n >= 25 && ikcp_getconv(inner + 1) == t->kcp_conv) {
            t->stat_kcp_in++;
            if (ikcp_input(t->kcp, (const char *)inner + 1, n - 1) < 0) t->stat_kcp_bad++;
        }
        break;
    case P_BYE: fail(t, XP_FAIL_HOST_LEFT); break;
    default: break;
    }
}
static void stun_received(xp_tunnel_t *t, const uint8_t *p, size_t size, uint32_t ip, uint16_t port) {
    xp_signal_t *s = t->signal; unsigned i; size_t off;
    if (!s || size < 20 || p[0] != 1 || p[1] != 1) return;
    for (i = 0; i < s->servers.stun_count; i++)
        if (s->servers.stun[i].ip == ip && s->servers.stun[i].port == port && !memcmp(p + 8, s->stun[i].transaction, 12)) break;
    if (i == s->servers.stun_count) return;
    for (off = 20; off + 4 <= size; ) {
        unsigned type = (unsigned)p[off] << 8 | p[off+1], len = (unsigned)p[off+2] << 8 | p[off+3]; const uint8_t *v = p + off + 4;
        if (off + 4 + len > size) return;
        if ((type == 0x20 || type == 1) && len >= 8 && v[1] == 1) {
            uint8_t pt[2], a[4]; int k;
            dce_memcpy(pt, v + 2, 2); dce_memcpy(a, v + 4, 4);
            if (type == 0x20) { for (k = 0; k < 2; k++) pt[k] ^= p[4+k]; for (k = 0; k < 4; k++) a[k] ^= p[4+k]; }
            dce_memcpy(&s->stun[i].address.ip, a, 4); dce_memcpy(&s->stun[i].address.port, pt, 2);
            if (usable(s->stun[i].address.ip, s->stun[i].address.port)) { if (!s->stun[i].mapped && t->stun_ok < 255) t->stun_ok++; s->stun[i].mapped = 1; if (!t->mapped_class) t->mapped_class = (uint8_t)xp_address_class(s->stun[i].address.ip); }
            return;
        }
        off += 4 + ((len + 3u) & ~3u);
    }
}
static void udp_read(xp_tunnel_t *t) {
    static uint8_t packet[HEADER + MAX_INNER + TAG]; /* one worker owns it */
    int reads;
    for (reads = 0; reads < UDP_READS; reads++) {
        uint32_t ip; uint16_t port;
        int n = t->io->udp_recv(t->ctx, t->udp_fd, packet, sizeof packet, &ip, &port);
        if (n < 0) return;
        if (n >= 1 && packet[0] == MAGIC) packet_received(t, packet, (size_t)n, ip, port);
        else if (n >= 20 && packet[4] == 0x21 && packet[5] == 0x12 && packet[6] == 0xA4 && packet[7] == 0x42) stun_received(t, packet, (size_t)n, ip, port);
        if (t->state == XP_FAILED) return;
    }
}
static int stun_settled(const xp_signal_t *s) {
    unsigned i;
    for (i = 0; i < s->servers.stun_count; i++) if (s->stun[i].mapped) return 1;
    for (i = 0; i < s->servers.stun_count; i++) if (s->stun[i].tries < STUN_TRIES) return 0;
    return 1;
}
static void stun_update(xp_tunnel_t *t) {
    xp_signal_t *s = t->signal; unsigned i;
    for (i = 0; i < s->servers.stun_count; i++) {
        uint8_t q[20];
        if (s->stun[i].mapped || s->stun[i].tries >= STUN_TRIES || (s->stun[i].tries && !over(t, s->stun[i].sent, STUN_RETRY_MS))) continue;
        if (!s->stun[i].tries) t->io->random(t->ctx, s->stun[i].transaction, 12);
        dce_memset(q, 0, 20); q[1] = 1; q[4] = 0x21; q[5] = 0x12; q[6] = 0xA4; q[7] = 0x42;
        dce_memcpy(q + 8, s->stun[i].transaction, 12);
        t->io->udp_send(t->ctx, t->udp_fd, s->servers.stun[i].ip, s->servers.stun[i].port, q, 20);
        s->stun[i].sent = now(t); s->stun[i].tries++;
    }
}
static void signal_free(xp_tunnel_t *t) {
    if (t->signal) {
        int i;
        for (i = 0; i < BROKERS; i++) broker_close(t, &t->signal->brokers[i]);
        crypto_wipe(t->signal, sizeof *t->signal);
        free(t->signal); t->signal = NULL;
    }
}
static void signal_update(xp_tunnel_t *t) {
    xp_signal_t *s = t->signal; int i, ready = 0;
    if (!t->answered) {
        if (over(t, t->started, JOIN_LIMIT_MS)) { fail(t, XP_FAIL_NO_ANSWER); return; }
    } else if (over(t, t->offered, PUNCH_LIMIT_MS)) { fail(t, XP_FAIL_NAT); return; }
    stun_update(t);
    if (!stun_settled(s)) return;
    for (i = 0; i < BROKERS && i < s->servers.broker_count && t->state == XP_REACHING; i++) { /* same client id: one link per listed broker */
        broker_update(t, &s->brokers[i]);
        ready |= s->brokers[i].state == B_READY;
    }
    /* Every listed broker refused or timed out BROKER_FAILS times and none ever came up: say so now, not NO_ANSWER at 90 s. */
    if (t->state == XP_REACHING && !s->broker_seen && s->broker_fails >= BROKER_FAILS * (s->servers.broker_count < BROKERS ? s->servers.broker_count : BROKERS)) {
        fail(t, XP_FAIL_NO_BROKER);
        return;
    }
    if (t->state != XP_REACHING || !ready) return;
    if (!t->answered && over(t, s->nonce_time, RENONCE_MS)) {
        t->io->random(t->ctx, s->nonce, 8); s->nonce_time = now(t) | 1; s->join_sent = 0;
    }
    if (!s->join_sent || over(t, s->join_sent, JOIN_MS)) send_join(t);
}

/* ---- public ---- */
int xp_begin(xp_tunnel_t *t, const xp_io_t *io, void *ctx, const char *invite, const xp_servers_t *servers) {
    uint8_t token[XP_TOKEN_BYTES], digest[32]; xp_signal_t *s; static const char an[] = "abcdefghijklmnopqrstuvwxyz0123456789"; unsigned i;
    dce_memset(t, 0, offsetof(xp_tunnel_t, stream));
    t->io = io; t->ctx = ctx; t->udp_fd = -1; t->state = XP_FAILED;
    if (io->local_ip) t->lan_class = (uint8_t)xp_address_class(io->local_ip(ctx));
    if (!servers || !xp_invite_parse(invite, t->host_hash, token)) { t->failure = XP_FAIL_INVITE; return -1; }
    if (!servers->broker_count) { t->failure = XP_FAIL_NO_BROKER; return -1; }
    if (!(s = calloc(1, sizeof *s))) { t->failure = XP_FAIL_MEMORY; return -1; }
    t->signal = s; s->servers = *servers; t->broker_n = servers->broker_count; t->stun_n = servers->stun_count;
    for (i = 0; i < BROKERS; i++) s->brokers[i].fd = -1;
    id_from_hash(t->host_hash, t->host_id);
    io->random(ctx, s->secret, 32);
    crypto_x25519_public_key(s->public_key, s->secret);
    xp_sha256(s->public_key, 32, digest);
    id_from_hash(digest, t->id);
    derive(token, "seal", NULL, s->join_key);   /* #338: keyed by the invite's token alone: anyone holding the invite (public: every listing, the pinned rows of config/xppins.cfg) can open a
                                                    * join and read the joiner's LAN and STUN address. The joiner knows only host_hash before ACCEPT, so no DH key exists yet; binding the seal
                                                    * to the host needs its public key in the invite (an invite v2, the host clients and the server too): the wire stays as the other clients
                                                    * speak it (crossplay). Admission is not the token: ACCEPT must hash to host_hash and carry the DH-keyed MAC (accept_received). This side
                                                    * only joins (it sends 'J', never answers one): a rate limit on sealed J messages is the host's and the server's. */
    make_topic(token, "host", t->host_id, s->host_topic);
    make_topic(token, "joiner", t->id, s->my_topic);
    io->random(ctx, s->nonce, 8); s->nonce_time = io->now_ms(ctx) | 1;
    io->random(ctx, s->client_id, 20);
    for (i = 0; i < 20; i++) s->client_id[i] = an[(uint8_t)s->client_id[i] % 36u];
    s->client_id[20] = 0;
    crypto_wipe(token, sizeof token);
    t->udp_fd = io->udp_open(ctx, &t->local_port);
    if (t->udp_fd < 0) { signal_free(t); t->failure = XP_FAIL_SOCKET; return -1; }
    t->started = io->now_ms(ctx); t->state = XP_REACHING;
    return 0;
}
int xp_step(xp_tunnel_t *t) {
    if (t->state != XP_REACHING && t->state != XP_CONNECTED) return t->state;
    udp_read(t);
    if (t->state == XP_REACHING) {
        signal_update(t);
        if (t->state == XP_REACHING && t->answered && (!t->sent || over(t, t->sent, PUNCH_MS))) {
            unsigned i;
            for (i = 0; i < t->candidate_count; i++) ping(t, t->candidates[i]);
            t->sent = now(t) | 1;
        }
    }
    if (t->state == XP_CONNECTED) {
        signal_free(t); /* brokers, TCP, STUN state drained before match load */
        if (over(t, t->heard, PEER_MS)) { fail(t, XP_FAIL_LOST); return t->state; }
        if (!t->sent || over(t, t->sent, PING_MS)) { ping(t, t->endpoint); t->sent = now(t) | 1; }
        if (t->kcp) {
            static char m[1 + CHUNK];
            ikcp_update(t->kcp, now(t));
            for (;;) {
                int n = ikcp_peeksize(t->kcp);
                if (n <= 0) break;
                if (n > (int)sizeof m) { fail(t, XP_FAIL_LOST); return t->state; }
                if ((uint32_t)n - 1u > XP_STREAM_RING - t->stream_used) { t->stat_flow_break++; break; } /* flow control */
                n = ikcp_recv(t->kcp, m, n);
                if (n <= 0) break;
                if (m[0] == S_DATA) {
                    ring_put(t->stream, XP_STREAM_RING, t->stream_head, t->stream_used, (const uint8_t *)m + 1, (uint32_t)n - 1u);
                    t->stream_used += (uint32_t)n - 1u;
                } else if (m[0] == S_CLOSE) t->stream_remote_closed = 1;
            }
            if (t->kcp->state == (IUINT32)-1) { fail(t, XP_FAIL_LOST); return t->state; }
        }
    }
    return t->state;
}
void xp_end(xp_tunnel_t *t) {
    if (!t || !t->io) return;
    if (t->state == XP_CONNECTED) { uint8_t bye = P_BYE; send_inner(t, &bye, 1); }
    signal_free(t);
    if (t->kcp) { ikcp_release(t->kcp); t->kcp = NULL; }
    if (t->udp_fd >= 0) t->io->close(t->ctx, t->udp_fd);
    t->udp_fd = -1;
    crypto_wipe(t->send_key, 32); crypto_wipe(t->receive_key, 32);
    t->state = XP_IDLE; t->stream_open = t->udp_open = 0;
}

/* ---- transport seam ---- */
static int route_ok(uint32_t ip, uint16_t port) { return ip == XP_ROUTE_IP && port == XP_GAME_PORT; }
static uint16_t big(uint16_t v) { uint8_t b[2]; uint16_t r; b[0] = (uint8_t)(v >> 8); b[1] = (uint8_t)v; dce_memcpy(&r, b, 2); return r; }
int xp_open_udp(xp_tunnel_t *t, uint32_t ip, uint16_t port, uint16_t local_port, uint16_t *bound) {
    uint16_t chosen = local_port ? local_port : XP_CLIENT_PORT;
    if (t->state != XP_CONNECTED || !route_ok(ip, port) || t->udp_open) return -1;
    t->game_port_be = big(chosen);
    if (bound) *bound = chosen;
    t->udp_open = 1; t->gram_head = t->gram_used = 0;
    return 2;
}
int xp_open_tcp(xp_tunnel_t *t, uint32_t ip, uint16_t port) {
    uint8_t open[5]; uint16_t v;
    if (t->state != XP_CONNECTED || !route_ok(ip, port) || t->stream_open) return -1;
    if (t->kcp) { ikcp_release(t->kcp); t->kcp = NULL; }
    t->io->random(t->ctx, &t->kcp_conv, 4); t->kcp_conv |= 1;
    if (!(t->kcp = ikcp_create(t->kcp_conv, t))) return -1;
    ikcp_setoutput(t->kcp, kcp_output);
    ikcp_nodelay(t->kcp, 1, 10, 2, 1);
    ikcp_wndsize(t->kcp, KCP_WINDOW, KCP_WINDOW);
    /* ikcp_wndsize raises a receive window to at least 128 (ikcp.c IKCP_WND_RCV), so it is set directly: 32 on broadband (PR #55 S2-1, #64: 128 let a busy game thread queue
     * about 159 KB in rcv_queue plus as much out of order), the slow line's own window on a modem. The host's KCP obeys the advertised window. */
    t->kcp->rcv_wnd = t->stream_window ? t->stream_window : KCP_WINDOW;
    ikcp_setmtu(t->kcp, KCP_MTU);
    open[0] = S_OPEN;
    v = big(port); dce_memcpy(open + 1, &v, 2);
    v = big(XP_CLIENT_PORT); dce_memcpy(open + 3, &v, 2);
    ikcp_send(t->kcp, (const char *)open, 5);
    t->stream_open = 1; t->stream_remote_closed = t->stream_local_closed = 0; t->stream_head = t->stream_used = 0;
    return 1;
}
int xp_ready(xp_tunnel_t *t, int fd) {
    if (t->state != XP_CONNECTED) return -1;
    return fd == 1 && t->stream_open ? 1 : -1;
}
int xp_send(xp_tunnel_t *t, int fd, const void *data, size_t size) {
    if (t->state != XP_CONNECTED) return -1;
    if (fd == 2) {
        uint8_t inner[MAX_INNER]; uint16_t v;
        if (size + 5 > MAX_INNER || !t->udp_open) return -1;
        inner[0] = P_DATAGRAM; dce_memcpy(inner + 1, &t->game_port_be, 2);
        v = big(XP_GAME_PORT); dce_memcpy(inner + 3, &v, 2);
        dce_memcpy(inner + 5, data, size);
        send_inner(t, inner, size + 5);
        return (int)size;
    }
    if (fd == 1 && t->kcp && t->stream_open) {
        uint8_t m[1 + CHUNK]; size_t n = size < CHUNK ? size : CHUNK;
        if (t->stream_remote_closed) return -1;
        if (ikcp_waitsnd(t->kcp) >= STREAM_WINDOW) return -2;
        m[0] = S_DATA; dce_memcpy(m + 1, data, n);
        ikcp_send(t->kcp, (const char *)m, (int)n + 1);
        return (int)n;
    }
    return -1;
}
int xp_recv(xp_tunnel_t *t, int fd, void *data, size_t size) {
    if (t->state != XP_CONNECTED) return -1;
    if (fd == 2) {
        uint8_t len[2]; uint32_t n, take;
        if (!t->gram_used) return -2;
        ring_get(t->gram, XP_DATAGRAM_RING, t->gram_head, len, 2);
        t->gram_head = (t->gram_head + 2) % XP_DATAGRAM_RING;
        n = (uint32_t)len[0] << 8 | len[1];
        take = n < size ? n : (uint32_t)size;
        ring_get(t->gram, XP_DATAGRAM_RING, t->gram_head, data, take);
        t->gram_head = (t->gram_head + n) % XP_DATAGRAM_RING; t->gram_used -= n + 2;
        return (int)take;
    }
    if (fd == 1) {
        uint32_t n;
        if (!t->stream_used) return t->stream_remote_closed ? 0 : -2;
        n = t->stream_used < size ? t->stream_used : (uint32_t)size;
        ring_get(t->stream, XP_STREAM_RING, t->stream_head, data, n);
        t->stream_head = (t->stream_head + n) % XP_STREAM_RING; t->stream_used -= n;
        t->stat_recv_calls++; t->stat_recv_bytes += n;
        return (int)n;
    }
    return -1;
}
void xp_close_fd(xp_tunnel_t *t, int fd) {
    if (fd == 1 && t->stream_open && t->kcp && !t->stream_local_closed && t->state == XP_CONNECTED) {
        uint8_t c = S_CLOSE; ikcp_send(t->kcp, (const char *)&c, 1); ikcp_flush(t->kcp);
        t->stream_local_closed = 1;
    }
    if (fd == 1) t->stream_open = 0;
    if (fd == 2) t->udp_open = 0;
}

/* The DCESTREAM row (opence_lobby.c, NET_MODEM_DIAG images only; mk/mp.mk passes -DNET_MODEM_DIAG to this object). At most
 * XP_STREAM_DIAG_MAX bytes: the old row was about 550 B every 5 s, and at 115200 baud (94 ms per KB) that is a 50 ms stall
 * in the game loop (issue #240 C2-1). The fields kept are the ones a wedge shows in; the lobby's own prefix keeps the byte counts. */
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
#define XP_STREAM_DIAG_MAX 160u
size_t xp_stream_diag(const xp_tunnel_t *t, char *out, size_t cap) {
    const struct IKCPCB *k = t->kcp;
    int n;
    if (!out || !cap) return 0;
    if (cap > XP_STREAM_DIAG_MAX) cap = XP_STREAM_DIAG_MAX;
    if (!k) n = snprintf(out, cap, "tun st=%u no kcp pin=%lu pout=%lu", (unsigned)t->state, (unsigned long)t->packets_in, (unsigned long)t->packets_out);
    else n = snprintf(out, cap,
        "tun st=%u kcp=%lu rcv=%lu q=%lu snd=%lu/%lu buf=%lu/%lu rwnd=%lu rto=%ld ring=%lu kin=%lu bad=%lu brk=%lu heard=%lu",
        (unsigned)t->state, (unsigned long)k->state, (unsigned long)k->rcv_nxt, (unsigned long)k->nrcv_que,
        (unsigned long)k->snd_una, (unsigned long)k->snd_nxt, (unsigned long)k->nsnd_buf, (unsigned long)k->nsnd_que,
        (unsigned long)k->rmt_wnd, (long)k->rx_rto, (unsigned long)t->stream_used, (unsigned long)t->stat_kcp_in,
        (unsigned long)t->stat_kcp_bad, (unsigned long)t->stat_flow_break, (unsigned long)(now((xp_tunnel_t *)t) - t->heard));
    if (n < 0) return 0;
    return (size_t)n < cap ? (size_t)n : cap - 1u;
}
#endif
