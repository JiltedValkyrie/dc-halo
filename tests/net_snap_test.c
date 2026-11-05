/* tests/net_snap_test.c (F-NET-SNAPSHOT step 5b): src/net_snap.h, the host's SNAP on the wire and the guest taking it. Run by tests/test_net.py (strict, and with the
 * Dreamcast math flags); prints "net_snap: 0 failures".
 * Order: OpenCE's packing (vector clamp, vitality fraction x 16384, camouflage of 255), the wire round trip (2 players = 78 B), the guest's tick rule (newest only,
 * wrap), the guest's checks (player, killer, position finite and in bound, weapon), then a lossy reordered 10 Hz stream. */
#include <stdio.h>
#include <math.h>
#include <float.h>
#include "net_snap.h"
#include "net_float_fixture.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b, e) (fabsf((a) - (b)) <= (e))

static net_snap_player_t mk(uint8_t player) {
    net_snap_player_t p;
    memset(&p, 0, sizeof p);
    p.player = player; p.flags = NET_SNAP_ALIVE | NET_SNAP_PLACED; p.killer = NET_SNAP_NO_PLAYER; p.weapon = NET_INPUT_NONE;
    p.pos[0] = 12.5f; p.pos[1] = -3.25f; p.pos[2] = 0.75f;
    p.vel[0] = 0.1f; p.vel[1] = -0.05f; p.vel[2] = 0.0f;
    p.yaw = 1.0f; p.pitch = -0.3f; p.body = 1.0f; p.shield = 1.0f;
    return p;
}

static void test_packing(void) {
    CHECK(NET_SNAP_ALIVE == 1 && NET_SNAP_PREDICTED == 128 && NET_SNAP_SHIELD_DEPLETED == 16);   /* OpenCE's bit order (NDc:207-224) */
    CHECK(net_snap_vitality_pack(1.0f) == 16384);
    CHECK(net_snap_vitality_pack(3.0f) == 49152);                    /* overshield 300 % */
    CHECK(net_snap_vitality_pack(5.0f) == 65535 && net_snap_vitality_pack(-1.0f) == 0);
    CHECK(net_snap_part_pack(0.1f, NET_SNAP_VELOCITY_SCALE) == 102);  /* floor(102.4 + 0.5) */
    CHECK(net_snap_part_pack(-0.05f, NET_SNAP_VELOCITY_SCALE) == -51); /* floor(-51.2 + 0.5) */
    CHECK(net_snap_part_pack(100.0f, NET_SNAP_VELOCITY_SCALE) == 32767 && net_snap_part_pack(-100.0f, NET_SNAP_VELOCITY_SCALE) == -32767);
    CHECK(net_snap_part_pack(FLT_MAX, NET_SNAP_VELOCITY_SCALE) == 32767);
    CHECK(net_snap_part_pack(-FLT_MAX, NET_SNAP_VELOCITY_SCALE) == -32767);
    CHECK(net_snap_vitality_pack(FLT_MAX) == 65535);
}

static void test_wire(void) {
    net_snap_player_t pl[2] = { mk(0), mk(1) }, got;
    pl[1].flags = NET_SNAP_FRIENDLY_FIRE; pl[1].killer = 0;           /* dead, a team mate's kill */
    pl[0].weapon = 2; pl[0].buttons = 0xBEEF; pl[0].predicted_time = 0x1234; pl[0].camo = 0.5f; pl[0].unit_flags = NET_SNAP_CAMOUFLAGED;
    pl[0].shield = 2.5f; pl[0].body = 0.4f;
    uint8_t b[NET_MAX_PAYLOAD + 1];
    memset(b, 0xEE, sizeof b);
    const unsigned n = net_snap_put(b, 0x01020304u, pl, 2);
    CHECK(n == 78 && b[n] == 0xEE);                                   /* 4 + 2 x 37 */
    CHECK(b[0] == 0x04 && b[3] == 0x01 && b[4 + 36] == 0);            /* little-endian tick, pad zero */
    net_snap_guest_t g; net_snap_guest_reset(&g);
    uint32_t tick = 0;
    CHECK(net_snap_take(&g, b, n, &tick) == 2 && tick == 0x01020304u);
    CHECK(net_snap_get_player(&got, b, 0));
    CHECK(got.player == 0 && got.flags == (NET_SNAP_ALIVE | NET_SNAP_PLACED) && got.killer == NET_SNAP_NO_PLAYER && got.unit_flags == NET_SNAP_CAMOUFLAGED);
    CHECK(got.pos[0] == 12.5f && got.pos[1] == -3.25f && got.pos[2] == 0.75f);   /* floats exact */
    CHECK(NEAR(got.vel[0], 0.1f, 0.5f / NET_SNAP_VELOCITY_SCALE) && NEAR(got.vel[1], -0.05f, 0.5f / NET_SNAP_VELOCITY_SCALE) && got.vel[2] == 0.0f);
    CHECK(NEAR(got.yaw, 1.0f, 1e-4f) && NEAR(got.pitch, -0.3f, 1e-4f));
    CHECK(NEAR(got.body, 0.4f, 0.5f / NET_SNAP_VITALITY_SCALE) && NEAR(got.shield, 2.5f, 0.5f / NET_SNAP_VITALITY_SCALE));
    CHECK(got.weapon == 2 && got.buttons == 0xBEEF && got.predicted_time == 0x1234);
    CHECK(NEAR(got.camo, 128.0f / 255.0f, 1e-6f));                    /* floor(127.5 + 0.5) */
    CHECK(net_snap_get_player(&got, b, 1));
    CHECK(got.player == 1 && got.killer == 0 && got.flags == NET_SNAP_FRIENDLY_FIRE);
    net_snap_player_t many[NET_SNAP_MAX_ENTRIES + 1];
    for (unsigned i = 0; i <= NET_SNAP_MAX_ENTRIES; i++) many[i] = mk(0);
    CHECK(net_snap_put(b, 1, many, NET_SNAP_MAX_ENTRIES) == NET_SNAP_HEAD_BYTES + NET_SNAP_PLAYER_BYTES * NET_SNAP_MAX_ENTRIES &&
          NET_SNAP_HEAD_BYTES + NET_SNAP_PLAYER_BYTES * NET_SNAP_MAX_ENTRIES <= NET_MAX_PAYLOAD);
    CHECK(net_snap_put(b, 1, many, NET_SNAP_MAX_ENTRIES + 1) == 0);   /* more than a packet: refused */
}

static void test_take(void) {
    net_snap_player_t pl[2] = { mk(0), mk(1) };
    uint8_t b[NET_MAX_PAYLOAD];
    net_snap_guest_t g; net_snap_guest_reset(&g);
    uint32_t tick = 0;
    unsigned n = net_snap_put(b, 100, pl, 2);
    CHECK(net_snap_take(&g, b, 3, &tick) == 0);                       /* short */
    CHECK(net_snap_take(&g, b, n - 1, &tick) == 0);                   /* not whole entries */
    CHECK(net_snap_take(&g, b, 4, &tick) == 0 && !g.valid);          /* no players: dropped, the tick not taken */
    net_snap_guest_reset(&g);
    CHECK(net_snap_take(&g, b, n, &tick) == 2 && tick == 100);
    CHECK(net_snap_take(&g, b, n, &tick) == 0);                       /* repeated */
    n = net_snap_put(b, 99, pl, 2);
    CHECK(net_snap_take(&g, b, n, &tick) == 0 && g.tick == 100);      /* older */
    g.tick = 0xFFFFFFFEu;
    n = net_snap_put(b, 2, pl, 2);
    CHECK(net_snap_take(&g, b, n, &tick) == 2 && tick == 2);          /* across the wrap */
}

static void test_checks(void) {
    uint8_t b[NET_MAX_PAYLOAD];
    net_snap_player_t p = mk(0), got;
    p.player = NET_MAX_PLAYERS; net_snap_put(b, 1, &p, 1); CHECK(!net_snap_get_player(&got, b, 0));
    p = mk(1); p.killer = NET_MAX_PLAYERS; net_snap_put(b, 1, &p, 1); CHECK(!net_snap_get_player(&got, b, 0));
    p = mk(1); net_snap_put(b, 1, &p, 1); net_put32(b + 12, 0x7FC00000u); CHECK(!net_snap_get_player(&got, b, 0));
    p = mk(1); net_snap_put(b, 1, &p, 1); net_put32(b + 16, 0x7F800000u); CHECK(!net_snap_get_player(&got, b, 0));
    p = mk(1); p.pos[0] = -40000.0f; net_snap_put(b, 1, &p, 1); CHECK(!net_snap_get_player(&got, b, 0));   /* UNIT_WORLD_BOUND 32768 */
    p = mk(1); p.pos[0] = 32768.0f; net_snap_put(b, 1, &p, 1); CHECK(net_snap_get_player(&got, b, 0));    /* on the bound: fine */
    p = mk(1); p.weapon = 4; net_snap_put(b, 1, &p, 1); CHECK(!net_snap_get_player(&got, b, 0));
    p = mk(1); p.weapon = 3; net_snap_put(b, 1, &p, 1); CHECK(net_snap_get_player(&got, b, 0));
    p = mk(1); p.weapon = -2; net_snap_put(b, 1, &p, 1); CHECK(!net_snap_get_player(&got, b, 0));
    p = mk(1);                                                        /* a NaN or infinity from the host packs as 0: velocity, body, camouflage, yaw */
    net_test_float_bits(&p.vel[0], 0x7FC00000u); net_test_float_bits(&p.body, 0x7FC00000u);
    net_test_float_bits(&p.camo, 0x7FC00000u); net_test_float_bits(&p.yaw, 0x7FC00000u);
    net_test_float_bits(&p.vel[1], 0x7F800000u);
    net_snap_put(b, 1, &p, 1);
    CHECK(net_snap_get_player(&got, b, 0));
    CHECK(got.vel[0] == 0.0f && got.vel[1] == 0.0f && got.body == 0.0f && got.camo == 0.0f && got.yaw == 0.0f);
}

/* modem: the host sends every 3rd tick (10 Hz), 5 % loss, a late one now and then: the guest takes each tick at most once, in order */
static void test_stream(void) {
    net_snap_guest_t g; net_snap_guest_reset(&g);
    net_snap_player_t pl[2] = { mk(0), mk(1) };
    uint8_t b[NET_MAX_PAYLOAD], held[NET_MAX_PAYLOAD];
    unsigned held_n = 0, taken = 0, older = 0;
    uint32_t rng = 11, last = 0, tick;
    for (uint32_t t = 3; t <= 9000; t += 3) {
        rng = rng * 1103515245u + 12345u;
        pl[0].pos[0] = (float)t * 0.01f;
        const unsigned n = net_snap_put(b, t, pl, 2), r = (rng >> 16) % 100;
        if (r < 5) continue;                                          /* r < 5: lost; 5..7: late, after the next one */
        if (r < 8 && !held_n) { memcpy(held, b, n); held_n = n; continue; }
        if (net_snap_take(&g, b, n, &tick)) { CHECK(tick > last); last = tick; taken++; }
        if (held_n) { if (!net_snap_take(&g, held, held_n, &tick)) older++; held_n = 0; }
    }
    CHECK(taken > 2700 && taken < 2900 && older > 50);               /* 3000 sends, 5 % lost: about 2850; 3 % late, each one older */
}

int main(void) {
    test_packing();
    test_wire();
    test_take();
    test_checks();
    test_stream();
    printf("net_snap: %d failures\n", failures);
    return failures != 0;
}
