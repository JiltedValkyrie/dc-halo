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

#endif
