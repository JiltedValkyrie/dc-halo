/* tools/net_pc/net_demo.c: the MULTIPLAYER net code on a PC, two processes over real UDP on localhost (run both with tools/net_pc/net_demo.py, one command).
 * It runs the same headers the Dreamcast runs, unchanged: src/net_play.h (link driver + session), src/net_proto.h (handshake, seq / ack, ping, BYE),
 * src/net_input.h (INPUT), src/net_snap.h (SNAP), over tools/net_pc/net_udp_pc.c in place of src/net/net_kos.c.
 *
 *   net_demo host [seconds]              listens on 5150 (NET_PORT_DEFAULT), takes one guest
 *   net_demo join <a.b.c.d> [seconds]    binds 5151 (NET_PORT_CLIENT), joins the host, plays for [seconds] (default 5), says BYE
 *
 * What it shows: the join (HELLO -> WELCOME), the guest's INPUT every tick (30 Hz), the host's SNAP every tick, ping, the 1 Hz NET traffic row, BYE.
 * Both sides move a point by its action (a stand-in for the game: no level, no physics). The guest checks the host's copy of its own player against its own
 * at the tick SNAP says (predicted_time): the gap it prints is what step 5c (prediction + correction) has to close; nothing corrects it here.
 * Exit 0 when the run passed its checks (printed at the end), 1 otherwise. NET_DEMO_LOSS=<percent> drops that share of every send. */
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
static void sleep_ms(unsigned ms) { struct timespec ts = { 0, (long)ms * 1000000L }; nanosleep(&ts, NULL); }
#endif
#include "net_play.h"
#include "net_input.h"
#include "net_snap.h"

/* waits for the next 33 ms tick on the link clock (a fixed sleep drifts to 20 Hz on Windows' 15.6 ms timer) */
static void tick_wait(uint32_t *next) {
    *next += 33u;
    while ((int32_t)(*next - net_link_ms()) > 0) sleep_ms(1);
    if ((int32_t)(net_link_ms() - *next) > 100) *next = net_link_ms();   /* far behind (a stall): start the beat again, no burst */
}

#define DEMO_BUILD 0x44454D4Fu   /* both ends must agree, as two images of one build do */
#define DEMO_SPEED 2.0f          /* wu a second at full throttle */
#define DEMO_HISTORY 64u         /* guest: its own positions by tick, for the SNAP check */
#define DEMO_JOIN_WAIT_MS 15000u

static void sim(float pos[3], const net_action_t *a) {   /* a point moved by its action, one tick: throttle i forward, j left (OpenCE's throttle) */
    const shz_sincos_t y = shz_sincosf(a->yaw);
    pos[0] += (y.cos * a->throttle_i - y.sin * a->throttle_j) * DEMO_SPEED / 30.0f;
    pos[1] += (y.sin * a->throttle_i + y.cos * a->throttle_j) * DEMO_SPEED / 30.0f;
}

static net_action_t scripted(uint32_t tick, float yaw0) {   /* walk forward, turn slowly, fire a short burst every second */
    net_action_t a;
    memset(&a, 0, sizeof a);
    a.weapon = a.grenade = a.zoom = NET_INPUT_NONE;
    a.yaw = yaw0 + (float)tick * 0.02f;
    a.throttle_i = 1.0f;
    a.trigger = tick % 30u < 5u ? 1.0f : 0.0f;
    a.flags = a.trigger > 0.0f ? (uint16_t)NET_INPUT_FIRE : 0u;
    return a;
}

/* ---- host ------------------------------------------------------------------------------------------------------------------------------------------------- */

typedef struct { net_input_host_t in; int32_t tick; unsigned taken, refused; } host_t;

static void host_data(void *user, int kind, const uint8_t *data, unsigned len) {
    host_t *h = user;
    net_input_t in;
    if (kind != NET_K_INPUT || !net_input_get(&in, data, len)) return;
    if (net_input_host_take(&h->in, &in, 1, h->tick + 1)) h->taken++; else h->refused++;   /* polled before the tick runs: the tick about to run */
}

static int run_host(unsigned seconds) {
    static net_play_t p;
    host_t h;
    memset(&h, 0, sizeof h);
    net_input_host_reset(&h.in);
    const net_match_t match = { 0, 0, 0, 25, 0x12345678u, 0xC0FFEEu };
    net_player_t me = { 0, "HOST" };
    if (net_play_host(&p, DEMO_BUILD, &match, &me, 1) != 0) { printf("host: the link would not open\n"); return 1; }
    float pos[2][3] = { { 0, 0, 0 }, { 5, 0, 0 } };
    uint8_t buf[NET_MAX_PAYLOAD];
    unsigned snaps = 0, joined_ticks = 0;
    int was_joined = 0, ended = 0;
    const uint32_t t0 = net_link_ms();
    uint32_t next = t0;
    for (;;) {
        if (net_play_poll(&p, host_data, &h) == NET_PLAY_LINK_FAILED) { printf("host: link failed, error %d (port %u busy?)\n", net_link_error(), NET_PORT_DEFAULT); break; }
        const int joined = net_play_joined(&p);
        if (was_joined && !joined) { ended = 1; break; }   /* the guest said BYE (or went silent 15 s) */
        if (!joined && net_link_ms() - t0 > DEMO_JOIN_WAIT_MS + seconds * 1000u) break;
        if (joined) {
            if (!was_joined) { net_input_host_reset(&h.in); h.tick = 0; }   /* a new guest: its ticks start over */
            was_joined = 1; joined_ticks++;
            h.tick++;
            const net_action_t mine = scripted((uint32_t)h.tick, 1.5f);
            sim(pos[0], &mine);
            net_action_t guest;
            net_input_host_action(&h.in, h.tick, &guest);
            if (h.in.valid) sim(pos[1], &guest);
            net_snap_player_t pl[2];
            memset(pl, 0, sizeof pl);
            for (int i = 0; i < 2; i++) {
                const net_action_t *a = i ? &guest : &mine;
                pl[i].player = (uint8_t)i; pl[i].flags = NET_SNAP_ALIVE | NET_SNAP_PLACED; pl[i].killer = NET_SNAP_NO_PLAYER;
                memcpy(pl[i].pos, pos[i], sizeof pos[i]);
                pl[i].yaw = a->yaw; pl[i].pitch = a->pitch; pl[i].body = 1.0f; pl[i].shield = 1.0f;   /* our percent / 100 */
                pl[i].weapon = NET_INPUT_NONE; pl[i].buttons = a->flags;
            }
            if (h.in.valid) { pl[1].flags |= NET_SNAP_PREDICTED; pl[1].predicted_time = (uint16_t)h.in.last_tick; }
            const unsigned n = net_snap_put(buf, (uint32_t)h.tick, pl, 2);
            if (net_play_send(&p, NET_K_SNAP, buf, n)) snaps++;
        }
        tick_wait(&next);
    }
    const unsigned guest_ticks = h.in.valid ? (unsigned)h.in.last_tick : 0u;
    const int pass = ended && h.taken > 0 && h.refused == 0 && h.taken * 100u >= guest_ticks * 80u;
    printf("host: %s; %u ticks joined, %u SNAP sent, %u INPUT taken of the guest's %u ticks, %u refused, rtt %.1f ticks\n",
           ended ? "the guest left" : "no guest", joined_ticks, snaps, h.taken, guest_ticks, h.refused, (double)net_input_rtt_ticks(&h.in));
    printf("host: %s\n", pass ? "PASS" : "FAIL");
    net_play_leave(&p, NET_R_QUIT);
    net_link_state();
    return pass ? 0 : 1;
}

/* ---- guest ------------------------------------------------------------------------------------------------------------------------------------------------ */

typedef struct {
    net_snap_guest_t sg;
    float hist[DEMO_HISTORY][3];
    uint32_t tick, host_tick;
    unsigned snaps, entries, checked;
    float gap_max;
} guest_t;

static void guest_data(void *user, int kind, const uint8_t *data, unsigned len) {
    guest_t *g = user;
    uint32_t host_tick;
    const unsigned count = kind == NET_K_SNAP ? net_snap_take(&g->sg, data, len, &host_tick) : 0u;
    if (!count) return;
    g->snaps++; g->host_tick = host_tick;
    for (unsigned i = 0; i < count; i++) {
        net_snap_player_t pl;
        if (!net_snap_get_player(&pl, data, i)) continue;   /* a bad entry: skipped, the rest still used */
        g->entries++;
        if (pl.player != 1 || !(pl.flags & NET_SNAP_PREDICTED)) continue;   /* predicted_time means something only with the flag */
        const uint16_t back = (uint16_t)((uint16_t)g->tick - pl.predicted_time);
        if (back >= DEMO_HISTORY) continue;
        const float *mine = g->hist[(g->tick - back) % DEMO_HISTORY];
        float gap = 0.0f;
        for (int k = 0; k < 2; k++) { const float d = shz_fabsf(mine[k] - pl.pos[k]); if (d > gap) gap = d; }
        if (gap > g->gap_max) g->gap_max = gap;
        g->checked++;
    }
}

static int run_guest(uint32_t host_ip, unsigned seconds) {
    static net_play_t p;
    static guest_t g;
    memset(&g, 0, sizeof g);
    net_snap_guest_reset(&g.sg);
    net_input_guest_t gi;
    net_input_guest_reset(&gi);
    net_player_t me = { 170, "GUEST" };
    if (net_play_join(&p, DEMO_BUILD, &me, host_ip, NET_PORT_DEFAULT, 1) != 0) { printf("guest: the link would not open\n"); return 1; }
    float pos[3] = { 5, 0, 0 };
    uint8_t buf[NET_MAX_PAYLOAD];
    unsigned inputs = 0;
    uint32_t joined_at = 0;
    const uint32_t t0 = net_link_ms();
    uint32_t next = t0;
    for (;;) {
        const int st = net_play_poll(&p, guest_data, &g);
        if (st == NET_PLAY_REFUSED || st == NET_PLAY_NO_ANSWER || st == NET_PLAY_LOST || st == NET_PLAY_LINK_FAILED) break;
        if (net_play_joined(&p)) {
            if (!joined_at) { joined_at = net_link_ms(); printf("guest: joined in %lu ms\n", (unsigned long)(joined_at - t0)); }
            if (net_link_ms() - joined_at >= seconds * 1000u) break;
            g.tick++;
            const net_action_t a = scripted(g.tick, 0.0f);
            sim(pos, &a);
            memcpy(g.hist[g.tick % DEMO_HISTORY], pos, sizeof pos);
            net_input_t in;
            net_input_guest_tick(&gi, 1, g.tick, g.snaps ? g.host_tick : NET_INPUT_NO_TIME, &a, &in);
            if (net_play_send(&p, NET_K_INPUT, buf, net_input_put(buf, &in))) inputs++;
        } else if (net_link_ms() - t0 > DEMO_JOIN_WAIT_MS) break;
        tick_wait(&next);
    }
    const int status = net_play_status(&p, net_link_ms());
    net_play_leave(&p, NET_R_QUIT);   /* BYE x3, then the link closes */
    net_link_state();
    const int pass = joined_at && g.tick > 0 && g.snaps * 100u >= g.tick * 70u && g.checked > 0;
    printf("guest: %s; %lu ticks, %u INPUT sent, %u SNAP taken (%u entries), own player checked %u times, largest gap %.3f wu (no 5c correction yet)\n",
           joined_at ? "played" : status == NET_PLAY_REFUSED ? "refused" : "never joined", (unsigned long)g.tick, inputs, g.snaps, g.entries, g.checked,
           (double)g.gap_max);
    printf("guest: %s\n", pass ? "PASS" : "FAIL");
    return pass ? 0 : 1;
}

static uint32_t parse_ip(const char *s) {
    unsigned a, b, c, d;
    if (sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return 0;
    return a << 24 | b << 16 | c << 8 | d;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);   /* the launcher interleaves both logs as they come */
    if (argc >= 2 && !strcmp(argv[1], "host")) return run_host(argc >= 3 ? (unsigned)atoi(argv[2]) : 5u);
    if (argc >= 3 && !strcmp(argv[1], "join")) {
        const uint32_t ip = parse_ip(argv[2]);
        if (ip) return run_guest(ip, argc >= 4 ? (unsigned)atoi(argv[3]) : 5u);
    }
    printf("usage: net_demo host [seconds] | net_demo join <a.b.c.d> [seconds]\n");
    return 2;
}
