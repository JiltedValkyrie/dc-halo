/* src/net/pubaddr.h (F-MP-PUBADDR, MP ELF only): the HEAD-TO-HEAD (IP) HOST page's PUBLIC address, found without typing and without a website. Never the console's own (private) address. Only that page runs it (src/net/menu_net.c): never a listed or relay host.
 *
 * 1. NAT-PMP (RFC 6886) to the console's own gateway, UDP 5351: the router's outside address (op 0) and a mapping of UDP 5150 (op 1, 7200 s). Nothing leaves the house.
 * 2. No answer, or the modem (no gateway to ask): plain-UDP STUN (RFC 5389 Binding, one 20 B datagram, no DNS, no TLS) to the numeric servers below, in order. The server sees
 *    this console's public address and port and a random transaction id, nothing else. Lead + her yes 2026-11-05.
 * A private, shared (100.64/10), loopback, link-local, test or multicast address is never reported: pubaddr_public() decides, every found address goes through it.
 * Once per HOST page open, a tick that sends at most one datagram per retransmit step (never per frame), a separate UDP socket (net_aux_*, src/net.h). */
#ifndef DCE_PUBADDR_H
#define DCE_PUBADDR_H

#include <stdint.h>

/* The numeric STUN servers (host byte order ip, port, name for the one serial row). Cloudflare first, Google second. Change a server here and nowhere else. */
#define PA_STUN_SERVERS { { 0xA29FCF00u, 3478u, "cloudflare" }, { 0x4A7DFA81u, 19302u, "google" } }   /* 162.159.207.0, 74.125.250.129 */
#define PA_STUN_COUNT 2u

enum {
    PA_IDLE = 0,       /* not asked (or the link is not up yet) */
    PA_ASKING,         /* sending / waiting */
    PA_OPEN,           /* public address found, the router confirmed the mapping of port 5150 */
    PA_UNCONFIRMED,    /* public address found, the port is not confirmed open (the router refused, or STUN cannot tell) */
    PA_SHARED,         /* the router's outside address is a provider-shared / private one: nobody outside can reach this console */
    PA_SILENT,         /* no answer from the router, and no STUN answer either */
    PA_NOLINK,         /* no network link */
    PA_GATED           /* the browser test gateway's subnet: its egress list refuses both lookups, so none is sent */
};

typedef struct {
    uint8_t state, phase, tries, server;
    uint16_t map_port;       /* the port NAT-PMP asked for, the same outside */
    uint32_t t_next, ext_ip, gw;
    uint8_t txn[12];
} pubaddr_t;

/* 1 only for a globally routable IPv4 address (host byte order). 0/8, 10/8, 100.64/10, 127/8, 169.254/16, 172.16/12, 192.0.0/24, 192.0.2/24, 192.168/16, 198.18/15,
 * 198.51.100/24, 203.0.113/24 and 224/4 up are not. */
int pubaddr_public(uint32_t ip);
/* 1 for this console's own address on the browser test gateway (10.77.0.0/16, tools/browser-test/gateway): no lookup runs there. A home network on that range also skips it and says so. */
int pubaddr_gated(uint32_t ip);
/* Starts one lookup (the link must be NET_L_UP: else PA_NOLINK). Prints the one serial row of a STUN lookup when it goes to a server. */
void pubaddr_start(pubaddr_t *p, uint32_t now);
/* Once a frame; sends only at the retransmit times. Returns the state. */
int pubaddr_tick(pubaddr_t *p, uint32_t now);
/* The address to show: the public one in PA_OPEN / PA_UNCONFIRMED, else 0. */
uint32_t pubaddr_shown(const pubaddr_t *p);
/* Ends the lookup: PA_OPEN asks the router to drop the mapping (best effort), the aux socket closes, the state goes IDLE. */
void pubaddr_stop(pubaddr_t *p);
/* Forgets everything without sending (the link is gone). */
void pubaddr_reset(pubaddr_t *p);

#endif
