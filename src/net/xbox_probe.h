/* src/net/xbox_probe.h (F-MP-XBOX-PROBE, MP ELF only): the passive Xbox probe. Pure part here (the 16 B search and the reply check, host tested by tests/xbox_probe_test.c),
 * the run part in src/net/xbox_probe.c (net.h: the BBA link). Senior wires it to the MULTIPLAYER page's XBOX row (menu.c / menu_net.c).
 *
 * It asks the LAN "is an Xbox Halo: CE system link game out there?" and records who answers. It NEVER joins, never answers a reply, sends nothing but the search below.
 * Wire = tools/net/xbox_probe.py encode_search (commit 11d5c2e2, the network developer's probe, whose tests pin the same bytes):
 *     16 B = u16 big endian ((16 << 4) | 12), codec 1, reply port u16 (5151), version word u16, nonce 8, message kind 0
 * OpenCE source/networking/network_client_manager.c:586-590 (message_client_broadcast_game_search, 0xC B), sent at :2720-2750 when "now - last_broadcast_search_time > 2000":
 * broadcast 255.255.255.255:5150 (NETWORK_GAME_SERVER_PORT), reply port NETWORK_GAME_CLIENT_PORT 5151, a fresh transport_get_nonce each time. The one field the OpenCE tree
 * does not hold for the Xbox is the version word (port/linux/include/halo_port_limits.h:54-60), so the probe walks it through 0..8 (version = sends % 9). A reply is a datagram
 * that carries the nonce just sent in its first 64 B (an advert starts with the client's nonce); nonce byte 0 is the version sent, so the reply says which one the Xbox accepted.
 * HYPOTHESIS until a real Xbox answers: nothing past the nonce echo is parsed; the first 16 B of each reply go to the serial log as the evidence. */
#ifndef DCE_XBOX_PROBE_H
#define DCE_XBOX_PROBE_H

#include <stdint.h>
#include <string.h>

#define XBP_SEARCH_BYTES 16
#define XBP_MAX 4                  /* replies kept: one row per new source address */
#define XBP_SENDS 15               /* one search per 2000 ms, 30 s in all (the version walks 0..8, then 0..5 again) */
#define XBP_INTERVAL_MS 2000u
#define XBP_RUN_MS 30000u
#define XBP_SCAN_BYTES 64

enum { XBP_OFF, XBP_LINK, XBP_SEARCHING, XBP_DONE, XBP_FAILED };

typedef struct { uint32_t ip; uint16_t port, len; uint8_t version; } xbp_reply_t;   /* ip host order a << 24 | ...; len = bytes read (cut at 256); version = nonce byte 0 */
typedef struct { uint8_t state, count, sends, fail; uint32_t t_next, t_end; uint8_t nonce[8]; xbp_reply_t r[XBP_MAX]; } xbp_t;   /* fail: MP_FAIL_* (menu.h) once XBP_FAILED */

/* The search into out: returns 16. */
static inline unsigned xbp_encode_search(uint8_t out[XBP_SEARCH_BYTES], uint16_t reply_port, uint16_t version, const uint8_t nonce[8]) {
    out[0] = (XBP_SEARCH_BYTES << 4 | 12) >> 8; out[1] = (XBP_SEARCH_BYTES << 4 | 12) & 0xFFu;
    out[2] = 1;
    out[3] = (uint8_t)(reply_port >> 8); out[4] = (uint8_t)reply_port;
    out[5] = (uint8_t)(version >> 8); out[6] = (uint8_t)version;
    memcpy(out + 7, nonce, 8);
    out[15] = 0;
    return XBP_SEARCH_BYTES;
}

/* 1 when the 8 nonce bytes sit in the first 64 B of the datagram (the probe's describe()). */
static inline int xbp_reply_echo(const uint8_t *b, unsigned n, const uint8_t nonce[8]) {
    if (n > XBP_SCAN_BYTES) n = XBP_SCAN_BYTES;
    for (unsigned at = 0; at + 8 <= n; at++)
        if (memcmp(b + at, nonce, 8) == 0) return 1;
    return 0;
}

/* Run part (xbox_probe.c). xbp_start: opens the link when it is DOWN (net_link_open, port 5151) or moves a kept one to 5151; 0 = started, else an MP_FAIL_* for the pop-up.
 * xbp_tick: once a frame, never blocks; returns the state. xbp_stop: stops sending, the link stays (B on the page / leaving MULTIPLAYER closes it as today). */
int xbp_start(xbp_t *p, uint32_t now);
int xbp_tick(xbp_t *p, uint32_t now);
void xbp_stop(xbp_t *p);

#endif
