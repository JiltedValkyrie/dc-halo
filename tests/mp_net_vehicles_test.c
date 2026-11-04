/* Vehicles on the wire: codec, pick, smoothing, seats, control. Host only: not gameplay proof. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "mp_net_vehicles.h"
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static int near(float a, float b, float e) { return fabsf(a - b) <= e; }
static mp_nv_entry_t ent(uint8_t p, uint8_t flags) {
    mp_nv_entry_t e; memset(&e, 0, sizeof e); e.placement = p; e.flags = flags;
    e.forward[0] = 1; e.up[2] = 1; e.com[0] = -123.456f; e.com[1] = 77.5f; e.com[2] = 3.25f; e.vel[0] = 0.25f;
    e.seat[1] = 2; e.body = 200; e.turn = -30; e.speed = 40; e.wheel = 9; e.susp[3] = 7;
    return e;
}
static void test_codec(void) {
    uint8_t b[MP_NV_BYTES]; mp_nv_entry_t in[2] = { ent(1, MP_NV_MOVING), ent(40, 0) }; mp_nv_packet_t p;
    const uint64_t live = UINT64_C(1) << 1 | UINT64_C(1) << 40;
    const unsigned n = mp_nv_put(b, live, 0xABCD, in, 2);
    CHECK(n == 11 + 68); CHECK(mp_nv_take(&p, b, n));
    CHECK(p.live == live && p.echo == 0xABCD && p.count == 2 && p.entry[1].placement == 40);
    const mp_nv_entry_t *e = &p.entry[0];
    CHECK(e->flags == MP_NV_MOVING && e->seat[0] == 0 && e->seat[1] == 2 && e->body == 200 && e->turn == -30 && e->speed == 40 && e->wheel == 9 && e->susp[3] == 7);
    CHECK(near(e->com[0], -123.456f, 0.001f) && near(e->com[1], 77.5f, 0.001f) && near(e->vel[0], 0.25f, 0.001f));
    CHECK(near(e->forward[0], 1, 0.003f) && near(e->up[2], 1, 0.003f));
    mp_nv_packet_t keep = p; uint8_t bad[MP_NV_BYTES];
    CHECK(!mp_nv_take(&p, b, n - 1));                                   /* short */
    memcpy(bad, b, n); bad[0] = 4; CHECK(!mp_nv_take(&p, bad, n));      /* count */
    memcpy(bad, b, n); bad[12] = 16; CHECK(!mp_nv_take(&p, bad, n));    /* flags */
    memcpy(bad, b, n); bad[11] = 2; CHECK(!mp_nv_take(&p, bad, n));     /* not live */
    memcpy(bad, b, n); bad[11 + 34] = 1; CHECK(!mp_nv_take(&p, bad, n));/* duplicate */
    memcpy(bad, b, n); bad[13] = 0x22; CHECK(!mp_nv_take(&p, bad, n));  /* same seat */
    memcpy(bad, b, n); memset(bad + 11 + 26, 0, 4); CHECK(!mp_nv_take(&p, bad, n)); /* dead axis */
    CHECK(!memcmp(&p, &keep, sizeof p));                                /* a refusal writes nothing */
    in[0].com[2] = 9000.0f; CHECK(!mp_nv_put(b, live, 0, in, 1));
    CHECK(mp_nv_put(b, 0, 0, in, 0) == MP_NV_HEAD_BYTES);
    CHECK(MP_AUTH_BYTES + MP_NV_BYTES == NET_MAX_PAYLOAD && NET_HDR_BYTES + NET_MAX_PAYLOAD + 28 < 576);
}
static void test_pick(void) {
    static mp_nv_host_t h; uint8_t out[3]; mp_nv_entry_t c[4];
    for (int i = 0; i < 4; i++) { c[i] = ent((uint8_t)i, 0); c[i].seat[1] = 0; }
    /* the first look at a state with sig 0: quiet until a keyframe */
    CHECK(mp_nv_pick(&h, c, 4, 0, 40, out) == 0);
    CHECK(mp_nv_pick(&h, c, 4, 10, 41, out) == 0 && mp_nv_pick(&h, c, 4, 10, 50, out) == 1 && out[0] == 1);
    /* moving goes in every SNAP */
    c[2].flags = MP_NV_MOVING;
    for (int t = 51; t < 60; t++) { CHECK(mp_nv_pick(&h, c, 4, 0, (uint32_t)t, out) == 1 && out[0] == 2); }
    /* a stop repeats, then quiet: the final pose is not lost to one drop */
    c[2].flags = 0; unsigned sent = 0;
    for (int t = 60; t < 80; t++) sent += mp_nv_pick(&h, c, 4, 0, (uint32_t)t, out);
    CHECK(sent == MP_NV_REPEAT);
    /* a seat change repeats; occupied ahead of a moving one */
    c[0].flags = MP_NV_MOVING; c[3].seat[0] = 1;
    CHECK(mp_nv_pick(&h, c, 4, 0, 90, out) == 2 && out[0] == 3 && out[1] == 0);
    /* more than fit: nobody starves */
    uint8_t seen = 0; for (int i = 0; i < 4; i++) { c[i].flags = MP_NV_MOVING; c[i].seat[0] = c[i].seat[1] = 0; }
    for (int t = 0; t < 8; t++) { unsigned g = mp_nv_pick(&h, c, 4, 0, (uint32_t)t, out); CHECK(g == 3); for (unsigned k = 0; k < g; k++) seen |= (uint8_t)(1u << out[k]); }
    CHECK(seen == 15);
}
static void test_smooth(void) {
    mp_nv_track_t t; mp_nv_entry_t e = ent(1, MP_NV_MOVING);
    memset(&t, 0, sizeof t);
    float com[3] = {0, 0, 0}, f[3] = {1, 0, 0}, u[3] = {0, 0, 1}, v[3] = {0, 0, 0};
    CHECK(!mp_nv_smooth(&t, com, f, u, v, 2) && com[0] == 0);     /* nothing yet: stays at its placement */
    mp_nv_track_set(&t, &e);
    CHECK(mp_nv_smooth(&t, com, f, u, v, 1) == 1 && near(com[0], -123.206f, 0.01f));   /* far: a respawn jumps */
    /* easing closes the error along the moving target */
    e.com[0] = com[0] + 1.0f; e.vel[0] = 0.0f; mp_nv_track_set(&t, &e);
    float was = e.com[0] - com[0];
    (void)mp_nv_smooth(&t, com, f, u, v, 4); CHECK(fabsf(e.com[0] - com[0]) < was * 0.5f);
    /* no news: stops dead reckoning instead of running away */
    e.vel[0] = 0.5f; mp_nv_track_set(&t, &e);
    (void)mp_nv_smooth(&t, com, f, u, v, 60);
    CHECK(near(t.com[0], e.com[0] + 0.5f * MP_NV_COAST_TICKS, 0.01f) && v[0] == 0.0f);
    /* axes stay unit through a turn */
    e.forward[0] = 0; e.forward[1] = 1; e.vel[0] = 0; mp_nv_track_set(&t, &e); f[0] = 1; f[1] = 0;
    (void)mp_nv_smooth(&t, com, f, u, v, 3); CHECK(near(f[0]*f[0] + f[1]*f[1] + f[2]*f[2], 1.0f, 0.001f) && f[1] > 0.3f);
}
static void test_snap_take(void) {
    static mp_snapshot_t pose; static mp_authority_t a; uint8_t d[NET_MAX_PAYLOAD]; mp_nv_packet_t t; uint8_t fresh = 0;
    memset(&t, 0, sizeof t); memset(d, 0, sizeof d);
    CHECK(!mp_nv_snap_take(&pose, &a, 1, 2, d, MP_AUTH_BYTES - 1, &t, &fresh));
    d[MP_AUTH_BYTES] = 9;   /* an invalid trailer: refused before the state is even looked at */
    CHECK(!mp_nv_snap_take(&pose, &a, 1, 2, d, MP_AUTH_BYTES + 11, &t, &fresh) && !fresh && !pose.clock.valid);
}
static void test_seats(void) {
    CHECK(mp_nv_seat_step(-1, -1, 0, 0) == MP_NV_SEAT_KEEP);
    CHECK(mp_nv_seat_step(-1, 0, 0, 0) == MP_NV_SEAT_ENTER);
    CHECK(mp_nv_seat_step(-1, 0, 1, 0) == MP_NV_SEAT_KEEP);    /* one body: leaves the other vehicle first */
    CHECK(mp_nv_seat_step(-1, 0, 0, 1) == MP_NV_SEAT_KEEP);    /* the dead do not re-enter from a stale entry */
    CHECK(mp_nv_seat_step(0, 0, 0, 0) == MP_NV_SEAT_KEEP);
    CHECK(mp_nv_seat_step(0, -1, 0, 0) == MP_NV_SEAT_LEAVE);   /* forced exit and refusal alike are the host's word */
    CHECK(mp_nv_seat_step(1, 0, 0, 0) == MP_NV_SEAT_LEAVE);
    uint8_t ph = 1, left = 5;
    mp_nv_seat_tick(&ph, &left, 3); CHECK(ph == 1 && left == 2);
    mp_nv_seat_tick(&ph, &left, 3); CHECK(ph == 0 && !left);
    ph = 2; left = 1; mp_nv_seat_tick(&ph, &left, 4); CHECK(ph == 2 && !left);   /* the exit holds for the host */
    ph = 3; left = 0; mp_nv_seat_tick(&ph, &left, 1); CHECK(ph == 3);
}
/* MORE_TESTS */
int main(void) {
    test_codec(); test_pick();
    test_smooth(); test_snap_take();
    test_seats();
    /* MORE_CALLS */
    puts("mp_net_vehicles ok");
    return 0;
}
