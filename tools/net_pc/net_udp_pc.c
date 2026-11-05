/* tools/net_pc/net_udp_pc.c: src/net.h on a PC (Windows Winsock or POSIX sockets), for tools/net_pc/net_demo.c and net_match_sim.c only. Never part of a Dreamcast build
 * (mk/mp.mk builds src/net/net_kos.c; this file is outside src/). The link is up at once (no DHCP, no dial), one non-blocking UDP socket on the given port.
 * NET_DEMO_LOSS=<percent> drops that share of sends, so the demo shows the protocol riding over loss. NET_PC_PORT_OFFSET=<n> binds every port n higher, so consoles on one machine stay apart. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "net.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mmsystem.h>
typedef SOCKET sock_t;
#define SOCK_BAD INVALID_SOCKET
static void sock_close(sock_t s) { closesocket(s); }
static int sock_nonblock(sock_t s) { u_long on = 1; return ioctlsocket(s, FIONBIO, &on); }
static int sock_would_block(void) { const int e = WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAECONNRESET; }   /* an ICMP port unreachable reads as a reset on Windows */
static int sock_cut(void) { return WSAGetLastError() == WSAEMSGSIZE; }   /* a datagram longer than the buffer: Windows fills it and reports an error */
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock_t;
#define SOCK_BAD (-1)
static void sock_close(sock_t s) { close(s); }
static int sock_nonblock(sock_t s) { return fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
static int sock_would_block(void) { return errno == EAGAIN || errno == EWOULDBLOCK || errno == ECONNREFUSED; }
static int sock_cut(void) { return 0; }   /* POSIX cuts it silently */
#endif

static sock_t sock = SOCK_BAD;
static int state = NET_L_DOWN, error_code;
static uint16_t bound_port;
static unsigned loss_pct;
static uint32_t rng = 12345u;
static unsigned port_offset;

uint32_t net_link_ms(void) {
#ifdef _WIN32
    return (uint32_t)timeGetTime();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
#endif
}

static int bind_port(uint16_t port) {
    sock_t s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == SOCK_BAD) { error_code = NET_E_SOCKET; return -1; }
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons((uint16_t)(port + port_offset)); a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (struct sockaddr *)&a, sizeof a) != 0 || sock_nonblock(s) != 0) { sock_close(s); error_code = NET_E_BIND; return -1; }
    if (sock != SOCK_BAD) sock_close(sock);
    sock = s; bound_port = port;
    return 0;
}

int net_link_open(uint16_t local_port, const net_static_t *st) {
    (void)st;
    if (state != NET_L_DOWN) return -1;   /* as net_kos.c: one open at a time */
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { state = NET_L_FAILED; error_code = NET_E_SOCKET; return 0; }
    timeBeginPeriod(1);   /* 1 ms timer: the demo's 30 Hz beat and GetTickCount's resolution */
#endif
    const char *offset = getenv("NET_PC_PORT_OFFSET");
    port_offset = offset ? (unsigned)atoi(offset) : 0u;
    const char *loss = getenv("NET_DEMO_LOSS");
    loss_pct = loss ? (unsigned)atoi(loss) : 0u;
    rng += port_offset;
    state = bind_port(local_port) == 0 ? NET_L_UP : NET_L_FAILED;
    if (state == NET_L_UP) printf("NET link up: UDP port %u (PC backend%s)\n", (unsigned)bound_port, loss_pct ? ", simulated loss" : "");
    else printf("NET link failed: error %d\n", error_code);
    return 0;
}

int net_link_state(void) { return state; }
int net_link_error(void) { return error_code; }
int net_link_trying(void) { return NET_LINK_NONE; }
uint32_t net_link_tx_dropped(void) { return 0; }
int net_link_type(void) { return state == NET_L_UP ? NET_LINK_BBA : NET_LINK_NONE; }
uint32_t net_link_ip(void) { return state == NET_L_UP ? 0x7F000001u : 0u; }   /* the demo runs on one machine: 127.0.0.1 */
uint16_t net_link_port(void) { return bound_port; }
int net_link_ppp_load(void) { return -1; }

int net_link_set_port(uint16_t port) {
    if (state != NET_L_UP) return -1;
    if (port == bound_port) return 0;
    if (bind_port(port) != 0) { state = NET_L_FAILED; return -1; }
    return 0;
}

void net_link_close(void) {
    if (sock != SOCK_BAD) sock_close(sock);
    sock = SOCK_BAD;
    if (state != NET_L_DOWN) {
#ifdef _WIN32
        timeEndPeriod(1);
        WSACleanup();
#endif
        printf("NET link closed\n");
    }
    state = NET_L_DOWN;
}

int net_link_send(uint32_t ip, uint16_t port, const void *buf, unsigned len) {
    if (state != NET_L_UP) return -1;
    rng = rng * 1103515245u + 12345u;
    if (loss_pct && (rng >> 16) % 100u < loss_pct) return (int)len;   /* lost on the wire: the sender never knows */
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(ip);
    const int n = (int)sendto(sock, (const char *)buf, (int)len, 0, (struct sockaddr *)&a, sizeof a);
    return n < 0 ? -1 : n;
}

int net_link_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port) {
    if (state != NET_L_UP) return -1;
    struct sockaddr_in a;
    socklen_t al = sizeof a;
    const int n = (int)recvfrom(sock, (char *)buf, (int)cap, 0, (struct sockaddr *)&a, &al);
    if (n < 0 && !sock_cut()) return sock_would_block() ? 0 : -1;
    *ip = ntohl(a.sin_addr.s_addr); *port = ntohs(a.sin_port);
    return n < 0 ? (int)cap : n;   /* net.h: cut without telling; cap = NET_MAX_PACKET + 1 makes it read as too long */
}
