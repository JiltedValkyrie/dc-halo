/* MP admission coordinator, owned only by src/net/menu_net.c. No UI or sockets.
 * OpenCE source/networking/network_client_manager.c: accepted_into_game enters
 * PREGAME; map presence/settings checks precede loading (:1315-1344, :1888).
 * DCE adaptation: no map bytes checked at connect (her rule 11-05), only the version
 * value; mp_data answers on the next poll with no disc read.
 * One net_play_t plus bounded request state; no heap, VRAM or AICA allocation.
 * The data worker owns its temporary stack. Ready/load barriers are separate
 * from gameplay: no caller may treat WELCOME or READY as a playable match.
 * N guests: one pregame per guest. START needs every guest READY and locks the
 * roster; RUN needs the host and every guest still here LOADED. OpenCE
 * network_server_manager.c waits for all machines; a guest over 60 s is dropped,
 * the rest play. Sizes: NET_PROTOCOL.md Player limits. */
#ifndef DCE_MP_LOBBY_H
#define DCE_MP_LOBBY_H
#include <stddef.h>
#include "net_play.h"
#include "net_pregame.h"
#include "net_roster.h"
#include "mp_data.h"

typedef struct {
    net_play_t play;
    struct { net_match_t request; uint32_t host_ip; uint16_t host_port; net_player_t me; } opening;
    net_pregame_t game[NET_MAX_GUESTS];    /* guest role: game[0] with the host; host role: one per play.peer[] */
    net_roster_t roster;                   /* host: built here; guest: from the host */
    uint32_t roster_ms[NET_MAX_GUESTS], wait_since;
    uint8_t roster_sent[NET_MAX_GUESTS], slot_peer[NET_MAX_HUMANS];   /* host: slot -> play.peer index, 0xFF the host */
    uint8_t role, preparing, checked, data_error, verbose;
    uint8_t host_phase, host_load_taken, wait_valid, bots_wanted;     /* host: NET_PRE_* of this console; BOTS row */
    uint8_t peer_age[NET_MAX_GUESTS], age_next;                       /* host: join order per peer, 0 not in the room (roster: the later joiner gives way) */
    uint8_t vehicles_wanted;                                          /* host: this match places vehicles (menu_net.c host_open) */
    uint8_t round_again, round_wait;                                  /* F-MP-REMATCH. host: this room came back from a match; guest: back from the report, waiting for the host's new seed */
    uint32_t round_prev, round_next, round_ms[NET_MAX_GUESTS];        /* host: seed of the match just played, resend clock; guest: next seed heard while still on the report */
} mp_lobby_t;
/* preparing: 1 boot (+host map), 2 guest map, 3 cancelled job awaiting reap. */
static inline int mp_lobby_rules_valid(const net_match_t *m) {
    return m->slot >= 1 && m->slot < NET_MAX_HUMANS && m->map < MP_DATA_CE_MAPS && m->gametype <= 1 &&
           (m->score == 10 || m->score == 15 || m->score == 25 || m->score == 50);
}
static inline void mp_lobby_games_reset(mp_lobby_t *l) {
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) { net_pregame_reset(&l->game[i]); l->roster_sent[i] = 0; l->roster_ms[i] = 0; }
    l->host_phase = NET_PRE_OFF; l->host_load_taken = 0; l->wait_valid = 0;
    l->roster.valid = 0;
    l->round_again = l->round_wait = 0; l->round_prev = l->round_next = 0;
}
/* F-MP-REMATCH: same sessions, same rules, a new seed. Nobody signs in or says HELLO again, and the checked data stays good: the map cannot change.
 * NOT OpenCE: its shell goes through the postgame menu (game_engine.c:5222-5238). DEPARTURE, her ask: the room stays together.
 * PREGAME version 2, host to guest, 16 B: 0, 2, 0, 0, guest nonce, old seed, new seed. Older code drops version 2 (net_pregame_recv), and a repeat drops once the seed moved.
 * Repeats at 2 Hz until that guest's PREGAME on the new seed arrives: at most 52 B/s a guest, only while the room comes back (a guest may stay on the report up to 17 s). */
#define NET_ROUND_VERSION 2u
#define NET_ROUND_RETRY_MS 500u
static inline void mp_lobby_round_apply(mp_lobby_t *l, uint32_t seed) {
    l->play.s.match.seed = seed; l->play.match.seed = seed;
    mp_lobby_games_reset(l);
}
/* Host: new seed at once, so a late guest cannot resume the old barrier. Guest: wait for the host's word, or take the one already heard. */
static inline void mp_lobby_round_end(mp_lobby_t *l) {
    net_play_t *p = &l->play;
    if (p->role != NET_ROLE_HOST) {
        if (l->round_next) mp_lobby_round_apply(l, l->round_next);
        else l->round_wait = 1;
        return;
    }
    const uint32_t prev = p->s.match.seed;
    uint32_t next = net_link_ms() | 1u;
    if (next == prev) next += 2u;
    mp_lobby_round_apply(l, next);
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) p->peer[i].match.seed = next;
    p->locked = 0;
    l->round_again = 1; l->round_prev = prev;
}
static inline void mp_lobby_round_take(mp_lobby_t *l, const uint8_t *b, unsigned n) {
    const net_session_t *s = &l->play.s;
    if (l->play.role != NET_ROLE_GUEST || n != NET_PREGAME_BYTES || b[0] || b[2] || b[3] ||
        net_get32(b + 4) != s->nonce || net_get32(b + 8) != s->match.seed || !net_get32(b + 12)) return;
    if (l->round_wait) mp_lobby_round_apply(l, net_get32(b + 12));
    else l->round_next = net_get32(b + 12);
}
static inline void mp_lobby_end(mp_lobby_t *l, int reason, int close_link) {
    if (l->preparing) { mp_data_cancel(); l->preparing = 3; }
    l->checked = 0;
    mp_lobby_games_reset(l);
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
    l->opening.me = *me; l->opening.host_ip = ip; l->opening.host_port = port;
    l->opening.request = match ? *match : (net_match_t){0};
    return 0;
}
static inline net_pregame_t *mp_lobby_game_of(mp_lobby_t *l, unsigned from) { return &l->game[from < NET_MAX_GUESTS ? from : 0u]; }
static inline const net_session_t *mp_lobby_session_of(const mp_lobby_t *l, unsigned from) {
    return l->play.role == NET_ROLE_HOST ? &l->play.peer[from < NET_MAX_GUESTS ? from : 0u] : &l->play.s;
}
static inline void mp_lobby_data(void *user, int kind, const uint8_t *data, unsigned len) {
    mp_lobby_t *l = user;
    const unsigned from = l->play.rx_from;
    if (l->preparing == 1 || l->preparing == 3 || l->data_error) return;
    if (kind == NET_K_PREGAME && len > 1 && data[1] == NET_ROUND_VERSION) mp_lobby_round_take(l, data, len);
    else if (kind == NET_K_PREGAME) net_pregame_recv(mp_lobby_game_of(l, from), mp_lobby_session_of(l, from), data, len);
    /* A taken load keeps the slots of the match: a late repeat cannot change them. */
    else if (kind == NET_K_ROSTER && l->play.role == NET_ROLE_GUEST && !l->game[0].load_taken)
        net_roster_take(&l->roster, l->play.s.nonce, l->play.s.match.seed, data, len);
}
/* A frame-local dispatcher avoids retaining a game callback or user pointer in
 * the resident controller. Rebinding before dispatch rejects gameplay from a
 * replacement connection in the same receive drain as its HELLO/WELCOME. */
typedef struct { mp_lobby_t *lobby; net_play_data_fn game; void *user; } mp_lobby_dispatch_t;
static inline void mp_lobby_dispatch(void *user, int kind, const uint8_t *data, unsigned len) {
    mp_lobby_dispatch_t *d = user;
    mp_lobby_t *l = d->lobby;
    const unsigned from = l->play.rx_from;
    if (kind == NET_K_PREGAME || kind == NET_K_ROSTER) mp_lobby_data(l, kind, data, len);
    else if (d->game && l->checked && !l->preparing && !l->data_error &&
             (kind == NET_K_INPUT || kind == NET_K_SNAP || kind == NET_K_DAMAGE || kind == NET_K_DAMAGE_ACK || kind == NET_K_ITEMS || kind == NET_K_RULES || kind == NET_K_BLAST) &&
             net_pregame_bind(mp_lobby_game_of(l, from), mp_lobby_session_of(l, from)) && mp_lobby_game_of(l, from)->phase == NET_PRE_RUN)
        d->game(d->user, kind, data, len);
}
/* Host: the roster's slots oldest first: the host, then the guests in the order they joined. Stamps newcomers, frees those gone. */
static inline void mp_lobby_join_order(mp_lobby_t *l, unsigned humans, uint8_t *order) {
    const net_play_t *p = &l->play;
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) {
        if (p->peer[i].state != NET_S_JOINED) { l->peer_age[i] = 0; continue; }
        if (l->peer_age[i]) continue;
        if (l->age_next == 0xFFu) {   /* compact, keeping the order */
            uint8_t rank = 0;
            for (unsigned a = 1; a <= 0xFFu; a++) for (unsigned g = 0; g < NET_MAX_GUESTS; g++) if (l->peer_age[g] == a) l->peer_age[g] = ++rank;
            l->age_next = rank;
        }
        l->peer_age[i] = ++l->age_next;
    }
    unsigned k = 0;
    order[k++] = 0;
    for (unsigned a = 1; a <= l->age_next && k < humans; a++)
        for (unsigned s = 1; s < humans; s++) if (l->peer_age[l->slot_peer[s]] == a) order[k++] = (uint8_t)s;
}

/* Host: the plates as the wire shows them. Before START it follows the room; START locks it, so slots stay the ticket's. */
static inline void mp_lobby_roster_build(mp_lobby_t *l) {
    net_play_t *p = &l->play;
    net_roster_t t; memset(&t, 0, sizeof t);
    t.valid = 1; t.version = l->roster.version; t.you = 0;
    t.flags = (uint8_t)net_play_limit_flags(p); t.capacity = (uint8_t)net_play_capacity(p);
    t.p[0].link = p->s.link; t.p[0].colour = p->me.colour; memcpy(t.p[0].name, p->me.name, sizeof t.p[0].name);
    unsigned n = 1;
    l->slot_peer[0] = 0xFFu;
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) {
        const net_session_t *o = &p->peer[i];
        if (o->state != NET_S_JOINED) continue;
        t.p[n].link = o->peer_link; t.p[n].colour = o->peer.colour; memcpy(t.p[n].name, o->peer.name, sizeof t.p[n].name);
        l->slot_peer[n++] = (uint8_t)i;
    }
    t.humans = (uint8_t)n;
    t.bots = (uint8_t)net_limit_bots(l->bots_wanted, n, t.flags);
    {
        uint8_t order[NET_MAX_HUMANS];
        mp_lobby_join_order(l, n, order);
        net_roster_resolve_colours(&t, order, p->match.gametype == 1);
        net_roster_resolve_names(&t, order);
    }
    if (!l->roster.valid || memcmp(&t.you, &l->roster.you, sizeof t - offsetof(net_roster_t, you))) {
        t.version = (uint8_t)(l->roster.version + 1u);
        if (!t.version) t.version = 1;
        l->roster = t;
    }
}
static inline uint8_t mp_lobby_slot_of_peer(const mp_lobby_t *l, unsigned peer) {
    for (unsigned s = 1; s < l->roster.humans; s++) if (l->slot_peer[s] == peer) return (uint8_t)s;
    return 0;
}
/* Host, every poll: this console's phase over every guest. Called only with the data worker idle. */
static inline void mp_lobby_host_tick(mp_lobby_t *l) {
    net_play_t *p = &l->play;
    const uint32_t now = net_link_ms();
    if (l->host_phase == NET_PRE_OFF) l->host_phase = NET_PRE_CHECK;
    if (l->host_phase == NET_PRE_CHECK && l->checked) l->host_phase = NET_PRE_READY;
    if (!p->locked) mp_lobby_roster_build(l);
    unsigned live = 0, loaded = 0;
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) {
        net_pregame_t *g = &l->game[i];
        const net_session_t *o = &p->peer[i];
        if (o->state != NET_S_JOINED) { net_pregame_reset(g); l->roster_sent[i] = 0; continue; }
        if (!net_pregame_bind(g, o)) continue;
        if (g->phase != l->host_phase) net_pregame_phase(g, l->host_phase);
        g->roster = l->roster.version; g->roster_valid = 1;
        live++; loaded += g->peer_phase >= NET_PRE_LOADED;
    }
    /* OpenCE's load wait: from the first machine done; the late one goes, a late host ends it. */
    if (l->host_phase >= NET_PRE_LOAD && l->host_phase < NET_PRE_RUN && (l->host_phase == NET_PRE_LOADED || loaded)) {
        if (!l->wait_valid) { l->wait_valid = 1; l->wait_since = now; }
        if (now - l->wait_since >= NET_PREGAME_LOAD_WAIT_MS) {
            if (l->host_phase < NET_PRE_LOADED) { mp_lobby_end(l, NET_R_CLOSED, 0); return; }
            for (unsigned i = 0; i < NET_MAX_GUESTS; i++)
                if (p->peer[i].state == NET_S_JOINED && l->game[i].peer_phase < NET_PRE_LOADED) { net_play_drop_peer(p, i, NET_R_CLOSED); net_pregame_reset(&l->game[i]); live--; }
            loaded = live;
            if (!live && !l->roster.bots) { mp_lobby_end(l, NET_R_CLOSED, 0); return; }
        }
    }
    if (l->host_phase == NET_PRE_LOADED && loaded == live && (live || l->roster.bots)) {
        l->host_phase = NET_PRE_RUN;
        for (unsigned i = 0; i < NET_MAX_GUESTS; i++) if (p->peer[i].state == NET_S_JOINED) net_pregame_phase(&l->game[i], NET_PRE_RUN);
    }
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) {
        net_pregame_t *g = &l->game[i];
        const net_session_t *o = &p->peer[i];
        if (o->state != NET_S_JOINED || !g->phase) continue;
        const uint32_t gap = l->host_phase >= NET_PRE_LOAD ? NET_ROSTER_LOAD_MS : NET_ROSTER_REPEAT_MS;
        if (o->proto == NET_PROTO && g->phase < NET_PRE_RUN && (l->roster_sent[i] != l->roster.version || now - l->roster_ms[i] >= gap)) {
            uint8_t data[NET_ROSTER_BYTES];
            const uint8_t you = mp_lobby_slot_of_peer(l, i);
            if (you) {
                const unsigned n = net_roster_put(data, &l->roster, you, o->peer_nonce, o->match.seed);
                net_play_send_to(p, i, NET_K_ROSTER, data, n);
                l->roster_sent[i] = l->roster.version; l->roster_ms[i] = now;
            }
        }
        uint8_t payload[NET_PREGAME_BYTES];
        if (l->round_prev && !g->peer_phase && now - l->round_ms[i] >= NET_ROUND_RETRY_MS) {
            memset(payload, 0, sizeof payload); payload[1] = NET_ROUND_VERSION;
            net_put32(payload + 4, o->peer_nonce); net_put32(payload + 8, l->round_prev); net_put32(payload + 12, o->match.seed);
            net_play_send_to(p, i, NET_K_PREGAME, payload, NET_PREGAME_BYTES);
            l->round_ms[i] = now;
        }
        const unsigned n = net_pregame_tick(g, o, now, payload);
        if (n) net_play_send_to(p, i, NET_K_PREGAME, payload, n);
    }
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
                l->opening.request.map_crc = d.map_crc;
                l->opening.request.seed = net_link_ms() | 1u;
                const int r = l->role == NET_ROLE_HOST ?
                    net_play_host(p, d.build, &l->opening.request, &l->opening.me, l->verbose) :
                    net_play_join(p, d.build, &l->opening.me, l->opening.host_ip, l->opening.host_port, l->verbose);
                if (r >= 0 && l->role == NET_ROLE_HOST) p->vehicles = l->vehicles_wanted;   /* before any HELLO is read: the limits depend on it */
                if (r < 0) l->data_error = NET_R_CLOSED;
                else l->checked = (uint8_t)(l->role == NET_ROLE_HOST);
            }
            mp_lobby_games_reset(l);
        }
    }
    /* Continue keep-alives during a map read, even past the 15 s drop timer. */
    mp_lobby_dispatch_t dispatch = { l, on_data, user };
    const int st = net_play_poll(p, mp_lobby_dispatch, &dispatch);
    if (p->role == NET_ROLE_GUEST && net_play_joined(p) && p->opened &&
        !l->checked && !l->data_error && l->preparing != 3) {
        const net_match_t *m = net_play_match(p);
        if (!mp_lobby_rules_valid(m) || p->s.players < 2u || p->s.players > NET_MAX_HUMANS) {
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
        mp_lobby_games_reset(l);
    else if (l->preparing != 1 && l->preparing != 3 && !l->data_error && p->s.proto == NET_PROTO) {
        if (p->role == NET_ROLE_HOST) {
            if (p->started) mp_lobby_host_tick(l);
            if (!p->opened) return p->status = NET_PLAY_ENDED;
        } else {
            net_pregame_t *g = &l->game[0];
            if (net_pregame_bind(g, &p->s)) {
                uint8_t payload[NET_PREGAME_BYTES];
                g->roster = l->roster.version; g->roster_valid = l->roster.valid;
                net_pregame_advance(g, p->role, l->checked);
                const unsigned n = net_pregame_tick(g, &p->s, net_link_ms(), payload);
                if (n) net_play_send(p, NET_K_PREGAME, payload, n);
            } else if (p->s.state != NET_S_JOINED) l->roster.valid = 0;
        }
    }
    return st;
}
static inline int mp_lobby_tick(mp_lobby_t *l) { return mp_lobby_poll(l, NULL, NULL); }
/* This console's pregame phase. */
static inline int mp_lobby_phase(const mp_lobby_t *l) { return l->play.role == NET_ROLE_HOST ? l->host_phase : l->game[0].phase; }
/* Match-loop API: poll throughout loading; consume one LOAD, then mark success
 * only after all assets loaded. Load failure uses mp_lobby_end, never LOADED.
 * The menu cannot expose START until a real network match consumes these APIs. */
static inline int mp_lobby_can_start(const mp_lobby_t *l) {
    if (!l->checked || !l->play.opened || l->play.link != NET_L_UP || !net_play_joined(&l->play) ||
        l->play.role != NET_ROLE_HOST || l->host_phase != NET_PRE_READY) return 0;
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++)
        if (l->play.peer[i].state == NET_S_JOINED && (l->game[i].phase != NET_PRE_READY || l->game[i].peer_phase != NET_PRE_READY)) return 0;
    return 1;
}
static inline int mp_lobby_start(mp_lobby_t *l) {
    if (!mp_lobby_can_start(l)) return 0;
    mp_lobby_roster_build(l);
    l->play.locked = 1;
    l->round_prev = 0;
    l->host_phase = NET_PRE_LOAD;
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++)
        if (l->play.peer[i].state == NET_S_JOINED) { l->game[i].roster = l->roster.version; net_pregame_phase(&l->game[i], NET_PRE_LOAD); l->roster_sent[i] = 0; }
    return 1;
}
static inline int mp_lobby_take_load(mp_lobby_t *l) {
    if (l->play.role != NET_ROLE_HOST) return net_pregame_take_load(&l->game[0]);
    if (l->host_phase != NET_PRE_LOAD || l->host_load_taken) return 0;
    l->host_load_taken = 1;
    return 1;
}
static inline int mp_lobby_load_taken(const mp_lobby_t *l) { return l->play.role == NET_ROLE_HOST ? l->host_load_taken : l->game[0].load_taken; }
static inline int mp_lobby_loaded(mp_lobby_t *l) {
    if (l->play.role != NET_ROLE_HOST) return net_pregame_loaded(&l->game[0], l->play.role);
    if (l->host_phase != NET_PRE_LOAD || !l->host_load_taken) return 0;
    l->host_phase = NET_PRE_LOADED;
    return 1;
}
/* Directory listing is a lobby service: LOAD ends it. No TLS or heap use in a match.
 * F-MP-REMATCH: a room back from a match with its guests stays off the list, so no new row or relay allocation under them. Alone again, it lists as a new room. */
static inline int mp_lobby_publish_open(const mp_lobby_t *l) {
    if (l->play.started && l->round_again && net_play_guests(&l->play)) return 0;
    return !l->play.started || mp_lobby_phase(l) < NET_PRE_LOAD;
}
static inline int mp_lobby_busy(const mp_lobby_t *l) {
    return l->preparing || net_play_link_busy(&l->play);
}
#endif
