/* F-MP-CONSOLE-FIN test ELF: KOS's real TCP input, driven with crafted frames through the BBA netif's input path, its output captured.
 * The reply of the 11-06 capture: 954 B, then 31 B + FIN arriving first. Good: recv returns all 985 B, then 0. The bug: recv returns 0 with the 954 B lost. */
#include <kos.h>
#include <kos/net.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <kos/thread.h>
KOS_INIT_FLAGS(INIT_DEFAULT | INIT_NET);
static const uint8_t PEER_MAC[6] = {2, 0, 0, 0, 0, 9};
static uint8_t peer_ip[4];
static netif_t *dev;
static int (*real_tx)(netif_t *, const uint8_t *, int, int);
static volatile uint32_t seen_isn, last_ack; static volatile int seen_syn, acks; static volatile uint16_t my_port, last_wnd;
static uint16_t sum(const uint8_t *b, unsigned n, uint32_t s) {
    for (; n > 1; b += 2, n -= 2) s += (uint32_t)b[0] << 8 | b[1];
    if (n) s += (uint32_t)b[0] << 8;
    while (s >> 16) s = (s & 0xFFFF) + (s >> 16);
    return (uint16_t)~s;
}
static int cap_tx(netif_t *d, const uint8_t *f, int len, int blocking) {
    (void)d; (void)blocking;
    if (len >= 54 && f[12] == 8 && f[13] == 0 && f[23] == 6) {
        const uint8_t *t = f + 14 + (f[14] & 15) * 4;
        my_port = (uint16_t)(t[0] << 8 | t[1]);
        last_ack = (uint32_t)t[8] << 24 | t[9] << 16 | t[10] << 8 | t[11];
        last_wnd = (uint16_t)(t[14] << 8 | t[15]);
        if (t[13] & 2) { seen_isn = (uint32_t)t[4] << 24 | t[5] << 16 | t[6] << 8 | t[7]; seen_syn = 1; }
        acks++;
    }
    return 0;   /* no wire */
}
static uint8_t frame[1600];
static void inject(uint32_t seq, uint32_t ack, uint8_t flags, const uint8_t *data, unsigned n, int syn_mss) {
    static uint16_t ident = 1;
    const unsigned opt = syn_mss ? 4u : 0u, tl = 20u + opt + n;
    uint8_t *e = frame, *ip = e + 14, *t = ip + 20;
    memcpy(e, dev->mac_addr, 6); memcpy(e + 6, PEER_MAC, 6); e[12] = 8; e[13] = 0;
    memset(ip, 0, 20); ip[0] = 0x45; ip[2] = (uint8_t)((20u + tl) >> 8); ip[3] = (uint8_t)(20u + tl); ip[4] = (uint8_t)(ident >> 8); ip[5] = (uint8_t)ident++; ip[8] = 64; ip[9] = 6;
    memcpy(ip + 12, peer_ip, 4); memcpy(ip + 16, dev->ip_addr, 4);
    const uint16_t c = sum(ip, 20, 0); ip[10] = (uint8_t)(c >> 8); ip[11] = (uint8_t)c;
    memset(t, 0, 20); t[0] = 0x1F; t[1] = 0x90; t[2] = (uint8_t)(my_port >> 8); t[3] = (uint8_t)my_port;
    t[4] = (uint8_t)(seq >> 24); t[5] = (uint8_t)(seq >> 16); t[6] = (uint8_t)(seq >> 8); t[7] = (uint8_t)seq;
    t[8] = (uint8_t)(ack >> 24); t[9] = (uint8_t)(ack >> 16); t[10] = (uint8_t)(ack >> 8); t[11] = (uint8_t)ack;
    t[12] = (uint8_t)((5u + opt / 4u) << 4); t[13] = flags; t[14] = 0x20; t[15] = 0;
    if (syn_mss) { t[20] = 2; t[21] = 4; t[22] = 5; t[23] = 0xB4; }
    if (n) memcpy(t + 20 + opt, data, n);
    uint32_t ps = 6u + tl; for (int i = 0; i < 4; i += 2) { ps += (uint32_t)peer_ip[i] << 8 | peer_ip[i + 1]; ps += (uint32_t)dev->ip_addr[i] << 8 | dev->ip_addr[i + 1]; }
    const uint16_t tc = sum(t, tl, ps); t[16] = (uint8_t)(tc >> 8); t[17] = (uint8_t)tc;
    net_input(dev, frame, 14 + 20 + tl);
}
static int rc_final = -1; static int got; static int eofs; static uint8_t rbuf[2048];
static void drain(int s) { for (;;) { const int r = recv(s, rbuf + got, sizeof rbuf - got, MSG_DONTWAIT); if (r > 0) { got += r; continue; } if (r == 0) eofs = 1; break; } }
static int scene(int order_ok) {
    /* Each scene a new connection */
    got = 0; eofs = 0; seen_syn = 0; acks = 0;
    int s = socket(AF_INET, SOCK_STREAM, 0); fcntl(s, F_SETFL, O_NONBLOCK);
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(8080); memcpy(&a.sin_addr, peer_ip, 4);
    (void)connect(s, (struct sockaddr *)&a, sizeof a);
    for (int i = 0; i < 200 && !seen_syn; i++) thd_sleep(10);
    if (!seen_syn) { printf("FINT no SYN\n"); return -1; }
    const uint32_t irs = 1000u, cli = seen_isn + 1;
    inject(irs, cli, 0x12, NULL, 0, 1); thd_sleep(50);
    uint8_t a954[954], b31[31]; memset(a954, 'A', sizeof a954); memset(b31, 'B', sizeof b31);
    const uint32_t d0 = irs + 1, d1 = d0 + 954, fin = d1 + 31;
    if (order_ok == 2) { inject(d0, cli, 0x18, a954, 954, 0); thd_sleep(30); inject(d1, cli, 0x19, b31, 31, 0); thd_sleep(30); }   /* in order */
    else {
        inject(d1, cli, 0x19, b31, 31, 0); thd_sleep(30);   /* early, with FIN */
        drain(s);
        printf("FINT early: ack=+%ld got=%d eof=%d\n", (long)(last_ack - irs), got, eofs);
        if (eofs) { printf("FINT result=BUG recv saw the end with %d of 985 B\n", got); close(s); return 0; }
        inject(d0, cli, 0x18, a954, 954, 0); thd_sleep(30);    /* the missing data */
        drain(s);
        printf("FINT filled: ack=+%ld got=%d eof=%d\n", (long)(last_ack - irs), got, eofs);
        inject(d1, cli, 0x19, b31, 31, 0); thd_sleep(30);       /* a whole retransmit: behind rcv.nxt, re-ACKed */
        printf("FINT whole retransmit: ack=+%ld eof=%d\n", (long)(last_ack - irs), eofs);
        inject(fin, cli, 0x11, NULL, 0, 0); thd_sleep(30);      /* the sender trims to what we ACKed: the FIN alone */
    }
    drain(s);
    const uint32_t after = last_ack;
    inject(fin, cli, 0x11, NULL, 0, 0); thd_sleep(30);  /* a duplicate FIN: re-ACK, no step */
    drain(s);
    printf("FINT done: fin_ack=+%ld dup_ack=+%ld want=+%ld got=%d eof=%d\n", (long)(after - irs), (long)(last_ack - irs), (long)(fin + 1 - irs), got, eofs);
    int ok = got == 985 && eofs && after == fin + 1 && last_ack == fin + 1;
    for (int i = 0; i < 985 && ok; i++) if (rbuf[i] != (i < 954 ? 'A' : 'B')) ok = 0;
    printf("FINT result=%s scene=%d\n", ok ? "GOOD" : "BAD", order_ok);
    close(s);
    return ok;
}
int main(void) {
    thd_sleep(1500);
    dev = net_default_dev;
    if (!dev) { printf("FINT no netif\n"); return 0; }
    if (!dev->ip_addr[0]) { memcpy(dev->ip_addr, (uint8_t[]){192,168,169,2}, 4); }
    memcpy(peer_ip, dev->ip_addr, 4); peer_ip[3] = 77;
    uint8_t ipb[4]; memcpy(ipb, peer_ip, 4);
    net_arp_insert(dev, PEER_MAC, ipb, 0xFFFFFFFFu);
    real_tx = dev->if_tx; dev->if_tx = cap_tx;
    printf("FINT start ip=%d.%d.%d.%d\n", dev->ip_addr[0], dev->ip_addr[1], dev->ip_addr[2], dev->ip_addr[3]);
    scene(1); scene(2);
    dev->if_tx = real_tx;
    printf("FINT end\n");
    (void)rc_final;
    for (;;) thd_sleep(1000);
    return 0;
}
