/* The single menu-owned session, serviced by loading and the MP match loop.
 * No second controller or buffers. OpenCE pumps its connection during pregame
 * and before game updates (network_client_manager.c:3035-3058,
 * network_game_globals.c:434-448,485-534). See PVP_MODERN_PLAN.md.
 * Game-thread only; callbacks must not load assets, block or reenter this API. */
#ifndef DCE_MP_NET_H
#define DCE_MP_NET_H
#include <stdint.h>
#include "net_proto.h"
#include "net_roster.h"

typedef void (*mp_net_data_fn)(void *user, int kind, const uint8_t *data, unsigned len);
/* Bounded receive drain, keep-alives and pregame retries. on_data receives
 * INPUT/SNAP and v3 damage/ack only in RUN, borrowed until the callback returns. NULL ignores
 * gameplay payloads (menu/loading); it never means simulation is ready. */
int mp_net_poll(mp_net_data_fn on_data, void *user);

/* Caller-owned load ticket: an old loader must never enter a replacement
 * session, even when it uses the same map. Everything is wire slot order
 * (host 0, guests 1.., bots after the humans). No pointers into the mutable
 * menu/session controller. */
typedef struct {
    net_match_t match;
    uint32_t nonce[NET_MAX_HUMANS];        /* session nonce per slot: a guest's own at `me`, a host's per guest */
    net_player_t player[NET_MAX_HUMANS];
    uint8_t link[NET_MAX_HUMANS];          /* NET_LINK_* of each console */
    uint8_t peer[NET_MAX_HUMANS];          /* host: slot -> net_play peer */
    uint8_t role, local_link, peer_link, proto; /* negotiated mode/types; peer_link: guest, the host's */
    uint8_t me, humans, bots, flags;       /* this console's slot; roster counts; net_limits.h flags */
    uint8_t version, pad[3];               /* the roster this ticket reflects */
} mp_net_ticket_t;
_Static_assert(sizeof(mp_net_ticket_t) <= 12 + NET_MAX_HUMANS * 24 + 8 + 8, "load ticket stack budget");

int mp_net_directory_drained(void); /* no TLS job running: the publisher is gone, or held for the load */
int mp_net_clock_offset(int32_t *peer_minus_local_ms); /* 0 before an RTT sample; serial telemetry only */
int mp_net_can_start(void);
int mp_net_start(void); /* host only, both verified READY; does not load */
int mp_net_take_load(mp_net_ticket_t *ticket); /* exactly once per LOAD */
/* -1 lost/replaced/invalid (a host: also no guest left and no bots), 0 still loading, 1 all loaded (RUN).
 * RUN alone does not give the guest an authoritative simulation clock. */
int mp_net_match_state(const mp_net_ticket_t *ticket);
int mp_net_loaded(const mp_net_ticket_t *ticket); /* successful asset load only */
/* Current RUN only: guest sends INPUT/DAMAGE_ACK to the host, host sends
 * SNAP/DAMAGE/ITEMS/RULES to one guest by slot; 0 on refusal, else
 * packet bytes sent. Payloads are bounded by NET_MAX_PAYLOAD. slot ignored by a guest. */
unsigned mp_net_send(const mp_net_ticket_t *ticket, unsigned slot, int kind, const void *data, unsigned len);
/* Inside on_data: the wire slot that sent this datagram; -1 not in this match. */
int mp_net_from(const mp_net_ticket_t *ticket);
/* Host: this console of the ticket is still connected. A guest gone stays gone: its nonce must match. */
int mp_net_slot_live(const mp_net_ticket_t *ticket, unsigned slot);
/* A running match: 1 when the roster moved on since this ticket, which now says the new list. Host: seated has a bit for each slot with a console newly sitting,
 * fresh for each of those that is a new occupant (zero its numbers), not a rejoin. A guest gets 0 in both. */
int mp_net_roster_sync(mp_net_ticket_t *ticket, unsigned *seated, unsigned *fresh);
/* Host: the match is decided: no more rejoins, joins or listing. */
void mp_net_close_joins(const mp_net_ticket_t *ticket);
/* Stop RUN retries only after the caller accepts valid gameplay input/state from that slot. */
int mp_net_playing(const mp_net_ticket_t *ticket, unsigned slot);
#if defined(NET_CEILING_TEST) && NET_CEILING_TEST
void mp_net_ceiling_stats(uint32_t *srtt, uint32_t *rx, uint32_t *lost, uint32_t *age);
#endif
/* A stale loader cannot end a replacement session. Link stays up for the menu. */
void mp_net_finish(const mp_net_ticket_t *ticket, int reason);
int mp_net_round_heard(void);                           /* guest: the host has left the report for the room */
int mp_net_next_round(const mp_net_ticket_t *ticket);   /* F-MP-REMATCH: a decided match ends, the room stays; 0: no live room, call mp_net_finish */

#endif
