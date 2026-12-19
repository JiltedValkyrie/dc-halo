/* MULTIPLAYER network link: one UDP socket over the BBA or the modem (F-NET-TRANSPORT, F-NET-MODEM). MP ELF only (mk/mp.mk adds the backend object; no campaign
 * source includes this file, tests/test_net.py pins it). The protocol on top is src/net_proto.h; the wire table docs/archive/multiplayer/NET_PROTOCOL.md.
 *
 * Who calls it: the MULTIPLAYER HOST / JOIN page opens the link, the match loop polls it once a frame. Lifetime (Lead + Parity ruling 2026-11-03): the link is
 * kept across net matches and across HOST <-> JOIN and B on those pages (dial once: a phone line stays busy while the player is on the MULTIPLAYER page;
 * net_link_set_port moves the socket), and closed when the player leaves MULTIPLAYER, starts an offline (bots) match, or on an error (NET_L_FAILED, also
 * a dropped line: NET_E_LINK_LOST). One open per player action: never redial in a loop.
 * Threading: every function here is a game-thread call. net_link_open() starts a bring-up thread (DHCP, or dial + PPP, both block for seconds) and returns at
 * once; net_link_state() reads the result each frame and never blocks; net_link_close() runs the close on a thread too. Once NET_L_UP, send / recv are
 * non-blocking. The caller must keep polling net_link_state() after net_link_close(): that call sees the close finish and prints the serial row.
 * State flow:  DOWN -> open -> STARTING -> UP | FAILED;   UP | FAILED -> close -> CLOSING -> DOWN;   close during STARTING waits for UP | FAILED first.
 * Memory: nothing before net_link_open() (an offline bots match pays 0 heap); net_link_close() gives back what KOS frees (BBA ring, sockets, work queue,
 * the PPP thread's stack). Sizes: src/net/net_kos.c header.
 *
 * Backend: src/net/net_kos.c (Dreamcast: KOS UDP, BBA driver, modem + libppp). Host tests drive src/net_proto.h directly over a mock wire. */
#ifndef DCE_NET_H
#define DCE_NET_H

#include <stdint.h>

enum { NET_LINK_NONE = 0, NET_LINK_BBA, NET_LINK_MODEM };   /* what the console has: the BBA and the modem share one port, so one or the other */
enum {
    NET_L_DOWN = 0,      /* closed, or never opened */
    NET_L_STARTING,      /* bring-up thread running: DHCP, or dial tone / dial / PPP */
    NET_L_UP,            /* address known, socket bound: send / recv work */
    NET_L_FAILED,        /* bring-up gave up, or the line dropped: net_link_error() says why; close, then open again */
    NET_L_CLOSING        /* close thread running (socket, stack, hang-up): DOWN when done; open waits for DOWN */
};
/* why NET_L_FAILED: no BBA / modem found, DHCP got no lease, modem: no dial tone / no carrier / PPP login failed, UDP socket or bind failed, the modem line dropped */
enum { NET_E_NONE = 0, NET_E_NO_ADAPTER, NET_E_DHCP, NET_E_NO_DIALTONE, NET_E_NO_CARRIER, NET_E_PPP, NET_E_SOCKET, NET_E_BIND, NET_E_LINK_LOST,
       NET_E_NOMEM, /* under provisional 192 KiB heap free at open, or no work thread */
       NET_E_STARTUP /* detected adapter/stack failed to start; never modem fallback */ };

/* Static address for a BBA on a LAN with no DHCP server (all 0 = DHCP). The console's saved ISP settings fill it when the player sets nothing. */
typedef struct { uint32_t ip, netmask, gateway; } net_static_t;

/* Why UDP and not TCP: net_proto.h carries its own seq / ack bits (docs/archive/multiplayer/NET_PROTOCOL.md), so one datagram socket is all the backend needs. */
/* Starts the link and binds local_port (host: the port it listens on; guest: any, 0 = NET_PORT_CLIENT 5151). Returns 0 when started, -1 when a link is already
 * open, still closing, or failed and not yet closed (net_link_close() first). Asked again while NET_L_STARTING: 0, the bring-up goes on (a close asked
 * meanwhile is called off; the port stays the first open's). */
int net_link_open(uint16_t local_port, const net_static_t *static_ip);
/* NET_L_*, cheap, poll each frame. Also prints the link's serial row once per state change (up / failed / closed) and joins the finished thread. */
int net_link_state(void);
int net_link_error(void);   /* NET_E_*, meaningful once NET_L_FAILED */
int net_link_trying(void);   /* while NET_L_STARTING: the NET_LINK_* being brought up (MODEM = dialling), else NONE */
uint32_t net_link_tx_dropped(void);   /* modem sends dropped since open (the ring was full or no carrier); 0 on the BBA */
int net_link_ether(void);   /* NET_ETHER_*: 0 BBA, 1 Sega LAN adapter, 2 W5500 (while NET_L_UP and the link is Ethernet) */
int net_link_w5500(void);   /* 1 when the Ethernet found is a W5500 on the serial port: net_link_type() says NET_LINK_BBA then, every broadband rule applies; the room limits below differ (net_limits.h) */
int net_link_type(void);    /* NET_LINK_*: the adapter found (sent in HELLO); NONE unless NET_L_UP */
/* This console's IPv4 address (host byte order, a.b.c.d = a << 24 | ...) once NET_L_UP, else 0; the HOST page shows it with the port. */
uint32_t net_link_ip(void);
uint16_t net_link_port(void);   /* the bound local UDP port */
/* The BBA's gateway (host byte order), 0 on the modem / PPP (no gateway to ask) or when not NET_L_UP. For the public-address lookup (src/net/pubaddr.h). */
uint32_t net_link_gateway(void);
/* A second UDP socket for one-off lookups beside the game socket (opened on the first send, any local port, non-blocking; closed by net_aux_close and by the link close).
 * send returns bytes or -1 (also when not NET_L_UP); recv returns bytes, 0 when nothing waits, -1 on error. Host byte order. */
int net_aux_send(uint32_t ip, uint16_t port, const void *buf, unsigned len);
int net_aux_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port);
void net_aux_close(void);
/* F-DC-HOST-BBA-LIST: the LOCAL (LAN) beacon socket (src/net_lan_beacon.h), a third UDP socket beside the game socket and the lookup socket, BBA only, opened on demand. net_lan_open(port)
 * binds it for listening (the JOIN list), 0 = send only on any local port (the host's beacon); net_lan_send is one datagram to the whole subnet (255.255.255.255:port, KOS sends it as an
 * ethernet broadcast); net_lan_recv as net_aux_recv. All -1 off the BBA or when not NET_L_UP; closed by net_lan_close and by the link close. Game thread only, never blocks. */
int net_lan_open(uint16_t listen_port);
int net_lan_send(uint16_t port, const void *buf, unsigned len);
int net_lan_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port);
void net_lan_close(void);
/* Moves the socket to another local port while NET_L_UP (HOST 5150 <-> JOIN 5151), the line stays up: no second dial. -1 when not up, or the bind failed
 * (then NET_L_FAILED, NET_E_BIND). */
int net_link_set_port(uint16_t port);
/* One datagram, never blocks: send returns bytes sent or -1 (also when not NET_L_UP, or the modem has no carrier); recv returns bytes read, 0 when nothing is
 * waiting, -1 on error or when not NET_L_UP. ip / port host byte order. On the modem a packet that does not fit the modem's ring is dropped at once, but
 * send still returns its bytes (libppp hides it): net_link_tx_dropped() counts those drops.
 * recv cuts a datagram longer than cap without telling: pass cap = NET_MAX_PACKET + 1, so an oversize one reads as too long and net_proto.h drops it. */
int net_link_send(uint32_t ip, uint16_t port, const void *buf, unsigned len);
int net_link_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port);
#define NET_LINK_RX_JUNK (-2)   /* recv: stepped past NET_LINK_INTERCEPT_SKIP directory datagrams, more may wait (PR #55 S2-6 residual, #69); a caller that stops on <= 0 is unchanged */
/* Closes the socket and the link (hang up on the modem), frees the net heap; safe in any state, never blocks: the close runs on a thread (NET_L_CLOSING
 * until a later net_link_state() sees it done, then NET_L_DOWN). Asked during the bring-up it starts once the bring-up is done (a dial: up to 60 s).
 * A worker thread still alive (list, setup, relay, publish, route): the line drops and the state reads NET_L_DOWN at once, but the KOS stack is freed
 * only when net_link_state() finds every worker ended (KOS frees sockets under a live call); net_link_open() returns -1 until then. */
void net_link_close(void);
/* F-NET-CONNECT-FIRST (2026-11-23: connect once, stay connected): while held, the MULTIPLAYER menus keep one UP link across list, setup, host, join and lobby
 * ends, and only menu_net_leave (DISCONNECT, B from the hub, an offline match) drops it. net_link_held() is weak: a host test without net_kos.c reads "not held". A
 * link that is not UP (failed, still starting) closes as ever: the hold keeps a working link, never a broken one. */
extern void net_link_hold(int on) __attribute__((weak));
extern int net_link_held(void) __attribute__((weak));
static inline void net_link_set_hold(int on) { if (net_link_hold) net_link_hold(on); }
static inline int net_link_is_held(void) { return net_link_held && net_link_held(); }
static inline void net_link_close_unless_held(void) { if (!net_link_is_held() || net_link_state() != NET_L_UP) net_link_close(); }
/* The PPP thread's CPU share since the last call, 1/1000; -1 off the modem. For the boot check (it busy-polls the modem), not for gameplay. */
int net_link_ppp_load(void);
/* Milliseconds since boot, the clock net_proto.h's timers take. */
uint32_t net_link_ms(void);

#endif
