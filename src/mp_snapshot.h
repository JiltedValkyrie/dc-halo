/* Match pose inbox, NET_PROTO 5: every player's pose as one guest last accepted it, wire order.
 * The SNAP that fills it is per guest (mp_authority.h): that guest's own pose in full, the rest compact.
 * OpenCE network_distributed.c distributed_state_from_player / distributed_handle_unit_state
 * use host unit identity and separate local prediction from remote presentation.
 * This pose inbox does not apply lifecycle, damage, inventory or prediction.
 * 460 B in mp_online_t (mp_run_t's tail, online matches only); no VRAM/AICA. */
#ifndef DCE_MP_SNAPSHOT_H
#define DCE_MP_SNAPSHOT_H
#include "net_snap.h"
#include "net_rate.h"
#include "dce_mem.h"

typedef struct {
    net_snap_guest_t clock;
    uint8_t count;
    net_snap_player_t wire[NET_MAX_PLAYERS];
} mp_snapshot_t;
_Static_assert(sizeof(net_snap_player_t) == 56, "player state budget");
_Static_assert(sizeof(mp_snapshot_t) <= 12 + NET_MAX_PLAYERS * 56, "snapshot inbox budget");

static inline void mp_snapshot_reset(mp_snapshot_t *s) { dce_memset(s, 0, sizeof *s); }

/* Local match slot 0 is always this machine's human. Wire slots: host 0, humans 1.., bots after. me is this console's wire slot (host 0).
 * Local <-> wire swaps 0 and me and leaves the rest, so bots keep one index on every console and killers map the same way.
 * It is its own inverse; NONE/foreign IDs stay invalid rather than becoming 0. */
static inline int mp_snapshot_slot(unsigned me, unsigned player) {
    if (player >= NET_MAX_PLAYERS || me >= NET_MAX_PLAYERS) return -1;
    return player == 0 ? (int)me : player == me ? 0 : (int)player;
}

static inline const net_snap_player_t *mp_snapshot_local(const mp_snapshot_t *s, unsigned me, unsigned local) {
    const int wire = mp_snapshot_slot(me, local);
    return s->clock.valid && wire >= 0 ? &s->wire[wire] : NULL;
}
#endif
