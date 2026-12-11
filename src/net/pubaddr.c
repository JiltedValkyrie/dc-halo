/* src/net/pubaddr.c (F-MP-PUBADDR, MP ELF only): see pubaddr.h. NAT-PMP: OpenCE has no equivalent (the Xbox LAN has no router step); wire format RFC 6886 sec 3.2 / 3.3,
 * STUN RFC 5389 sec 6 / 15.2. State is one pubaddr_t (32 B), no heap here. */
#include "pubaddr.h"
#include "../net.h"
#include <stdio.h>
#include <string.h>
#include "../dce_mem.h"

#define PMP_PORT 5351u
#define PMP_LIFETIME 7200u
#define PMP_TRIES 4u              /* 250, 500, 1000, 2000 ms: RFC 6886 sec 3.1 doubling, stopped at 3.75 s */
#define STUN_TRIES 3u             /* 500, 1000, 2000 ms */
#define STUN_COOKIE 0x2112A442u
enum { PH_PMP_ADDR, PH_PMP_MAP, PH_STUN };

static const struct { uint32_t ip; uint16_t port; const char *name; } stun_servers[PA_STUN_COUNT] = PA_STUN_SERVERS;

int pubaddr_public(uint32_t ip) {
    const uint32_t a = ip >> 24, b = ip >> 16 & 255u;
    if (a == 0 || a == 10 || a == 127 || a >= 224) return 0;
    if (a == 100 && (b & 0xC0u) == 64u) return 0;                   /* 100.64/10: carrier-grade NAT */
    if (a == 169 && b == 254) return 0;
    if (a == 172 && (b & 0xF0u) == 16u) return 0;
    if (a == 192 && b == 168) return 0;
    if (a == 192 && b == 0 && ((ip >> 8 & 255u) == 0 || (ip >> 8 & 255u) == 2)) return 0;   /* 192.0.0/24, 192.0.2/24 */
    if (a == 198 && ((b & 0xFEu) == 18u || (b == 51 && (ip >> 8 & 255u) == 100))) return 0;   /* 198.18/15, 198.51.100/24 */
    if (a == 203 && b == 0 && (ip >> 8 & 255u) == 113) return 0;
    return 1;
}

static void put16(uint8_t *o, unsigned v) { o[0] = (uint8_t)(v >> 8); o[1] = (uint8_t)v; }
static void put32(uint8_t *o, uint32_t v) { put16(o, v >> 16); put16(o + 2, v & 0xFFFFu); }
static unsigned get16(const uint8_t *b) { return (unsigned)b[0] << 8 | b[1]; }
static uint32_t get32(const uint8_t *b) { return (uint32_t)get16(b) << 16 | get16(b + 2); }

static void send_pmp_map(const pubaddr_t *p, uint32_t lifetime) {
    uint8_t q[12] = { 0, 1 };   /* version 0, op 1 = map UDP */
    put16(q + 4, p->map_port); put16(q + 6, p->map_port); put32(q + 8, lifetime);
    net_aux_send(p->gw, PMP_PORT, q, sizeof q);
}

static void send_stun(const pubaddr_t *p, unsigned server) {
    uint8_t q[20] = { 0, 1 };   /* Binding request, no attributes */
    put32(q + 4, STUN_COOKIE); dce_memcpy(q + 8, p->txn, 12);
    net_aux_send(stun_servers[server].ip, stun_servers[server].port, q, sizeof q);
}

static void to_stun(pubaddr_t *p, uint32_t now, unsigned server) {
    p->phase = PH_STUN; p->server = (uint8_t)server; p->tries = 0; p->t_next = now;
    uint32_t x = now * 2654435761u + server;   /* only to tell this answer from a stray datagram */
    for (unsigned i = 0; i < sizeof p->txn; i++) { x = x * 1664525u + 1013904223u; p->txn[i] = (uint8_t)(x >> 24); }
    printf("NET address: asking STUN %s\n", stun_servers[server].name);
}

int pubaddr_gated(uint32_t ip) { return ip >> 16 == (10u << 8 | 77u); }

void pubaddr_reset(pubaddr_t *p) { dce_memset(p, 0, sizeof *p); }

void pubaddr_start(pubaddr_t *p, uint32_t now) {
    pubaddr_reset(p);
    if (net_link_state() != NET_L_UP) { p->state = PA_NOLINK; return; }
    if (pubaddr_gated(net_link_ip())) { p->state = PA_GATED; return; }   /* nothing leaves: no NAT-PMP, no STUN */
    p->state = PA_ASKING; p->t_next = now; p->map_port = net_link_port();
    p->gw = net_link_gateway();
    if (p->gw) p->phase = PH_PMP_ADDR; else to_stun(p, now, 0);   /* the modem / DreamPi: no gateway that speaks NAT-PMP */
}

/* A timeout: the next step, or the end */
static void give_up(pubaddr_t *p, uint32_t now) {
    if (p->phase == PH_PMP_ADDR) to_stun(p, now, 0);
    else if (p->phase == PH_PMP_MAP) p->state = PA_UNCONFIRMED;   /* the address is known, the router never answered the mapping */
    else if (p->server + 1u < PA_STUN_COUNT) to_stun(p, now, p->server + 1u);
    else p->state = PA_SILENT;
}

static void on_reply(pubaddr_t *p, uint32_t now, const uint8_t *b, int n, uint32_t from, unsigned port) {
    if (p->phase == PH_STUN) {
        if (from != stun_servers[p->server].ip || port != stun_servers[p->server].port) return;
        if (n < 20 || get16(b) != 0x0101u || get32(b + 4) != STUN_COOKIE || memcmp(b + 8, p->txn, 12)) return;
        if (get16(b + 2) != (unsigned)n - 20u) return;
        for (int at = 20; at + 4 <= n;) {
            const unsigned kind = get16(b + at), size = get16(b + at + 2);
            if (at + 4 + (int)size > n) return;
            if (kind == 0x0020u && size >= 8 && b[at + 5] == 1) {   /* XOR-MAPPED-ADDRESS, IPv4 */
                p->ext_ip = get32(b + at + 8) ^ STUN_COOKIE;
                p->state = pubaddr_public(p->ext_ip) ? PA_UNCONFIRMED : PA_SILENT;   /* STUN cannot say that 5150 is open */
                return;
            }
            at += 4 + (int)((size + 3u) & ~3u);
        }
        return;
    }
    if (from != p->gw || port != PMP_PORT || n < 8 || b[0] != 0) return;
    if (p->phase == PH_PMP_ADDR) {
        if (n != 12 || b[1] != 128) return;
        if (get16(b + 2) != 0) { to_stun(p, now, 0); return; }   /* the router speaks another version or refuses: ask STUN */
        p->ext_ip = get32(b + 8);
        if (!pubaddr_public(p->ext_ip)) { p->state = PA_SHARED; return; }   /* a private / shared outside address: STUN would only say the carrier's */
        p->phase = PH_PMP_MAP; p->tries = 0; p->t_next = now;
    } else {
        if (n != 16 || b[1] != 129) return;
        p->state = get16(b + 2) == 0 && get16(b + 10) == p->map_port ? PA_OPEN : PA_UNCONFIRMED;   /* a mapping to another outside port is not the port the page names */
    }
}

int pubaddr_tick(pubaddr_t *p, uint32_t now) {
    if (p->state != PA_ASKING) return p->state;
    if (net_link_state() != NET_L_UP) { pubaddr_reset(p); p->state = PA_NOLINK; return p->state; }
    uint8_t b[64];
    uint32_t from; uint16_t port;
    for (int guard = 0; guard < 4 && p->state == PA_ASKING; guard++) {
        const int n = net_aux_recv(b, sizeof b, &from, &port);
        if (n <= 0) break;
        on_reply(p, now, b, n, from, port);
    }
    if (p->state != PA_ASKING) return p->state;
    if ((int32_t)(now - p->t_next) < 0) return p->state;
    const unsigned max = p->phase == PH_STUN ? STUN_TRIES : PMP_TRIES;
    if (p->tries >= max) { give_up(p, now); return p->state; }
    if (p->phase == PH_PMP_ADDR) { static const uint8_t q[2] = { 0, 0 }; net_aux_send(p->gw, PMP_PORT, q, sizeof q); }
    else if (p->phase == PH_PMP_MAP) send_pmp_map(p, PMP_LIFETIME);
    else send_stun(p, p->server);
    p->t_next = now + ((p->phase == PH_STUN ? 500u : 250u) << p->tries);
    p->tries++;
    return p->state;
}

uint32_t pubaddr_shown(const pubaddr_t *p) {
    return (p->state == PA_OPEN || p->state == PA_UNCONFIRMED) && pubaddr_public(p->ext_ip) ? p->ext_ip : 0;
}

void pubaddr_stop(pubaddr_t *p) {
    if (p->state == PA_OPEN && p->gw && net_link_state() == NET_L_UP) send_pmp_map(p, 0);   /* lifetime 0 = drop the mapping (RFC 6886 sec 3.4) */
    net_aux_close();
    pubaddr_reset(p);
}
