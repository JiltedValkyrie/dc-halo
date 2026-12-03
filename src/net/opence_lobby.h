/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Native-only admission controller. OpenCE899219cc
 * source/networking/network_client_manager.c accepted_into_game / PREGAME.
 * Real shared link and serialized content worker; no simulated game readiness.
 * Storage is loaned from menu difficulty pixels, not a new global/heap buffer. */
#ifndef DCE_OPENCE_LOBBY_H
#define DCE_OPENCE_LOBBY_H
#ifndef DCE_OPENCE_WORLD_PROBE
#define DCE_OPENCE_WORLD_PROBE 0
#endif
#include "opence_transport.h"
#include "opence_content_kos.h"
#include "../menu_native_arena.h"
/* transport_error holds an opence_transport_error or, from the invite route, an XP_FAIL_* above this: the two enums overlap (8 is IN_GAME and HOST_LEFT). */
#define OPENCE_LOBBY_ROUTE_ERROR(xp_fail) ((uint8_t)(128u + (unsigned)(xp_fail)))
_Static_assert(OPENCE_TRANSPORT_IN_GAME < 128, "transport errors stay below the route errors");
#if DCE_OPENCE_WORLD_PROBE
#include "opence_world.h"
#include "opence_clock.h"
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
#include "opence_tick.h"
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
/* Observation only. This probe never advances a native client simulation.
 * A future tick owner MUST invalidate control/prediction/hit histories and tick
 * debt before applying correction_target. No completed tick is implied. */
typedef struct {
    opence_clock_t gate;
    opence_clock_update_t host; /* latest parsed packet, including invalid time */
    uint32_t correction_target;
    uint8_t seen, time_valid, correction_required, decision;
} opence_probe_clock_t;
_Static_assert(sizeof(opence_probe_clock_t)==32, "native clock icon loan budget");
#endif

#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
enum opence_lobby_phase { OPENCE_LOBBY_CHECK, OPENCE_LOBBY_LINK, OPENCE_LOBBY_ROUTE,
    OPENCE_LOBBY_SESSION, OPENCE_LOBBY_CLOSING, OPENCE_LOBBY_CLOSED };
#else /* POC-ONLY BASELINE */
enum opence_lobby_phase { OPENCE_LOBBY_CHECK, OPENCE_LOBBY_LINK,
    OPENCE_LOBBY_SESSION, OPENCE_LOBBY_CLOSING, OPENCE_LOBBY_CLOSED };
#endif /* POC-ONLY END */
enum opence_lobby_failure { OPENCE_LOBBY_OK, OPENCE_LOBBY_DATA,
    OPENCE_LOBBY_NETWORK, OPENCE_LOBBY_TRANSPORT, OPENCE_LOBBY_REFUSED };
typedef struct {
    opence_session_t session;
    opence_transport_t transport;
    opence_verified_content_t content;
    opence_profile_t profile;
    uint8_t udp[OPENCE_TRANSPORT_UDP_BYTES];
    uint32_t generation, host_ip, profile_revision;
    uint32_t countdown_ms;   /* C7: net_link_ms() of the last packet 7 (the host sends one about every 1 s; a pause sends NONE, a stop nothing) */
    uint16_t host_port;
    uint8_t phase, failure, data_pending, link_error;
    uint8_t transport_error, rejection, profile_result, verified;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    const char *route_invite; /* caller's copy, kept until CLOSED; NULL = direct address */
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
#if DCE_OPENCE_WORLD_PROBE
    opence_load_ticket_t probe_ticket;
    opence_world_t *world; /* borrowed match-union storage; detach before free */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    opence_tick_t *runtime_tick; /* actual native scheduler, borrowed with world */
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
    int32_t probe_tick; /* actual loaded game clock, not a fabricated frame */
    opence_probe_clock_t probe_clock;
    uint32_t probe_request_ms; /* transport retry clock, never a simulation tick */
    uint16_t probe_retry_ms;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    uint8_t probe_valid, probe_taken, probe_ready, finished; /* 0 active, 1 final scores drain, 2 report sealed */
    OPENCE_XP_MODEM_LOBBY_FIELDS
    int8_t map; /* stock map row verified for this session, -1 none yet */
    /* Players the host added to the running match (packet 21), oldest first, for the level to add (opence_lobby_joined). */
    struct { uint8_t slot, team, machine, reserved; uint8_t name[24]; } joined[4];
    uint8_t joined_count, joined_dropped;
#else /* POC-ONLY BASELINE */
    uint8_t probe_valid, probe_taken, probe_ready, probe_reserved;
    OPENCE_XP_MODEM_LOBBY_FIELDS
#endif /* POC-ONLY END */
#endif
} opence_lobby_t;
_Static_assert(sizeof(opence_lobby_t) <= MENU_NATIVE_ARENA_BYTES,
               "native lobby must fit existing difficulty pixels");
/* Fresh loan only; caller keeps it alive until poll returns CLOSED. */
int opence_lobby_begin(opence_lobby_t *l, const char *player, uint32_t ip,
                       uint16_t port, uint32_t generation);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
/* As begin, reached only through the invite route of the selected row. */
int opence_lobby_begin_invite(opence_lobby_t *l, const char *player, const char *invite, uint32_t generation);
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
int opence_lobby_poll(opence_lobby_t *l);
void opence_lobby_end(opence_lobby_t *l);
/* C10/L7 (Delta peer.md "Lobby ready", HEAD pin 93e5a61c: a host without READY shows the Xbox's START SOONER; a dedicated server shows neither,
 * its own countdown decides). Each press is one packet 17, event 1 (Chupathingy lobby_screen.c request_start_time_change; the server takes 5 s off,
 * floor 999 ms). Pressable once this console's files are checked for the host's current settings. */
static inline int opence_lobby_start_sooner_offered(const opence_lobby_t *l) {
    return l && l->phase == OPENCE_LOBBY_SESSION && !l->failure && l->session.phase == OPENCE_LOBBY && l->session.precached &&
           l->session.content_revision == l->session.revision && !opence_session_dedicated(&l->session);
}
static inline int opence_lobby_start_sooner(opence_lobby_t *l) {
    return opence_lobby_start_sooner_offered(l) && opence_transport_request(&l->transport, OPENCE_REQUEST_START);
}
#if DCE_OPENCE_WORLD_PROBE
int opence_lobby_probe_current(const opence_lobby_t *);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
/* Decode a host ADD_PLAYER_INGAME frame (packet 21: 3-byte header, the 32-byte network_player, kind) into the lobby's queue.
 * 1 queued, 0 not a well formed one (counted, the match goes on). */
int opence_lobby_queue_joined(opence_lobby_t *l, const uint8_t *frame, size_t size);
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
int opence_lobby_probe_loaded(opence_lobby_t *, opence_world_t *, int32_t loaded_tick);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
int opence_lobby_bind_tick(opence_lobby_t *, opence_tick_t *);
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
void opence_lobby_probe_detach(opence_lobby_t *);
/* NULL outside the exact active loaded ticket/connection. host.game_time is
 * host-local full packet20 time, NOT world distributed-header time. time_valid
 * distinguishes a decoded invalid native time; seen alone never releases hold.
 * probe_tick stays the actual frozen loader tick. correction_required is sticky
 * until detach/end; target is a request, never an applied simulation clock. */
const opence_probe_clock_t *opence_lobby_probe_clock(const opence_lobby_t *);
#endif
#endif
