/* DC pregame barrier. OpenCE source/networking/network_client_manager.c:
 * network_game_client_game_has_started loads, sends client_loaded, then waits
 * for the host's first update; network_server_manager.c waits for all machines.
 * ADAPT: bounded repeated state over our UDP session, not OpenCE's TCP channel.
 * READY (the phase) means actual local file verification. F-LOBBY16 (v8): once a guest is READY it may also say it is set, a player's toggle: PREGAME byte 3 bit 0, the host's
 * roster tells every console (net_roster.h). The phase and the toggle are two things: the toggle enables after the check, and START needs both.
 * LOAD is host-authorized; RUN requires both loaders to finish. The caller must
 * keep polling during loading and must not simulate the guest ahead of snapshots.
 * One per guest on a host; RUN is the host's call over all of them (mp_lobby.h). PREGAME names the ROSTER version: a guest takes LOAD only with that list.
 * 24 B caller state; no heap/VRAM/AICA. Current state repeats at most 4 Hz until
 * both peers confirm RUN, using fresh packet sequence numbers on each retry.
 * The guest stops its RUN echoes when the match validates a host snapshot.
 * Session nonce + match seed bind delayed messages; they are not authentication. */
#ifndef DCE_NET_PREGAME_H
#define DCE_NET_PREGAME_H
#include "net_proto.h"
#include "dce_mem.h"

#define NET_PREGAME_BYTES 16u
#define NET_PREGAME_RETRY_MS 250u
#define NET_PREGAME_LOAD_WAIT_MS 60000u /* OpenCE server: first loaded machine starts the wait */
enum { NET_PRE_OFF, NET_PRE_CHECK, NET_PRE_READY, NET_PRE_LOAD, NET_PRE_LOADED, NET_PRE_RUN };
typedef struct {
    uint32_t nonce, seed, last_tx, wait_since;
    uint8_t phase, peer_phase, load_taken, sent;
    uint8_t wait_valid : 1, roster_valid : 1, ready : 1, peer_ready : 1;   /* ready: this end's toggle (a guest's); peer_ready: the toggle the other end last said */
    uint8_t roster, peer_roster;   /* roster version this end holds (host: sends), version the host named; roster_valid: whether it holds one */
} net_pregame_t;
_Static_assert(sizeof(net_pregame_t) == 24, "pregame state budget");
_Static_assert(NET_PREGAME_BYTES <= NET_MAX_PAYLOAD, "pregame payload budget");

static inline void net_pregame_reset(net_pregame_t *g) { dce_memset(g, 0, sizeof *g); }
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
/* A guest's toggle: only between the check (READY) and the host's LOAD; true when it changed (sent at once, then with the repeats). */
static inline int net_pregame_set_ready(net_pregame_t *g, int on) {
    if (g->phase < NET_PRE_READY || g->phase >= NET_PRE_LOAD || g->ready == (on ? 1u : 0u)) return 0;
    g->ready = on ? 1u : 0u; g->sent = 0;
    return 1;
}
static inline void net_pregame_advance(net_pregame_t *g, int role, int verified) {
    if (verified && g->phase == NET_PRE_CHECK) net_pregame_phase(g, NET_PRE_READY);
    if (role == NET_ROLE_GUEST && g->phase == NET_PRE_READY && g->peer_phase >= NET_PRE_LOAD &&
        g->roster_valid && g->roster == g->peer_roster)
        net_pregame_phase(g, NET_PRE_LOAD);
    if (role == NET_ROLE_GUEST && g->phase == NET_PRE_LOADED && g->peer_phase == NET_PRE_RUN)
        net_pregame_phase(g, NET_PRE_RUN);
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
 * mp_lobby.h keeps that clock: the late guest is dropped, the rest play. */
static inline int net_pregame_recv(net_pregame_t *g, const net_session_t *s, const uint8_t *b, unsigned n) {
    if (!net_pregame_bind(g, s) || n != NET_PREGAME_BYTES || b[1] != 1 || (b[3] & ~1u) ||
        net_get32(b + 4) != g->nonce || net_get32(b + 8) != g->seed || net_get32(b + 12) != s->match.map_crc)
        return 0;
    const int phase = b[0];
    if (phase < NET_PRE_CHECK || phase > NET_PRE_RUN || phase < g->peer_phase) return 0;
    /* A guest cannot order a load or start; a host cannot skip our local load. */
    if (s->role == NET_ROLE_HOST && phase >= NET_PRE_LOAD && g->phase < NET_PRE_LOAD) return 0;
    if (s->role == NET_ROLE_GUEST && phase >= NET_PRE_LOAD && g->phase < NET_PRE_READY) return 0;
    if (phase == NET_PRE_RUN && g->phase < (s->role == NET_ROLE_HOST ? NET_PRE_RUN : NET_PRE_LOADED)) return 0;
    g->peer_phase = (uint8_t)phase;
    if (s->role == NET_ROLE_HOST) g->peer_ready = phase >= NET_PRE_READY && phase < NET_PRE_LOAD ? (b[3] & 1u) : g->peer_ready;   /* only a checked guest, only before the LOAD */
    if (s->role == NET_ROLE_GUEST) g->peer_roster = b[2];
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
    out[0] = g->phase; out[1] = 1; out[2] = g->roster; out[3] = s->role == NET_ROLE_GUEST ? (uint8_t)g->ready : 0u;
    net_put32(out + 4, g->nonce); net_put32(out + 8, g->seed); net_put32(out + 12, s->match.map_crc);
    g->last_tx = now; g->sent = 1;
    return NET_PREGAME_BYTES;
}
#endif
