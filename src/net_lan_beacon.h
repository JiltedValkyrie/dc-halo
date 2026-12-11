/* LOCAL (LAN) match beacon (F-DC-HOST-BBA-LIST, 2026-11-23): a BBA host in LOCAL (LAN) says "here I am" once a second to the whole subnet; the JOIN page lists what it hears.
 * Dreamcast only, own format, no server, no OpenCE and no Chupathingy (Delta lists consoles never; this is the LAN beside it, not the internet list). Pure: no state of its own beyond
 * the table the caller owns, no link calls. The socket is src/net/net_kos.c net_lan_*, the callers src/net/menu_net.c; host tested by tests/lan_beacon_test.c.
 *
 * Wire (little-endian, byte access only: no cast to a wider type), one UDP datagram to 255.255.255.255:LAN_BEACON_PORT (KOS sends it as an ethernet broadcast,
 * KallistiOS kernel/net/net_ipv4.c:254; the BBA only, a modem line has no LAN):
 *    0  "HLB1"   magic
 *    4  version  LAN_BEACON_VERSION
 *    5  map      mp map index
 *    6  mode     NET_GAME_*
 *    7  score    the score to win
 *    8  players  humans in the lobby, host included
 *    9  capacity humans it takes
 *   10  flags    net_limits.h listing bits (dial-up, vehicles); bit 7: the lobby is full or locked, listed greyed
 *   11  port     u16, the host's game port (it listens there)
 *   13  build    u32, the host's game build (a HELLO of another build is refused: the row says so before the walk)
 *   17  map_crc  u32, the wire map checksum (the guest has the same map data or the row is greyed, as the internet list's compatible test)
 *   21  name     NET_NAME_LEN (12) bytes, zero padded, the host's callsign (net_put_name)
 * 33 bytes in all: LAN_BEACON_BYTES. */
#ifndef DCE_LAN_BEACON_H
#define DCE_LAN_BEACON_H
#include <stdint.h>
#include <string.h>
#include "net_proto.h"
#include "dce_mem.h"

#define LAN_BEACON_PORT 5152u         /* beside HOST 5150 / JOIN 5151 */
#define LAN_BEACON_VERSION 1u
#define LAN_BEACON_BYTES 33u
#define LAN_BEACON_MS 1000u           /* one datagram a second while the lobby is open: 33 B + 28 B headers, 61 B/s on the wire */
#define LAN_BEACON_EXPIRE_MS 3500u    /* three beacons missed (and a bit): the row goes */
#define LAN_BEACON_ROWS 8             /* a LAN with more than eight open lobbies shows the eight heard last */
#define LAN_BEACON_FULL 0x80u         /* flags bit 7: not joinable now (the lobby's capacity is reached, or the match started) */

typedef struct {
    uint32_t build, map_crc;
    uint16_t port;
    uint8_t map, mode, score, players, capacity, flags;
    char name[NET_NAME_LEN + 1];
} lan_beacon_t;

typedef struct {
    lan_beacon_t b;
    uint32_t ip, heard;   /* the sender's address (a << 24 | ...) and when its beacon came last (net_link_ms) */
    uint8_t used;
} lan_row_t;
typedef struct { lan_row_t row[LAN_BEACON_ROWS]; uint32_t revision; } lan_list_t;

static inline unsigned lan_beacon_encode(uint8_t *out, const lan_beacon_t *b) {
    dce_memcpy(out, "HLB1", 4);
    out[4] = LAN_BEACON_VERSION; out[5] = b->map; out[6] = b->mode; out[7] = b->score; out[8] = b->players; out[9] = b->capacity; out[10] = b->flags;
    net_put16(out + 11, b->port); net_put32(out + 13, b->build); net_put32(out + 17, b->map_crc);
    net_put_name(out + 21, b->name);
    return LAN_BEACON_BYTES;
}
/* 1 when n bytes are a beacon of this version and say something sane (a port, capacity 1..NET_MAX_HUMANS, players inside it); anything else is some other program's datagram: 0, no state touched */
static inline int lan_beacon_decode(lan_beacon_t *b, const uint8_t *in, unsigned n) {
    if (n != LAN_BEACON_BYTES || memcmp(in, "HLB1", 4) || in[4] != LAN_BEACON_VERSION) return 0;
    dce_memset(b, 0, sizeof *b);
    b->map = in[5]; b->mode = in[6]; b->score = in[7]; b->players = in[8]; b->capacity = in[9]; b->flags = in[10];
    b->port = net_get16(in + 11); b->build = net_get32(in + 13); b->map_crc = net_get32(in + 17);
    net_get_name(b->name, in + 21);
    return b->port && b->capacity >= 1 && b->capacity <= NET_MAX_HUMANS && b->players >= 1 && b->players <= b->capacity;
}
/* field by field: a struct memcmp would read padding */
static inline int lan_beacon_same(const lan_beacon_t *a, const lan_beacon_t *b) {
    return a->build == b->build && a->map_crc == b->map_crc && a->port == b->port && a->map == b->map && a->mode == b->mode && a->score == b->score &&
           a->players == b->players && a->capacity == b->capacity && a->flags == b->flags && !strcmp(a->name, b->name);
}
/* a beacon heard from ip at now: the host's row is refreshed (the same ip and port), or a free row is taken, or the oldest is replaced. Returns the row. */
static inline unsigned lan_list_note(lan_list_t *l, uint32_t ip, const lan_beacon_t *b, uint32_t now) {
    const unsigned none = LAN_BEACON_ROWS;
    unsigned at = none, free_at = none, oldest = none;
    for (unsigned i = 0; i < LAN_BEACON_ROWS; i++) {
        const lan_row_t *r = &l->row[i];
        if (!r->used) { if (free_at == none) free_at = i; continue; }
        if (r->ip == ip && r->b.port == b->port) { at = i; break; }
        if (oldest == none || (int32_t)(r->heard - l->row[oldest].heard) < 0) oldest = i;
    }
    if (at == none) at = free_at != none ? free_at : oldest;
    lan_row_t *r = &l->row[at];
    const int changed = !r->used || r->ip != ip || !lan_beacon_same(&r->b, b);
    r->b = *b; r->ip = ip; r->heard = now; r->used = 1;
    if (changed) l->revision++;
    return at;
}
/* drops the rows not heard for LAN_BEACON_EXPIRE_MS; returns how many are left */
static inline unsigned lan_list_expire(lan_list_t *l, uint32_t now) {
    unsigned n = 0;
    for (unsigned i = 0; i < LAN_BEACON_ROWS; i++) {
        lan_row_t *r = &l->row[i];
        if (!r->used) continue;
        if ((uint32_t)(now - r->heard) > LAN_BEACON_EXPIRE_MS) { r->used = 0; l->revision++; } else n++;
    }
    return n;
}
#endif
