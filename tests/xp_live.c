/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Manual live probe: real sockets, public brokers and STUN, one invite you are allowed to join.
 * usage: xp_live INVITE [seconds]. Reaches the host, opens the stream, runs the native
 * discovery/join framing no further than the first bytes. Prints no keys or tokens. */
#include "../src/net/copyleft/xp_tunnel.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static uint32_t l_now(void *c) { struct timespec t; (void)c; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000u + (uint32_t)t.tv_nsec / 1000000u); }
static void l_rand(void *c, void *o, size_t n) { (void)c; if (getrandom(o, n, 0) != (ssize_t)n) abort(); }
static uint32_t l_lan(void *c) {
    struct sockaddr_in a; socklen_t l = sizeof a; int s = socket(AF_INET, SOCK_DGRAM, 0); (void)c;
    memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(9); a.sin_addr.s_addr = htonl(0x08080808);
    connect(s, (void *)&a, sizeof a); getsockname(s, (void *)&a, &l); close(s); return a.sin_addr.s_addr;
}
static int l_uopen(void *c, uint16_t *p) {
    struct sockaddr_in a; socklen_t l = sizeof a; int s = socket(AF_INET, SOCK_DGRAM, 0); (void)c;
    memset(&a, 0, sizeof a); a.sin_family = AF_INET; bind(s, (void *)&a, sizeof a); getsockname(s, (void *)&a, &l);
    fcntl(s, F_SETFL, O_NONBLOCK); *p = a.sin_port; return s;
}
static int l_usend(void *c, int fd, uint32_t ip, uint16_t port, const void *d, size_t n) {
    struct sockaddr_in a; (void)c; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_addr.s_addr = ip; a.sin_port = port;
    return (int)sendto(fd, d, n, 0, (void *)&a, sizeof a);
}
static int l_urecv(void *c, int fd, void *d, size_t cap, uint32_t *ip, uint16_t *port) {
    struct sockaddr_in a; socklen_t l = sizeof a; ssize_t n = recvfrom(fd, d, cap, 0, (void *)&a, &l); (void)c;
    if (n < 0) return errno == EAGAIN ? -2 : -1;
    *ip = a.sin_addr.s_addr; *port = a.sin_port; return (int)n;
}
static int l_topen(void *c, uint32_t ip, uint16_t port) {
    struct sockaddr_in a; int s = socket(AF_INET, SOCK_STREAM, 0); (void)c;
    memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_addr.s_addr = ip; a.sin_port = port;
    fcntl(s, F_SETFL, O_NONBLOCK); connect(s, (void *)&a, sizeof a); return s;
}
static int l_tready(void *c, int fd) {
    struct sockaddr_in a; socklen_t l = sizeof a; char b; (void)c;
    if (getpeername(fd, (void *)&a, &l) == 0) return 1;
    if (errno != ENOTCONN) return -1;
    if (read(fd, &b, 0) < 0 && errno != EAGAIN && errno != ENOTCONN) return -1;
    return 0;
}
static int l_tsend(void *c, int fd, const void *d, size_t n) { ssize_t r = send(fd, d, n, MSG_NOSIGNAL); (void)c; return r < 0 ? (errno == EAGAIN ? -2 : -1) : (int)r; }
static int l_trecv(void *c, int fd, void *d, size_t n) { ssize_t r = recv(fd, d, n, 0); (void)c; return r < 0 ? (errno == EAGAIN ? -2 : -1) : (int)r; }
static void l_close(void *c, int fd) { (void)c; close(fd); }
static const xp_io_t io = {l_now, l_rand, l_lan, l_uopen, l_usend, l_urecv, l_topen, l_tready, l_tsend, l_trecv, l_close};
static uint32_t lookup(const char *h) { struct hostent *e = gethostbyname(h); uint32_t ip = 0; if (e) memcpy(&ip, e->h_addr, 4); return ip; }
static xp_tunnel_t T;
int main(int argc, char **argv) {
    xp_servers_t s; int secs = argc > 2 ? atoi(argv[2]) : 60, reported = 0, opened = 0; uint32_t t0;
    static const char *const b[] = {"mqtt.chupathingy.org", "broker.emqx.io", "test.mosquitto.org"};
    unsigned i;
    if (argc < 2) return 2;
    memset(&s, 0, sizeof s);
    for (i = 0; i < 3; i++) { uint32_t ip = lookup(b[i]); if (ip) { s.brokers[s.broker_count].ip = ip; s.brokers[s.broker_count++].port = htons(1883); } }
    s.stun[0].ip = lookup("stun.cloudflare.com"); s.stun[0].port = htons(3478); s.stun[1].ip = lookup("stun.l.google.com"); s.stun[1].port = htons(19302); s.stun_count = 2;
    printf("brokers %u\n", s.broker_count);
    if (xp_begin(&T, &io, 0, argv[1], &s)) { printf("begin failed: %s\n", xp_failure_text(T.failure)); return 1; }
    t0 = l_now(0);
    while (l_now(0) - t0 < (uint32_t)secs * 1000u) {
        int st = xp_step(&T); uint32_t ms = l_now(0) - t0;
        if (T.answered && reported == 0) { printf("ANSWERED at %u ms, candidates %u\n", ms, T.candidate_count); reported = 1; }
        if (st == XP_CONNECTED && reported == 1) { printf("CONNECTED at %u ms\n", ms); reported = 2; }
        if (st == XP_FAILED) { printf("FAILED %s at %u ms\n", xp_failure_text(T.failure), ms); return 1; }
        if (st == XP_CONNECTED && !opened) { uint16_t bound; printf("open tcp %d udp %d\n", xp_open_tcp(&T, XP_ROUTE_IP, XP_GAME_PORT), xp_open_udp(&T, XP_ROUTE_IP, XP_GAME_PORT, 0, &bound)); opened = 1; }
        if (st == XP_CONNECTED) {
            static uint8_t buf[2048]; int n;
            while ((n = xp_recv(&T, 1, buf, sizeof buf)) > 0) printf("STREAM %d bytes first %02x at %u ms\n", n, buf[0], ms);
            if (n == 0) { printf("stream closed by host at %u ms\n", ms); opened = 2; break; }
            while ((n = xp_recv(&T, 2, buf, sizeof buf)) > 0) printf("DATAGRAM %d bytes\n", n);
        }
        usleep(10000);
    }
    printf("end state %d in %u out %u\n", T.state, T.packets_in, T.packets_out);
    xp_end(&T);
    return 0;
}
