/* MP stream cadence for DreamPi/modem and BBA. Simulation remains 30 Hz.
 * INPUT carries four ticks of buttons; SNAP is a complete two-player state.
 * Use the slow profile unless BOTH link types are known BBA. v1 WELCOME has
 * no host link field: its guest stays slow until an application-level exchange
 * confirms BBA. This does not change HELLO/WELCOME or guess from a short RTT.
 * Budget: 8 B caller-owned state per outgoing stream, no heap/VRAM/AICA.
 * Caller resets at each match and calls due once per simulation tick. It never
 * flushes missed frames after a stall; reliable events need their own budget.
 * ADAPT: reduced transmission, retaining OpenCE's 30 Hz player/rules tick. */
#ifndef DCE_NET_RATE_H
#define DCE_NET_RATE_H
#include "net.h"
#include "net_proto.h"

typedef struct { uint32_t last; uint8_t valid; } net_rate_t;

static inline unsigned net_rate_period(int role, int local_link, int peer_link) {
    if (role != NET_ROLE_HOST && role != NET_ROLE_GUEST) return 0;
    if (local_link == NET_LINK_BBA && peer_link == NET_LINK_BBA) return 1;
    return role == NET_ROLE_HOST ? 4u : 2u; /* SNAP 7.5 Hz (vehicle compatibility mode, NET_PROTOCOL.md), INPUT 15 Hz */
}

static inline void net_rate_reset(net_rate_t *r) { r->last = 0; r->valid = 0; }

static inline int net_rate_due(net_rate_t *r, int role, int local_link, int peer_link, uint32_t tick) {
    const unsigned period = net_rate_period(role, local_link, peer_link);
    const uint32_t elapsed = tick - r->last;
    if (!period || (r->valid && (elapsed < period || elapsed >= 0x80000000u))) return 0;
    r->last = tick; r->valid = 1;
    return 1;
}
#endif
