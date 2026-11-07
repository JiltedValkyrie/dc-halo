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
    e.rider[0] = 2; e.body = 200; e.turn = -30; e.speed = 40; e.wheel = 9; e.susp[3] = 7;
    return e;
}
static void test_codec(void) {
    uint8_t b[MP_NV_BYTES]; mp_nv_entry_t in[2] = { ent(1, MP_NV_MOVING), ent(40, 0) }; mp_nv_packet_t p;
    const uint64_t live = UINT64_C(1) << 1 | UINT64_C(1) << 40;
    const unsigned n = mp_nv_put(b, live, 0xABCD, in, 2);
    CHECK(n == 11 + 72); CHECK(mp_nv_take(&p, b, n));
    CHECK(p.live == live && p.echo == 0xABCD && p.count == 2 && p.entry[1].placement == 40);
    const mp_nv_entry_t *e = &p.entry[0];
    CHECK(e->flags == MP_NV_MOVING && e->rider[0] == 2 && e->rider[1] == 0 && mp_nv_seat_of(e, 1) == 0 && mp_nv_seat_of(e, 0) == -1 && e->body == 200 && e->turn == -30 && e->speed == 40 && e->wheel == 9 && e->susp[3] == 7);
    CHECK(near(e->com[0], -123.456f, 0.001f) && near(e->com[1], 77.5f, 0.001f) && near(e->vel[0], 0.25f, 0.001f));
    CHECK(near(e->forward[0], 1, 0.003f) && near(e->up[2], 1, 0.003f));
    mp_nv_packet_t keep = p; uint8_t bad[MP_NV_BYTES];
    CHECK(!mp_nv_take(&p, b, n - 1));                                   /* short */
    memcpy(bad, b, n); bad[0] = 4; CHECK(!mp_nv_take(&p, bad, n));      /* count */
    CHECK(MP_NV_HORN == 128u && MP_NV_EXIT_SEAT(4) == 64u && !(MP_NV_HORN & MP_NV_EXIT_SEAT(4)));   /* every flag bit has one meaning */
    memcpy(bad, b, n); bad[12] = (uint8_t)(MP_NV_HORN | MP_NV_EXIT_SEAT(4)); CHECK(mp_nv_take(&p, bad, n) && (p.entry[0].flags & MP_NV_HORN) && (p.entry[0].flags & MP_NV_EXIT_SEAT(4))); p = keep;
    memcpy(bad, b, n); bad[11] = 2; CHECK(!mp_nv_take(&p, bad, n));     /* not live */
    memcpy(bad, b, n); bad[11 + 36] = 1; CHECK(!mp_nv_take(&p, bad, n));/* duplicate */
    memcpy(bad, b, n); bad[13] = 0x22; CHECK(!mp_nv_take(&p, bad, n));  /* one player in two seats */
    memcpy(bad, b, n); bad[13] = 0x09; CHECK(!mp_nv_take(&p, bad, n));  /* slot above 8 */
    memcpy(bad, b, n); bad[13] = 0x21; bad[14] = 0x83; CHECK(mp_nv_take(&p, bad, n) && p.entry[0].rider[3] == 8 && mp_nv_seat_of(&p.entry[0], 7) == 3); p = keep;  /* four riders, any slot */
    memcpy(bad, b, n); bad[11 + 35] = 5; CHECK(mp_nv_take(&p, bad, n) && p.entry[0].rider[4] == 5 && mp_nv_seat_of(&p.entry[0], 4) == 4); p = keep;  /* a Scorpion's fifth seat */
    memcpy(bad, b, n); bad[11 + 35] = 2; CHECK(!mp_nv_take(&p, bad, n));  /* one player in two seats, fifth seat */
    memcpy(bad, b, n); bad[11 + 35] = 9; CHECK(!mp_nv_take(&p, bad, n));  /* slot above 8, fifth seat */
    { uint8_t all[8] = { 1, 2, 3, 4, 5, 6, 7, 8 }, got[8]; memset(got, 0, 8); mp_nv_entry_t t; memset(&t, 0, sizeof t); mp_nv_susp_put(&t, all, 1); CHECK(t.susp[1] == 3 && t.susp[3] == 7); mp_nv_susp_take(&t, got, 1); CHECK(got[0] == 1 && got[1] == 1 && got[7] == 7); mp_nv_susp_put(&t, all, 0); CHECK(t.susp[3] == 4); }
    memcpy(bad, b, n); memset(bad + 11 + 27, 0, 4); CHECK(!mp_nv_take(&p, bad, n)); /* dead axis */
    CHECK(!memcmp(&p, &keep, sizeof p));                                /* a refusal writes nothing */
    in[0].com[2] = 9000.0f; CHECK(!mp_nv_put(b, live, 0, in, 1));
    CHECK(mp_nv_put(b, 0, 0, in, 0) == MP_NV_HEAD_BYTES);
    CHECK(MP_AUTH_SNAP_BYTES(8) + MP_NV_BYTES <= NET_MAX_PAYLOAD && NET_HDR_BYTES + NET_MAX_PAYLOAD + 28 < 576);
}
static void test_pick(void) {
    static mp_nv_host_t h; uint8_t out[3]; mp_nv_entry_t c[4];
    for (int i = 0; i < 4; i++) { c[i] = ent((uint8_t)i, 0); memset(c[i].rider, 0, MP_NV_SEATS); }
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
    c[0].flags = MP_NV_MOVING; c[3].rider[0] = 1;
    CHECK(mp_nv_pick(&h, c, 4, 0, 90, out) == 2 && out[0] == 3 && out[1] == 0);
    /* more than fit: nobody starves */
    uint8_t seen = 0; for (int i = 0; i < 4; i++) { c[i].flags = MP_NV_MOVING; memset(c[i].rider, 0, MP_NV_SEATS); }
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
    const unsigned state = MP_AUTH_SNAP_BYTES(4);
    CHECK(!mp_nv_snap_take(&pose, &a, 1, 4, 2, d, state - 1, &t, &fresh));
    d[state] = 9;   /* an invalid trailer: refused before the state is even looked at */
    CHECK(!mp_nv_snap_take(&pose, &a, 1, 4, 2, d, state + 11, &t, &fresh) && !fresh && !pose.clock.valid);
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
static void test_drive(void) {
    net_action_t a; vehicle_control_t c; memset(&a, 0, sizeof a);
    a.throttle_i = 1.0f; a.throttle_j = 1.0f; a.flags = NET_INPUT_JUMP; a.yaw = 0.0f; a.pitch = 0.0f;
    mp_nv_control(&a, 0, &c);
    CHECK(c.throttle_i == 1.0f && c.throttle_j == 1.0f && c.flags == VEHICLE_CTL_JUMP && near(c.facing[0], 1.0f, 0.01f));
    mp_nv_control(&a, 1, &c); CHECK(near(c.throttle_i, 0.7071f, 0.01f));   /* the scout's unit throttle */
    a.throttle_i = 9.0f; a.flags = NET_INPUT_CROUCH; mp_nv_control(&a, 0, &c); CHECK(c.throttle_i == 1.0f && c.flags == VEHICLE_CTL_CROUCH);   /* the guest is untrusted */
    /* Prediction: a 6 tick round trip at 0.3 wu/tick; the host agrees: no pull at all. */
    static mp_nv_own_t o; float com[3] = {0, 0, 0}, f[3] = {1, 0, 0}, u[3] = {0, 0, 1}, v[3] = {0.3f, 0, 0};
    mp_nv_entry_t e = ent(1, MP_NV_MOVING); e.vel[0] = 0.3f;
    uint32_t tick = 100;
    for (; tick < 110; tick++) { com[0] += 0.3f; mp_nv_own_note(&o, tick, com); }
    e.com[0] = o.com[104 & 31][0]; e.com[1] = 0; e.com[2] = 0;
    CHECK(!mp_nv_own_correct(&o, &e, 104, tick, com, f, u, v));
    CHECK(near(o.err[0], 0.0f, 0.001f));
    float was = com[0]; mp_nv_own_tick(&o, com, 5); CHECK(near(com[0], was, 0.001f));
    /* the host disagrees by 1 wu: worked off over ticks, not counted twice by a later SNAP of the same history */
    e.com[0] += 1.0f; CHECK(!mp_nv_own_correct(&o, &e, 104, tick, com, f, u, v));
    was = com[0]; mp_nv_own_tick(&o, com, 30); CHECK(near(com[0] - was, 1.0f, 0.01f));
    CHECK(!mp_nv_own_correct(&o, &e, 104, tick, com, f, u, v) && near(o.err[0], 0.0f, 0.01f));
    /* far off: jump, whole state */
    e.com[1] = 50.0f; CHECK(mp_nv_own_correct(&o, &e, 104, tick, com, f, u, v) && com[1] == 50.0f && v[0] == e.vel[0]);
    /* echo too old for the ring: compare with now rather than fail */
    e.com[1] = 0.0f; memcpy(com, e.com, 12); CHECK(!mp_nv_own_correct(&o, &e, (uint16_t)(tick - 200), tick, com, f, u, v) && near(o.err[0], 0.0f, 0.01f));
}
static void test_combat(void) {
    CHECK(mp_nv_splat_attacker(0, -2) == -1);     /* the host's human */
    CHECK(mp_nv_splat_attacker(5, -2) == 4);      /* the guest's actor slot */
    CHECK(mp_nv_splat_attacker(-1, -2) == -2);    /* nobody: killed by an empty vehicle */
    CHECK(mp_nv_splat_attacker(VEHICLE_RESERVED_SLOT, -2) == -2);
}
static void test_modem(void) {
    CHECK(net_rate_period(NET_ROLE_HOST, NET_LINK_BBA, NET_LINK_BBA) == 1 && net_rate_period(NET_ROLE_GUEST, NET_LINK_BBA, NET_LINK_BBA) == 1);   /* BBA unchanged */
    CHECK(net_rate_period(NET_ROLE_HOST, NET_LINK_MODEM, NET_LINK_BBA) == 4 && net_rate_period(NET_ROLE_HOST, NET_LINK_BBA, NET_LINK_MODEM) == 4);
    CHECK(net_rate_period(NET_ROLE_GUEST, NET_LINK_MODEM, NET_LINK_BBA) == 2);
    /* CALCULATED budget, host to one modem guest: frame = payload + 46 B (NET_PROTOCOL.md); other traffic 859 B/s in a fight; limits 3,360 B/s at 33.6k, 2,640 at 26.4k */
    const unsigned st2 = MP_AUTH_SNAP_BYTES(2), st4 = MP_AUTH_SNAP_BYTES(4);
    const unsigned two_moving = (st2 + MP_NV_HEAD_BYTES + 2 * MP_NV_ENTRY_BYTES + 46) * 15 / 2 + 859;   /* the rule's 2 players, two vehicles moving */
    const unsigned three = (st2 + MP_NV_BYTES + 46) * 15 / 2 + 859;                                    /* a full trailer */
    const unsigned four = (st4 + 46) * 15 / 2 + 859;                                                   /* the rule's 4 players, no vehicles */
    CHECK(two_moving == 2659 && three == 2929 && four == 2411);
    CHECK(two_moving < 3360 && three < 3360 && four < 2640);   /* 2 players, 2 moving, in a fight: 4 B/s over 26.4k, a reaction waits */
}
/* MORE_TESTS */
int main(void) {
    test_codec(); test_pick();
    test_smooth(); test_snap_take();
    test_seats();
    test_drive();
    test_combat();
    test_modem();
    /* MORE_CALLS */
    puts("mp_net_vehicles ok");
    return 0;
}
