/* tools/net_pc/net_match_sim.c: one console of an N-player match on a PC, over real UDP (tests/test_net_players.py runs several, direct and through tools/net-relay).
 * Real code: src/mp_lobby.h (join, roster, START, load barrier), net_play.h (peers by address and relay channel), mp_authority.h (per-guest SNAP, RULES), mp_input.h.
 * Stand-ins: no level, no physics. A guest's point moves by its own input, a bot's by a formula both sides know, so a wrong slot or a crossed guest shows as a wrong position.
 *
 *   net_match_sim host <humans> <bots> <seconds> <gone> [relay-ip relay-hello-port token]
 *   net_match_sim join <host-ip> <host-port> <name> <seconds> <quit-after-s or 0> [token]
 *
 * SIM_DROP="after,silent" on a guest: at after s into RUN it goes silent for silent s with no BYE. Under the 15 s drop timer that is a stall and it plays on; past it, its session is lost and it joins again with the same lobby.
 * SIM_STALL_OK=1 on a host: a guest's silence is the test, so its share of INPUT is not judged.
 * SIM_NO_LATE=1 on a host: a new console may not join a running match. Final rows "FINAL" hold each console's roster and kills, for the test to compare.
 * <gone>: guests the host expects to leave during the match. NET_PC_PORT_OFFSET keeps consoles on one machine apart (net_udp_pc.c). Exit 0 when the console's checks passed. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
static void sleep_ms(unsigned ms) { Sleep(ms); }
#else
#include <time.h>
static void sleep_ms(unsigned ms) { struct timespec ts = { (time_t)(ms / 1000u), (long)(ms % 1000u) * 1000000L }; nanosleep(&ts, NULL); }
#endif
#include "mp_lobby.h"
#include "mp_input.h"

#define SIM_BUILD 0xD15EA5E1u
#define SIM_CRC 0x12345678u
#define SIM_TICK_MS 33u
#define SIM_WAIT_MS 20000u
#define SIM_RATE 0.1f     /* wu a tick at full throttle */
#define SIM_THROTTLE(slot) ((float)(slot) * 0.25f)   /* each guest walks at its own speed: the others can tell whose position they read */
#define SIM_BOT_X(slot, tick) ((float)(slot) * 10.0f + (float)(tick) * 0.05f)

static const uint8_t HOST_MAGIC[8] = { 'D','C','E','R','L','Y','1',0 }, GUEST_MAGIC[8] = { 'D','C','E','R','L','Y','2',0 };

static int job, job_map;
int mp_data_begin(int map) { job = 1; job_map = map; return 0; }
int mp_data_poll(mp_data_result_t *r) {
    if (!job) return -1;
    job = 0; r->build = SIM_BUILD; r->map_crc = job_map < 0 ? 0u : SIM_CRC; r->error = 0;
    return 1;
}
void mp_data_cancel(void) { job = 0; }

static mp_lobby_t lobby;

static uint32_t parse_ip(const char *s) {
    unsigned a, b, c, d;
    if (sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4) return 0;
    return a << 24 | b << 16 | c << 8 | d;
}
static int hex_token(const char *s, uint8_t out[16]) {
    for (unsigned i = 0; i < 16; i++) { unsigned v; if (sscanf(s + i * 2, "%2x", &v) != 1) return 0; out[i] = (uint8_t)v; }
    return 1;
}
static void relay_hello(const uint8_t magic[8], const uint8_t token[16], uint32_t ip, uint16_t port) {
    uint8_t b[24];
    memcpy(b, magic, 8); memcpy(b + 8, token, 16);
    if (net_link_state() == NET_L_UP) (void)net_link_send(ip, port, b, sizeof b);
}
static void tick_wait(uint32_t *next) {
    *next += SIM_TICK_MS;
    while ((int32_t)(*next - net_link_ms()) > 0) sleep_ms(1);
}

/* ---- host ---- */

typedef struct {
    uint8_t peer, live;
    uint32_t nonce, rules_sig, rules_ms, inputs, refused, tx0, since;
    int rules_sent;
    float x;
    net_input_host_t in;
} host_slot_t;
typedef struct { host_slot_t s[NET_MAX_HUMANS]; unsigned humans; int32_t tick; uint32_t seed, life; } host_t;

static void host_data(void *user, int kind, const uint8_t *data, unsigned len) {
    host_t *h = user;
    if (kind != NET_K_INPUT) return;
    for (unsigned s = 1; s < h->humans; s++) {
        host_slot_t *o = &h->s[s];
        if (!o->live || o->peer != lobby.play.rx_from) continue;
        if (mp_input_take(&o->in, NET_PROTO, o->nonce, h->seed, h->life, data, len, h->tick, NULL)) o->inputs++;
        else o->refused++;
        return;
    }
}

static int run_host(unsigned humans, unsigned bots, unsigned seconds, unsigned gone, uint32_t relay_ip, uint16_t relay_port, const uint8_t *token) {
    static host_t h;
    net_match_t match = { 1, 0, 0, 15, 1, 0 };
    net_player_t me = { 0, "HOST" };
    h.humans = humans;
    if (mp_lobby_open(&lobby, NET_ROLE_HOST, &match, &me, 0, 0, 0) != 0) { printf("host: lobby would not open\n"); return 1; }
    lobby.bots_wanted = (uint8_t)bots;
    lobby.late_wanted = !getenv("SIM_NO_LATE");
    const uint32_t t0 = net_link_ms();
    uint32_t next = t0, hello_at = t0;
    /* the lobby, then START, then the load barrier */
    int started = 0, loaded_done = 0;
    uint32_t loaded_at = 0;
    while (mp_lobby_phase(&lobby) != NET_PRE_RUN) {
        mp_lobby_poll(&lobby, host_data, &h);
        if (token && (int32_t)(net_link_ms() - hello_at) >= 0) { relay_hello(HOST_MAGIC, token, relay_ip, relay_port); hello_at = net_link_ms() + 10000u; }
        if (!started && net_play_guests(&lobby.play) == humans - 1u && mp_lobby_can_start(&lobby)) {
            if (!mp_lobby_start(&lobby)) { printf("host: START refused\n"); return 1; }
            started = 1;
            printf("host: START with %u humans, %u bots, capacity %u, flags %u\n", (unsigned)lobby.roster.humans, (unsigned)lobby.roster.bots, (unsigned)lobby.roster.capacity, (unsigned)lobby.roster.flags);
        }
        if (started && !lobby.host_load_taken && mp_lobby_take_load(&lobby)) loaded_at = net_link_ms() + 300u;
        if (loaded_at && !loaded_done && (int32_t)(net_link_ms() - loaded_at) >= 0) loaded_done = mp_lobby_loaded(&lobby);
        if (net_link_ms() - t0 > SIM_WAIT_MS) { printf("host: FAIL no match in time, guests %u, phase %d\n", net_play_guests(&lobby.play), mp_lobby_phase(&lobby)); return 1; }
        tick_wait(&next);
    }
    unsigned n = (unsigned)lobby.roster.humans + lobby.roster.bots;
    if (lobby.roster.humans != humans || n > NET_MAX_PLAYERS) { printf("host: FAIL roster %u\n", (unsigned)lobby.roster.humans); return 1; }
    h.seed = lobby.play.peer[lobby.slot_peer[1]].match.seed;
    h.life = 1;
    for (unsigned s = 1; s < humans; s++) {
        host_slot_t *o = &h.s[s];
        o->peer = lobby.slot_peer[s]; o->live = 1; o->nonce = lobby.play.peer[o->peer].peer_nonce; o->x = (float)s;
        o->tx0 = lobby.play.peer[o->peer].tx_bytes;
        net_input_host_reset(&o->in);
    }
    static mp_authority_t a;
    static net_snap_player_t pose[NET_MAX_PLAYERS];
    for (unsigned p = 0; p < NET_MAX_PLAYERS; p++) {
        a.player[p].life = 1; a.player[p].speed = 1.0f; a.player[p].team = (uint8_t)p; a.player[p].zoom = -1;
        a.player[p].weapon[0].kind = a.player[p].weapon[1].kind = WPN_TYPES;
    }
    uint8_t out[NET_MAX_PAYLOAD];
    const uint32_t run0 = net_link_ms();
    unsigned left = 0, snaps = 0, seen_version = lobby.roster.version;
    static uint16_t kills[NET_MAX_PLAYERS];
    while (net_link_ms() - run0 < seconds * 1000u) {
        mp_lobby_poll(&lobby, host_data, &h);
        if (lobby.roster.version != seen_version) {   /* what the level does on a seat: mp_level_roster_follow */
            seen_version = lobby.roster.version; humans = lobby.roster.humans; h.humans = humans; n = humans + (unsigned)lobby.roster.bots;
            for (unsigned s = 1; s < humans; s++) {
                const net_slot_t *q = &lobby.play.slot[s - 1u];
                host_slot_t *o = &h.s[s];
                if (q->state != NET_SLOT_LIVE || o->nonce == q->nonce) continue;
                if (q->fresh) kills[s] = 0;
                printf("host: slot %u %s, kills %u, %u humans %u bots\n", s, q->fresh ? "new" : "back", (unsigned)kills[s], humans, (unsigned)lobby.roster.bots);
                o->peer = q->peer; o->live = 1; o->nonce = q->nonce; o->x = (float)s; o->inputs = 0; o->since = (uint32_t)h.tick;
                o->rules_sent = 0; o->tx0 = lobby.play.peer[o->peer].tx_bytes;
                net_input_host_reset(&o->in);
            }
        }
        if (token && (int32_t)(net_link_ms() - hello_at) >= 0) { relay_hello(HOST_MAGIC, token, relay_ip, relay_port); hello_at = net_link_ms() + 10000u; }
        h.tick++;
        a.in_game = 0; a.rules_tick = h.tick;
        for (unsigned p = 0; p < n; p++) {
            net_snap_player_t *e = &pose[p];
            memset(e, 0, sizeof *e);
            e->player = (uint8_t)p; e->killer = NET_SNAP_NO_PLAYER; e->weapon = NET_INPUT_NONE; e->kind = NET_SNAP_NO_KIND;
            if (p && p < humans) {
                host_slot_t *o = &h.s[p];
                const net_session_t *peer = &lobby.play.peer[o->peer];
                if (o->live && (peer->state != NET_S_JOINED || peer->peer_nonce != o->nonce)) { o->live = 0; left++; printf("host: slot %u left at tick %d\n", p, (int)h.tick); }
                if (!o->live) { e->unit_flags = NET_SNAP_UNIT_GONE; continue; }
                net_action_t action;
                net_input_host_action(&o->in, h.tick, &action);
                if (o->in.valid) o->x += action.throttle_i * SIM_RATE;
                e->pos[0] = o->x;
            } else {
                e->pos[0] = p ? SIM_BOT_X(p, h.tick) : 0.0f;
            }
            e->pos[1] = (float)p; e->flags = NET_SNAP_ALIVE | NET_SNAP_PLACED; e->body = 1.0f; e->shield = 1.0f;
            a.in_game |= (uint8_t)(1u << p);
            if (!(h.tick % 30)) kills[p]++;
            a.player[p].kills = kills[p]; a.player[p].score = kills[p];
        }
        for (unsigned s = 1; s < humans; s++) {
            host_slot_t *o = &h.s[s];
            if (!o->live) continue;
            const uint32_t tag = mp_authority_tag(o->nonce, h.seed);
            const unsigned len = mp_authority_put(out, (uint32_t)h.tick, pose, n, &a, s, tag);
            if (len && net_play_send_to(&lobby.play, o->peer, NET_K_SNAP, out, len)) snaps++;
            const unsigned rules = mp_rules_put(out, &a, n, (uint32_t)h.tick, tag);
            const uint32_t sig = mp_rules_sig(out, rules), now = net_link_ms();
            if (mp_rules_due(o->rules_sent, o->rules_sig, sig, o->rules_ms, now, 0) && net_play_send_to(&lobby.play, o->peer, NET_K_RULES, out, rules)) {
                o->rules_sent = 1; o->rules_sig = sig; o->rules_ms = now;
            }
        }
        tick_wait(&next);
    }
    const float secs = (float)(net_link_ms() - run0) / 1000.0f;
    int pass = left == gone && snaps > 0;
    for (unsigned s = 1; s < humans; s++) {
        const host_slot_t *o = &h.s[s];
        const unsigned tx = lobby.play.peer[o->peer].tx_bytes - o->tx0;
        printf("host: slot %u %s, %u INPUT taken of %d ticks, %u refused, x %.1f, %.0f B/s to it (packets, no UDP/IP)\n", s, o->live ? "here" : "left", o->inputs, (int)h.tick, o->refused, (double)o->x, o->live ? (double)tx / (double)secs : 0.0);
        if (o->refused || (o->live && !getenv("SIM_STALL_OK") && o->inputs * 100u < ((unsigned)h.tick - o->since) * 60u)) pass = 0;
    }
    printf("FINAL host humans %u bots %u kills", humans, (unsigned)lobby.roster.bots);
    for (unsigned p = 0; p < humans; p++) printf(" %u", (unsigned)kills[p]);
    printf("\n");
    printf("host: %u players, %u SNAP, %u left, %s\n", n, snaps, left, pass ? "PASS" : "FAIL");
    mp_lobby_end(&lobby, NET_R_QUIT, 1);
    net_link_state();
    return pass ? 0 : 1;
}

/* ---- guest ---- */

typedef struct {
    unsigned me, n, humans, snaps, rules, bad_bot, bad_own, bad_rules, gone, lists;
    uint32_t nonce, seed, tag, host_tick;
    float first_x[NET_MAX_PLAYERS], last_x[NET_MAX_PLAYERS];
    uint32_t first_tick[NET_MAX_PLAYERS], last_tick[NET_MAX_PLAYERS];
    mp_snapshot_t snap;
    mp_authority_t auth;
} guest_t;

static void guest_data(void *user, int kind, const uint8_t *data, unsigned len) {
    guest_t *g = user;
    if (kind == NET_K_RULES) {
        if (len < 10u || data[9] != g->n) return;   /* a new list on its way */
        if (!mp_rules_take(&g->auth, g->n, g->tag, data, len)) { g->bad_rules++; return; }
        g->rules++;
        for (unsigned p = 0; p < g->n; p++) if (g->auth.player[p].team != p) g->bad_rules++;
        return;
    }
    if (kind != NET_K_SNAP) return;
    if (!mp_authority_take(&g->snap, &g->auth, g->me, g->n, g->tag, data, len)) return;   /* an older or repeated tick */
    g->snaps++;
    const uint32_t tick = (uint32_t)g->snap.clock.tick;
    g->host_tick = tick;
    if (g->snap.wire[g->me].player != g->me) g->bad_own++;
    for (unsigned p = 0; p < g->n; p++) {
        const net_snap_player_t *e = &g->snap.wire[p];
        if (e->unit_flags & NET_SNAP_UNIT_GONE) { g->gone |= 1u << p; continue; }
        if (!(e->flags & NET_SNAP_ALIVE) || shz_fabsf(e->pos[1] - (float)p) > 0.02f) { if (p == g->me) g->bad_own++; else g->bad_bot++; continue; }
        if (p >= g->humans && shz_fabsf(e->pos[0] - SIM_BOT_X(p, tick)) > 0.02f) g->bad_bot++;
        if (!g->first_tick[p]) { g->first_tick[p] = tick; g->first_x[p] = e->pos[0]; }
        g->last_tick[p] = tick; g->last_x[p] = e->pos[0];
    }
}

static int run_guest(uint32_t host_ip, uint16_t host_port, const char *name, unsigned seconds, unsigned quit_after, const uint8_t *token) {
    static guest_t g;
    net_player_t me = { 0, "" };
    snprintf(me.name, sizeof me.name, "%s", name);
    if (mp_lobby_open(&lobby, NET_ROLE_GUEST, NULL, &me, host_ip, host_port, 0) != 0) { printf("guest %s: lobby would not open\n", name); return 1; }
    const uint32_t t0 = net_link_ms();
    uint32_t next = t0, hello_at = t0, loaded_at = 0, run0 = 0, tick = 0;
    int loaded_done = 0, refused = 0;
    unsigned drop_after = 0, drop_silent = 0, seen_version = 0, rejoined = 0;
    if (getenv("SIM_DROP")) sscanf(getenv("SIM_DROP"), "%u,%u", &drop_after, &drop_silent);
    uint8_t rejoin_token = 0;
    net_input_guest_t gi;
    net_input_guest_reset(&gi);
    uint8_t out[NET_MAX_PAYLOAD];
    for (;;) {
        const int st = mp_lobby_poll(&lobby, guest_data, &g);
        if (lobby.game[0].phase == NET_PRE_READY) mp_lobby_set_ready(&lobby, 1);   /* F-LOBBY16 (v8): START needs the guest's READY; the sim player says it at once */
        if (st == NET_PLAY_REFUSED) refused = 1;
        if (st == NET_PLAY_LOST && rejoin_token) {   /* the player picks the same match from the list */
            printf("guest %s: session lost, joining again\n", name);
            rejoin_token = 0; rejoined = 1;
            mp_lobby_end(&lobby, NET_R_QUIT, 0);
            if (mp_lobby_open(&lobby, NET_ROLE_GUEST, NULL, &me, host_ip, host_port, 0) != 0) { printf("guest %s: lobby would not reopen\n", name); return 1; }
            memset(&g.snap, 0, sizeof g.snap); memset(&g.auth, 0, sizeof g.auth); memset(g.first_tick, 0, sizeof g.first_tick); g.snaps = 0; g.rules = 0;
            loaded_at = 0; loaded_done = 0; run0 = 0; seen_version = 0; tick = 0; net_input_guest_reset(&gi);
            tick_wait(&next); next = net_link_ms();
            continue;
        }
        if (st == NET_PLAY_REFUSED || st == NET_PLAY_NO_ANSWER || st == NET_PLAY_LOST || st == NET_PLAY_LINK_FAILED || (run0 && st == NET_PLAY_ENDED)) break;
        if (token && !net_play_joined(&lobby.play) && (int32_t)(net_link_ms() - hello_at) >= 0) { relay_hello(GUEST_MAGIC, token, host_ip, host_port); hello_at = net_link_ms() + 200u; }
        if (!lobby.game[0].load_taken && mp_lobby_take_load(&lobby)) {
            g.me = lobby.roster.you; g.humans = lobby.roster.humans; g.n = g.humans + lobby.roster.bots;
            g.nonce = lobby.play.s.nonce; g.seed = lobby.play.s.match.seed; g.tag = mp_authority_tag(g.nonce, g.seed);
            lobby.last_nonce = g.nonce; seen_version = lobby.roster.version;
            printf("guest %s: load, slot %u of %u humans + %u bots, capacity %u\n", name, g.me, g.humans, (unsigned)lobby.roster.bots, (unsigned)lobby.roster.capacity);
            loaded_at = net_link_ms() + 200u + g.me * 150u;   /* the load barrier waits for the slowest */
        }
        if (loaded_at && !loaded_done && (int32_t)(net_link_ms() - loaded_at) >= 0) loaded_done = mp_lobby_loaded(&lobby);
        if (lobby.game[0].phase == NET_PRE_RUN) {
            if (!run0) run0 = net_link_ms();
            if (lobby.roster.version != seen_version) {   /* what the level does: mp_level_roster_follow */
                g.lists++;   /* a same-size SNAP can pass the list by a few ticks: a body seat changes hands */
                seen_version = lobby.roster.version; g.me = lobby.roster.you; g.humans = lobby.roster.humans; g.n = g.humans + lobby.roster.bots;
                memset(g.first_tick, 0, sizeof g.first_tick);
                printf("guest %s: new list, slot %u of %u humans + %u bots\n", name, g.me, g.humans, (unsigned)lobby.roster.bots);
            }
            if (drop_silent && net_link_ms() - run0 >= drop_after * 1000u) {
                const unsigned silent = drop_silent;
                drop_silent = 0;
                rejoin_token = silent * 1000u >= NET_DROP_MS;
                printf("guest %s: silent %u s, %u SNAP so far\n", name, silent, g.snaps);
                sleep_ms(silent * 1000u); next = net_link_ms();
                { static uint8_t gone_rx[NET_MAX_PACKET + 1]; uint32_t ip; uint16_t port; while (net_link_recv(gone_rx, sizeof gone_rx, &ip, &port) > 0) {} }   /* a line that was down carried nothing: a PC socket would have queued it */
                memset(g.first_tick, 0, sizeof g.first_tick);
                continue;
            }
            net_action_t a = { .weapon = -1, .grenade = -1, .zoom = -1 };
            a.throttle_i = SIM_THROTTLE(g.me);
            net_input_t in;
            tick++;
            net_input_guest_tick(&gi, 1, tick, g.snaps ? g.host_tick : NET_INPUT_NO_TIME, &a, &in);
            const unsigned len = mp_input_put(out, NET_PROTO, &in, g.nonce, g.seed, 1u, NULL);
            net_play_send(&lobby.play, NET_K_INPUT, out, len);
            if (g.snaps) net_pregame_playing(&lobby.game[0]);
            if (quit_after && net_link_ms() - run0 >= quit_after * 1000u) { mp_lobby_end(&lobby, NET_R_QUIT, 1); net_link_state(); printf("guest %s: left on purpose, %u SNAP, PASS\n", name, g.snaps); return g.snaps ? 0 : 1; }
            if (net_link_ms() - run0 >= (seconds + 15u) * 1000u) break;
        } else if (!rejoined && net_link_ms() - t0 > SIM_WAIT_MS) break;
        tick_wait(&next);
    }
    if (refused && !g.n) { printf("guest %s: refused reason %d\n", name, net_play_reason(&lobby.play)); mp_lobby_end(&lobby, NET_R_QUIT, 1); net_link_state(); return 3; }
    int pass = run0 && g.snaps && g.rules && g.bad_bot <= g.lists * 4u && !g.bad_own && !g.bad_rules;
    /* every other guest walks at its own rate: this proves input reached the right body and the right body reached here */
    for (unsigned p = 1; p < g.humans; p++) {
        if (!g.last_tick[p] || g.last_tick[p] <= g.first_tick[p] || (g.gone >> p & 1u)) continue;
        const float rate = (g.last_x[p] - g.first_x[p]) / (float)(g.last_tick[p] - g.first_tick[p]);
        const float want = SIM_THROTTLE(p) * SIM_RATE;
        printf("guest %s: slot %u walks %.4f wu/tick, wanted %.4f\n", name, p, (double)rate, (double)want);
        if (shz_fabsf(rate - want) > want * 0.35f) pass = 0;
    }
    printf("guest %s: slot %u, %u SNAP, %u RULES, bad bots %u own %u rules %u, gone mask %02x, in_game %02x, %s\n", name, g.me, g.snaps, g.rules, g.bad_bot, g.bad_own, g.bad_rules, g.gone, (unsigned)g.auth.in_game, pass ? "PASS" : "FAIL");
    printf("GONE %02x\n", g.gone);
    printf("FINAL %s humans %u bots %u slot %u kills", name, g.humans, (unsigned)lobby.roster.bots, g.me);
    for (unsigned p = 0; p < g.humans; p++) printf(" %u", (unsigned)g.auth.player[p].kills);
    printf("\n");
    mp_lobby_end(&lobby, NET_R_QUIT, 1);
    net_link_state();
    return pass ? 0 : 1;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    uint8_t token[16];
    if (argc >= 6 && !strcmp(argv[1], "host")) {
        const int relayed = argc >= 9 && hex_token(argv[8], token);
        return run_host((unsigned)atoi(argv[2]), (unsigned)atoi(argv[3]), (unsigned)atoi(argv[4]), (unsigned)atoi(argv[5]),
                        relayed ? parse_ip(argv[6]) : 0u, relayed ? (uint16_t)atoi(argv[7]) : 0u, relayed ? token : NULL);
    }
    if (argc >= 7 && !strcmp(argv[1], "join")) {
        const int relayed = argc >= 8 && hex_token(argv[7], token);
        return run_guest(parse_ip(argv[2]), (uint16_t)atoi(argv[3]), argv[4], (unsigned)atoi(argv[5]), (unsigned)atoi(argv[6]), relayed ? token : NULL);
    }
    printf("usage: net_match_sim host <humans> <bots> <seconds> <gone> [relay-ip port token] | join <ip> <port> <name> <seconds> <quit-after-s> [token]\n");
    return 2;
}
