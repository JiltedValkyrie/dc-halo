#ifndef DCE_TEST_NET_LINK_MOCK_H
#define DCE_TEST_NET_LINK_MOCK_H
/* ---- the mock link: two consoles, one clock, one wire ---- */
typedef struct { int state, error, type, pending, close_polls; uint32_t ip, up_at; uint16_t port; } mock_link_t;
typedef struct { uint32_t at, from_ip, to_ip; uint16_t from_port, to_port; unsigned len; uint8_t b[NET_MAX_PACKET]; } mock_dg_t;
static mock_link_t links[2];
static int mock_cur;
static uint32_t mock_now, mock_latency = 20, mock_dial_ms;
static int mock_fail;
static mock_dg_t wire[256];
static int nwire;
static const uint32_t IPS[2] = { 0xC0A80114u, 0xC0A80115u };   /* 192.168.1.20 / .21 */

int net_link_open(uint16_t local_port, const net_static_t *st) {
    (void)st;
    mock_link_t *l = &links[mock_cur];
    if (l->state != NET_L_DOWN) return -1;
    l->state = NET_L_STARTING; l->port = local_port; l->ip = IPS[mock_cur]; l->up_at = mock_now + mock_dial_ms; l->type = NET_LINK_MODEM;
    return 0;
}
/* as src/net/net_kos.c: a close asked during the bring-up waits for it, then CLOSING shows for at least one poll (the close thread) before DOWN */
int net_link_state(void) {
    mock_link_t *l = &links[mock_cur];
    if (l->state == NET_L_STARTING && mock_now >= l->up_at) {
        l->state = mock_fail ? NET_L_FAILED : NET_L_UP; l->error = mock_fail ? NET_E_NO_CARRIER : 0;
        if (l->pending) { l->pending = 0; l->state = NET_L_CLOSING; l->close_polls = 0; }
    } else if (l->state == NET_L_CLOSING && l->close_polls++ >= 1) {
        l->state = NET_L_DOWN;
    }
    return l->state;
}
int net_link_error(void) { return links[mock_cur].error; }
uint32_t net_link_tx_dropped(void) { return 0; }
int net_link_type(void) { return links[mock_cur].state == NET_L_UP ? links[mock_cur].type : NET_LINK_NONE; }
uint32_t net_link_ip(void) { return links[mock_cur].state == NET_L_UP ? links[mock_cur].ip : 0; }
uint16_t net_link_port(void) { return links[mock_cur].port; }
uint32_t mock_gateway;      /* net_link_gateway: 0 the modem */
unsigned mock_aux_sends;    /* F-MP-PUBADDR: datagrams the lookup sent */
uint32_t net_link_gateway(void) { return mock_gateway; }
int net_aux_send(uint32_t ip, uint16_t port, const void *buf, unsigned len) { (void)ip; (void)port; (void)buf; mock_aux_sends++; return (int)len; }
int net_aux_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port) { (void)buf; (void)cap; (void)ip; (void)port; return 0; }
void net_aux_close(void) {}
int net_lan_open(uint16_t listen_port) { (void)listen_port; return -1; }
int net_lan_send(uint16_t port, const void *buf, unsigned len) { (void)port; (void)buf; (void)len; return -1; }
int net_lan_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port) { (void)buf; (void)cap; (void)ip; (void)port; return 0; }
void net_lan_close(void) {}
uint32_t net_link_ms(void) { return mock_now; }
int net_link_ppp_load(void) { return -1; }
void net_link_close(void) {
    mock_link_t *l = &links[mock_cur];
    if (l->state == NET_L_DOWN || l->state == NET_L_CLOSING) return;
    if (l->state == NET_L_STARTING) { l->pending = 1; return; }
    l->state = NET_L_CLOSING; l->close_polls = 0;
}
int net_link_send(uint32_t ip, uint16_t port, const void *buf, unsigned len) {
    mock_link_t *l = &links[mock_cur];
    if (l->state != NET_L_UP || nwire >= 256 || len > NET_MAX_PACKET) return -1;
    mock_dg_t *d = &wire[nwire++];
    d->at = mock_now + mock_latency; d->from_ip = l->ip; d->from_port = l->port; d->to_ip = ip; d->to_port = port; d->len = len; memcpy(d->b, buf, len);
    return (int)len;
}
int net_link_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port) {
    mock_link_t *l = &links[mock_cur];
    if (l->state != NET_L_UP) return -1;
    for (int i = 0; i < nwire; i++) {
        mock_dg_t *d = &wire[i];
        if (d->to_ip != l->ip || d->to_port != l->port || (int32_t)(d->at - mock_now) > 0) continue;   /* across the clock wrap too */
        const unsigned n = d->len < cap ? d->len : cap;
        memcpy(buf, d->b, n); *ip = d->from_ip; *port = d->from_port;
        wire[i] = wire[--nwire];
        return (int)n;
    }
    return 0;
}

#endif
