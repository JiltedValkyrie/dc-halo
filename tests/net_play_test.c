/* tests/net_play_test.c (F-NET-TRANSPORT step 3): src/net_play.h over a mock src/net.h: two consoles in one process (mock_cur picks whose link a call is),
 * a link that comes up after a delay (a dial), a wire with latency. Join after a 12 s dial (the join timer starts at link up), traffic both ways, rtt,
 * BYE, the host listening again, a failed link. Run by tests/test_net.py. */
#include <stdarg.h>
#include <stdio.h>

/* every serial row net_play.h prints goes through here: counted, so a row a frame fails the test */
static unsigned net_rows;
static int net_row_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = vprintf(fmt, ap);
    va_end(ap);
    net_rows++;
    return n;
}
#define printf net_row_printf
#include "net_play.h"
#undef printf

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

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

/* ---- the test ---- */
typedef struct { unsigned n; int kind; uint32_t last; } got_t;
static void on_data(void *user, int kind, const uint8_t *data, unsigned len) {
    got_t *g = user;
    g->n++; g->kind = kind; g->last = len >= 4 ? net_get32(data) : 0;
}

static net_play_t host, guest;
static got_t got_host, got_guest;
static int st_host, st_guest, guest_saw_closing, guest_mute;

/* ms of 33 ms frames (a counter, not an end time: the clock may wrap); guest_mute: the guest console is frozen (not polled, sends nothing) */
static void frames(uint32_t ms, int data) {
    for (uint32_t t = 0; t < ms; t += 33, mock_now += 33) {
        uint8_t p[24] = { 0 };
        net_put32(p, mock_now);
        mock_cur = 0; st_host = net_play_poll(&host, on_data, &got_host);
        if (data) net_play_send(&host, NET_K_SNAP, p, sizeof p);
        if (guest_mute) continue;
        mock_cur = 1; st_guest = net_play_poll(&guest, on_data, &got_guest);
        if (st_guest == NET_PLAY_CLOSING) guest_saw_closing = 1;
        if (data) net_play_send(&guest, NET_K_INPUT, p, sizeof p);
    }
}

static void start_at(uint32_t now, uint32_t dial_ms, int fail) {
    memset(links, 0, sizeof links); nwire = 0; mock_now = now; mock_dial_ms = dial_ms; mock_fail = fail; guest_saw_closing = guest_mute = 0;
    memset(&got_host, 0, sizeof got_host); memset(&got_guest, 0, sizeof got_guest);
    const net_match_t m = { 1, 8, 0, 15, 77u, 0xABCDu };
    mock_cur = 0; CHECK(net_play_host(&host, 0x1234u, &m, 1) == 0);
    mock_cur = 1; CHECK(net_play_join(&guest, 0x1234u, IPS[0], NET_PORT_DEFAULT, 1) == 0);
}
static void start(uint32_t dial_ms, int fail) { start_at(1000, dial_ms, fail); }

/* the guest leaves and the link reaches DOWN, then it joins host 0 again */
static void guest_rejoin(uint32_t build) {
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT); frames(100, 0);
    mock_cur = 1; CHECK(net_play_join(&guest, build, IPS[0], NET_PORT_DEFAULT, 0) == 0);
}

int main(void) {
    /* a 12 s dial on both: CONNECTING all through, then the guest joins (the 10 s join timer started at link up, not at open) */
    start(12000, 0);
    frames(11000, 0);
    CHECK(st_host == NET_PLAY_CONNECTING && st_guest == NET_PLAY_CONNECTING);
    frames(2000, 0);
    CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);
    CHECK(links[0].port == NET_PORT_DEFAULT && links[1].port == NET_PORT_CLIENT);
    CHECK(net_play_match(&guest)->map == 8 && net_play_match(&guest)->score == 15 && net_play_match(&guest)->seed == 77u);
    mock_cur = 0; CHECK(net_link_state() == NET_L_UP);   /* a second open is refused while up */
    CHECK(net_play_host(&host, 0x1234u, net_play_match(&guest), 0) == -1);
    CHECK(host.s.state == NET_S_JOINED);   /* the refused open left the session alone */

    /* traffic both ways, rtt about 2 x 20 ms latency + a frame */
    start(0, 0);
    net_rows = 0;
    frames(3000, 1);
    CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);
    CHECK(got_guest.n > 60 && got_guest.kind == NET_K_SNAP && got_host.n > 60 && got_host.kind == NET_K_INPUT);
    CHECK(guest.s.srtt >= 40 && guest.s.srtt <= 110);
    CHECK(guest.s.lost == 0 && host.s.lost == 0);
    CHECK(net_rows <= 12);   /* 2 join rows + a traffic row a second each (verbose), over 90 frames a console: never a row a frame */
    {
        uint8_t big[NET_MAX_PAYLOAD + 1] = { 0 };
        CHECK(net_play_send(&host, NET_K_SNAP, big, sizeof big) == 0);   /* over the payload ceiling: refused, nothing sent */
        CHECK(net_play_send(&host, NET_K_SNAP, big, NET_MAX_PAYLOAD) == NET_MAX_PACKET);
    }

    /* the guest leaves: BYE x3, its link closes, the host listens again; a new guest can join */
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT);
    frames(200, 0);
    CHECK(st_host == NET_PLAY_WAITING && st_guest == NET_PLAY_ENDED && guest_saw_closing);   /* it was in session: ENDED, after a CLOSING poll */
    CHECK(host.s.state == NET_S_CLOSED && host.s.reason == NET_R_QUIT && !host.s.self_closed);   /* the first BYE closed it; the copies after it are dropped */
    mock_cur = 1; CHECK(net_play_join(&guest, 0x1234u, IPS[0], NET_PORT_DEFAULT, 0) == 0);
    frames(1000, 0);
    CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);

    /* a build that differs: REFUSED with the reason */
    start(0, 0);
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT); frames(100, 0);
    mock_cur = 1; CHECK(net_play_join(&guest, 0x9999u, IPS[0], NET_PORT_DEFAULT, 0) == 0);
    frames(1000, 0);
    CHECK(st_guest == NET_PLAY_REFUSED && net_play_reason(&guest) == NET_R_BUILD && st_host == NET_PLAY_WAITING);

    /* no host at that address: NO ANSWER after 10 s */
    start(0, 0);
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT); frames(100, 0);
    mock_cur = 1; CHECK(net_play_join(&guest, 0x1234u, 0x0A000001u, NET_PORT_DEFAULT, 0) == 0);
    frames(9000, 0);
    CHECK(st_guest == NET_PLAY_JOINING);
    frames(1500, 0);
    CHECK(st_guest == NET_PLAY_NO_ANSWER);

    /* the link fails (no carrier): LINK FAILED with the link's error */
    start(500, 1);
    frames(1000, 0);
    CHECK(st_host == NET_PLAY_LINK_FAILED && st_guest == NET_PLAY_LINK_FAILED);
    mock_cur = 1; CHECK(net_link_error() == NET_E_NO_CARRIER);

    /* leave during the dial: no BYE (no session yet), the close waits for the bring-up, CLOSING shows, then OFF; the host never saw it */
    start(5000, 0);
    frames(1000, 0);
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT);
    frames(1000, 0);
    CHECK(st_guest == NET_PLAY_CONNECTING);
    frames(4500, 0);
    CHECK(guest_saw_closing && st_guest == NET_PLAY_OFF && links[1].state == NET_L_DOWN && st_host == NET_PLAY_WAITING);

    /* the guest's line drops mid-session and it joins again inside the host's 15 s drop timer: its seq restarted below the host's window */
    start(0, 0);
    frames(1000, 1);
    CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);
    links[1].state = NET_L_FAILED; links[1].error = NET_E_LINK_LOST;
    frames(100, 0);
    CHECK(st_guest == NET_PLAY_LINK_FAILED && st_host == NET_PLAY_JOINED);
    guest_rejoin(0x1234u);
    frames(2000, 0);
    CHECK(st_guest == NET_PLAY_JOINED && st_host == NET_PLAY_JOINED);

    /* the guest console freezes: the host drops it after 15 s and listens again; the guest leaves and joins again */
    start(0, 0);
    frames(1000, 1);
    guest_mute = 1;
    frames(16000, 0);
    CHECK(st_host == NET_PLAY_WAITING && host.s.state == NET_S_LOST);
    guest_mute = 0;
    guest_rejoin(0x1234u);
    frames(1000, 0);
    CHECK(st_guest == NET_PLAY_JOINED && st_host == NET_PLAY_JOINED);

    /* the ms clock wraps mid-session (49.7 days of uptime): timers and rtt are unsigned deltas */
    start_at(0xFFFFF000u, 0, 0);
    frames(10000, 1);
    CHECK(st_host == NET_PLAY_JOINED && st_guest == NET_PLAY_JOINED);
    CHECK(guest.s.srtt >= 40 && guest.s.srtt <= 110 && guest.s.lost == 0 && host.s.lost == 0);

    printf("net_play: %d failures\n", failures);
    return failures != 0;
}
