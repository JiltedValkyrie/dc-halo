/* src/net/xbox_probe.c (F-MP-XBOX-PROBE, MP ELF only: mk/mp.mk, outside the Makefile wildcard of src/ files): the run part of the passive Xbox probe; the wire and the reply
 * check are in xbox_probe.h. Nothing here runs until xbp_start (the XBOX row's action): no thread, no socket, no heap of its own. The link is the MULTIPLAYER link (net.h): the BBA
 * on port 5151, the port the search tells the Xbox to answer to. A kept link bound to 5150 (HOST) is moved with net_link_set_port; xbp_stop leaves the link as it is.
 * Serial: one row per new source address and one at the end (xbp_tick prints nothing per frame). */
#include "../menu.h"
#include "../net.h"
#include "../net_proto.h"
#include "xbox_probe.h"
#include <stdio.h>

#define XBP_BROADCAST 0xFFFFFFFFu   /* 255.255.255.255, host order as net.h */
#define XBP_SERVER_PORT 5150u       /* NETWORK_GAME_SERVER_PORT (OpenCE network_game_protocol.h) */

/* the pop-up of a link failure while the probe waits for it: as menu_net.c menu_net_why (JOIN's causes) */
static int xbp_link_why(int err) {
    switch (err) {
    case NET_E_NO_ADAPTER: return MP_FAIL_NO_LINK;
    case NET_E_DHCP: return MP_FAIL_DHCP;
    case NET_E_NO_DIALTONE: return MP_FAIL_DIALTONE;
    case NET_E_NO_CARRIER: return MP_FAIL_CARRIER;
    case NET_E_PPP: return MP_FAIL_LOGIN;
    case NET_E_BIND: return MP_FAIL_PORT_BUSY_JOIN;
    case NET_E_NOMEM: return MP_FAIL_NOMEM;
    case NET_E_LINK_LOST: return MP_FAIL_LINK_LOST;
    default: return MP_FAIL_NET_START;
    }
}

int xbp_start(xbp_t *p, uint32_t now) {
    if (p->state == XBP_LINK || p->state == XBP_SEARCHING) return 0;   /* already going */
    memset(p, 0, sizeof *p);
    const int ls = net_link_state();
    if (ls == NET_L_DOWN) {
        if (net_link_open(NET_PORT_CLIENT, 0) < 0) return MP_FAIL_CLOSING_JOIN;
    } else if (ls == NET_L_UP) {
        if (net_link_port() != NET_PORT_CLIENT && net_link_set_port(NET_PORT_CLIENT) < 0) return MP_FAIL_PORT_BUSY_JOIN;
    } else if (ls != NET_L_STARTING) {
        return MP_FAIL_CLOSING_JOIN;   /* CLOSING, or FAILED and not yet closed */
    }
    p->state = XBP_LINK;
    p->t_next = now;
    return 0;
}

static void xbp_nonce(xbp_t *p, uint32_t now) {   /* a fresh nonce per search, byte 0 = the version value sent */
    const uint32_t a = (now + 0x9E3779B9u * (p->sends + 1u)) * 2654435761u, b = (a ^ (a >> 15)) * 2246822519u + p->sends;
    p->nonce[0] = (uint8_t)(p->sends % 9u);
    for (int i = 0; i < 4; i++) p->nonce[1 + i] = (uint8_t)(a >> (8 * i));
    for (int i = 0; i < 3; i++) p->nonce[5 + i] = (uint8_t)(b >> (8 * i));
}

static void xbp_take(xbp_t *p, const uint8_t *b, unsigned n, uint32_t ip, uint16_t port) {
    if (ip == net_link_ip() || p->count >= XBP_MAX || !xbp_reply_echo(b, n, p->nonce)) return;   /* our own search heard back, a full list, not an answer to us */
    for (unsigned i = 0; i < p->count; i++) if (p->r[i].ip == ip) return;   /* the same Xbox again */
    xbp_reply_t *r = &p->r[p->count++];
    r->ip = ip; r->port = port; r->len = (uint16_t)n; r->version = p->nonce[0];
    char hex[2 * XBP_SEARCH_BYTES + 1];
    for (unsigned i = 0; i < XBP_SEARCH_BYTES; i++) {
        const unsigned v = i < n ? b[i] : 0;
        hex[2 * i] = "0123456789abcdef"[v >> 4]; hex[2 * i + 1] = "0123456789abcdef"[v & 15u];
    }
    hex[2 * XBP_SEARCH_BYTES] = 0;
    printf("XBOX probe: reply from %u.%u.%u.%u:%u, %u B, first 16 B %s\n", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255u), (unsigned)(ip >> 8 & 255u), (unsigned)(ip & 255u),
           (unsigned)port, n, hex);
}

static void xbp_end(xbp_t *p, int state) {
    p->state = (uint8_t)state;
    printf("XBOX probe: %u sends, %u answered\n", (unsigned)p->sends, (unsigned)p->count);
}

int xbp_tick(xbp_t *p, uint32_t now) {
    if (p->state == XBP_LINK) {
        const int ls = net_link_state();
        if (ls == NET_L_FAILED) { p->state = XBP_FAILED; p->fail = (uint8_t)xbp_link_why(net_link_error()); }
        else if (ls == NET_L_UP) {
            if (net_link_type() == NET_LINK_MODEM) { p->state = XBP_FAILED; p->fail = MP_FAIL_NO_LINK; }   /* a modem line has no broadcast: nothing is sent */
            else { p->state = XBP_SEARCHING; p->t_next = now; p->t_end = now + XBP_RUN_MS; }
        } else if (ls != NET_L_STARTING) { p->state = XBP_FAILED; p->fail = MP_FAIL_NET_START; }   /* closed under us */
        return p->state;
    }
    if (p->state != XBP_SEARCHING) return p->state;
    if (net_link_state() != NET_L_UP) { p->state = XBP_FAILED; p->fail = MP_FAIL_LINK_LOST; return p->state; }
    uint8_t buf[256];
    for (int k = 0; k < 8; k++) {
        uint32_t ip = 0; uint16_t port = 0;
        const int n = net_link_recv(buf, sizeof buf, &ip, &port);
        if (n <= 0) break;
        xbp_take(p, buf, (unsigned)n, ip, port);
    }
    if (p->sends < XBP_SENDS && (int32_t)(now - p->t_next) >= 0) {
        uint8_t pkt[XBP_SEARCH_BYTES];
        xbp_nonce(p, now);
        xbp_encode_search(pkt, NET_PORT_CLIENT, p->nonce[0], p->nonce);
        net_link_send(XBP_BROADCAST, XBP_SERVER_PORT, pkt, sizeof pkt);   /* a datagram lost is only a datagram lost; the link dropping shows above */
        p->sends++;
        p->t_next = now + XBP_INTERVAL_MS;
    }
    if ((int32_t)(now - p->t_end) >= 0) xbp_end(p, XBP_DONE);
    return p->state;
}

void xbp_stop(xbp_t *p) {
    if (p->state == XBP_SEARCHING) xbp_end(p, XBP_OFF);
    else if (p->state != XBP_DONE && p->state != XBP_FAILED) p->state = XBP_OFF;
}
