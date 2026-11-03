/* MP admission coordinator, owned only by src/net/menu_net.c. No UI or sockets.
 * OpenCE source/networking/network_client_manager.c: accepted_into_game enters
 * PREGAME; map presence/settings checks precede loading (:1315-1344, :1888).
 * DCE adaptation: mp_data verifies executable/map bytes off the frame thread.
 * One net_play_t plus bounded request state; no heap, VRAM or AICA allocation.
 * The data worker owns its temporary stack. Gameplay/ready/start remain pending. */
#ifndef DCE_MP_LOBBY_H
#define DCE_MP_LOBBY_H
#include "net_play.h"
#include "mp_data.h"

typedef struct {
    net_play_t play;
    net_match_t request;
    net_player_t me;
    uint32_t host_ip;
    uint16_t host_port;
    uint8_t role, preparing, checked, data_error, verbose;
} mp_lobby_t;
/* preparing: 1 boot (+host map), 2 guest map, 3 cancelled job awaiting reap. */
static inline int mp_lobby_rules_valid(const net_match_t *m) {
    return m->slot == 1 && m->map < MP_DATA_CE_MAPS && m->gametype <= 1 &&
           (m->score == 10 || m->score == 15 || m->score == 25 || m->score == 50);
}
static inline void mp_lobby_end(mp_lobby_t *l, int reason, int close_link) {
    if (l->preparing) { mp_data_cancel(); l->preparing = 3; }
    l->checked = 0;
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
    l->me = *me; l->host_ip = ip; l->host_port = port;
    l->request = match ? *match : (net_match_t){0};
    return 0;
}
static inline int mp_lobby_tick(mp_lobby_t *l) {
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
                l->request.map_crc = d.map_crc;
                l->request.seed = net_link_ms() | 1u;
                const int r = l->role == NET_ROLE_HOST ?
                    net_play_host(p, d.build, &l->request, &l->me, l->verbose) :
                    net_play_join(p, d.build, &l->me, l->host_ip, l->host_port, l->verbose);
                if (r < 0) l->data_error = NET_R_CLOSED;
                else l->checked = (uint8_t)(l->role == NET_ROLE_HOST);
            }
        }
    }
    /* Continue keep-alives during a map read, even past the 15 s drop timer. */
    const int st = net_play_poll(p, NULL, NULL);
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
    return st;
}
static inline int mp_lobby_busy(const mp_lobby_t *l) {
    return l->preparing || net_play_link_busy(&l->play);
}
#endif
