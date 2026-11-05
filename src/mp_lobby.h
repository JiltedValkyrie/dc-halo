/* MP admission coordinator, owned only by src/net/menu_net.c. No UI or sockets.
 * OpenCE source/networking/network_client_manager.c: accepted_into_game enters
 * PREGAME; map presence/settings checks precede loading (:1315-1344, :1888).
 * DCE adaptation: mp_data verifies executable/map bytes off the frame thread,
 * once per disc per power-on; a checked result answers on the next poll.
 * One net_play_t plus bounded request state; no heap, VRAM or AICA allocation.
 * The data worker owns its temporary stack. Ready/load barriers are separate
 * from gameplay: no caller may treat WELCOME or READY as a playable match. */
#ifndef DCE_MP_LOBBY_H
#define DCE_MP_LOBBY_H
#include "net_play.h"
#include "net_pregame.h"
#include "mp_data.h"

typedef struct {
    net_play_t play;
    union {   /* opening fields die before pregame starts; no added resident RAM */
        struct { net_match_t request; uint32_t host_ip; uint16_t host_port; net_player_t me; } opening;
        net_pregame_t game;
    } pending;
    uint8_t role, preparing, checked, data_error, verbose;
} mp_lobby_t;
_Static_assert(sizeof(mp_lobby_t) <= sizeof(net_play_t) + 40, "reuse admission memory for pregame");
/* preparing: 1 boot (+host map), 2 guest map, 3 cancelled job awaiting reap. */
static inline int mp_lobby_rules_valid(const net_match_t *m) {
    return m->slot == 1 && m->map < MP_DATA_CE_MAPS && m->gametype <= 1 &&
           (m->score == 10 || m->score == 15 || m->score == 25 || m->score == 50);
}
static inline void mp_lobby_end(mp_lobby_t *l, int reason, int close_link) {
    if (l->preparing) { mp_data_cancel(); l->preparing = 3; }
    l->checked = 0;
    net_pregame_reset(&l->pending.game);
    if (close_link) net_play_leave(&l->play, reason);
    else net_play_end(&l->play, reason);
}
static inline int mp_lobby_open(mp_lobby_t *l, int role, const net_match_t *match,
                               const net_player_t *me, uint32_t ip, uint16_t port, int verbose) {
    const int link = net_link_state();
    if (l->preparing || link == NET_L_CLOSING || link == NET_L_FAILED) return -1;
    /* Repeated JOIN must not restart a live session or its already checked data. */
    if (link != NET_L_DOWN && net_play_live(&l->play, role, ip, port)) return 0;
    net_play_end(&l->play, NET_R_QUIT);
    l->checked = l->data_error = 0;
    if (role == NET_ROLE_HOST && (!match || !mp_lobby_rules_valid(match))) {
        l->data_error = NET_R_GAMETYPE; return 0; /* show reason on HOST page */
    }
    if (role == NET_ROLE_GUEST && (!ip || !(ip >> 24) || (ip >> 24) >= 224u || !port)) return -1;
    if (mp_data_begin(role == NET_ROLE_HOST ? match->map : -1) < 0) {
        l->data_error = NET_R_MAP; return 0;
    }
    l->preparing = 1; l->role = (uint8_t)role; l->verbose = (uint8_t)verbose;
    l->pending.opening.me = *me; l->pending.opening.host_ip = ip; l->pending.opening.host_port = port;
    l->pending.opening.request = match ? *match : (net_match_t){0};
    return 0;
}
static inline void mp_lobby_data(void *user, int kind, const uint8_t *data, unsigned len) {
    mp_lobby_t *l = user;
    if (kind == NET_K_PREGAME && l->preparing != 1 && l->preparing != 3 && !l->data_error)
        net_pregame_recv(&l->pending.game, &l->play.s, data, len);
}
/* A frame-local dispatcher avoids retaining a game callback or user pointer in
 * the resident controller. Rebinding before dispatch rejects gameplay from a
 * replacement connection in the same receive drain as its HELLO/WELCOME. */
typedef struct { mp_lobby_t *lobby; net_play_data_fn game; void *user; } mp_lobby_dispatch_t;
static inline void mp_lobby_dispatch(void *user, int kind, const uint8_t *data, unsigned len) {
    mp_lobby_dispatch_t *d = user;
    mp_lobby_t *l = d->lobby;
    if (kind == NET_K_PREGAME) mp_lobby_data(l, kind, data, len);
    else if (d->game && l->checked && !l->preparing && !l->data_error &&
             (kind == NET_K_INPUT || kind == NET_K_SNAP || kind == NET_K_DAMAGE || kind == NET_K_DAMAGE_ACK || kind == NET_K_ITEMS) &&
             net_pregame_bind(&l->pending.game, &l->play.s) && l->pending.game.phase == NET_PRE_RUN)
        d->game(d->user, kind, data, len);
}
static inline int mp_lobby_poll(mp_lobby_t *l, net_play_data_fn on_data, void *user) {
    net_play_t *p = &l->play;
    if (l->preparing == 3) {
        mp_data_result_t ignored;
        if (mp_data_poll(&ignored)) l->preparing = 0;
    } else if (l->preparing == 1) {
        mp_data_result_t d;
        const int done = mp_data_poll(&d);
        if (done) {
            l->preparing = 0;
            if (done < 0) l->data_error = NET_R_MAP;
            else {
                l->pending.opening.request.map_crc = d.map_crc;
                l->pending.opening.request.seed = net_link_ms() | 1u;
                const int r = l->role == NET_ROLE_HOST ?
                    net_play_host(p, d.build, &l->pending.opening.request, &l->pending.opening.me, l->verbose) :
                    net_play_join(p, d.build, &l->pending.opening.me, l->pending.opening.host_ip, l->pending.opening.host_port, l->verbose);
                if (r < 0) l->data_error = NET_R_CLOSED;
                else l->checked = (uint8_t)(l->role == NET_ROLE_HOST);
            }
            net_pregame_reset(&l->pending.game);
        }
    }
    /* Continue keep-alives during a map read, even past the 15 s drop timer. */
    mp_lobby_dispatch_t dispatch = { l, on_data, user };
    const int st = net_play_poll(p, mp_lobby_dispatch, &dispatch);
    if (p->role == NET_ROLE_GUEST && net_play_joined(p) && p->opened &&
        !l->checked && !l->data_error && l->preparing != 3) {
        const net_match_t *m = net_play_match(p);
        if (!mp_lobby_rules_valid(m) || p->s.players != NET_MAX_PLAYERS) {
            l->data_error = NET_R_GAMETYPE;
        } else if (!l->preparing) {
            if (mp_data_begin(m->map) < 0) l->data_error = NET_R_MAP;
            else l->preparing = 2;
        }
        if (l->preparing == 2) {
            mp_data_result_t d;
            const int done = mp_data_poll(&d);
            if (done) {
                l->preparing = 0;
                if (done < 0 || d.build != p->build || d.map_crc != m->map_crc) l->data_error = NET_R_MAP;
                else l->checked = 1;
            }
        }
        if (l->data_error) mp_lobby_end(l, l->data_error, 0);
    } else if (l->preparing == 2) {
        mp_lobby_end(l, NET_R_QUIT, 0); /* host left/dropped while reading: never accept stale result */
    }
    if (l->preparing != 1 && l->preparing != 3 && (p->link != NET_L_UP || !p->opened))
        net_pregame_reset(&l->pending.game);
    else if (l->preparing != 1 && l->preparing != 3 && !l->data_error && net_pregame_bind(&l->pending.game, &p->s)) {
        uint8_t payload[NET_PREGAME_BYTES];
        net_pregame_advance(&l->pending.game, p->role, l->checked);
        if (net_pregame_timed_out(&l->pending.game, p->role, net_link_ms())) {
            mp_lobby_end(l, NET_R_CLOSED, 0); return p->status = NET_PLAY_ENDED;
        }
        const unsigned n = net_pregame_tick(&l->pending.game, &p->s, net_link_ms(), payload);
        if (n) net_play_send(p, NET_K_PREGAME, payload, n);
    }
    return st;
}
static inline int mp_lobby_tick(mp_lobby_t *l) { return mp_lobby_poll(l, NULL, NULL); }
/* Match-loop API: poll throughout loading; consume one LOAD, then mark success
 * only after all assets loaded. Load failure uses mp_lobby_end, never LOADED.
 * The menu cannot expose START until a real network match consumes these APIs. */
static inline int mp_lobby_can_start(const mp_lobby_t *l) {
    return l->checked && l->play.opened && l->play.link == NET_L_UP && net_play_joined(&l->play) &&
           net_pregame_can_start(&l->pending.game, l->play.role);
}
static inline int mp_lobby_start(mp_lobby_t *l) {
    return mp_lobby_can_start(l) && net_pregame_start(&l->pending.game, l->play.role);
}
/* Directory listing is a lobby service: LOAD ends it. No TLS or heap use in a match. */
static inline int mp_lobby_publish_open(mp_lobby_t *l) {
    return !net_pregame_bind(&l->pending.game, &l->play.s) || l->pending.game.phase < NET_PRE_LOAD;
}
static inline int mp_lobby_busy(const mp_lobby_t *l) {
    return l->preparing || net_play_link_busy(&l->play);
}
#endif
