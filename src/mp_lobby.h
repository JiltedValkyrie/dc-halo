/* MP admission coordinator, owned only by src/net/menu_net.c. No UI or sockets.
 * OpenCE source/networking/network_client_manager.c: accepted_into_game enters
 * PREGAME; map presence/settings checks precede loading (:1315-1344, :1888).
 * DCE adaptation: no map bytes checked at connect (11-05), only the version
 * value; mp_data answers on the next poll with no disc read.
 * One net_play_t plus bounded request state; no heap, VRAM or AICA allocation.
 * The data worker owns its temporary stack. Ready/load barriers are separate
 * from gameplay: no caller may treat WELCOME or READY as a playable match.
 * N guests: one pregame per guest. START needs every guest READY and locks the
 * roster; RUN needs the host and every guest still here LOADED. OpenCE
 * network_server_manager.c waits for all machines; a guest over 60 s is dropped,
 * the rest play. Sizes: NET_PROTOCOL.md Player limits.
 * A running match (F-NET-REJOIN): a console that returns (held slot) or arrives (free slot, a bot's slot, or one more) loads alone while the others play; the
 * seat and its roster change happen when it reports LOADED. DEPARTURE: OpenCE closes joins at game start (network_server_manager.c). */
#ifndef DCE_MP_LOBBY_H
#define DCE_MP_LOBBY_H
#include <stddef.h>
#include "net_play.h"
#include "net_pregame.h"
#include "net_roster.h"
#include "mp_data.h"
#include "mp_h2_types.h"
#include "dce_mem.h"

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
    uint8_t allow_modem_wanted;                                       /* host: this BBA room takes modem players (menu_net.c host_open; F-DC-HOST-BBA-LIST) */
    uint8_t vehicles_wanted;                                          /* host: this match places vehicles (menu_net.c host_open) */
    uint8_t cap_wanted;                                               /* host: the PLAYERS row, 0 none (menu_net.c host_open) */
    uint8_t late_wanted;                                              /* host: a new console may join a running match */
    uint8_t roster_left[NET_MAX_GUESTS];                              /* host, RUN: copies of this change still to send */
    uint32_t late_ms[NET_MAX_GUESTS];                                 /* host: when this late console was told LOAD */
    uint32_t last_nonce;                                              /* guest: its last match session, kept across sessions for a rejoin */
    uint8_t round_again, round_wait;                                  /* F-MP-REMATCH. host: this room came back from a match; guest: back from the report, waiting for the host's new seed */
    uint32_t round_prev, round_next, round_ms[NET_MAX_GUESTS];        /* host: seed of the match just played, resend clock; guest: next seed heard while still on the report */
    uint32_t round_from[NET_MAX_GUESTS];                              /* host: the seed each guest last spoke on, which its next word must name */
    net_match_t round_rules;                                          /* guest: the map and rules that came with round_next */
} mp_lobby_t;
/* preparing: 1 boot (+host map), 2 guest map, 3 cancelled job awaiting reap, 4 host's new map in the room. */
/* map 13+ (Halo 2): what the map's rows can run, as mp_types.h mp_type_on_map (this header stays free of the engine) */
static inline int mp_lobby_rules_valid(const net_match_t *m) {
    return m->slot >= 1 && m->slot < NET_MAX_HUMANS && mp_data_net_row(m->map) && (m->map < MP_H2_FIRST_MAP || m->map >= MP_H2_FIRST_MAP + MP_H2_MAP_COUNT || (m->gametype < 8u && (mp_h2_types[m->map - MP_H2_FIRST_MAP] >> m->gametype & 1u))) && net_game_valid(m->gametype, m->score);
}
static inline void mp_lobby_games_reset(mp_lobby_t *l) {
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) { net_pregame_reset(&l->game[i]); l->roster_sent[i] = 0; l->roster_ms[i] = 0; }
    l->host_phase = NET_PRE_OFF; l->host_load_taken = 0; l->wait_valid = 0;
    l->play.running = l->play.late = 0;
    l->roster.valid = 0;
    l->round_again = l->round_wait = 0; l->round_prev = l->round_next = 0;
}
/* F-MP-REMATCH: same sessions, a new seed. Nobody signs in or says HELLO again. F-MP-ROOM-RULES: the host may change map and rules in the room (mp_lobby_round_rules); a guest re-checks its data when the map moved.
 * NOT OpenCE: its shell goes through the postgame menu (game_engine.c:5222-5238). DEPARTURE,: the room stays together.
 * PREGAME version 2, host to guest, 24 B: 0, 2, 0, 0, guest nonce, old seed, new seed, map, game type, score, 0, map crc. A repeat drops once the seed moved.
 * Repeats at 2 Hz until that guest's PREGAME on the new seed arrives: at most 68 B/s a guest, only while the room comes back (a guest may stay on the report up to 17 s). */
#define NET_ROUND_VERSION 2u
#define NET_ROUND_BYTES 24u
_Static_assert(NET_ROUND_BYTES <= NET_MAX_PAYLOAD, "round payload budget");
#define NET_ROUND_RETRY_MS 500u
static inline void mp_lobby_round_apply(mp_lobby_t *l, uint32_t seed) {
    l->play.s.match.seed = seed; l->play.match.seed = seed;
    mp_lobby_games_reset(l);
}
/* Guest: this seed with the rules that came with it. The map's data check runs again only when the map moved; a check under way is for the old one. */
static inline void mp_lobby_round_follow(mp_lobby_t *l) {
    net_play_t *p = &l->play;
    const net_match_t r = l->round_rules;
    const int moved = r.map != p->s.match.map || r.map_crc != p->s.match.map_crc;
    net_match_t *const both[2] = { &p->s.match, &p->match };
    for (unsigned i = 0; i < 2; i++) { both[i]->map = r.map; both[i]->gametype = r.gametype; both[i]->score = r.score; both[i]->map_crc = r.map_crc; }
    mp_lobby_round_apply(l, l->round_next);
    if (!moved) return;
    l->checked = 0;
    if (l->preparing == 2) { mp_data_cancel(); l->preparing = 3; }
}
/* Host: new seed at once, so a late guest cannot resume the old barrier. Guest: wait for the host's word, or take the one already heard. */
static inline void mp_lobby_round_end(mp_lobby_t *l) {
    net_play_t *p = &l->play;
    if (p->role != NET_ROLE_HOST) {
        if (l->round_next) mp_lobby_round_follow(l);
        else l->round_wait = 1;
        return;
    }
    const uint32_t prev = p->s.match.seed;
    uint32_t next = net_link_ms() | 1u;
    if (next == prev) next += 2u;
    mp_lobby_round_apply(l, next);
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) { p->peer[i].match.seed = next; l->round_from[i] = prev; }
    p->locked = 0;
    p->running = 0;   /* no held slot or late join carries into the next round (F-NET-REJOIN) */
    dce_memset(p->slot, 0, sizeof p->slot);
    dce_memset(l->roster_left, 0, sizeof l->roster_left); dce_memset(l->late_ms, 0,
        sizeof l->late_ms);
    l->round_again = 1; l->round_prev = prev;
}
static inline void mp_lobby_round_take(mp_lobby_t *l, const uint8_t *b, unsigned n) {
    const net_session_t *s = &l->play.s;
    if (l->play.role != NET_ROLE_GUEST || n != NET_ROUND_BYTES || b[0] || b[2] || b[3] || b[19] ||
        net_get32(b + 4) != s->nonce || net_get32(b + 8) != s->match.seed || !net_get32(b + 12)) return;
    net_match_t r = s->match;
    r.map = b[16]; r.gametype = b[17]; r.score = b[18]; r.map_crc = net_get32(b + 20);
    if (!mp_lobby_rules_valid(&r)) return;
    l->round_rules = r; l->round_next = net_get32(b + 12);
    /* in the room (a later change of rules) or back from the report: now. Still on the report: its A, or the 17 s clock (mp_lobby_round_end). */
    if (l->round_wait || l->game[0].phase <= NET_PRE_READY) mp_lobby_round_follow(l);
}
/* F-MP-ROOM-RULES, host: the room takes this map and these rules, checked like a new room's (no disc read). Each guest's next word names the seed it last spoke on, so a guest still on the report follows the latest change. -1: not now.
 * DEPARTURE as F-MP-REMATCH: OpenCE changes them in its postgame shell, game_engine.c:5222-5238, with the machines dropping back to the lobby. */
static inline int mp_lobby_round_rules(mp_lobby_t *l, unsigned map, unsigned gametype, unsigned score, unsigned vehicles) {
    net_play_t *p = &l->play;
    if (p->role != NET_ROLE_HOST || !l->round_again || l->preparing || !l->checked || l->data_error || l->host_phase > NET_PRE_READY) return -1;
    net_match_t r = p->s.match;
    r.map = (uint8_t)map; r.gametype = (uint8_t)gametype; r.score = (uint8_t)score;
    if (!mp_lobby_rules_valid(&r)) return -1;
    /* The room's consoles must fit the new limits, as a HELLO must (net_limit_admit): a modem anywhere with vehicles is 2 players. Too many: -2, the old rules stay. Bots are trimmed by the roster. */
    int modem = 0;
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) modem |= p->peer[i].state == NET_S_JOINED && p->peer[i].peer_link == NET_LINK_MODEM;
    if (1u + net_play_guests(p) > net_limit_humans(p->s.link, net_limit_flags(p->s.link, modem || p->allow_modem, (int)vehicles))) return -2;
    if (mp_data_begin((int)map) < 0) return -1;
    l->opening.request = r;
    l->vehicles_wanted = (uint8_t)vehicles;
    l->checked = 0; l->preparing = 4;
    return 0;
}
static inline void mp_lobby_round_rules_done(mp_lobby_t *l, uint32_t map_crc) {
    net_play_t *p = &l->play;
    const net_match_t r = l->opening.request;
    const uint32_t prev = p->s.match.seed;
    uint32_t next = net_link_ms() | 1u;
    if (next == prev) next += 2u;
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) {
        net_session_t *o = &p->peer[i];
        if (l->game[i].peer_phase) l->round_from[i] = prev;
        o->match.map = r.map; o->match.gametype = r.gametype; o->match.score = r.score; o->match.map_crc = map_crc;
        o->match.seed = next;
    }
    net_match_t *const both[2] = { &p->s.match, &p->match };
    for (unsigned i = 0; i < 2; i++) { both[i]->map = r.map; both[i]->gametype = r.gametype; both[i]->score = r.score; both[i]->map_crc = map_crc; }
    p->vehicles = l->vehicles_wanted;
    mp_lobby_round_apply(l, next);
    l->round_again = 1; l->round_prev = prev;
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
/* ROSTER_MORE: the rest of a roster of more than 24 humans. */
static inline int mp_lobby_roster_more_kind(int kind) {
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
    return kind == NET_K_ROSTER_MORE;
#else
    (void)kind;
    return 0;
#endif
}

/* Host: after a ROSTER, its ROSTER_MORE for the same peer when the roster has more than 24. */
static inline void mp_lobby_roster_more_send(net_play_t *p, unsigned peer, const net_roster_t *r,
                                             uint32_t nonce, uint32_t seed, uint8_t *data) {
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
    const unsigned n = net_roster_more_put(data, r, nonce, seed);
    if (n)
        net_play_send_to(p, peer, NET_K_ROSTER_MORE, data, n);
#else
    (void)p;
    (void)peer;
    (void)r;
    (void)nonce;
    (void)seed;
    (void)data;
#endif
}

static inline void mp_lobby_data(void *user, int kind, const uint8_t *data, unsigned len) {
    mp_lobby_t *l = user;
    const unsigned from = l->play.rx_from;
    if (l->preparing == 1 || l->preparing == 3 || l->data_error) return;
    if (kind == NET_K_PREGAME && len > 1 && data[1] == NET_ROUND_VERSION) mp_lobby_round_take(l, data, len);
    else if (kind == NET_K_PREGAME) net_pregame_recv(mp_lobby_game_of(l, from), mp_lobby_session_of(l, from), data, len);
    /* The newest list: in a running match the level follows it (mp_net_roster_sync). net_roster_take refuses an older copy, so a late repeat cannot change a taken load. */
    else if (kind == NET_K_ROSTER && l->play.role == NET_ROLE_GUEST)
        net_roster_take(&l->roster, l->play.s.nonce, l->play.s.match.seed, data, len);
    else if (mp_lobby_roster_more_kind(kind) && l->play.role == NET_ROLE_GUEST)
        net_roster_more_take(&l->roster, l->play.s.nonce, l->play.s.match.seed, data, len);
}
/* A frame-local dispatcher avoids retaining a game callback or user pointer in
 * the resident controller. Rebinding before dispatch rejects gameplay from a
 * replacement connection in the same receive drain as its HELLO/WELCOME. */
typedef struct { mp_lobby_t *lobby; net_play_data_fn game; void *user; } mp_lobby_dispatch_t;
/* The kinds a running match's game takes. */
static inline int mp_lobby_game_kind(int kind) {
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
    if (kind == NET_K_SNAP_MORE || kind == NET_K_RULES_MORE)
        return 1;
#endif
    return kind == NET_K_INPUT || kind == NET_K_SNAP || kind == NET_K_DAMAGE ||
           kind == NET_K_DAMAGE_ACK || kind == NET_K_ITEMS || kind == NET_K_RULES ||
           kind == NET_K_BLAST;
}
static inline void mp_lobby_dispatch(void *user, int kind, const uint8_t *data, unsigned len) {
    mp_lobby_dispatch_t *d = user;
    mp_lobby_t *l = d->lobby;
    const unsigned from = l->play.rx_from;
    if (kind == NET_K_PREGAME || kind == NET_K_ROSTER || mp_lobby_roster_more_kind(kind))
        mp_lobby_data(l, kind, data, len);
    else if (d->game && l->checked && !l->preparing && !l->data_error &&
             mp_lobby_game_kind(kind) &&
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

/* Host: the bots a match of `humans` consoles gets: the BOTS row trimmed to the room, with one place kept for a console that may still join while
 * JOIN IN PROGRESS is on and the room takes more consoles (#532). */
static inline unsigned mp_lobby_bots(const mp_lobby_t *l, unsigned humans) {
    const unsigned spare = l->late_wanted && humans < net_play_capacity(&l->play) ? 1u : 0u;
    const unsigned flags = net_play_limit_flags(&l->play);
    unsigned bots = net_limit_bots(l->bots_wanted, humans + spare, flags);
    const unsigned cap = l->play.cap;
    const unsigned seated = humans + spare;
    if (cap && seated + bots > cap) bots = cap > seated ? cap - seated : 0u;
    return bots;
}
/* Host: the plates as the wire shows them. Before START it follows the room; START locks it, so slots stay the ticket's. */
static inline void mp_lobby_roster_build(mp_lobby_t *l) {
    net_play_t *p = &l->play;
    net_roster_t t; dce_memset(&t, 0, sizeof t);
    t.valid = 1; t.version = l->roster.version; t.you = 0;
    t.flags = (uint8_t)net_play_limit_flags(p); t.capacity = (uint8_t)net_play_capacity(p);
    t.p[0].link = p->s.link; t.p[0].colour = p->me.colour; dce_memcpy(t.p[0].name, p->me.name, sizeof t.p[0].name); t.p[0].ready = 1;   /* the host has no toggle */
    unsigned n = 1;
    l->slot_peer[0] = 0xFFu;
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) {
        const net_session_t *o = &p->peer[i];
        if (o->state != NET_S_JOINED) continue;
        t.p[n].link = o->peer_link; t.p[n].colour = o->peer.colour; dce_memcpy(t.p[n].name, o->peer.name, sizeof t.p[n].name);
        t.p[n].ready = (uint8_t)(l->game[i].peer_ready && l->game[i].peer_phase >= NET_PRE_READY);   /* the guest's toggle, a checked guest's only */
        l->slot_peer[n++] = (uint8_t)i;
    }
    t.humans = (uint8_t)n;
    t.bots = (uint8_t)mp_lobby_bots(l, n);
    {
        uint8_t order[NET_MAX_HUMANS];
        mp_lobby_join_order(l, n, order);
        net_roster_resolve_colours(&t, order, net_game_teams(p->match.gametype));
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
static inline int mp_lobby_peer_sits(const mp_lobby_t *l, unsigned peer) {
    for (unsigned k = 0; k < NET_MAX_GUESTS; k++) if (l->play.slot[k].state == NET_SLOT_LIVE && l->play.slot[k].peer == peer) return 1;
    return 0;
}
/* The wire slot a console not yet sitting will take: its held one, else the lowest free one below the bots, else the first bot's or one more. */
static inline unsigned mp_lobby_late_slot(const mp_lobby_t *l, unsigned peer) {
    const net_play_t *p = &l->play;
    for (unsigned k = 0; k < NET_MAX_GUESTS; k++) if (p->slot[k].state == NET_SLOT_BACK && p->slot[k].peer == peer) return k + 1u;
    for (unsigned s = 1; s < l->roster.humans; s++) if (p->slot[s - 1u].state == NET_SLOT_FREE) return s;
    return l->roster.humans;
}
/* Who sits, as a mask over wire slots: the host, live, held and returning consoles. */
static inline unsigned mp_lobby_sitting(const mp_lobby_t *l) {
    unsigned m = 1u;
    for (unsigned k = 0; k < NET_MAX_GUESTS; k++) if (l->play.slot[k].state != NET_SLOT_FREE) m |= 1u << (k + 1u);
    return m;
}
/* What this seat does to the list. */
static inline unsigned mp_lobby_late_seat(const mp_lobby_t *l, unsigned peer, net_roster_t *t) {
    const unsigned s = mp_lobby_late_slot(l, peer);
    const net_session_t *o = &l->play.peer[peer];
    if (s >= NET_MAX_HUMANS) return 0;
    if (s >= t->humans) { if (t->bots) t->bots--; t->humans = (uint8_t)(s + 1u); }
    if (l->play.slot[s - 1u].state == NET_SLOT_BACK) t->p[s].link = o->peer_link;   /* its name and colour come back as they were */
    else net_roster_seat(t, s, mp_lobby_sitting(l), o->peer.name, o->peer.colour, o->peer_link, l->play.match.gametype == 1);
    return s;
}
static inline uint8_t mp_lobby_late_list(const mp_lobby_t *l, unsigned peer, net_roster_t *own) { return (uint8_t)mp_lobby_late_seat(l, peer, own); }
/* It finished loading: it sits, everyone hears the new list. */
static inline void mp_lobby_late_promote(mp_lobby_t *l, unsigned peer) {
    net_play_t *p = &l->play;
    const net_session_t *o = &p->peer[peer];
    net_roster_t t = l->roster;
    const unsigned s = mp_lobby_late_seat(l, peer, &t);
    if (!s) { net_play_drop_peer(p, peer, NET_R_FULL); return; }
    net_slot_t *q = &p->slot[s - 1u];
    q->fresh = q->state != NET_SLOT_BACK;
    if (q->fresh) { q->colour = o->peer.colour; dce_memcpy(q->name, o->peer.name, sizeof q->name); }
    q->state = NET_SLOT_LIVE; q->peer = (uint8_t)peer; q->nonce = o->peer_nonce; q->link = o->peer_link;
    l->slot_peer[s] = (uint8_t)peer;
    t.flags = (uint8_t)net_play_limit_flags(p); t.capacity = (uint8_t)net_play_capacity(p);
    t.version = (uint8_t)(t.version + 1u); if (!t.version) t.version = 1;
    l->roster = t;
    if (p->verbose) printf("NET %c seat: slot %u \"%s\" %s, %u humans %u bots\n", p->tag, s, t.p[s].name, q->fresh ? "new" : "back", (unsigned)t.humans, (unsigned)t.bots);
    net_pregame_phase(&l->game[peer], NET_PRE_RUN);
}
/* Host, running match: held slots run out, and consoles not yet sitting step through their own load. The others are not touched. */
static inline void mp_lobby_late_tick(mp_lobby_t *l, uint32_t now) {
    net_play_t *p = &l->play;
    for (unsigned k = 0; k < NET_MAX_GUESTS; k++) if (p->slot[k].state == NET_SLOT_HELD && now - p->slot[k].since >= NET_HOLD_MS) p->slot[k].state = NET_SLOT_FREE;
    unsigned total = (unsigned)l->roster.humans + l->roster.bots, free_below = 0;
    for (unsigned s = 1; s < l->roster.humans; s++) free_below += p->slot[s - 1u].state == NET_SLOT_FREE;
    p->total_now = (uint8_t)total; p->total_after = (uint8_t)(free_below || l->roster.bots ? total : total + 1u);
    l->roster.capacity = (uint8_t)net_play_capacity(p);
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) {
        net_pregame_t *g = &l->game[i];
        const net_session_t *o = &p->peer[i];
        if (o->state != NET_S_JOINED || mp_lobby_peer_sits(l, i) || !net_pregame_bind(g, o)) continue;
        g->roster = l->roster.version; g->roster_valid = 1;
        if (g->phase < NET_PRE_READY) net_pregame_phase(g, NET_PRE_READY);
        if (g->phase == NET_PRE_READY && g->peer_phase >= NET_PRE_READY) { net_pregame_phase(g, NET_PRE_LOAD); l->late_ms[i] = now; l->roster_sent[i] = 0; }
        if (g->phase == NET_PRE_LOAD && g->peer_phase >= NET_PRE_LOADED) mp_lobby_late_promote(l, i);
        else if (g->phase == NET_PRE_LOAD && now - l->late_ms[i] >= NET_LATE_LOAD_MS) { net_play_drop_peer(p, i, NET_R_CLOSED); net_pregame_reset(g); }
    }
}
/* Host, every poll: this console's phase over every guest. Called only with the data worker idle. */
static inline void mp_lobby_host_tick(mp_lobby_t *l) {
    net_play_t *p = &l->play;
    const uint32_t now = net_link_ms();
    if (l->host_phase == NET_PRE_OFF) l->host_phase = NET_PRE_CHECK;
    if (p->running) mp_lobby_late_tick(l, now);
    if (l->host_phase == NET_PRE_CHECK && l->checked) l->host_phase = NET_PRE_READY;
    if (!p->locked) mp_lobby_roster_build(l);
    unsigned live = 0, loaded = 0;
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) {
        net_pregame_t *g = &l->game[i];
        const net_session_t *o = &p->peer[i];
        if (o->state != NET_S_JOINED) { net_pregame_reset(g); l->roster_sent[i] = 0; continue; }
        if (!net_pregame_bind(g, o)) continue;
        if (p->running && !mp_lobby_peer_sits(l, i)) continue;   /* loading alone: mp_lobby_late_tick */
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
        p->running = 1; p->late = l->late_wanted;
        for (unsigned i = 0; i < NET_MAX_GUESTS; i++) if (p->peer[i].state == NET_S_JOINED) net_pregame_phase(&l->game[i], NET_PRE_RUN);
    }
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) {
        net_pregame_t *g = &l->game[i];
        const net_session_t *o = &p->peer[i];
        if (o->state != NET_S_JOINED || !g->phase) continue;
        const uint32_t gap = g->phase >= NET_PRE_RUN ? NET_ROSTER_RUN_MS : l->host_phase >= NET_PRE_LOAD ? NET_ROSTER_LOAD_MS : NET_ROSTER_REPEAT_MS;
        if (l->roster_sent[i] != l->roster.version) l->roster_left[i] = NET_ROSTER_RUN_REPEATS;
        if (o->proto == NET_PROTO && (g->phase < NET_PRE_RUN ? (l->roster_sent[i] != l->roster.version || now - l->roster_ms[i] >= gap)
                                                             : l->roster_left[i] && (l->roster_sent[i] != l->roster.version || now - l->roster_ms[i] >= gap))) {
            uint8_t data[NET_ROSTER_BYTES];
            net_roster_t own = l->roster;
            uint8_t you = mp_lobby_slot_of_peer(l, i);
            if (p->running && !mp_lobby_peer_sits(l, i)) you = mp_lobby_late_list(l, i, &own);   /* the list as it will read once this console sits */
            if (you) {
                const unsigned n = net_roster_put(data, &own, you, o->peer_nonce, o->match.seed);
                net_play_send_to(p, i, NET_K_ROSTER, data, n);
                mp_lobby_roster_more_send(p, i, &own, o->peer_nonce, o->match.seed, data);
                l->roster_sent[i] = l->roster.version; l->roster_ms[i] = now;
                if (l->roster_left[i]) l->roster_left[i]--;
            }
        }
        uint8_t payload[NET_ROUND_BYTES];
        if (l->round_prev && !g->peer_phase && now - l->round_ms[i] >= NET_ROUND_RETRY_MS) {
            dce_memset(payload, 0, sizeof payload); payload[1] = NET_ROUND_VERSION;
            net_put32(payload + 4, o->peer_nonce); net_put32(payload + 8, l->round_from[i]); net_put32(payload + 12, o->match.seed);
            payload[16] = o->match.map; payload[17] = o->match.gametype; payload[18] = o->match.score; net_put32(payload + 20, o->match.map_crc);
            net_play_send_to(p, i, NET_K_PREGAME, payload, NET_ROUND_BYTES);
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
    } else if (l->preparing == 4) {   /* F-MP-ROOM-RULES: the old rules stay if the new map fails its check */
        mp_data_result_t d;
        const int done = mp_data_poll(&d);
        if (done) {
            l->preparing = 0; l->checked = 1;
            if (done > 0 && d.build == p->build) mp_lobby_round_rules_done(l, d.map_crc);
        }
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
                if (r >= 0 && l->role == NET_ROLE_GUEST) p->last_nonce = l->last_nonce;
                if (r >= 0 && l->role == NET_ROLE_HOST) { p->vehicles = l->vehicles_wanted; p->allow_modem = l->allow_modem_wanted; p->cap = l->cap_wanted; }   /* before any HELLO is read: the limits depend on them */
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
/* A guest's READY / NOT READY (F-LOBBY16, DC-hosted rooms): after its own file check and before the host's LOAD. True when it changed. */
static inline int mp_lobby_set_ready(mp_lobby_t *l, int on) {
    if (l->play.role != NET_ROLE_GUEST || !net_play_joined(&l->play) || !l->checked) return 0;
    return net_pregame_set_ready(&l->game[0], on);
}
static inline int mp_lobby_my_ready(const mp_lobby_t *l) { return l->play.role == NET_ROLE_GUEST && l->game[0].ready; }
static inline int mp_lobby_can_start(const mp_lobby_t *l) {
    if (!l->checked || !l->play.opened || l->play.link != NET_L_UP || !l->play.started ||
        l->play.role != NET_ROLE_HOST || l->host_phase != NET_PRE_READY) return 0;
    unsigned joined = 0;
    for (unsigned i = 0; i < NET_MAX_GUESTS; i++) {
        if (l->play.peer[i].state != NET_S_JOINED) continue;
        if (l->game[i].phase != NET_PRE_READY || l->game[i].peer_phase != NET_PRE_READY || !l->game[i].peer_ready) return 0;   /* v8: checked AND set */
        joined++;
    }
    return joined || mp_lobby_bots(l, 1u);   /* one ready guest at least; alone only with bots */
}
static inline int mp_lobby_start(mp_lobby_t *l) {
    if (!mp_lobby_can_start(l)) return 0;
    mp_lobby_roster_build(l);
    l->play.locked = 1;
    for (unsigned s = 1; s < l->roster.humans; s++) {
        const net_session_t *o = &l->play.peer[l->slot_peer[s]];
        net_slot_t *q = &l->play.slot[s - 1u];
        q->state = NET_SLOT_LIVE; q->peer = l->slot_peer[s]; q->nonce = o->peer_nonce; q->colour = o->peer.colour; q->link = o->peer_link;
        dce_memcpy(q->name, o->peer.name, sizeof q->name);
    }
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
/* The listing: 1 run, 2 keep its thread and row owner but no TLS (the map loads, or the row serves nobody), 0 stop. A running match keeps it only for a free slot or a held one:
 * a full match costs no TLS, a modem host with its one guest puts no TLS on the line. A disc load's heap is left alone. The same row and relay allocation carry the whole match. */
static inline int mp_lobby_publish_mode(const mp_lobby_t *l) {
    const net_play_t *p = &l->play;
    /* F-MP-REMATCH: a room back from a match with its guests stays off the list, so no new row or relay allocation under them. Alone again, it lists as a new room. */
    if (!p->started || mp_lobby_phase(l) < NET_PRE_LOAD) return p->started && l->round_again && net_play_guests(p) ? 0 : 1;
    if (!p->running) return mp_lobby_phase(l) == NET_PRE_RUN ? 0 : 2;
    return net_play_held(p) || (p->late && 1u + net_play_guests(p) < net_play_capacity(p)) ? 1 : 2;
}
static inline int mp_lobby_publish_open(const mp_lobby_t *l) { return mp_lobby_publish_mode(l) != 0; }
static inline int mp_lobby_busy(const mp_lobby_t *l) {
    return l->preparing || net_play_link_busy(&l->play);
}
#endif
