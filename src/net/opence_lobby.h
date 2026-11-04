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
#if DCE_OPENCE_WORLD_PROBE
#include "opence_world.h"
#endif

enum opence_lobby_phase { OPENCE_LOBBY_CHECK, OPENCE_LOBBY_LINK,
    OPENCE_LOBBY_SESSION, OPENCE_LOBBY_CLOSING, OPENCE_LOBBY_CLOSED };
enum opence_lobby_failure { OPENCE_LOBBY_OK, OPENCE_LOBBY_DATA,
    OPENCE_LOBBY_NETWORK, OPENCE_LOBBY_TRANSPORT, OPENCE_LOBBY_REFUSED };
typedef struct {
    opence_session_t session;
    opence_transport_t transport;
    opence_verified_content_t content;
    opence_profile_t profile;
    uint8_t udp[OPENCE_TRANSPORT_UDP_BYTES];
    uint32_t generation, host_ip, profile_revision;
    uint16_t host_port;
    uint8_t phase, failure, data_pending, link_error;
    uint8_t transport_error, rejection, profile_result, verified;
#if DCE_OPENCE_WORLD_PROBE
    opence_load_ticket_t probe_ticket;
    opence_world_t *world; /* borrowed match-union storage; detach before free */
    int32_t probe_tick; /* actual loaded game clock, not a fabricated frame */
    uint32_t probe_request_ms; /* transport retry clock, never a simulation tick */
    uint16_t probe_retry_ms;
    uint8_t probe_valid, probe_taken, probe_ready, probe_reserved;
#endif
} opence_lobby_t;
_Static_assert(sizeof(opence_lobby_t) <= MENU_NATIVE_ARENA_BYTES,
               "native lobby must fit existing difficulty pixels");
/* Fresh loan only; caller keeps it alive until poll returns CLOSED. */
int opence_lobby_begin(opence_lobby_t *l, const char *player, uint32_t ip,
                       uint16_t port, uint32_t generation);
int opence_lobby_poll(opence_lobby_t *l);
void opence_lobby_end(opence_lobby_t *l);
#if DCE_OPENCE_WORLD_PROBE
int opence_lobby_probe_current(const opence_lobby_t *);
int opence_lobby_probe_loaded(opence_lobby_t *, opence_world_t *, int32_t loaded_tick);
void opence_lobby_probe_detach(opence_lobby_t *);
#endif
#endif
