/* tests/net_input_test.c (F-NET-SNAPSHOT step 5a): src/net_input.h, the guest's INPUT on the wire and the host taking it. Run by tests/test_net.py (strict, and with the
 * Dreamcast math flags); prints "net_input: 0 failures".
 * Order: quantising (OpenCE's angle / throttle / trigger rounding), the wire round trip, Parity's host checks (bad slot, bad weapon / grenade / zoom, tick replay,
 * tick old), missing ticks (buttons ORed from the history, sticks held), silence, rtt, then a lossy modem stream (every 2nd tick sent, 5 % loss, reorder). */
#include <stdio.h>
#include <math.h>
#include "net_input.h"
#include "net_float_fixture.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b, e) (fabsf((a) - (b)) <= (e))

static net_action_t act(uint16_t flags, float yaw, float pitch, float ti, float tj, float trig) {
    net_action_t a = { flags, NET_INPUT_NONE, NET_INPUT_NONE, NET_INPUT_NONE, yaw, pitch, ti, tj, trig };
    return a;
}

/* guest tick -> wire -> host take, as the match loop does it */
static int send_tick(net_input_guest_t *g, net_input_host_t *h, uint8_t player, uint32_t tick, uint32_t host_time, const net_action_t *a, int32_t host_tick, int deliver) {
    net_input_t in, out;
    uint8_t b[NET_INPUT_BYTES];
    net_input_guest_tick(g, player, tick, host_time, a, &in);
    if (net_input_put(b, &in) != NET_INPUT_BYTES) failures++;
    if (!deliver) return 0;
    if (!net_input_get(&out, b, sizeof b)) return 0;
    return net_input_host_take(h, &out, 1, host_tick);
}

static void test_quantise(void) {
    CHECK(net_angle_pack(0.0f) == 0);
    CHECK(net_angle_pack(NET_INPUT_PI) == 0x8000);
    CHECK(net_angle_pack(2.0f * NET_INPUT_PI) == 0);                 /* a full turn is 0 */
    CHECK(net_angle_pack(-NET_INPUT_PI / 2.0f) == 0xC000);            /* negative wraps into the turn */
    CHECK(NEAR(net_angle_unpack(0x8000, 1), -NET_INPUT_PI, 1e-5f));   /* signed: pi reads as -pi */
    CHECK(NEAR(net_angle_unpack(0x8000, 0), NET_INPUT_PI, 1e-5f));
    for (int i = -40; i <= 40; i++) {                                 /* an angle comes back within a step (2 pi / 65536): half from the rounding, the rest float error */
        const float a = (float)i * 0.157f, pitch = net_angle_unpack(net_angle_pack(a), 1);
        float d = pitch - a;
        while (d > NET_INPUT_PI) d -= 2.0f * NET_INPUT_PI;
        while (d < -NET_INPUT_PI) d += 2.0f * NET_INPUT_PI;
        CHECK(fabsf(d) <= 2.0f * NET_INPUT_PI / 65536.0f);
    }
    net_input_guest_t g; net_input_guest_reset(&g);
    net_input_t in;
    net_action_t a = act(0, 0.0f, 0.0f, 1.5f, -2.0f, 3.0f);           /* out of range: pinned before quantising */
    net_input_guest_tick(&g, 1, 1, NET_INPUT_NO_TIME, &a, &in);
    CHECK(in.throttle_i == 127 && in.throttle_j == -127 && in.trigger == 255);
    a = act(0, 0.0f, 0.0f, 0.5f, -0.5f, 0.5f);                         /* floor(x * 127 + 0.5): 64, -63; floor(127.5 + 0.5) = 128 */
    net_input_guest_tick(&g, 1, 2, NET_INPUT_NO_TIME, &a, &in);
    CHECK(in.throttle_i == 64 && in.throttle_j == -63 && in.trigger == 128);
    a = act(0, 0, 0, 0, 0, 0);
    net_test_float_bits(&a.yaw, 0x7FC00000u); net_test_float_bits(&a.pitch, 0x7F800000u);
    net_test_float_bits(&a.throttle_i, 0x7FC00000u); net_test_float_bits(&a.throttle_j, 0xFF800000u);
    net_test_float_bits(&a.trigger, 0x7FC00000u);
    net_input_guest_tick(&g, 1, 3, NET_INPUT_NO_TIME, &a, &in);
    CHECK(in.throttle_i == 0 && in.throttle_j == 0 && in.trigger == 0 && in.yaw == 0 && in.pitch == 0);
}

static void test_wire(void) {
    net_input_t in = { 1, 2, 1, 0, 0x01020304u, 0xA0B0C0D0u, { 0x1111, 0x2222, 0x3333, 0x4444 }, 0x8001, 0x7FFE, -5, 7, 200 }, out;
    uint8_t b[NET_INPUT_BYTES + 4];
    memset(b, 0xEE, sizeof b);
    CHECK(net_input_put(b, &in) == NET_INPUT_BYTES && NET_INPUT_BYTES == 28);
    CHECK(b[NET_INPUT_BYTES - 1] == 0 && b[NET_INPUT_BYTES] == 0xEE);   /* 28 B exactly, pad zero */
    CHECK(b[4] == 0x04 && b[7] == 0x01);                              /* little-endian */
    CHECK(net_input_get(&out, b, NET_INPUT_BYTES));
    CHECK(memcmp(&in.flags, &out.flags, sizeof in.flags) == 0);
    CHECK(out.player == 1 && out.weapon == 2 && out.grenade == 1 && out.zoom == 0 && out.tick == in.tick && out.host_time == in.host_time);
    CHECK(out.yaw == 0x8001 && out.pitch == 0x7FFE && out.throttle_i == -5 && out.throttle_j == 7 && out.trigger == 200);
    CHECK(!net_input_get(&out, b, NET_INPUT_BYTES - 1));              /* short: dropped */
    CHECK(net_input_get(&out, b, NET_INPUT_BYTES + 4));               /* longer: room for later fields */
}

static void test_host_checks(void) {
    net_input_host_t h; net_input_host_reset(&h);
    net_input_t in = { 0 };
    in.weapon = in.grenade = in.zoom = NET_INPUT_NONE; in.tick = 10; in.host_time = NET_INPUT_NO_TIME;
    in.player = 0;
    CHECK(!net_input_host_take(&h, &in, 1, 100));                     /* the host's own player: not the guest's to drive */
    in.player = 1;
    in.weapon = 4; CHECK(!net_input_host_take(&h, &in, 1, 100));      /* MAXIMUM_WEAPONS_PER_UNIT 4: 0..3 */
    in.weapon = -2; CHECK(!net_input_host_take(&h, &in, 1, 100));
    in.weapon = 3; in.grenade = 2; CHECK(!net_input_host_take(&h, &in, 1, 100));   /* 2 grenade types */
    in.grenade = 1; in.zoom = -3; CHECK(!net_input_host_take(&h, &in, 1, 100));
    in.zoom = 1;
    CHECK(!h.valid);                                                  /* nothing taken by a refused input */
    CHECK(net_input_host_take(&h, &in, 1, 100));
    CHECK(h.current.weapon == 3 && h.current.grenade == 1 && h.current.zoom == 1);
    {   /* zoom 127 passes the check as in OpenCE (PQ:1075-1085 bounds only below): the host bounds it at use (weapons.c:1226), net_input.h says so */
        net_input_host_t z; net_input_host_reset(&z);
        net_input_t big = in; big.zoom = 127;
        CHECK(net_input_valid(&big) && net_input_host_take(&z, &big, 1, 100) && z.current.zoom == 127);
    }
    CHECK(!net_input_host_take(&h, &in, 1, 101));                     /* replay of tick 10: dropped whole */
    in.tick = 9; in.weapon = 0;
    CHECK(!net_input_host_take(&h, &in, 1, 101));                     /* older tick: dropped, nothing changes */
    CHECK(h.current.weapon == 3 && h.received == 100);
    in.tick = 11; in.throttle_i = -128; in.trigger = 255;             /* -128 / 127 pinned to -1 */
    CHECK(net_input_host_take(&h, &in, 1, 101));
    CHECK(h.current.throttle_i == -1.0f && h.current.trigger == 1.0f);
    net_input_host_reset(&h);                                         /* the guest's tick wraps: 0xFFFFFFFE then 1 is 3 ticks on */
    in.tick = 0xFFFFFFFEu; in.flags[0] = 0x0001; CHECK(net_input_host_take(&h, &in, 1, 200));
    net_action_t out; net_input_host_action(&h, 200, &out);
    in.tick = 1; in.flags[0] = 0x0008; in.flags[1] = 0x0004; in.flags[2] = 0x0002; in.flags[3] = 0x0001;
    CHECK(net_input_host_take(&h, &in, 1, 201));
    net_input_host_action(&h, 201, &out);
    CHECK(out.flags == (0x0008 | 0x0004 | 0x0002));                   /* 3 new ticks from the history, 0xFFFFFFFE's not again */
    in.tick = 0xFFFFFFFFu; CHECK(!net_input_host_take(&h, &in, 1, 202));   /* before the wrap: older */
}

static void test_missing_ticks(void) {
    net_input_guest_t g; net_input_guest_reset(&g);
    net_input_host_t h; net_input_host_reset(&h);
    net_action_t out, a;
    a = act(0x0001, 1.0f, 0.1f, 0.5f, 0.0f, 0.0f);
    CHECK(send_tick(&g, &h, 1, 1, NET_INPUT_NO_TIME, &a, 50, 1));
    net_input_host_action(&h, 50, &out);
    CHECK(out.flags == 0x0001 && NEAR(out.throttle_i, 64.0f / 127.0f, 1e-6f));
    a = act(0x0002, 1.0f, 0.1f, 0.5f, 0.0f, 0.0f); send_tick(&g, &h, 1, 2, NET_INPUT_NO_TIME, &a, 51, 0);   /* lost */
    a = act(0x0004, 1.0f, 0.1f, 0.5f, 0.0f, 0.0f); send_tick(&g, &h, 1, 3, NET_INPUT_NO_TIME, &a, 51, 0);   /* lost */
    net_input_host_action(&h, 51, &out);
    CHECK(out.flags == 0x0001 && NEAR(out.throttle_i, 64.0f / 127.0f, 1e-6f));   /* no message: the action held, buttons as last */
    a = act(0x0008, 2.0f, 0.1f, -0.5f, 0.0f, 0.0f);
    CHECK(send_tick(&g, &h, 1, 4, NET_INPUT_NO_TIME, &a, 52, 1));
    net_input_host_action(&h, 52, &out);
    CHECK(out.flags == (0x0008 | 0x0004 | 0x0002));                  /* ticks 2..4 from the history; tick 1's already taken */
    CHECK(NEAR(out.yaw, 2.0f, 1e-3f) && NEAR(out.throttle_i, -63.0f / 127.0f, 1e-6f));
    net_input_host_action(&h, 53, &out);
    CHECK(out.flags == 0x0008);                                       /* pending cleared, the latest buttons held */
    for (uint32_t t = 5; t <= 9; t++) {                               /* ticks 5..8 lost, 9 arrives */
        a = act((uint16_t)(1u << t), 2.0f, 0.1f, 0.0f, 0.0f, 0.0f);
        send_tick(&g, &h, 1, t, NET_INPUT_NO_TIME, &a, 53, t == 9);
    }
    net_input_host_action(&h, 54, &out);
    CHECK(out.flags == ((1u << 9) | (1u << 8) | (1u << 7) | (1u << 6)));   /* a gap of 4: history 4 covers 6..9, tick 5's buttons lost (as OpenCE) */
}

static void test_silence(void) {
    net_input_guest_t g; net_input_guest_reset(&g);
    net_input_host_t h; net_input_host_reset(&h);
    net_action_t out, a = act(0x0010, 1.25f, 0.2f, 1.0f, 1.0f, 1.0f);
    net_input_host_action(&h, 0, &out);
    CHECK(out.flags == 0 && out.trigger == 0.0f && out.weapon == NET_INPUT_NONE);   /* no input yet: idle */
    send_tick(&g, &h, 1, 1, NET_INPUT_NO_TIME, &a, 100, 1);
    net_input_host_action(&h, 110, &out);
    CHECK(out.flags == 0x0010 && out.trigger == 1.0f);                /* 10 ticks: still held (a third of a second) */
    net_input_host_action(&h, 111, &out);
    CHECK(out.flags == 0 && out.trigger == 0.0f && out.throttle_i == 0.0f && out.throttle_j == 0.0f);
    CHECK(NEAR(out.yaw, 1.25f, 1e-3f));                               /* faces where it faced */
    /* The host clock crosses INT32_MAX: the elapsed ticks keep their meaning. */
    h.received = INT32_MAX - 4;
    net_input_host_action(&h, INT32_MIN + 5, &out);
    CHECK(out.flags == 0x0010 && out.trigger == 1.0f);
    net_input_host_action(&h, INT32_MIN + 6, &out);
    CHECK(out.flags == 0 && out.trigger == 0.0f);
}

static void test_rtt(void) {
    net_input_host_t h; net_input_host_reset(&h);
    CHECK(net_input_rtt_ticks(&h) == 0.0f);
    net_input_rtt_sample(&h, 100, NET_INPUT_NO_TIME); CHECK(!h.rtt_valid);
    net_input_rtt_sample(&h, 100, 101); CHECK(!h.rtt_valid);         /* from the future: no sample */
    net_input_rtt_sample(&h, 100, 92); CHECK(h.rtt_avg == 8.0f && h.rtt_dev == 4.0f);   /* first: avg s, dev s / 2 */
    net_input_rtt_sample(&h, 200, 184);                               /* d = 8: avg += 1, dev += (8 - 4) / 4 */
    CHECK(h.rtt_avg == 9.0f && h.rtt_dev == 5.0f);
    net_input_rtt_sample(&h, 500, 0);                                 /* clamped to 60: d = 51 */
    CHECK(NEAR(h.rtt_avg, 9.0f + 51.0f / 8.0f, 1e-5f));
    const float before = h.rtt_avg;
    net_input_rtt_sample(&h, 5, 0x80000000u);                         /* host_time far ahead of the host: no overflow, a negative difference, no sample */
    CHECK(h.rtt_avg == before);
    net_input_host_reset(&h);                                         /* host_time counts from a replayed tick too (NDc:2446-2448), never from another slot */
    net_input_t in = { 0 };
    in.player = 1; in.weapon = in.grenade = in.zoom = NET_INPUT_NONE; in.tick = 5; in.host_time = 90;
    CHECK(net_input_host_take(&h, &in, 1, 100) && h.rtt_avg == 10.0f);
    in.host_time = 96;
    CHECK(!net_input_host_take(&h, &in, 1, 100) && h.rtt_avg == 9.25f);   /* tick 5 again: dropped, but its sample taken: 10 + (4 - 10) / 8 */
    in.player = 0; in.host_time = 0;
    CHECK(!net_input_host_take(&h, &in, 1, 100) && h.rtt_avg == 9.25f);
}

/* modem: the guest sends every 2nd tick (15 Hz), 5 % loss, a reorder now and then; the host must see every button press that its history covers, never a tick twice */
static void test_modem_stream(void) {
    net_input_guest_t g; net_input_guest_reset(&g);
    net_input_host_t h; net_input_host_reset(&h);
    uint32_t rng = 7, seen = 0, pressed = 0, taken = 0;
    uint8_t held[NET_INPUT_BYTES]; int have_held = 0;
    for (uint32_t t = 1; t <= 3000; t++) {
        rng = rng * 1103515245u + 12345u;
        const uint16_t f = (t % 37 == 0) ? 0x0040 : 0;                /* a short press (one tick) every 37 ticks */
        if (f) pressed++;
        net_action_t a = act(f, 0.5f, 0.0f, 0.25f, 0.0f, 0.0f);
        net_input_t in;
        net_input_guest_tick(&g, 1, t, t > 3 ? t - 3 : NET_INPUT_NO_TIME, &a, &in);
        if (t % 2) continue;                                          /* 15 Hz */
        uint8_t b[NET_INPUT_BYTES];
        net_input_put(b, &in);
        const unsigned r = (rng >> 16) % 100;
        if (r < 5) continue;                                          /* lost */
        if (r < 8 && !have_held) { memcpy(held, b, sizeof b); have_held = 1; continue; }   /* late: arrives after the next one */
        net_input_t got;
        net_input_get(&got, b, sizeof b);
        taken += (uint32_t)net_input_host_take(&h, &got, 1, (int32_t)t);
        if (have_held) { net_input_get(&got, held, sizeof held); CHECK(!net_input_host_take(&h, &got, 1, (int32_t)t)); have_held = 0; }   /* older than the last: dropped */
        net_action_t out;
        net_input_host_action(&h, (int32_t)t, &out);
        if (out.flags & 0x0040) seen++;
    }
    CHECK(taken > 1300 && taken < 1500);
    CHECK(seen <= pressed && seen * 100 >= pressed * 90);             /* a lost message at 15 Hz is covered by the next one's history: only a double loss drops a press */
    CHECK(h.rtt_valid && h.rtt_avg >= 3.0f && h.rtt_avg < 4.0f);      /* 3 ticks, a late message's 5 now and then */
}

int main(void) {
    test_quantise();
    test_wire();
    test_host_checks();
    test_missing_ticks();
    test_silence();
    test_rtt();
    test_modem_stream();
    printf("net_input: %d failures\n", failures);
    return failures != 0;
}
