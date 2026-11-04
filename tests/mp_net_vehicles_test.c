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
/* MORE_TESTS */
int main(void) {
    test_codec(); test_pick();
    /* MORE_CALLS */
    puts("mp_net_vehicles ok");
    return 0;
}
