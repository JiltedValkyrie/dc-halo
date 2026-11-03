/* DC pregame barrier. OpenCE source/networking/network_client_manager.c:
 * network_game_client_game_has_started loads, sends client_loaded, then waits
 * for the host's first update; network_server_manager.c waits for all machines.
 * ADAPT: bounded repeated state over our UDP session, not OpenCE's TCP channel.
 * READY means actual local file verification, not a player-facing READY button.
 * LOAD is host-authorized; RUN requires both loaders to finish. The caller must
 * keep polling during loading and must not simulate the guest ahead of snapshots.
 * 24 B caller state; no heap/VRAM/AICA. Current state repeats at most 4 Hz until
 * both peers confirm RUN, using fresh packet sequence numbers on each retry.
 * The guest stops its RUN echoes when the match validates a host snapshot.
 * Session nonce + match seed bind delayed messages; they are not authentication. */
#ifndef DCE_NET_PREGAME_H
#define DCE_NET_PREGAME_H
#include "net_proto.h"

#define NET_PREGAME_BYTES 16u
#define NET_PREGAME_RETRY_MS 250u
#define NET_PREGAME_LOAD_WAIT_MS 60000u /* OpenCE server: first loaded machine starts the wait */
enum { NET_PRE_OFF, NET_PRE_CHECK, NET_PRE_READY, NET_PRE_LOAD, NET_PRE_LOADED, NET_PRE_RUN };
typedef struct {
    uint32_t nonce, seed, last_tx, wait_since;
    uint8_t phase, peer_phase, load_taken, sent, wait_valid;
} net_pregame_t;
_Static_assert(sizeof(net_pregame_t) == 24, "pregame state budget");
_Static_assert(NET_PREGAME_BYTES <= NET_MAX_PAYLOAD, "pregame payload budget");

static inline void net_pregame_reset(net_pregame_t *g) { memset(g, 0, sizeof *g); }
static inline int net_pregame_bind(net_pregame_t *g, const net_session_t *s) {
    if (s->state != NET_S_JOINED || s->proto != NET_PROTO) {
        net_pregame_reset(g); return 0;
    }
    const uint32_t nonce = s->role == NET_ROLE_HOST ? s->peer_nonce : s->nonce;
    if (!g->phase || g->nonce != nonce || g->seed != s->match.seed) {
        net_pregame_reset(g);
        g->nonce = nonce; g->seed = s->match.seed; g->phase = NET_PRE_CHECK;
    }
    return 1;
}
static inline void net_pregame_phase(net_pregame_t *g, int phase) {
    if (g->phase != phase) { g->phase = (uint8_t)phase; g->sent = 0; }
}
static inline void net_pregame_advance(net_pregame_t *g, int role, int verified) {
    if (verified && g->phase == NET_PRE_CHECK) net_pregame_phase(g, NET_PRE_READY);
    if (role == NET_ROLE_GUEST && g->phase == NET_PRE_READY && g->peer_phase >= NET_PRE_LOAD)
        net_pregame_phase(g, NET_PRE_LOAD);
    if (g->phase == NET_PRE_LOADED &&
        ((role == NET_ROLE_HOST && g->peer_phase >= NET_PRE_LOADED) ||
         (role == NET_ROLE_GUEST && g->peer_phase == NET_PRE_RUN)))
        net_pregame_phase(g, NET_PRE_RUN);
}
static inline int net_pregame_can_start(const net_pregame_t *g, int role) {
    return role == NET_ROLE_HOST && g->phase == NET_PRE_READY && g->peer_phase == NET_PRE_READY;
}
static inline int net_pregame_start(net_pregame_t *g, int role) {
    if (!net_pregame_can_start(g, role)) return 0;
    net_pregame_phase(g, NET_PRE_LOAD); return 1;
}
static inline int net_pregame_take_load(net_pregame_t *g) {
    if (g->phase != NET_PRE_LOAD || g->load_taken) return 0;
    g->load_taken = 1; return 1;
}
static inline int net_pregame_loaded(net_pregame_t *g, int role) {
    if (g->phase != NET_PRE_LOAD || !g->load_taken) return 0;
    net_pregame_phase(g, NET_PRE_LOADED);
    net_pregame_advance(g, role, 1); return 1;
}
/* Called only after validating the first gameplay input (host) / snapshot (guest). */
static inline void net_pregame_playing(net_pregame_t *g) {
    if (g->phase == NET_PRE_RUN) g->load_taken = 2;
}
/* The 15 s session timeout handles silence. As in OpenCE's loading state, a
 * live but unfinished peer has at most 60 s after the first machine finishes.
 * Two-player adaptation: abort this match, rather than remove one and play solo. */
static inline int net_pregame_timed_out(net_pregame_t *g, int role, uint32_t now) {
    if (role != NET_ROLE_HOST || g->phase < NET_PRE_LOAD || g->phase >= NET_PRE_RUN ||
        (g->phase < NET_PRE_LOADED && g->peer_phase < NET_PRE_LOADED)) return 0;
    if (!g->wait_valid) { g->wait_valid = 1; g->wait_since = now; }
    return now - g->wait_since >= NET_PREGAME_LOAD_WAIT_MS;
}
static inline int net_pregame_recv(net_pregame_t *g, const net_session_t *s, const uint8_t *b, unsigned n) {
    if (!net_pregame_bind(g, s) || n != NET_PREGAME_BYTES || b[1] != 1 || b[2] || b[3] ||
        net_get32(b + 4) != g->nonce || net_get32(b + 8) != g->seed || net_get32(b + 12) != s->match.map_crc)
        return 0;
    const int phase = b[0];
    if (phase < NET_PRE_CHECK || phase > NET_PRE_RUN || phase < g->peer_phase) return 0;
    /* A guest cannot order a load or start; a host cannot skip our local load. */
    if (s->role == NET_ROLE_HOST && phase >= NET_PRE_LOAD && g->phase < NET_PRE_LOAD) return 0;
    if (s->role == NET_ROLE_GUEST && phase >= NET_PRE_LOAD && g->phase < NET_PRE_READY) return 0;
    if (phase == NET_PRE_RUN && g->phase < (s->role == NET_ROLE_HOST ? NET_PRE_RUN : NET_PRE_LOADED)) return 0;
    g->peer_phase = (uint8_t)phase;
    net_pregame_advance(g, s->role, 0);
    return 1;
}
/* Returns a payload, never a packet. A failed send waits for the bounded retry;
 * transition retries continue even if a transport ack or the RUN echo was lost. */
static inline unsigned net_pregame_tick(net_pregame_t *g, const net_session_t *s, uint32_t now, uint8_t *out) {
    if (!net_pregame_bind(g, s) ||
        (g->sent && now - g->last_tx < NET_PREGAME_RETRY_MS)) return 0;
    /* The host stops after the guest echoes RUN. The guest keeps echoing until
     * gameplay supplies an authoritative snapshot (future match-loop hook). */
    if (s->role == NET_ROLE_HOST && g->phase == NET_PRE_RUN && (g->peer_phase == NET_PRE_RUN || g->load_taken == 2)) return 0;
    if (s->role == NET_ROLE_GUEST && g->phase == NET_PRE_RUN && g->load_taken == 2) return 0;
    out[0] = g->phase; out[1] = 1; out[2] = out[3] = 0;
    net_put32(out + 4, g->nonce); net_put32(out + 8, g->seed); net_put32(out + 12, s->match.map_crc);
    g->last_tx = now; g->sent = 1;
    return NET_PREGAME_BYTES;
}
#endif
