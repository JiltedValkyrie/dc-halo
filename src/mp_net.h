/* The single menu-owned session, serviced by loading and the MP match loop.
 * No second controller or buffers. OpenCE pumps its connection during pregame
 * and before game updates (network_client_manager.c:3035-3058,
 * network_game_globals.c:434-448,485-534). See PVP_MODERN_PLAN.md.
 * Game-thread only; callbacks must not load assets, block or reenter this API. */
#ifndef DCE_MP_NET_H
#define DCE_MP_NET_H
#include <stdint.h>
#include "net_proto.h"

typedef void (*mp_net_data_fn)(void *user, int kind, const uint8_t *data, unsigned len);
/* Bounded receive drain, keep-alives and pregame retries. on_data receives
 * INPUT/SNAP only in RUN, borrowed until the callback returns. NULL ignores
 * gameplay payloads (menu/loading); it never means simulation is ready. */
int mp_net_poll(mp_net_data_fn on_data, void *user);

/* Caller-owned load ticket: an old loader must never enter a replacement
 * session, even when it uses the same map. Names/colours are wire slot order
 * (host 0, guest 1). No pointers into the mutable menu/session controller. */
typedef struct {
    net_match_t match;
    uint32_t nonce;
    net_player_t player[NET_MAX_PLAYERS];
    uint8_t role;
} mp_net_ticket_t;
_Static_assert(sizeof(mp_net_ticket_t) == 48, "load ticket stack budget");

int mp_net_can_start(void);
int mp_net_start(void); /* host only, both verified READY; does not load */
int mp_net_take_load(mp_net_ticket_t *ticket); /* exactly once per LOAD */
/* -1 lost/replaced/invalid, 0 still loading, 1 both loaded (RUN).
 * RUN alone does not give the guest an authoritative simulation clock. */
int mp_net_match_state(const mp_net_ticket_t *ticket);
int mp_net_loaded(const mp_net_ticket_t *ticket); /* successful asset load only */
/* A stale loader cannot end a replacement session. Link stays up for the menu. */
void mp_net_finish(const mp_net_ticket_t *ticket, int reason);

#endif
