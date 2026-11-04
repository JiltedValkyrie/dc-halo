/* src/net/menu_net.c (F-NET-JOIN-UI, MP ELF only: mk/mp.mk, outside the Makefile wildcard of src/ files): the MULTIPLAYER HOST / JOIN / LEAVE pages' link.
 * One mp_lobby_t (src/mp_lobby.h, bounded static state, no heap); menu.c calls these through weak hooks (menu.h), so a host test of menu.c alone links without it.
 *
 * Each frame menu_net_tick polls the link and the session and copies what the pages draw into m->mp_net (menu_t: the page cache sees a change). A failed link
 * is closed here at once (Senior 2026-11-03: host / join refuse a FAILED link, so the player's next HOST / JOIN opens a fresh one, never a redial loop);
 * its error and CONNECTION LOST stay on the page until the next HOST / JOIN.
 *
 * Who the player is on the wire (HELLO / WELCOME): the callsign is the OUTPOST profile's (m->op.tag, 1-4 characters; "SPARTAN" when there is none, Lead 2026-11-03: CE has no default player name, SPARTAN is the human default of MP_BOT_NAMES.md), the colour
 * the team's in TEAM SLAYER (RED / BLUE, OpenCE game_engine.c:7150 team colour) else the profile's (m->op.colour, a hue, outpost_profile.h opp_colour_argb).
 * The build fingerprint hashes the actual boot executable; selected map files are verified by mp_data before admission.
 * The menu owns the only controller; main.c must not tick a second lobby. Online LOAD dispatch never substitutes an offline launch. */
#define MENU_NET_IMPLEMENTATION
#include "../menu.h"
#include "../net_play.h"
#include "../mp_lobby.h"
#include "../mp_net.h"
#include <string.h>

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif

#define MENU_NET_HUE_RED 0u      /* opp_colour_argb hues: 0 red, 170 blue (240 degrees) */
#define MENU_NET_HUE_BLUE 170u

static mp_lobby_t lobby;
#define np lobby.play

static void menu_net_me(const menu_t *m, net_player_t *me) {
    memset(me, 0, sizeof *me);
    me->colour = m->mp_type ? (m->mp_team ? MENU_NET_HUE_BLUE : MENU_NET_HUE_RED) : m->op.colour;
    size_t n = 0;
    while (n < OPS_TAG_LEN && m->op.tag[n]) n++;
    memcpy(me->name, n ? m->op.tag : "SPARTAN", n ? n : sizeof "SPARTAN" - 1);   /* no terminator copied: the memset keeps one */
}

/* a new HOST / JOIN: what the last link left on the page goes */
static void menu_net_fresh(menu_t *m) { m->mp_net.error = 0; m->mp_net.lost = 0; m->mp_net.reason = 0; }

int mp_net_poll(mp_net_data_fn on_data, void *user) {
    return mp_lobby_poll(&lobby, on_data, user);
}

int mp_net_can_start(void) { return mp_lobby_can_start(&lobby); }
int mp_net_start(void) { return mp_lobby_start(&lobby); }
int menu_net_start(void) { return mp_net_start(); }
int menu_net_load_ready(void) {
    return lobby.checked && !lobby.preparing && !lobby.data_error &&
        np.opened && np.link == NET_L_UP && net_link_state() == NET_L_UP && net_play_joined(&np) &&
        net_pregame_bind(&lobby.pending.game, &np.s) &&
        lobby.pending.game.phase >= NET_PRE_LOAD && !lobby.pending.game.load_taken;
}

/* Compare the whole agreed match, not just map/CRC or the current phase. The
 * nonce distinguishes a guest that rejoined while this loader was busy. */
static int mp_net_ticket_current(const mp_net_ticket_t *t) {
    if (!t || t->role != np.role || t->proto != np.s.proto || !np.started || !np.opened) return 0;
    const net_match_t *m = net_play_match(&np);
    const uint32_t nonce = np.role == NET_ROLE_HOST ? np.s.peer_nonce : np.s.nonce;
    return t->nonce == nonce && t->match.slot == m->slot && t->match.map == m->map &&
           t->match.gametype == m->gametype && t->match.score == m->score &&
           t->match.seed == m->seed && t->match.map_crc == m->map_crc;
}

int mp_net_take_load(mp_net_ticket_t *t) {
    if (!t || !lobby.checked || lobby.preparing || lobby.data_error ||
        !np.opened || np.link != NET_L_UP || net_link_state() != NET_L_UP || !net_play_joined(&np) ||
        !net_pregame_bind(&lobby.pending.game, &np.s) ||
        !net_pregame_take_load(&lobby.pending.game)) return 0;
    memset(t, 0, sizeof *t);
    t->match = *net_play_match(&np); t->role = (uint8_t)np.role;
    t->local_link = np.s.link; t->peer_link = np.s.peer_link; t->proto = np.s.proto;
    t->nonce = lobby.pending.game.nonce;
    const int local = np.role == NET_ROLE_HOST ? 0 : 1;
    t->player[local] = np.s.me; t->player[local ^ 1] = np.s.peer;
    return 1;
}

int mp_net_match_state(const mp_net_ticket_t *t) {
    if (!mp_net_ticket_current(t) || !lobby.checked || lobby.preparing || lobby.data_error ||
        np.link != NET_L_UP || net_link_state() != NET_L_UP || !net_play_joined(&np) ||
        !net_pregame_bind(&lobby.pending.game, &np.s) ||
        !lobby.pending.game.load_taken || lobby.pending.game.phase < NET_PRE_LOAD) return -1;
    return lobby.pending.game.phase == NET_PRE_RUN;
}

int mp_net_loaded(const mp_net_ticket_t *t) {
    if (mp_net_match_state(t) < 0) return 0;
    if (lobby.pending.game.phase >= NET_PRE_LOADED) return 1;
    return net_pregame_loaded(&lobby.pending.game, np.role);
}

unsigned mp_net_send(const mp_net_ticket_t *t, int kind, const void *data, unsigned len) {
    if (!data || !len || len > NET_MAX_PAYLOAD || mp_net_match_state(t) != 1) return 0;
    const int state_kind = t->role == NET_ROLE_HOST ? NET_K_SNAP : NET_K_INPUT;
    const int damage_kind = t->role == NET_ROLE_HOST ? NET_K_DAMAGE : NET_K_DAMAGE_ACK;
    if (kind != state_kind && (t->proto != NET_PROTO || kind != damage_kind)) return 0;
    return net_play_send(&np, kind, data, len);
}

int mp_net_playing(const mp_net_ticket_t *t) {
    if (mp_net_match_state(t) != 1) return 0;
    net_pregame_playing(&lobby.pending.game);
    return 1;
}

void mp_net_finish(const mp_net_ticket_t *t, int reason) {
    if (mp_net_ticket_current(t)) mp_lobby_end(&lobby, reason, 0);
}

void menu_net_tick(menu_t *m) {
    menu_net_view_t *v = &m->mp_net;
    const int st = mp_net_poll(NULL, NULL);
    if (st == NET_PLAY_LINK_FAILED) {
        v->error = (uint8_t)net_link_error();
        mp_lobby_end(&lobby, NET_R_QUIT, 1);   /* closes the FAILED link: the next HOST / JOIN is a new open */
    }
    if (net_play_take_lost(&np)) v->lost = 1;
    v->ind = net_play_indicator(&np);
    v->status = (uint8_t)st;
    v->trying = (uint8_t)net_link_trying();
    v->busy = (uint8_t)mp_lobby_busy(&lobby);
    v->checking = lobby.preparing; v->data_error = lobby.data_error; v->verified = lobby.checked;
    v->can_start = (uint8_t)mp_net_can_start();
    const int up = net_link_state() == NET_L_UP;
    v->link = up ? (uint8_t)net_link_type() : (uint8_t)NET_LINK_NONE;
    v->ip = up ? net_link_ip() : 0;
    v->port = up ? net_link_port() : 0;
    if (np.started) v->reason = (uint8_t)net_play_reason(&np);
    v->match = np.role == NET_ROLE_GUEST && net_play_joined(&np) ? *net_play_match(&np) : (net_match_t){ 0 };
    v->players = (uint8_t)net_play_slots(&np, v->slots);
}

int menu_net_host(menu_t *m) {
    net_player_t me;
    menu_net_me(m, &me);
    const net_match_t match = { 1, (uint8_t)m->mp_map, (uint8_t)m->mp_type, (uint8_t)menu_mp_score(m->mp_score), net_link_ms() | 1u, 0u };   /* filled from verified map bytes before listening */
    menu_net_fresh(m);
    return mp_lobby_open(&lobby, NET_ROLE_HOST, &match, &me, 0, 0, SERIAL_VERBOSE);
}

int menu_net_join(menu_t *m) {
    const uint32_t ip = menu_mp_join_ip(m);
    const uint16_t port = menu_mp_join_port(m);
    if (!ip || !port) return -1;
    net_player_t me;
    menu_net_me(m, &me);
    menu_net_fresh(m);
    return mp_lobby_open(&lobby, NET_ROLE_GUEST, NULL, &me, ip, port, SERIAL_VERBOSE);
}

void menu_net_end(void) { mp_lobby_end(&lobby, NET_R_QUIT, 0); }
void menu_net_leave(void) { mp_lobby_end(&lobby, NET_R_QUIT, 1); }
