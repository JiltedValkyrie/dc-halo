/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Host tests for the invite tunnel joiner, against a synthetic network and a synthetic host
 * written from the wire description. Live interop with a real host is a separate gate. */
#include "../src/net/xp_tunnel.h"
#include "ikcp.h"
#include "monocypher.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- heap watch ---- */
static long live;
void *__real_malloc(size_t); void __real_free(void *); void *__real_calloc(size_t, size_t);
void *__wrap_malloc(size_t n) { void *p = __real_malloc(n); if (p) live++; return p; }
void *__wrap_calloc(size_t a, size_t b) { void *p = __real_calloc(a, b); if (p) live++; return p; }
void __wrap_free(void *p) { if (p) live--; __real_free(p); }

/* ---- fake network ---- */
typedef struct { uint8_t data[1600]; int size; uint32_t ip; uint16_t port; } gram_t;
static uint32_t clk = 1000; static unsigned rnd = 7;
static gram_t up[64], down[64]; static int upn, downn;
static uint8_t tcp_in[2][4096], tcp_out[2][4096]; static int tcp_in_n[2], tcp_out_n[2], tcp_open[2], tcp_opens, closes, opens;
static int brokers_dead, udp_dead; static uint32_t dead_ip;   /* dead_ip: only that broker refuses */
static uint32_t n_now(void *c) { (void)c; return clk; }
static void n_rand(void *c, void *o, size_t n) { uint8_t *p = o; (void)c; while (n--) { rnd = rnd * 1103515245u + 12345u; *p++ = (uint8_t)(rnd >> 16); } }
static uint32_t n_lan(void *c) { (void)c; return 0x6401A8C0u; }
static int n_uopen(void *c, uint16_t *p) { (void)c; if (udp_dead) return -1; *p = 0x1234; opens++; return 50; }
static int n_usend(void *c, int fd, uint32_t ip, uint16_t port, const void *d, size_t n) { (void)c; (void)fd; if (upn < 64 && n <= 1600) { memcpy(up[upn].data, d, n); up[upn].size = (int)n; up[upn].ip = ip; up[upn++].port = port; } return (int)n; }
static int n_urecv(void *c, int fd, void *d, size_t cap, uint32_t *ip, uint16_t *port) { (void)c; (void)fd; (void)cap;
    if (!downn) return -2; { int n = down[0].size; memcpy(d, down[0].data, (size_t)n); *ip = down[0].ip; *port = down[0].port; memmove(down, down + 1, sizeof(gram_t) * (size_t)--downn); return n; } }
static int n_topen(void *c, uint32_t ip, uint16_t port) { int i; (void)c; (void)ip; (void)port; if (brokers_dead || (dead_ip && ip == dead_ip)) return -1; for (i = 0; i < 2; i++) if (!tcp_open[i]) { tcp_open[i] = 1; tcp_in_n[i] = tcp_out_n[i] = 0; tcp_opens++; opens++; return 10 + i; } return -1; }
static int n_tready(void *c, int fd) { (void)c; (void)fd; return 1; }
static int n_tsend(void *c, int fd, const void *d, size_t n) { (void)c; memcpy(tcp_out[fd-10] + tcp_out_n[fd-10], d, n); tcp_out_n[fd-10] += (int)n; assert(tcp_out_n[fd-10] < 4096); return (int)n; }
static int n_trecv(void *c, int fd, void *d, size_t cap) { int i = fd - 10, n = tcp_in_n[i] < (int)cap ? tcp_in_n[i] : (int)cap; (void)c; if (!n) return -2; memcpy(d, tcp_in[i], (size_t)n); memmove(tcp_in[i], tcp_in[i] + n, (size_t)(tcp_in_n[i] -= n)); return n; }
static void n_close(void *c, int fd) { (void)c; closes++; if (fd == 10 || fd == 11) tcp_open[fd-10] = 0; }
static const xp_io_t io = {n_now, n_rand, n_lan, n_uopen, n_usend, n_urecv, n_topen, n_tready, n_tsend, n_trecv, n_close};
static void net_reset(void) { upn = downn = tcp_opens = closes = opens = brokers_dead = udp_dead = 0; dead_ip = 0; memset(tcp_open, 0, sizeof tcp_open); memset(tcp_in_n, 0, sizeof tcp_in_n); memset(tcp_out_n, 0, sizeof tcp_out_n); clk += 100000; live = 0; }

/* ---- synthetic host ---- */
typedef struct {
    uint8_t secret[32], pub[32], hash[16], id[6], token[16], join_key[32], send_key[32], recv_key[32], base[32], nonce[8], jpub[32], jnonce[8], jid[6];
    char topic[40], jtopic[40], invite[65]; uint64_t counter, highest; int proven, joined, heard_open, version; uint32_t kcp_conv; ikcpcb *kcp; char stream_got[2048]; int stream_got_n; uint8_t last_packet[1600]; int last_size;
} host_t;
static host_t H;
static void topic_of(const uint8_t *tok, const char *label, const uint8_t *id, char *out) {
    uint8_t d[22], dg[32]; size_t n = strlen(label); int i; static const char x[] = "0123456789abcdef";
    memcpy(d, label, n); memcpy(d + n, id, 6); xp_hmac(tok, 16, d, n + 6, dg);
    memcpy(out, "hceu/3/", 7); for (i = 0; i < 16; i++) { out[7+i*2] = x[dg[i]>>4]; out[8+i*2] = x[dg[i]&15]; } out[39] = 0;
}
static void host_setup(void) {
    int i; static const char x[] = "0123456789abcdef"; uint8_t dg[32];
    memset(&H, 0, sizeof H);
    n_rand(0, H.secret, 32); crypto_x25519_public_key(H.pub, H.secret); n_rand(0, H.token, 16); n_rand(0, H.nonce, 8);
    xp_sha256(H.pub, 32, dg); memcpy(H.hash, dg, 16); memcpy(H.id, dg, 6); H.id[0] = (uint8_t)((H.id[0] & 0xFC) | 2);
    xp_hmac(H.token, 16, "seal", 4, H.join_key); topic_of(H.token, "host", H.id, H.topic);
    for (i = 0; i < 16; i++) { H.invite[i*2] = x[H.hash[i]>>4]; H.invite[i*2+1] = x[H.hash[i]&15]; H.invite[32+i*2] = x[H.token[i]>>4]; H.invite[33+i*2] = x[H.token[i]&15]; }
    H.version = 4;
}
static void broker_deliver(int b, const char *topic, const uint8_t *payload, int size) {
    uint8_t *o = tcp_in[b] + tcp_in_n[b]; int tl = (int)strlen(topic), rem = 2 + tl + size, h = 1;
    o[0] = 0x30; { int v = rem; do { uint8_t c = v & 127; v >>= 7; o[h++] = (uint8_t)(v ? c|128 : c); } while (v); }
    o[h++] = 0; o[h++] = (uint8_t)tl; memcpy(o + h, topic, (size_t)tl); h += tl; memcpy(o + h, payload, (size_t)size); tcp_in_n[b] += h + size;
}
enum { ACC_GOOD, ACC_WRONG_KEY, ACC_BAD_TAG, ACC_STALE_NONCE, ACC_BROWSER };
static void host_accept(int b, int mode, const uint8_t *cand, int count) {
    uint8_t m[256], sealed[300], shared[32], in[70], tag[32], data[300], secret_key[32], pub[32], basek[32]; int n = 0;
    memcpy(secret_key, H.secret, 32); memcpy(pub, H.pub, 32);
    if (mode == ACC_WRONG_KEY) { n_rand(0, secret_key, 32); crypto_x25519_public_key(pub, secret_key); }
    crypto_x25519(shared, secret_key, H.jpub);
    memcpy(in, "hceu/2", 6); memcpy(in+6, H.jpub, 32); memcpy(in+38, pub, 32); xp_hmac(shared, 32, in, 70, basek);
    if (mode == ACC_GOOD) memcpy(H.base, basek, 32);
    m[n++] = 'A'; m[n++] = (uint8_t)H.version; memcpy(m+n, pub, 32); n += 32;
    memcpy(m+n, H.jnonce, 8); if (mode == ACC_STALE_NONCE) m[n] ^= 1; n += 8;
    memcpy(m+n, H.nonce, 8); n += 8;
    m[n++] = (uint8_t)count; memcpy(m+n, cand, (size_t)count*6); n += count*6;
    if (H.version == 4) m[n++] = mode == ACC_BROWSER ? 2 : 0;
    memcpy(data, "accept", 6); memcpy(data+6, m, (size_t)n); xp_hmac(basek, 32, data, 6u+(size_t)n, tag);
    memcpy(m+n, tag, 16); if (mode == ACC_BAD_TAG) m[n] ^= 1; n += 16;
    n_rand(0, sealed, 12); n = 12 + (int)xp_aead_seal(H.join_key, sealed, NULL, 0, m, (size_t)n, sealed+12);
    { char t[40]; topic_of(H.token, "joiner", H.jid, t); broker_deliver(b, t, sealed, n); }
    if (mode == ACC_GOOD) {
        uint8_t i2[23], sec[32];
        memcpy(i2, "session", 7); memcpy(i2+7, H.jnonce, 8); memcpy(i2+15, H.nonce, 8); xp_hmac(H.base, 32, i2, 23, sec);
        xp_hmac(sec, 32, "joiner", 6, H.recv_key); xp_hmac(sec, 32, "host", 4, H.send_key);
    }
}
/* Consume everything the joiner wrote to broker b: reply CONNACK, read JOINs. Returns JOINs seen. */
static int host_read_broker(int b) {
    int off = 0, joins = 0;
    while (off < tcp_out_n[b]) {
        uint8_t *p = tcp_out[b] + off; int rem = 0, s = 0, h = 1; uint8_t c;
        do { c = p[h++]; rem |= (c & 127) << s; s += 7; } while (c & 128);
        if ((p[0] & 0xF0) == 0x10) { static const uint8_t ack[] = {0x20, 2, 0, 0}; memcpy(tcp_in[b] + tcp_in_n[b], ack, 4); tcp_in_n[b] += 4; }
        else if ((p[0] & 0xF0) == 0x30) {
            uint8_t *body = p + h; int tl = body[0] << 8 | body[1]; char t[64]; uint8_t m[600]; int n;
            memcpy(t, body+2, (size_t)tl); t[tl] = 0;
            assert(!strcmp(t, H.topic));
            n = xp_aead_open(H.join_key, body+2+tl, NULL, 0, body+2+tl+12, (size_t)(rem-2-tl-12), m);
            assert(n > 42 && m[0] == 'J');
            memcpy(H.jpub, m+2, 32); memcpy(H.jnonce, m+34, 8);
            { uint8_t dg[32]; xp_sha256(H.jpub, 32, dg); memcpy(H.jid, dg, 6); H.jid[0] = (uint8_t)((H.jid[0] & 0xFC) | 2); }
            joins++;
            { int a = 42 + 1 + m[42]*6 + (m[1] == 4 ? 1 : 0);
              if (n == a + 24 && H.base[0] | H.base[1] | H.base[2]) { uint8_t d[600], tg[32]; memcpy(d, "join", 4); memcpy(d+4, m, (size_t)n-16); xp_hmac(H.base, 32, d, 4u+(size_t)n-16u, tg); assert(!memcmp(tg, m+n-16, 16)); assert(!memcmp(m+a, H.nonce, 8)); H.proven = 1; } }
        }
        off += h + rem;
    }
    tcp_out_n[b] = 0;
    return joins;
}
static void host_packet(const uint8_t *inner, int size) {
    uint8_t p[1600], nonce[12]; uint64_t c = ++H.counter; int i, n;
    p[0] = 0x69; memcpy(p+1, H.id, 6); for (i = 0; i < 8; i++) p[7+i] = (uint8_t)(c >> (8*i));
    memset(nonce, 0, 4); memcpy(nonce+4, p+7, 8);
    n = (int)xp_aead_seal(H.send_key, nonce, p, 15, inner, (size_t)size, p+15);
    memcpy(down[downn].data, p, (size_t)n+15); down[downn].size = n+15; down[downn].ip = 0x0100007Fu ^ 0x7E; down[downn].port = 0x4444; downn++;
    memcpy(H.last_packet, p, (size_t)n+15); H.last_size = n+15;
}
static int kcp_out(const char *b, int n, ikcpcb *k, void *u) { uint8_t i[1500]; (void)k; (void)u; i[0] = 4; memcpy(i+1, b, (size_t)n); host_packet(i, n+1); return 0; }
/* Open what the joiner sent over UDP: ping -> pong, stream -> kcp, datagram echo. */
static void host_udp(void) {
    int k;
    for (k = 0; k < upn; k++) {
        uint8_t in[1500], nonce[12]; int n; uint8_t *p = up[k].data;
        if (p[0] != 0x69 || !H.send_key[0] && !H.send_key[1]) continue;
        memset(nonce, 0, 4); memcpy(nonce+4, p+7, 8);
        n = xp_aead_open(H.recv_key, nonce, p, 15, p+15, (size_t)up[k].size-15, in);
        if (n < 1) continue;
        if (in[0] == 1) { in[0] = 2; host_packet(in, 5); H.joined = 1; }
        else if (in[0] == 4) {
            if (!H.kcp) { H.kcp_conv = ikcp_getconv(in+1); H.kcp = ikcp_create(H.kcp_conv, 0); ikcp_setoutput(H.kcp, kcp_out); ikcp_nodelay(H.kcp, 1, 10, 2, 1); ikcp_wndsize(H.kcp, 256, 256); ikcp_setmtu(H.kcp, 1200); }
            ikcp_input(H.kcp, (char *)in+1, n-1);
        } else if (in[0] == 3) { uint8_t tmp[2]; memcpy(tmp, in+1, 2); memcpy(in+1, in+3, 2); memcpy(in+3, tmp, 2); memcpy(H.stream_got + 1000, in+5, (size_t)n-5); host_packet(in, n); }
    }
    upn = 0;
}
static xp_tunnel_t T;
static xp_servers_t servers(void) {
    xp_servers_t s; memset(&s, 0, sizeof s);
    s.brokers[0].ip = 0x01010101; s.brokers[0].port = 1; s.brokers[1].ip = 0x02020202; s.brokers[1].port = 1; s.broker_count = 2;
    s.stun[0].ip = 0x03030303; s.stun[0].port = 2; s.stun_count = 1;
    return s;
}
static void answer_stun(void) {
    int k;
    for (k = 0; k < upn; k++) if (up[k].data[0] == 0 && up[k].data[1] == 1) {
        uint8_t r[32] = {1,1,0,12,0x21,0x12,0xA4,0x42};
        memcpy(r+8, up[k].data+8, 12); r[20]=0; r[21]=0x20; r[22]=0; r[23]=8; r[25]=1;
        r[26]=0x55^0x21; r[27]=0x66^0x12; r[28]=8^0x21; r[29]=8^0x12; r[30]=4^0xA4; r[31]=4^0x42;
        memcpy(down[downn].data, r, 32); down[downn].size = 32; down[downn].ip = up[k].ip; down[downn].port = up[k].port; downn++;
    }
    upn = 0;
}
static void ticks(int ms, int with_host) {
    int i;
    for (i = 0; i < ms; i += 10) {
        clk += 10; xp_step(&T);
        if (with_host) { host_read_broker(0); host_read_broker(1); }
        if (with_host == 2) host_udp(); else if (with_host) answer_stun();
        if (H.kcp) { ikcp_update(H.kcp, clk); }
    }
}
static void reach_join(void) {
    xp_servers_t s = servers(); int i;
    host_setup();
    assert(xp_begin(&T, &io, 0, H.invite, &s) == 0);
    for (i = 0; i < 100 && !(H.jpub[0] | H.jpub[1]); i++) ticks(10, 1);
    assert(H.jpub[0] | H.jpub[1]);
}
static void connect_full(void) {
    uint8_t cand[6] = {8,8,4,4,0x11,0x22}; int i;
    reach_join();
    host_accept(0, ACC_GOOD, cand, 1);
    for (i = 0; i < 100 && T.state != XP_CONNECTED; i++) ticks(10, 2);
    assert(T.state == XP_CONNECTED);
    assert(T.signal == NULL); /* drained once reached */
    assert(H.proven);
    assert(T.broker_n == 2 && T.stun_n == 1 && T.stun_ok == 1 && T.answered == 1 && T.broker_bad <= T.broker_n);   /* D4: the XPROUTE row's counters (a broker torn down at connect counts as bfail) */
}

/* ---- vectors ---- */
static void t_vectors(void) {
    uint8_t o[32], k[32], n[12], s[300], d[300]; int i; size_t z;
    static const uint8_t sha_abc[32] = {0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
    static const uint8_t hmac2[32] = {0x5b,0xdc,0xc1,0x46,0xbf,0x60,0x75,0x4e,0x6a,0x04,0x24,0x26,0x08,0x95,0x75,0xc7,0x5a,0x00,0x3f,0x08,0x9d,0x27,0x39,0x83,0x9d,0xec,0x58,0xb9,0x64,0xec,0x38,0x43};
    /* RFC 8439 2.8.2 */
    static const char pt[] = "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
    static const uint8_t ad[12] = {0x50,0x51,0x52,0x53,0xc0,0xc1,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7};
    static const uint8_t tag[16] = {0x1a,0xe1,0x0b,0x59,0x4f,0x09,0xe2,0x6a,0x7e,0x90,0x2e,0xcb,0xd0,0x60,0x06,0x91};
    static const uint8_t n8439[12] = {0x07,0,0,0,0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47};
    xp_sha256("abc", 3, o); assert(!memcmp(o, sha_abc, 32));
    xp_hmac((const uint8_t *)"Jefe", 4, "what do ya want for nothing?", 28, o); assert(!memcmp(o, hmac2, 32));
    for (i = 0; i < 32; i++) k[i] = (uint8_t)(0x80 + i);
    memcpy(n, n8439, 12);
    z = xp_aead_seal(k, n, ad, 12, pt, 114, s);
    assert(z == 130 && !memcmp(s + 114, tag, 16));
    assert(xp_aead_open(k, n, ad, 12, s, z, d) == 114 && !memcmp(d, pt, 114));
    s[3] ^= 1; assert(xp_aead_open(k, n, ad, 12, s, z, d) == -1);
    puts("ok vectors");
}
static void t_invite(void) {
    uint8_t h[16], t[16]; char a[70];
    memset(a, 'a', 64); a[64] = 0; assert(xp_invite_parse(a, h, t) && h[0] == 0xaa);
    a[63] = 0; assert(!xp_invite_parse(a, h, t));
    a[63] = 'a'; a[64] = 'a'; a[65] = 0; assert(!xp_invite_parse(a, h, t));
    memset(a, 'a', 64); a[64] = 0; a[0] = 'A'; assert(!xp_invite_parse(a, h, t));
    a[0] = 'p'; assert(!xp_invite_parse(a, h, t)); assert(!xp_invite_parse(NULL, h, t));
    { xp_servers_t s = servers(); net_reset(); a[0]='x'; assert(xp_begin(&T, &io, 0, a, &s) == -1 && T.failure == XP_FAIL_INVITE && !opens && !live); }
    puts("ok invite");
}
static void t_connect_and_stream(void) {
    char out[32]; int i, n; uint16_t bound;
    net_reset(); connect_full();
    assert(xp_open_tcp(&T, 0x08080808, 5150) == -1); /* only the route */
    assert(xp_open_tcp(&T, XP_ROUTE_IP, 5151) == -1);
    assert(xp_open_tcp(&T, XP_ROUTE_IP, 5150) == 1);
    assert(T.kcp && T.kcp->rcv_wnd == 32);   /* PR #55 S2-1 (#64): broadband receive window 32, not ikcp_wndsize's floor 128 */
    assert(xp_open_udp(&T, XP_ROUTE_IP, 5150, 0, &bound) == 2 && bound == 5151);
    assert(xp_ready(&T, 1) == 1);
    assert(xp_send(&T, 1, "hello", 5) == 5);
    assert(xp_send(&T, 2, "dgram", 5) == 5);
    for (i = 0; i < 30; i++) { char m[64]; ticks(10, 2); if (H.kcp) while ((n = ikcp_recv(H.kcp, m, 64)) > 0) { if (m[0] == 'D') { memcpy(H.stream_got + H.stream_got_n, m+1, (size_t)n-1); H.stream_got_n += n-1; } else if (m[0] == 'O') { assert(n == 5 && (uint8_t)m[1] == 0x14 && (uint8_t)m[2] == 0x1E); H.heard_open = 1; } } }
    assert(H.heard_open && H.stream_got_n == 5 && !memcmp(H.stream_got, "hello", 5));
    assert(!memcmp(H.stream_got + 1000, "dgram", 5));
    n = xp_recv(&T, 2, out, sizeof out); assert(n == 5 && !memcmp(out, "dgram", 5));
    assert(xp_recv(&T, 2, out, sizeof out) == -2);
    { char big[3000]; int sent = 0; char *m = malloc(1025); memset(big, 0x41, 3000); m[0] = 'D';
      while (sent < 3000) { int c = 3000 - sent > 1024 ? 1024 : 3000 - sent; memcpy(m+1, big, (size_t)c); ikcp_send(H.kcp, m, c+1); sent += c; }
      free(m); ikcp_flush(H.kcp); ticks(100, 2);
      sent = 0; while ((n = xp_recv(&T, 1, big, sizeof big)) > 0) sent += n; assert(sent == 3000 && n == -2); }
    /* replay: same packet twice is dropped */
    { uint32_t c0 = T.packets_in; uint8_t pp[5] = {3,0,0,0,0}; int sz; host_packet(pp, 5); memcpy(down[downn].data, H.last_packet, (size_t)H.last_size); sz = H.last_size; down[downn].size = sz; down[downn].ip = 1; down[downn].port = 1; downn++; clk += 10; xp_step(&T); assert(T.packets_in == c0 + 1); }
    /* forged: wrong key dropped */
    { uint8_t k2[32]; uint32_t c0 = T.packets_in; memcpy(k2, H.send_key, 32); H.send_key[0] ^= 1; { uint8_t pp[5] = {2,0,0,0,0}; host_packet(pp, 5); } memcpy(H.send_key, k2, 32); clk += 10; xp_step(&T); assert(T.packets_in == c0); }
    /* host closes stream */
    { char c = 'C'; ikcp_send(H.kcp, &c, 1); ikcp_flush(H.kcp); ticks(50, 2); assert(xp_recv(&T, 1, out, 8) == 0); assert(xp_send(&T, 1, "x", 1) == -1); }
    xp_close_fd(&T, 1); xp_close_fd(&T, 2);
    upn = 0; xp_end(&T);
    assert(up[0].data[0] == 0x69 && upn >= 1); /* goodbye sent */
    ikcp_release(H.kcp); H.kcp = NULL;
    assert(live == 0); xp_end(&T);
    puts("ok connect, stream, datagram, replay, forged, close");
}
static void t_refusals(void) {
    uint8_t cand[6] = {8,8,4,4,0x11,0x22}; int modes[] = {ACC_WRONG_KEY, ACC_BAD_TAG, ACC_STALE_NONCE, ACC_BROWSER}; unsigned i; int k;
    for (i = 0; i < 4; i++) {
        net_reset(); reach_join();
        host_accept(0, modes[i], cand, 1); ticks(200, 1);
        assert(!T.answered && T.state == XP_REACHING);
        xp_end(&T); assert(live == 0);
    }
    /* Untrusted candidates: only the routable one is dialled */
    { static const uint8_t bad[24] = {127,0,0,1,1,1, 224,0,0,1,1,1, 169,254,169,254,0,80, 9,9,9,9,1,1};
      net_reset(); reach_join(); upn = 0; host_accept(0, ACC_GOOD, bad, 4); ticks(10, 0); xp_step(&T);
      assert(T.answered && T.candidate_count == 1);
      for (k = 0; k < upn; k++) if (up[k].data[0] == 0x69) assert(up[k].ip == 0x09090909);
      xp_end(&T); assert(live == 0); }
    puts("ok wrong peer, bad tag, stale nonce, browser host, bad candidates");
}
static void t_timeouts(void) {
    uint8_t cand[6] = {8,8,4,4,0x11,0x22}; int i;
    /* no answer: new nonce at 20 s, fail at 90 s */
    net_reset(); reach_join();
    { uint8_t first[8]; memcpy(first, H.jnonce, 8); for (i = 0; i < 2300; i++) ticks(10, 1); assert(memcmp(first, H.jnonce, 8)); }
    for (i = 0; i < 9000 && T.state == XP_REACHING; i++) ticks(10, 1);
    assert(T.state == XP_FAILED && T.failure == XP_FAIL_NO_ANSWER && T.signal);
    xp_end(&T); assert(live == 0); assert(!tcp_open[0] && !tcp_open[1]);
    /* answered, never reached: strict NAT */
    net_reset(); reach_join(); host_accept(0, ACC_GOOD, cand, 1);
    for (i = 0; i < 3200 && T.state == XP_REACHING; i++) ticks(10, 1);
    assert(T.failure == XP_FAIL_NAT); xp_end(&T); assert(live == 0);
    /* all brokers down */
    { xp_servers_t s = servers(); net_reset(); host_setup(); brokers_dead = 1; assert(!xp_begin(&T, &io, 0, H.invite, &s));
      for (i = 0; i < 9200 && T.state == XP_REACHING; i++) ticks(10, 1); assert(T.state == XP_FAILED && T.failure == XP_FAIL_NO_BROKER); assert(T.broker_n == 2 && T.broker_bad >= 6 && !T.answered && T.stun_ok == 1); xp_end(&T); assert(live == 0); }   /* D4 counters; review #238 E11: said at once, not NO_ANSWER at 90 s */
    /* all brokers down: the failure comes well before the 90 s answer limit (BROKER_FAILS 3 per broker, 5 s retry) */
    { xp_servers_t s = servers(); uint32_t t0; net_reset(); host_setup(); brokers_dead = 1; assert(!xp_begin(&T, &io, 0, H.invite, &s)); t0 = clk;
      for (i = 0; i < 9200 && T.state == XP_REACHING; i++) ticks(10, 1); assert(T.failure == XP_FAIL_NO_BROKER && clk - t0 < 40000); xp_end(&T); assert(live == 0); }
    /* one broker down, the other up: the join goes on, no NO_BROKER */
    { xp_servers_t s = servers(); net_reset(); host_setup(); dead_ip = 0x01010101; assert(!xp_begin(&T, &io, 0, H.invite, &s));
      for (i = 0; i < 100 && !(H.jpub[0] | H.jpub[1]); i++) ticks(10, 1); assert(H.jpub[0] | H.jpub[1]);
      for (i = 0; i < 4000; i++) ticks(10, 1); assert(T.state == XP_REACHING && T.failure != XP_FAIL_NO_BROKER); xp_end(&T); assert(live == 0); }
    /* a single listed broker (the own-broker image, review #238 E8): one link, never a second */
    { xp_servers_t s = servers(); net_reset(); host_setup(); s.broker_count = 1; assert(!xp_begin(&T, &io, 0, H.invite, &s));
      for (i = 0; i < 100 && !(H.jpub[0] | H.jpub[1]); i++) ticks(10, 1); assert(H.jpub[0] | H.jpub[1]); assert(tcp_opens == 1); xp_end(&T); assert(live == 0); }
    /* no UDP socket */
    { xp_servers_t s = servers(); net_reset(); host_setup(); udp_dead = 1; assert(xp_begin(&T, &io, 0, H.invite, &s) == -1 && T.failure == XP_FAIL_SOCKET && !live); }
    /* cancel while signalling */
    net_reset(); reach_join(); xp_end(&T); assert(live == 0 && !tcp_open[0] && !tcp_open[1]); xp_end(&T);
    /* lost peer */
    net_reset(); connect_full(); for (i = 0; i < 3100 && T.state == XP_CONNECTED; i++) ticks(10, 0);
    assert(T.failure == XP_FAIL_LOST); xp_end(&T); assert(live == 0);
    /* host says bye */
    net_reset(); connect_full(); { uint8_t b = 5; host_packet(&b, 1); } clk += 10; xp_step(&T);
    assert(T.failure == XP_FAIL_HOST_LEFT); assert(xp_send(&T, 1, "x", 1) == -1); assert(xp_recv(&T, 1, &i, 1) == -1); xp_end(&T); assert(live == 0);
    puts("ok timeouts, cancel, teardown, lost, bye");
}
static void t_broker_garbage(void) {
    int i; static uint8_t junk[1200];
    net_reset(); reach_join();
    /* oversized frame closes that broker only, then it reconnects */
    { int before = tcp_opens; junk[0] = 0x30; junk[1] = 0xFF; junk[2] = 0xFF; junk[3] = 0x7F; memcpy(tcp_in[0] + tcp_in_n[0], junk, 4); tcp_in_n[0] += 4;
      ticks(50, 1); assert(T.state == XP_REACHING); for (i = 0; i < 600; i++) ticks(10, 1); assert(tcp_opens > before); }
    /* publish on an unknown topic and with junk sealed payload are ignored */
    { broker_deliver(0, "other/topic", junk, 40); char t[40]; topic_of(H.token, "joiner", H.jid, t); broker_deliver(1, t, junk, 60); ticks(30, 1); assert(!T.answered && T.state == XP_REACHING); }
    xp_end(&T); assert(live == 0);
    puts("ok broker garbage");
}
static void t_dns(void) {
    uint8_t q[128], r[256]; uint32_t ip = 0; size_t n = xp_dns_query(q, sizeof q, "broker.emqx.io", 0x1234), m;
    static const uint8_t cname[] = {0xC0,12,0,5,0,1,0,0,0,9,0,2,0xC0,12};
    static const uint8_t a[] = {0xC0,12,0,1,0,1,0,0,0,9,0,4,34,243,217,54};
    assert(n == 12 + 16 + 4 && q[12] == 6 && q[19] == 4 && q[24] == 2 && q[27] == 0);
    assert(!xp_dns_query(q, sizeof q, "bad..name", 1) && !xp_dns_query(q, 20, "broker.emqx.io", 1));
    n = xp_dns_query(q, sizeof q, "broker.emqx.io", 0x1234);
    memcpy(r, q, n); r[2] = 0x81; r[3] = 0x80; r[7] = 2;
    memcpy(r + n, cname, sizeof cname); memcpy(r + n + sizeof cname, a, sizeof a); m = n + sizeof cname + sizeof a;
    assert(xp_dns_answer(r, m, q, n, &ip) == 1 && !memcmp(&ip, a + 12, 4));
    r[1] ^= 1; assert(!xp_dns_answer(r, m, q, n, &ip)); r[1] ^= 1;      /* wrong id: an earlier query's reply */
    r[13] ^= 1; assert(!xp_dns_answer(r, m, q, n, &ip)); r[13] ^= 1;    /* other name */
    r[2] = 1; assert(!xp_dns_answer(r, m, q, n, &ip)); r[2] = 0x81;     /* not a reply */
    r[3] = 0x83; assert(!xp_dns_answer(r, m, q, n, &ip)); r[3] = 0x80;  /* no such name */
    { size_t k; for (k = 0; k < m; k++) xp_dns_answer(r, k, q, n, &ip); } /* truncated: bounds, under sanitizers */
    r[n + sizeof cname + 11] = 200; assert(!xp_dns_answer(r, m, q, n, &ip));
}
int main(void) {
    printf("sizeof tunnel %u\n", (unsigned)sizeof(xp_tunnel_t));
    t_vectors(); t_dns(); t_invite(); t_connect_and_stream(); t_refusals(); t_timeouts(); t_broker_garbage();
    puts("PASS");
    return 0;
}
