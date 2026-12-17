/* tests/net_mock.h: a mock src/net.h for the host tests (net_play_test.c, mp_net_menu_test.c, net_players_test.c): up to five consoles in one process (mock_cur picks whose link a
 * call is), one clock, one wire with latency; a link comes up after mock_dial_ms (a dial), or fails (mock_fail). Include after net_play.h (or menu.h). */
#ifndef NET_MOCK_H
#define NET_MOCK_H
#include <string.h>

typedef struct { int state, error, type, pending, close_polls; uint32_t ip, up_at; uint16_t port; } mock_link_t;
typedef struct { uint32_t at, from_ip, to_ip; uint16_t from_port, to_port; unsigned len; uint8_t b[NET_MAX_PACKET]; } mock_dg_t;
#ifndef NET_MOCK_CONSOLES
#define NET_MOCK_CONSOLES 5
#endif
static mock_link_t links[NET_MOCK_CONSOLES];
static int mock_cur, mock_opens[NET_MOCK_CONSOLES], mock_type[NET_MOCK_CONSOLES];   /* mock_type 0: a modem */
static uint32_t mock_now, mock_latency = 20, mock_dial_ms;
static int mock_fail, mock_port_fail;   /* the bring-up fails (no carrier); the socket move fails (port in use) */
static mock_dg_t wire[1024];
static int nwire;
static int mock_rx_skip;            /* next recvs read as directory datagrams (src/net/net_kos.c); negative: every recv */
static unsigned mock_rx_skip_seen;
static const uint32_t IPS[NET_MOCK_CONSOLES] = { 0xC0A80114u, 0xC0A80115u, 0xC0A80116u, 0xC0A80117u, 0xC0A80118u };   /* 192.168.1.20 / .21 */
static uint32_t mock_ip0;   /* non-zero: side 0's address instead of IPS[0] */

int net_link_open(uint16_t local_port, const net_static_t *st) {
    (void)st;
    mock_link_t *l = &links[mock_cur];
    if (l->state == NET_L_STARTING) { l->pending = 0; return 0; }   /* as net_kos.c: asked again during the bring-up, it goes on */
    if (l->state != NET_L_DOWN) return -1;
    l->state = NET_L_STARTING; l->port = local_port; l->ip = mock_ip0 && !mock_cur ? mock_ip0 : IPS[mock_cur]; l->up_at = mock_now + mock_dial_ms; l->type = mock_type[mock_cur] ? mock_type[mock_cur] : NET_LINK_MODEM;
    mock_opens[mock_cur]++;   /* a dial each: HOST <-> JOIN must not add one */
    return 0;
}
int net_link_set_port(uint16_t port) {
    mock_link_t *l = &links[mock_cur];
    if (l->state != NET_L_UP) return -1;
    if (mock_port_fail) { l->state = NET_L_FAILED; l->error = NET_E_BIND; return -1; }
    l->port = port;
    return 0;
}
int net_link_trying(void) { return links[mock_cur].state == NET_L_STARTING ? NET_LINK_MODEM : NET_LINK_NONE; }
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
int net_link_w5500(void) { return 0; }
int net_link_ether(void) { return 0; }
int net_link_type(void) { return links[mock_cur].state == NET_L_UP ? links[mock_cur].type : NET_LINK_NONE; }
uint32_t net_link_ip(void) { return links[mock_cur].state == NET_L_UP ? links[mock_cur].ip : 0; }
uint16_t net_link_port(void) { return links[mock_cur].port; }
uint32_t mock_gateway;      /* net_link_gateway: 0 the modem */
unsigned mock_aux_sends;    /* F-MP-PUBADDR: datagrams the lookup sent */
uint32_t net_link_gateway(void) { return mock_gateway; }
int net_aux_send(uint32_t ip, uint16_t port, const void *buf, unsigned len) { (void)ip; (void)port; (void)buf; mock_aux_sends++; return (int)len; }
int net_aux_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port) { (void)buf; (void)cap; (void)ip; (void)port; return 0; }
void net_aux_close(void) {}
/* F-DC-HOST-BBA-LIST: the LAN beacon socket. Sends are counted and the last one kept; a test pushes beacons for the listening menu with mock_lan_push. BBA only, as net_kos.c. */
typedef struct { uint32_t ip; uint8_t b[64]; unsigned len; } mock_lan_dg_t;
static mock_lan_dg_t mock_lan_q[8];
static unsigned mock_lan_n, mock_lan_sends, mock_lan_opens, mock_lan_closes, mock_lan_last_len;
static uint8_t mock_lan_last[64];
static int mock_lan_on;
static inline void mock_lan_push(uint32_t ip, const void *b, unsigned len) { if (mock_lan_n < 8 && len <= 64) { mock_lan_q[mock_lan_n].ip = ip; mock_lan_q[mock_lan_n].len = len; memcpy(mock_lan_q[mock_lan_n++].b, b, len); } }
static int mock_lan_bba(void) { return links[mock_cur].state == NET_L_UP && links[mock_cur].type == NET_LINK_BBA; }
int net_lan_open(uint16_t listen_port) { (void)listen_port; if (!mock_lan_bba()) return -1; if (!mock_lan_on) mock_lan_opens++; mock_lan_on = 1; return 0; }
int net_lan_send(uint16_t port, const void *buf, unsigned len) {
    if (!mock_lan_bba() || port != 5152u || len > sizeof mock_lan_last) return -1;
    mock_lan_sends++; mock_lan_last_len = len; memcpy(mock_lan_last, buf, len); return (int)len;
}
int net_lan_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port) {
    if (!mock_lan_on || !mock_lan_bba()) return -1;
    if (!mock_lan_n) return 0;
    const mock_lan_dg_t *d = &mock_lan_q[0];
    const unsigned n = d->len < cap ? d->len : cap;
    memcpy(buf, d->b, n); *ip = d->ip; *port = 5150u;
    memmove(&mock_lan_q[0], &mock_lan_q[1], (mock_lan_n - 1) * sizeof mock_lan_q[0]); mock_lan_n--;
    return (int)n;
}
void net_lan_close(void) { if (mock_lan_on) mock_lan_closes++; mock_lan_on = 0; }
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
    if (l->state != NET_L_UP || nwire >= (int)(sizeof wire / sizeof *wire) || len > NET_MAX_PACKET) return -1;
    mock_dg_t *d = &wire[nwire++];
    d->at = mock_now + mock_latency; d->from_ip = l->ip; d->from_port = l->port; d->to_ip = ip; d->to_port = port; d->len = len; memcpy(d->b, buf, len);
    return (int)len;
}
int net_link_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port) {
    mock_link_t *l = &links[mock_cur];
    if (l->state != NET_L_UP) return -1;
    if (mock_rx_skip && (mock_rx_skip < 0 || mock_rx_skip-- > 0)) { mock_rx_skip_seen++; return NET_LINK_RX_JUNK; }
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
