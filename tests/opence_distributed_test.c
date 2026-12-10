/* Portable codec fixtures, not gameplay/network acceptance. Native oracle is
 * generated from pinned upstream source by test_opence_distributed.py. */
#include "net/opence_distributed.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; \
    fprintf(stderr, "line %d: %s\n", __LINE__, #x); } } while (0)
static void put16(uint8_t *p, unsigned n) { p[0] = (uint8_t)n; p[1] = (uint8_t)(n >> 8); }
static void put32(uint8_t *p, uint32_t n)
{ p[0] = (uint8_t)n; p[1] = (uint8_t)(n >> 8); p[2] = (uint8_t)(n >> 16); p[3] = (uint8_t)(n >> 24); }
static void header(uint8_t *p, size_t size, unsigned kind, unsigned count, int32_t tick)
{
    unsigned n = ((unsigned)size << 4) | 8;
    p[0] = (uint8_t)(n >> 8); p[1] = (uint8_t)n;
    p[2] = (uint8_t)kind; p[3] = (uint8_t)count; put32(p + 4, (uint32_t)tick);
}
static float bits_float(uint32_t n) { float f; memcpy(&f, &n, 4); return f; }
static opence_player_input_t input(void)
{
    opence_player_input_t v;
    memset(&v, 0, sizeof(v));
    v.player = 127; v.bsp = 255; v.coop_no_friendly_fire = 1;
    v.client_tick = INT32_MIN; v.observed_host_tick = INT32_MAX;
    v.controls = 0x8305; v.yaw = 1.25f; v.pitch = -0.5f;
    v.throttle[0] = -1; v.throttle[1] = 0.25f; v.trigger = 1;
    v.weapon = 3; v.grenade = -1; v.zoom = 32767;
    v.buttons[0] = 0x8305; v.buttons[1] = 0xffff; v.buttons[2] = 0x1234; v.buttons[3] = 0;
    return v;
}
static opence_hit_report_t hit(void)
{
    opence_hit_report_t v;
    unsigned i;
    memset(&v, 0, sizeof(v));
    v.target_id = (int32_t)UINT32_C(0x81231fff);
    v.damage.definition_id = (int32_t)UINT32_C(0x9abc4567);
    v.damage.flags = 0x12345678; v.damage.owner_player = 127;
    v.damage.owner_team = -1; v.damage.owner_object_id = 0x12340009;
    for (i = 0; i < 3; ++i) {
        v.damage.origin[i] = 1.0f + (float)i;
        v.damage.epicenter[i] = -2.0f - (float)i;
        v.target_position[i] = 5.0f + (float)i;
    }
    v.damage.direction[1] = 1; v.normal[2] = -1;
    v.damage.scale = 1.5f; v.damage.multiplier = 2.25f;
    v.damage.material_effect_scale = 0.5f; v.damage.material_type = -1;
    v.node = -1; v.region = 7; v.material = 1023; v.has_normal = 1;
    v.observed_host_tick = 0x12345678;
    return v;
}
static void vectors(void)
{
    uint8_t p[108]; size_t i, n;
    opence_player_input_t a = input(); opence_hit_report_t b = hit();
    n = opence_dist_encode_input(p, sizeof(p), &a);
    printf("input "); for (i = 0; i < n; ++i) printf("%02x", p[i]); puts("");
    n = opence_dist_encode_hit(p, sizeof(p), &b);
    printf("hit "); for (i = 0; i < n; ++i) printf("%02x", p[i]); puts("");
}
static void test_frames(void)
{
    uint8_t p[4096] = {0}, copy[4096];
    opence_dist_iter_t it;
    opence_dist_view_t v;
    opence_player_input_t a = input();
    size_t n, i;
    CHECK(opence_dist_encode_input(p + 8, 52, &a) == 52);
    n = opence_dist_frame(p, sizeof(p), 14, 1, INT32_MIN, p + 8, 52,
                          OPENCE_DIST_UDP, OPENCE_DIST_FROM_CLIENT);
    CHECK(n == 60 && p[0] == 3 && p[1] == 0xc8);
    CHECK(opence_dist_init(&it, p, n, OPENCE_DIST_UDP, OPENCE_DIST_FROM_CLIENT) == 1);
    CHECK(it.tick == INT32_MIN);
    CHECK(opence_dist_next(&it, &v) == 1 && v.kind == 14 && v.count == 1 &&
          v.tick == INT32_MIN && v.size == 52 && v.entries == p + 8);
    CHECK(opence_dist_next(&it, &v) == 0);
    CHECK(opence_dist_init(&it, p, n, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) == OPENCE_DIST_ROUTE);
    CHECK(opence_dist_init(&it, p, n, OPENCE_DIST_TCP, OPENCE_DIST_FROM_CLIENT) == OPENCE_DIST_ROUTE);
    for (i = 0; i < n; ++i)
        CHECK(opence_dist_init(&it, p, i, OPENCE_DIST_UDP, OPENCE_DIST_FROM_CLIENT) < 0);
    memcpy(copy, p, n);
    for (i = 0; i < 8; ++i) {
        memcpy(p, copy, n); p[1] = (uint8_t)((p[1] & 0xf0) | i);
        CHECK(opence_dist_init(&it, p, n, OPENCE_DIST_UDP, OPENCE_DIST_FROM_CLIENT) < 0);
    }
    memcpy(p, copy, n); p[3] = 2;
    CHECK(opence_dist_init(&it, p, n, OPENCE_DIST_UDP, OPENCE_DIST_FROM_CLIENT) < 0);
    header(p, 8, 18, 0, 1);
    CHECK(opence_dist_init(&it, p, 8, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) == OPENCE_DIST_OK);   /* PR55 S3-17 */
    CHECK(opence_dist_init(&it, p, 8, OPENCE_DIST_UDP, OPENCE_DIST_FROM_CLIENT) == OPENCE_DIST_UNSUPPORTED);
    header(p, 8, 9, 1, -1);
    CHECK(opence_dist_init(&it, p, 8, OPENCE_DIST_TCP, OPENCE_DIST_FROM_CLIENT) == 1);
    CHECK(opence_dist_init(&it, p, 8, OPENCE_DIST_UDP, OPENCE_DIST_FROM_CLIENT) == OPENCE_DIST_ROUTE);
    p[3] = 2;
    CHECK(opence_dist_init(&it, p, 8, OPENCE_DIST_TCP, OPENCE_DIST_FROM_CLIENT) < 0);
    header(p, 8, 8, 0, 1);
    CHECK(opence_dist_init(&it, p, 8, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == 1);
    p[3] = 1;
    CHECK(opence_dist_init(&it, p, 8, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);
    header(p, 3968, 5, 30, 4);
    CHECK(opence_dist_init(&it, p, 3968, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == 1);
    header(p, 4100, 5, 31, 4);
    CHECK(opence_dist_init(&it, p, sizeof(p), OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);
    header(p, 4004, 11, 37, 4);
    CHECK(opence_dist_init(&it, p, 4004, OPENCE_DIST_TCP, OPENCE_DIST_FROM_CLIENT) == 1);
    CHECK(opence_dist_init(&it, p, 4004, OPENCE_DIST_UDP, OPENCE_DIST_FROM_CLIENT) < 0);
    CHECK(opence_dist_init(NULL, p, 8, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);
    CHECK(opence_dist_init(&it, NULL, 8, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);
    CHECK(opence_dist_next(&it, &v) < 0);
    CHECK(!opence_dist_frame(p, sizeof(p), 14, 1, 0, p + 8, SIZE_MAX,
                             OPENCE_DIST_UDP, OPENCE_DIST_FROM_CLIENT));
}
static void test_batch(void)
{
    uint8_t p[128] = {0};
    opence_dist_iter_t it;
    opence_dist_view_t v;
    size_t i;
    /* Independent hand-built native batch: two dead states at equal ticks.
     * The outer tick is separate; same-tick chunks MUST both remain visible. */
    header(p, 30, 16, 0, 42);
    put16(p + 8, 9); p[10] = 2; p[11] = 1; put32(p + 12, 7); p[16] = 13;
    put16(p + 19, 9); p[21] = 2; p[22] = 1; put32(p + 23, 7); p[27] = 127;
    CHECK(opence_dist_init(&it, p, 30, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) == 1);
    CHECK(it.tick == 42);
    CHECK(opence_dist_next(&it, &v) == 1 && v.tick == 7 && v.entries[0] == 13);
    CHECK(opence_dist_next(&it, &v) == 1 && v.tick == 7 && v.entries[0] == 127);
    CHECK(opence_dist_next(&it, &v) == 0);
    CHECK(opence_dist_init(&it, p, 30, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == OPENCE_DIST_ROUTE);
    /* init must catch a bad later entry before publishing the first. */
    p[21] = 16;
    CHECK(opence_dist_init(&it, p, 30, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) < 0);
    CHECK(opence_dist_next(&it, &v) < 0);
    p[21] = 2;
    for (i = 0; i < 30; ++i) {
        put16(p + 19, (unsigned)i);
        CHECK((opence_dist_init(&it, p, 30, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) == 1) == (i == 9));
    }
    put16(p + 19, 9); header(p, 31, 16, 0, 42);
    CHECK(opence_dist_init(&it, p, 31, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) < 0);
    header(p, 30, 16, 1, 42);
    CHECK(opence_dist_init(&it, p, 30, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) < 0);
    header(p, 8, 16, 0, 42);
    CHECK(opence_dist_init(&it, p, 8, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) < 0);
    header(p, 16, 16, 0, 42); put16(p + 8, 6); p[10] = 9; p[11] = 0;
    CHECK(opence_dist_init(&it, p, 16, OPENCE_DIST_UDP, OPENCE_DIST_FROM_CLIENT) == OPENCE_DIST_ROUTE);
}
static void test_numbers(void)
{
    opence_player_input_t a = input(); opence_hit_report_t b = hit();
    uint8_t p[108], original[108];
    unsigned i;
    const uint32_t invalid[] = {0x7f800000, 0xff800000, 0x7fc00000, 0x7f800001};
    memset(p, 0x5a, sizeof(p)); memcpy(original, p, sizeof(p));
    CHECK(!opence_dist_encode_input(p, 51, &a));
    CHECK(!opence_dist_encode_hit(p, 107, &b));
    for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        a = input(); a.yaw = bits_float(invalid[i]);
        CHECK(!opence_dist_encode_input(p, sizeof(p), &a));
        b = hit(); b.damage.multiplier = bits_float(invalid[i]);
        CHECK(!opence_dist_encode_hit(p, sizeof(p), &b));
        CHECK(!memcmp(p, original, sizeof(p)));
    }
    a = input(); a.throttle[0] = 1.01f; CHECK(!opence_dist_encode_input(p, sizeof(p), &a));
    a = input(); a.trigger = -0.01f; CHECK(!opence_dist_encode_input(p, sizeof(p), &a));
    a = input(); a.weapon = 4; CHECK(!opence_dist_encode_input(p, sizeof(p), &a));
    a = input(); a.grenade = 2; CHECK(!opence_dist_encode_input(p, sizeof(p), &a));
    a = input(); a.zoom = -2; CHECK(!opence_dist_encode_input(p, sizeof(p), &a));
    a = input(); a.controls = 0x10000; CHECK(!opence_dist_encode_input(p, sizeof(p), &a));
    a = input(); a.player = 128; CHECK(!opence_dist_encode_input(p, sizeof(p), &a));
    b = hit(); b.target_id = 0x1234; CHECK(!opence_dist_encode_hit(p, sizeof(p), &b));
    b = hit(); b.target_id = 0x12342000; CHECK(!opence_dist_encode_hit(p, sizeof(p), &b));
    b = hit(); b.observed_host_tick = -1; CHECK(!opence_dist_encode_hit(p, sizeof(p), &b));
    b = hit(); b.damage.origin[2] = 32769; CHECK(!opence_dist_encode_hit(p, sizeof(p), &b));
    b = hit(); b.normal[2] = -2.01f; CHECK(!opence_dist_encode_hit(p, sizeof(p), &b));
    b = hit(); b.region = 8; CHECK(!opence_dist_encode_hit(p, sizeof(p), &b));
    b = hit(); b.damage.scale = 1.51f; CHECK(!opence_dist_encode_hit(p, sizeof(p), &b));
    CHECK(!memcmp(p, original, sizeof(p)));
}
static void test_every_float(void)
{
    opence_player_input_t a;
    opence_hit_report_t b;
    uint8_t p[132] = {0}, dst[132];
    opence_object_change_t o;
    opence_dist_view_t v = {p, sizeof(p), 0, 5, 1};
    size_t i;
    float *inputs[5], *hits[18];
    a = input(); b = hit();
    inputs[0] = &a.yaw; inputs[1] = &a.pitch; inputs[2] = &a.throttle[0];
    inputs[3] = &a.throttle[1]; inputs[4] = &a.trigger;
    for (i = 0; i < 3; ++i) {
        hits[i] = &b.damage.origin[i]; hits[3+i] = &b.damage.epicenter[i];
        hits[6+i] = &b.damage.direction[i]; hits[9+i] = &b.target_position[i];
        hits[12+i] = &b.normal[i];
    }
    hits[15] = &b.damage.scale; hits[16] = &b.damage.multiplier;
    hits[17] = &b.damage.material_effect_scale;
    for (i = 0; i < 5; ++i) {
        float saved = *inputs[i]; *inputs[i] = bits_float(0x7fc12345);
        CHECK(!opence_dist_encode_input(dst, sizeof(dst), &a)); *inputs[i] = saved;
    }
    for (i = 0; i < 18; ++i) {
        float saved = *hits[i]; *hits[i] = bits_float(0xff800000);
        CHECK(!opence_dist_encode_hit(dst, sizeof(dst), &b)); *hits[i] = saved;
    }
    put32(p + 4, 0xabcd0001); put32(p + 8, 0xabcd0002);
    CHECK(opence_dist_object(&v, 0, &o) == 1);
    for (i = 16; i < 124; i += 4) {
        put32(p + i, 0x7fc12345);
        CHECK(opence_dist_object(&v, 0, &o) < 0); put32(p + i, 0);
    }
    p[1] = 8; CHECK(opence_dist_object(&v, 0, &o) < 0); p[1] = 0;
    p[2] = 128; CHECK(opence_dist_object(&v, 0, &o) < 0); p[2] = 255;
    put32(p + 4, 0x1234); CHECK(opence_dist_object(&v, 0, &o) < 0);
}
static void test_units(void)
{
    uint8_t p[71] = {0}; size_t offset, n;
    opence_dist_view_t v = {p + 8, 35, 0, 2, 1};
    opence_dist_iter_t it;
    opence_unit_state_t u, saved;
    header(p, 43, 2, 1, 3);
    p[8] = 7; p[9] = 3; put32(p + 11, 0xabcd0007);
    put16(p + 33, 32767); put16(p + 39, 16384); put16(p + 41, 65535);
    offset = 0;
    CHECK(opence_dist_unit(&v, &offset, &u) == 1 && offset == 35);
    CHECK((uint32_t)u.unit_id == 0xabcd0007 && u.body == 16384 && u.shield == 65535);
    CHECK(u.vehicle_id == -1 && u.up[2] == 32767 && u.killer == 255 && u.parts == 0);
    memset(&saved, 0x6b, sizeof(saved));
    for (n = 0; n < 35; ++n) {
        v.size = n; offset = 0; u = saved;
        CHECK(opence_dist_unit(&v, &offset, &u) < 0 && offset == 0 && !memcmp(&u, &saved, sizeof(u)));
    }
    v.size = 35; put32(p + 15, 0x7fc00000); offset = 0;
    CHECK(opence_dist_unit(&v, &offset, &u) < 0 && offset == 0);
    put32(p + 15, 0); p[10] = 0x80;
    CHECK(opence_dist_init(&it, p, 43, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) < 0);
    p[10] = OPENCE_UNIT_KILLER;
    CHECK(opence_dist_init(&it, p, 43, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) < 0);
    p[9] = 0; p[10] = OPENCE_UNIT_DAMAGE;
    CHECK(opence_dist_unit(&v, &offset, &u) < 0);
    p[10] = OPENCE_UNIT_KILLER; p[11] = 17; v.size = 4; offset = 0;
    CHECK(opence_dist_unit(&v, &offset, &u) == 1 && offset == 4 && u.unit_id == -1 && u.killer == 17);
    p[11] = 128; offset = 0; CHECK(opence_dist_unit(&v, &offset, &u) < 0);
}
/* Chupathingy Delta 42..44 (network_rules.c:1050-1092 unit parts, :1113-1244 the header's epoch): the layout vectors the Parity gate reads */
static void test_delta(void)
{
    uint8_t p[8 + 100] = {0}, w[256], x[256], y[256]; size_t offset, n, i;
    opence_dist_view_t v = {p + 8, 0, 0, 2, 1};
    opence_unit_state_t u;
    uint32_t epoch = 0; int event;
    header(p, 43, 2, 1, 3);
    /* a placed unit with the deck part (bit 7, 28 B after the position / velocity / forward, before the body) and the pose part (bit 6, 30 B, last) */
    p[8] = 7; p[9] = 3; p[10] = 0x80; put32(p + 11, 0xabcd0007);
    memset(p + 39, 0xee, 28); put16(p + 67, 16384); put16(p + 69, 65535);
    v.size = 63;
    opence_dist_set_delta(0);  offset = 0; CHECK(opence_dist_unit(&v, &offset, &u) < 0);          /* the stock layout: bit 7 is not a part */
    opence_dist_set_delta(42); offset = 0; CHECK(opence_dist_unit(&v, &offset, &u) < 0);          /* 42 has the pose part, no deck */
    opence_dist_set_delta(43); offset = 0;
    CHECK(opence_dist_unit(&v, &offset, &u) == 1 && offset == 63 && u.body == 16384 && u.shield == 65535 && (uint32_t)u.unit_id == 0xabcd0007);
    opence_dist_set_delta(44); offset = 0; CHECK(opence_dist_unit(&v, &offset, &u) == 1 && offset == 63);   /* 44: 43's layout */
    for (n = 0; n < 63; ++n) { v.size = n; offset = 0; CHECK(opence_dist_unit(&v, &offset, &u) < 0 && offset == 0); }
    p[10] = 0x40; memset(p + 39, 0, 28); put16(p + 39, 16384); put16(p + 41, 65535); memset(p + 43, 0xdd, 30); v.size = 35 + 30;
    opence_dist_set_delta(0);  offset = 0; CHECK(opence_dist_unit(&v, &offset, &u) < 0);
    opence_dist_set_delta(42); offset = 0; CHECK(opence_dist_unit(&v, &offset, &u) == 1 && offset == 65 && u.body == 16384);
    opence_dist_set_delta(43); offset = 0; CHECK(opence_dist_unit(&v, &offset, &u) == 1 && offset == 65);
    for (n = 0; n < 65; ++n) { v.size = n; offset = 0; CHECK(opence_dist_unit(&v, &offset, &u) < 0); }
    p[10] = 0xc0; memset(p + 39, 0xee, 28); put16(p + 67, 16384); put16(p + 69, 65535); memset(p + 71, 0xdd, 30); v.size = 35 + 28 + 30;
    offset = 0; CHECK(opence_dist_unit(&v, &offset, &u) == 1 && offset == 93 && u.body == 16384 && u.shield == 65535);          /* both parts */
    p[9] = 1; offset = 0; CHECK(opence_dist_unit(&v, &offset, &u) < 0);                      /* the deck rides after the up of a PLACED unit only */
    p[9] = 0; p[10] = 0x40; v.size = 33; offset = 0; CHECK(opence_dist_unit(&v, &offset, &u) < 0);   /* a dead unit has no parts but the killer's */
    opence_dist_set_delta(0);
    /* the epoch: a host frame is header(8) + u32 epoch + body; a client takes the host's messages of its epoch alone, none before the first boundary */
    memset(w, 0, sizeof w);
    header(w, 12, 96, 0, 5); put32(w + 8, 7);
    memcpy(x, w, 12);
    CHECK(opence_dist_epoch_strip(x, 12, 1, &epoch, &event) == 0 && event == OPENCE_EPOCH_TAKEN && epoch == 7);          /* the boundary: epoch 7 taken, nothing handed on */
    memcpy(x, w, 12); CHECK(opence_dist_epoch_strip(x, 12, 1, &epoch, &event) == 0 && event == OPENCE_EPOCH_DROPPED && epoch == 7);   /* the same epoch again: not newer */
    put32(w + 8, 6); memcpy(x, w, 12); CHECK(opence_dist_epoch_strip(x, 12, 1, &epoch, &event) == 0 && epoch == 7);        /* an older one */
    put32(w + 8, 8); memcpy(x, w, 12); CHECK(opence_dist_epoch_strip(x, 12, 0, &epoch, &event) == 0 && epoch == 7);        /* over a datagram: never a boundary */
    w[3] = 1; memcpy(x, w, 12); CHECK(opence_dist_epoch_strip(x, 12, 1, &epoch, &event) == 0 && epoch == 7);               /* a count */
    w[3] = 0; put32(w + 8, 0); memcpy(x, w, 12); CHECK(opence_dist_epoch_strip(x, 12, 1, &epoch, &event) == 0 && epoch == 7);   /* epoch 0 */
    put32(w + 8, 0x80000007u); memcpy(x, w, 12); CHECK(opence_dist_epoch_strip(x, 12, 1, &epoch, &event) == 0 && epoch == 7);  /* not newer: past half the range */
    put32(w + 8, 0xfffffff0u); memcpy(x, w, 12);
    { uint32_t cur = 0xfffffff0u - 4; CHECK(opence_dist_epoch_strip(x, 12, 1, &cur, &event) == 0 && event == OPENCE_EPOCH_TAKEN && cur == 0xfffffff0u); }
    /* a unit message: the same epoch passes with the 4 bytes gone and the header's size word the new size; another epoch, and none yet, do not */
    memset(w, 0, sizeof w); header(w, 8 + 4 + 3, 2, 1, 9); put32(w + 8, 7); w[12] = 1; w[13] = 2; w[14] = 3;
    memcpy(x, w, 15); CHECK(opence_dist_epoch_strip(x, 15, 1, &epoch, &event) == 11 && x[0] == (uint8_t)((11 << 4 | 8) >> 8) && x[1] == (uint8_t)(11 << 4 | 8) &&
                            x[2] == 2 && x[3] == 1 && x[8] == 1 && x[9] == 2 && x[10] == 3);
    put32(w + 8, 6); memcpy(x, w, 15); CHECK(opence_dist_epoch_strip(x, 15, 1, &epoch, &event) == 0 && event == OPENCE_EPOCH_DROPPED);
    { uint32_t none = 0; put32(w + 8, 0); memcpy(x, w, 15); CHECK(opence_dist_epoch_strip(x, 15, 1, &none, &event) == 0); put32(w + 8, 1); memcpy(x, w, 15); CHECK(opence_dist_epoch_strip(x, 15, 1, &none, &event) == 0 && none == 0); }
    CHECK(opence_dist_epoch_strip(x, 11, 1, &epoch, &event) == 0 && event == OPENCE_EPOCH_BAD);
    /* the kinds this port does not play (92 and up: OpenCE's client build, MCC 97..100 / 103..106, 107 riding) never reach the world */
    { static const uint8_t gone[] = {92, 93, 97, 100, 103, 106, 107, 200};
      put32(w + 8, 7);
      for (i = 0; i < sizeof gone; ++i) { w[2] = gone[i]; memcpy(x, w, 15); CHECK(opence_dist_epoch_strip(x, 15, 1, &epoch, &event) == 0 && epoch == 7); }
      w[2] = 2; }
    /* a batch (UDP): each inner message of the epoch is kept with its 4 bytes gone, the others left out; all out = nothing */
    {   size_t at = 8 + 4; memset(w, 0, sizeof w);   /* the outer header has the epoch bytes too */
        w[at] = 6 + 4 + 2; w[at + 2] = 2; w[at + 3] = 1; put32(w + at + 4, 10); put32(w + at + 8, 7); w[at + 12] = 0xa1; w[at + 13] = 0xa2; at += 2 + 12;   /* ours */
        w[at] = 6 + 4 + 1; w[at + 2] = 2; w[at + 3] = 1; put32(w + at + 4, 10); put32(w + at + 8, 6); w[at + 12] = 0xb1; at += 2 + 11;                       /* an old epoch */
        w[at] = 6 + 4 + 1; w[at + 2] = 107; w[at + 3] = 1; put32(w + at + 4, 10); put32(w + at + 8, 7); w[at + 12] = 0xc1; at += 2 + 11;                     /* riding */
        w[at] = 6 + 4 + 1; w[at + 2] = 2; w[at + 3] = 1; put32(w + at + 4, 11); put32(w + at + 8, 7); w[at + 12] = 0xd1; at += 2 + 11;                       /* ours */
        header(w, at, OPENCE_DIST_BATCH, 0, 9);
        memcpy(x, w, at);
        n = opence_dist_epoch_strip(x, at, 0, &epoch, &event);
        CHECK(n == 8 + 2 + 8 + 2 + 7 && x[0] == (uint8_t)((n << 4 | 8) >> 8) && x[1] == (uint8_t)(n << 4 | 8));
        CHECK(x[8] == 8 && x[10] == 2 && x[16] == 0xa1 && x[17] == 0xa2 && x[18] == 7 && x[20] == 2 && x[26] == 0xd1);   /* inner messages from byte 8: the outer's epoch is gone too */
        for (i = 8; i < at; ++i) w[i] = 0;   /* a batch with nothing of ours: nothing */
        w[12] = 6 + 4 + 1; w[14] = 2; w[15] = 1; put32(w + 16, 10); put32(w + 20, 3); w[24] = 1;
        header(w, 8 + 4 + 2 + 11, OPENCE_DIST_BATCH, 0, 9);
        CHECK(opence_dist_epoch_strip(w, 8 + 4 + 2 + 11, 0, &epoch, &event) == 0);
    }
    /* the client's frames: stamped with its epoch, the header's size word the new size (the reverse of strip) */
    memset(w, 0, sizeof w); header(w, 8 + 3, 2, 1, 9); w[8] = 1; w[9] = 2; w[10] = 3;
    n = opence_dist_epoch_stamp(w, 11, y, sizeof y, 0x01020304u);
    CHECK(n == 15 && y[0] == (uint8_t)((15 << 4 | 8) >> 8) && y[1] == (uint8_t)(15 << 4 | 8) && y[2] == 2 && y[3] == 1 && y[8] == 4 && y[9] == 3 && y[10] == 2 && y[11] == 1 &&
          y[12] == 1 && y[13] == 2 && y[14] == 3);
    epoch = 0x01020304u; memcpy(x, y, n); CHECK(opence_dist_epoch_strip(x, n, 1, &epoch, &event) == 11 && !memcmp(x + 2, w + 2, 9));
    CHECK(opence_dist_epoch_stamp(w, 11, y, 14, 1) == 0);                    /* it does not fit */
    CHECK(opence_dist_epoch_stamp(w, 11, w, sizeof w, 1) == 0);              /* never in place */
    /* a client ready (the header alone): 12 bytes, as native builds it; a batch's inner messages each get the 4 bytes */
    header(w, 8, OPENCE_DIST_READY, 0, 4); CHECK(opence_dist_epoch_stamp(w, 8, y, sizeof y, 0) == 12 && y[8] == 0 && y[11] == 0 && y[0] == (uint8_t)((12 << 4 | 8) >> 8));
    memset(w, 0, sizeof w); w[8] = 6 + 2; w[10] = 2; w[11] = 1; w[16] = 0x55; w[17] = 0x66; header(w, 8 + 2 + 8, OPENCE_DIST_BATCH, 0, 9);
    n = opence_dist_epoch_stamp(w, 8 + 2 + 8, y, sizeof y, 9);
    CHECK(n == 8 + 4 + 2 + 12 && y[8] == 9 && y[12] == 12 && y[14] == 2 && y[20] == 9 && y[24] == 0x55 && y[25] == 0x66);   /* the outer and each inner message carry the epoch */
    epoch = 9; memcpy(x, y, n); CHECK(opence_dist_epoch_strip(x, n, 0, &epoch, &event) == 8 + 2 + 8 && x[8] == 8 && x[16] == 0x55);
}
static void test_host_bounds(void)
{
    uint8_t p[2716] = {0};   /* #545: a Race state frame is the largest */
    opence_dist_iter_t it;
    opence_dist_view_t v = {p + 8, 0, 0, 0, 1};
    opence_inventory_t inv, saved_inv;
    opence_player_statistics_t stats;
    opence_object_state_t state;
    opence_damage_event_t damage, saved_damage;
    opence_slayer_player_t slayer;
    opence_relayed_action_t action;
    opence_player_ping_t ping;
    size_t i, offset;
    const unsigned kinds[] = {3, 4, 6, 10, 19};
    const unsigned lengths[] = {64, 64, 44, 108, 4};
    for (i = 0; i < 5; ++i) {
        size_t size = lengths[i] + 8;
        header(p, size, kinds[i], 1, INT32_MIN);
        CHECK(opence_dist_init(&it, p, size, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) == 1);
        CHECK(opence_dist_init(&it, p, size, OPENCE_DIST_UDP, OPENCE_DIST_FROM_CLIENT) == OPENCE_DIST_ROUTE);
        CHECK(opence_dist_init(&it, p, size, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == OPENCE_DIST_ROUTE);
        header(p, size - 1, kinds[i], 1, INT32_MIN);
        CHECK(opence_dist_init(&it, p, size - 1, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) < 0);
        header(p, size, kinds[i], 2, INT32_MIN);
        CHECK(opence_dist_init(&it, p, size, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) < 0);
    }
    /* Reliable native damage repeats ONLY kills, same tick as its UDP copy. */
    header(p, 116, 10, 1, 99); p[8] = 2;
    CHECK(opence_dist_init(&it, p, 116, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == 1);
    CHECK(opence_dist_init(&it, p, 116, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) == 1);
    p[8] = 1;
    CHECK(opence_dist_init(&it, p, 116, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == OPENCE_DIST_ROUTE);
    memset(p, 0, sizeof(p)); header(p, 1420, 7, 0, 77);
    CHECK(opence_dist_init(&it, p, 1420, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == 1);
    CHECK(opence_dist_init(&it, p, 1420, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) < 0);
    CHECK(opence_dist_next(&it, &v) < 0);
    v.entries = p + 8; v.kind = 7; v.count = 0; v.size = 1412;
    CHECK(opence_dist_slayer(&v, 0, 0, OPENCE_RULES_STANDARD_SLAYER, &slayer) == 1);
    put32(p + 8, 4);
    CHECK(opence_dist_slayer(&v, 0, 0, OPENCE_RULES_STANDARD_SLAYER, &slayer) < 0);
    put32(p + 8, 0); p[1036] = 128;
    CHECK(opence_dist_slayer(&v, 0, 0, OPENCE_RULES_STANDARD_SLAYER, &slayer) < 0);
    for (i = 0; i < 1412; ++i) {
        v.size = i;
        CHECK(opence_dist_slayer(&v, 0, 0, OPENCE_RULES_STANDARD_SLAYER, &slayer) < 0);
    }
    {   /* #542: the CTF state (Chupathingy game_engine_ctf.c ctf_network_state after the postgame prefix), 60 B in a 68 B frame */
        opence_ctf_state_t ctf;
        memset(p, 0, sizeof(p)); header(p, 68, 7, 0, 77);
        CHECK(opence_dist_init(&it, p, 68, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == 1);
        v.entries = p + 8; v.kind = 7; v.count = 0; v.size = 60;
        put32(p + 8 + 12, 2); put32(p + 8 + 16, 1);                        /* scores red 2, blue 1 */
        put32(p + 8 + 36, 0x00010005u); put32(p + 8 + 40, UINT32_MAX);    /* red's flag object, blue's NONE */
        p[8 + 46] = 0xff; p[8 + 47] = 0xff;                                 /* blue's flag team NONE */
        p[8 + 48] = 1; p[8 + 50] = 3; p[8 + 52] = 2; p[8 + 54] = 255;     /* a capture by player 3, two grabs (grabber NONE) */
        p[8 + 51] = p[8 + 55] = p[8 + 58] = p[8 + 59] = 255;              /* the other player bytes NONE */
        CHECK(opence_dist_ctf(&v, OPENCE_RULES_CTF, &ctf) == 1 && ctf.postgame_state == 0 && ctf.score[0] == 2 && ctf.score[1] == 1 &&
              ctf.flag_id[0] == 0x00010005 && ctf.flag_id[1] == -1 && ctf.flag_team[0] == 0 && ctf.flag_team[1] == -1 &&
              ctf.captures[0] == 1 && ctf.capturers[0] == 3 && ctf.grabs[0] == 2 && ctf.grabbers[0] == 255);
        CHECK(opence_dist_ctf(&v, OPENCE_RULES_STANDARD_SLAYER, &ctf) == OPENCE_DIST_UNSUPPORTED);
        CHECK(opence_dist_slayer(&v, 0, 0, OPENCE_RULES_STANDARD_SLAYER, &slayer) < 0);
        put32(p + 8, 1); CHECK(opence_dist_ctf(&v, OPENCE_RULES_CTF, &ctf) == 1 && ctf.postgame_state == 1);   /* the game is over */
        put32(p + 8, 4); CHECK(opence_dist_ctf(&v, OPENCE_RULES_CTF, &ctf) < 0); put32(p + 8, 0);
        p[8 + 50] = 128; CHECK(opence_dist_ctf(&v, OPENCE_RULES_CTF, &ctf) < 0); p[8 + 50] = 3;               /* no such player */
        p[8 + 44] = 2; CHECK(opence_dist_ctf(&v, OPENCE_RULES_CTF, &ctf) < 0); p[8 + 44] = 0;                 /* a third team */
        put32(p + 8 + 40, 7); CHECK(opence_dist_ctf(&v, OPENCE_RULES_CTF, &ctf) < 0); put32(p + 8 + 40, UINT32_MAX);   /* not an object id */
        v.size = 59; CHECK(opence_dist_ctf(&v, OPENCE_RULES_CTF, &ctf) < 0);
        v.size = 1412; CHECK(opence_dist_ctf(&v, OPENCE_RULES_CTF, &ctf) < 0);
        header(p, 67, 7, 0, 77); CHECK(opence_dist_init(&it, p, 67, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);   /* a 59 B state: no engine's */
    }
    {   /* #544: the King state (Chupathingy game_engine_king.h king_globals at 128 slots after the postgame prefix), 1440 B in a 1448 B frame */
        opence_king_state_t k; opence_ctf_state_t ctf;
        const uint8_t team[3] = { 0, 5, 127 };   /* roster slots' host teams (free for all: each player's own) */
        memset(p, 0, sizeof(p)); header(p, 1448, 7, 0, 77);
        CHECK(opence_dist_init(&it, p, 1448, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == 1);
        v.entries = p + 8; v.kind = 7; v.count = 0; v.size = 1440;
        put32(p + 8 + 4, 1800); put32(p + 8 + 4 + 5 * 4, 450); put32(p + 8 + 4 + 127 * 4, 3599);   /* scores of teams 0, 5, 127 */
        put32(p + 8 + 516, 77); p[8 + 1028] = 1;                                                    /* score_tick, on_the_hill: not taken */
        put32(p + 8 + 1432, 3); put32(p + 8 + 1436, 1200);                                          /* hill id 3, its timer */
        CHECK(opence_dist_king(&v, OPENCE_RULES_KING, team, 3, &k) == 1 && k.postgame_state == 0 && k.hill_id == 3 &&
              k.score[0] == 1800 && k.score[1] == 450 && k.score[2] == 3599);
        CHECK(opence_dist_king(&v, OPENCE_RULES_CTF, team, 3, &k) == OPENCE_DIST_UNSUPPORTED);
        CHECK(opence_dist_ctf(&v, OPENCE_RULES_CTF, &ctf) < 0 && opence_dist_slayer(&v, 0, 0, OPENCE_RULES_STANDARD_SLAYER, &slayer) < 0);
        put32(p + 8, 2); CHECK(opence_dist_king(&v, OPENCE_RULES_KING, team, 3, &k) == 1 && k.postgame_state == 2);   /* the game is over */
        put32(p + 8, 4); CHECK(opence_dist_king(&v, OPENCE_RULES_KING, team, 3, &k) < 0); put32(p + 8, 0);
        put32(p + 8 + 1432, 40000); CHECK(opence_dist_king(&v, OPENCE_RULES_KING, team, 3, &k) < 0); put32(p + 8 + 1432, 3);   /* no flag usage id */
        put32(p + 8 + 4 + 5 * 4, UINT32_MAX); CHECK(opence_dist_king(&v, OPENCE_RULES_KING, team, 3, &k) < 0); put32(p + 8 + 4 + 5 * 4, 450);   /* negative score */
        { const uint8_t bad[1] = { 128 }; CHECK(opence_dist_king(&v, OPENCE_RULES_KING, bad, 1, &k) < 0); }   /* no such team */
        CHECK(opence_dist_king(&v, OPENCE_RULES_KING, team, OPENCE_KING_SLOTS + 1u, &k) < 0);
        v.size = 1412; CHECK(opence_dist_king(&v, OPENCE_RULES_KING, team, 3, &k) < 0);
        header(p, 1447, 7, 0, 77); CHECK(opence_dist_init(&it, p, 1447, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);   /* a 1439 B state: no engine's */
    }
    {   /* #543: the Oddball state (Chupathingy game_engine_oddball.c oddball_network_state at 128 slots after the postgame prefix), 1112 B in a 1120 B frame */
        opence_oddball_state_t o; opence_king_state_t k;
        const uint8_t roster[3] = { 0, 4, 127 }, team[3] = { 0, 1, 1 };
        memset(p, 0, sizeof(p)); header(p, 1120, 7, 0, 77);
        CHECK(opence_dist_init(&it, p, 1120, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == 1);
        v.entries = p + 8; v.kind = 7; v.count = 0; v.size = 1112;
        put32(p + 8 + 4, 600); put32(p + 8 + 4 + 4, 1500);                                       /* team scores 0, 1 */
        put32(p + 8 + 516, 600); put32(p + 8 + 516 + 4 * 4, 900); put32(p + 8 + 516 + 127 * 4, 600);   /* players 0, 4, 127 */
        put32(p + 8 + 1028, 120);                                                                 /* ball 0: 4 s to its spawn */
        memset(p + 8 + 1092, 255, 16); p[8 + 1092] = 4;                                           /* ball 0's carrier: player 4 */
        p[8 + 1108] = 7; p[8 + 1109] = 3; p[8 + 1110] = 0; p[8 + 1111] = 255;
        CHECK(opence_dist_oddball(&v, OPENCE_RULES_ODDBALL, roster, team, 3, &o) == 1 && o.postgame_state == 0 &&
              o.team_score[0] == 600 && o.team_score[1] == 1500 && o.team_score[2] == 1500 &&
              o.individual_score[0] == 600 && o.individual_score[1] == 900 && o.individual_score[2] == 600 &&
              o.spawn_timer[0] == 120 && o.owner[0] == 4 && o.owner[1] == 255 && o.resets == 7 && o.touched_resets == 3 && o.transfer_player == 255);
        CHECK(opence_dist_oddball(&v, OPENCE_RULES_KING, roster, team, 3, &o) == OPENCE_DIST_UNSUPPORTED);
        CHECK(opence_dist_king(&v, OPENCE_RULES_KING, team, 3, &k) < 0);
        p[8 + 1092 + 3] = 200; CHECK(opence_dist_oddball(&v, OPENCE_RULES_ODDBALL, roster, team, 3, &o) < 0); p[8 + 1092 + 3] = 255;   /* no such player */
        put32(p + 8 + 1028 + 4, UINT32_MAX); CHECK(opence_dist_oddball(&v, OPENCE_RULES_ODDBALL, roster, team, 3, &o) < 0); put32(p + 8 + 1028 + 4, 0);   /* negative timer */
        put32(p + 8 + 516 + 4 * 4, UINT32_MAX); CHECK(opence_dist_oddball(&v, OPENCE_RULES_ODDBALL, roster, team, 3, &o) < 0); put32(p + 8 + 516 + 4 * 4, 900);
        put32(p + 8, 4); CHECK(opence_dist_oddball(&v, OPENCE_RULES_ODDBALL, roster, team, 3, &o) < 0); put32(p + 8, 0);
        { const uint8_t bad[1] = { 128 }; CHECK(opence_dist_oddball(&v, OPENCE_RULES_ODDBALL, bad, team, 1, &o) < 0); }
        v.size = 1440; CHECK(opence_dist_oddball(&v, OPENCE_RULES_ODDBALL, roster, team, 3, &o) < 0);
        header(p, 1119, 7, 0, 77); CHECK(opence_dist_init(&it, p, 1119, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);   /* a 1111 B state: no engine's */
    }
    {   /* #545: the Race state (Chupathingy game_engine_race.c race_network_state at 128 slots after the postgame prefix), 2708 B in a 2716 B frame */
        opence_race_state_t o; opence_oddball_state_t b;
        const uint8_t roster[3] = { 0, 4, 127 }, team[3] = { 0, 1, 1 };
        memset(p, 0, sizeof(p)); header(p, 2716, 7, 0, 77);
        CHECK(opence_dist_init(&it, p, 2716, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == 1);
        v.entries = p + 8; v.kind = 7; v.count = 0; v.size = 2708;
        put32(p + 8 + 4, 7); put32(p + 8 + 1032, UINT32_MAX);                                     /* three flags, no rally flag */
        put32(p + 8 + 8 + 4 * 4, 2); put32(p + 8 + 520 + 4 * 4, 3);                               /* player 4: first flag 2, flags 0 and 1 this lap */
        put32(p + 8 + 1036, 1); put32(p + 8 + 1036 + 4, 2);                                       /* team laps 0, 1 */
        p[8 + 1556 + 4] = 9; p[8 + 1684 + 4] = 2; p[8 + 1812 + 4] = 1;                            /* player 4's touches, laps, best laps */
        p[8 + 1940 + 8] = 0x84; p[8 + 1940 + 9] = 3; p[8 + 2196 + 8] = 0x52; p[8 + 2196 + 9] = 3;  /* lap times 900, 850 ticks */
        p[8 + 2452 + 8] = 2;                                                                      /* laps completed 2 */
        CHECK(opence_dist_race(&v, OPENCE_RULES_RACE, roster, team, 3, &o) == 1 && o.postgame_state == 0 && o.done_mask == 7 && o.rally_flag == -1 &&
              o.first_flag[0] == 0 && o.first_flag[1] == 2 && o.lap_bits[1] == 3 && o.team_laps[0] == 1 && o.team_laps[1] == 2 && o.team_laps[2] == 2 &&
              o.touches[1] == 9 && o.laps[1] == 2 && o.best_laps[1] == 1 && o.last_lap_time[1] == 900 && o.best_lap_time[1] == 850 && o.laps_completed[1] == 2 &&
              o.laps_completed[2] == 0);
        CHECK(opence_dist_race(&v, OPENCE_RULES_ODDBALL, roster, team, 3, &o) == OPENCE_DIST_UNSUPPORTED);
        CHECK(opence_dist_oddball(&v, OPENCE_RULES_ODDBALL, roster, team, 3, &b) < 0);
        put32(p + 8 + 8 + 4 * 4, 32); CHECK(opence_dist_race(&v, OPENCE_RULES_RACE, roster, team, 3, &o) < 0); put32(p + 8 + 8 + 4 * 4, 2);   /* no such flag */
        put32(p + 8 + 1032, 40); CHECK(opence_dist_race(&v, OPENCE_RULES_RACE, roster, team, 3, &o) < 0); put32(p + 8 + 1032, UINT32_MAX);
        p[8 + 2452 + 9] = 0x80; CHECK(opence_dist_race(&v, OPENCE_RULES_RACE, roster, team, 3, &o) < 0); p[8 + 2452 + 9] = 0;   /* negative laps */
        put32(p + 8 + 1036 + 4, UINT32_MAX); CHECK(opence_dist_race(&v, OPENCE_RULES_RACE, roster, team, 3, &o) < 0); put32(p + 8 + 1036 + 4, 2);
        { const uint8_t bad[1] = { 128 }; CHECK(opence_dist_race(&v, OPENCE_RULES_RACE, bad, team, 1, &o) < 0); }
        v.size = 1440; CHECK(opence_dist_race(&v, OPENCE_RULES_RACE, roster, team, 3, &o) < 0);
        header(p, 2715, 7, 0, 77); CHECK(opence_dist_init(&it, p, 2715, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);   /* a 2707 B state: no engine's */
    }
    memset(p, 0, sizeof(p)); v.entries = p; v.kind = 4; v.count = 1; v.size = 64;
    put32(p, 0xabcd0001); put32(p + 8, UINT32_MAX); put32(p + 12, UINT32_MAX);
    put32(p + 16, UINT32_MAX); put32(p + 20, UINT32_MAX);
    CHECK(opence_dist_inventory(&v, 0, &inv) == 1);
    memset(&saved_inv, 0x4b, sizeof(saved_inv));
    for (i = 0; i < 64; ++i) {
        v.size = i; inv = saved_inv;
        CHECK(opence_dist_inventory(&v, 0, &inv) < 0 && !memcmp(&inv, &saved_inv, sizeof(inv)));
    }
    v.size = 64; p[4] = 17; CHECK(opence_dist_inventory(&v, 0, &inv) < 0); p[4] = 0;
    p[6] = 4; CHECK(opence_dist_inventory(&v, 0, &inv) < 0); p[6] = 0;
    put32(p + 8, 1); CHECK(opence_dist_inventory(&v, 0, &inv) < 0);
    memset(p, 0, 64); v.kind = 3;
    CHECK(opence_dist_statistics(&v, 0, &stats) == 1);
    put16(p, 128); CHECK(opence_dist_statistics(&v, 0, &stats) < 0); put16(p, 0);
    put16(p + 54, 7); CHECK(opence_dist_statistics(&v, 0, &stats) < 0);
    memset(p, 0, 44); v.kind = 6; v.size = 44; put32(p, 0xabcd0001);
    CHECK(opence_dist_object_state(&v, 0, &state) == 1);
    for (i = 8; i < 20; i += 4) {
        put32(p + i, 0x7fc12345); CHECK(opence_dist_object_state(&v, 0, &state) < 0); put32(p + i, 0);
    }
    p[4] = 64; CHECK(opence_dist_object_state(&v, 0, &state) < 0);
    memset(p, 0, 108); v.kind = 10; v.size = 108;
    p[0] = 2; put32(p + 4, 0xabcd0001); put32(p + 8, 0xabcd0002); put32(p + 20, UINT32_MAX);
    CHECK(opence_dist_damage(&v, 0, &damage) == 1);
    memset(&saved_damage, 0x3c, sizeof(saved_damage));
    for (i = 0; i < 108; ++i) {
        v.size = i; damage = saved_damage;
        CHECK(opence_dist_damage(&v, 0, &damage) < 0 && !memcmp(&damage, &saved_damage, sizeof(damage)));
    }
    v.size = 108;
    for (i = 24; i < 72; i += 4) {
        put32(p + i, 0x7f800000); CHECK(opence_dist_damage(&v, 0, &damage) < 0); put32(p + i, 0);
    }
    for (i = 80; i < 96; i += 4) {
        put32(p + i, 0x7fc12345); CHECK(opence_dist_damage(&v, 0, &damage) < 0); put32(p + i, 0);
    }
    memset(p, 0, 24); v.kind = 15; v.size = 18; offset = 0;
    CHECK(opence_dist_action(&v, &offset, &action) == 1 && offset == 18);
    p[5] = 8; offset = 0; CHECK(opence_dist_action(&v, &offset, &action) < 0 && offset == 0);
    p[5] = 0; p[6] = 4; CHECK(opence_dist_action(&v, &offset, &action) < 0);
    v.kind = 19; v.size = 4; p[0] = 128;
    CHECK(opence_dist_ping(&v, 0, &ping) < 0);
}
static void test_policies(void)
{
    uint8_t p[168] = {0};
    opence_dist_iter_t it; opence_dist_view_t v;
    opence_aim_assist_policy_t aim;
    opence_shield_effects_policy_t shield;
    opence_host_notice_t notice, saved_notice;
    opence_pickup_t pickup;
    unsigned kind, value;
    size_t size;
    for (kind = 90; kind <= 91; ++kind) {
        unsigned limit = kind == 90 ? 1 : 6;
        for (value = 0; value <= limit; ++value) {
            memset(p, 0, 12); header(p, 12, kind, 1, 9); put16(p + 8, value);
            CHECK(opence_dist_init(&it, p, 12, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == 1);
            CHECK(opence_dist_next(&it, &v) == 1);
            if (kind == 90) CHECK(opence_dist_aim_assist(&v, &aim) == 1 && aim.block_mouse == value);
            else CHECK(opence_dist_shield_effects(&v, &shield) == 1 && shield.effects == value);
            CHECK(opence_dist_init(&it, p, 12, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) == OPENCE_DIST_ROUTE);
            CHECK(opence_dist_init(&it, p, 12, OPENCE_DIST_TCP, OPENCE_DIST_FROM_CLIENT) == OPENCE_DIST_ROUTE);
        }
        put16(p + 8, limit + 1);
        CHECK(opence_dist_init(&it, p, 12, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);
        aim.block_mouse = 0x1234; shield.effects = 0x1234;
        if (kind == 90) CHECK(opence_dist_aim_assist(&v, &aim) < 0 && aim.block_mouse == 0x1234);
        else CHECK(opence_dist_shield_effects(&v, &shield) < 0 && shield.effects == 0x1234);
        put16(p + 8, 0); put16(p + 10, 1);
        CHECK(opence_dist_init(&it, p, 12, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);
        put16(p + 10, 0); p[3] = 0;
        CHECK(opence_dist_init(&it, p, 12, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);
        p[3] = 2;
        CHECK(opence_dist_init(&it, p, 12, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);
        p[3] = 1;
        for (size = 0; size < 12; ++size)
            CHECK(opence_dist_init(&it, p, size, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);
    }
    memset(p + 8, 'Z', 160); p[167] = 0; header(p, 168, 17, 0, 9);
    CHECK(opence_dist_init(&it, p, 168, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == 1);
    CHECK(opence_dist_next(&it, &v) == 1 && opence_dist_notice(&v, &notice) == 1);
    CHECK(strlen(notice.text) == 159);
    p[9] = '\n'; p[10] = 0xff;
    CHECK(opence_dist_notice(&v, &notice) == 1 && notice.text[1] == '?' && notice.text[2] == '?');
    CHECK(opence_dist_init(&it, p, 168, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) == OPENCE_DIST_ROUTE);
    memset(&saved_notice, 0x73, sizeof(saved_notice)); notice = saved_notice;
    p[167] = 'Z'; CHECK(opence_dist_notice(&v, &notice) < 0 && !memcmp(&notice, &saved_notice, sizeof(notice)));
    p[167] = 0; p[11] = 0;
    CHECK(opence_dist_init(&it, p, 168, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);
    header(p, 8, 17, 0, 9);
    CHECK(opence_dist_init(&it, p, 8, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) < 0);
    memset(p, 0, 16); header(p, 16, 13, 1, 9); put32(p + 12, 0xabcd1234);
    CHECK(opence_dist_init(&it, p, 16, OPENCE_DIST_TCP, OPENCE_DIST_FROM_HOST) == 1);
    CHECK(opence_dist_next(&it, &v) == 1 && opence_dist_pickup(&v, 0, &pickup) == 1);
    CHECK(opence_dist_init(&it, p, 16, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) == OPENCE_DIST_ROUTE);
    p[9] = 5; CHECK(opence_dist_pickup(&v, 0, &pickup) < 0); p[9] = 0;
    put16(p + 10, 0xffff); CHECK(opence_dist_pickup(&v, 0, &pickup) < 0); put16(p + 10, 0);
    p[8] = 128; CHECK(opence_dist_pickup(&v, 0, &pickup) < 0); p[8] = 0;
    put32(p + 12, UINT32_MAX); CHECK(opence_dist_pickup(&v, 0, &pickup) < 0);
}
static void oracle(const char *path)
{
    FILE *f = fopen(path, "rb");
    uint8_t p[1412], mixed[1200]; int type, length;
    unsigned count = 0, mixed_count = 0, mixed_unit = 0;
    size_t mixed_size = 8;
    CHECK(f != NULL); if (!f) return;
    while ((type = fgetc(f)) != EOF) {
        opence_dist_view_t v;
        length = fgetc(f);
        if (length >= 0) { int high = fgetc(f); length = high < 0 ? -1 : length + high * 256; }
        CHECK(length > 0 && length <= 1412);
        if (length <= 0 || length > 1412) break;
        CHECK(fread(p, 1, (size_t)length, f) == (size_t)length);
        memset(&v, 0, sizeof(v)); v.entries = p; v.size = (size_t)length; v.count = 1;
        {
            unsigned kind = type == 'V' ? 4 : type == 'S' ? 3 : type == 'A' ? 15 :
                            type == 'T' ? 6 : type == 'D' ? 10 : type == 'P' ? 19 :
                            type == 'U' && !mixed_unit ? 2 : 0;
            if (kind) {
                size_t prefix = type == 'A' ? 4 : 0;
                size_t bytes = 8 + prefix + (size_t)length;
                CHECK(mixed_size + bytes <= sizeof(mixed));
                if (mixed_size + bytes <= sizeof(mixed)) {
                    uint8_t *entry = mixed + mixed_size;
                    put16(entry, (unsigned)(bytes - 2)); entry[2] = (uint8_t)kind; entry[3] = 1;
                    put32(entry + 4, 7); if (prefix) put32(entry + 8, 0x12345678);
                    memcpy(entry + 8 + prefix, p, (size_t)length);
                    mixed_size += bytes; ++mixed_count;
                    if (kind == 2) mixed_unit = 1;
                }
            }
        }
        if (type == 'O') {
            opence_object_change_t o, saved;
            size_t i;
            v.kind = 5; memset(&saved, 0x33, sizeof(saved));
            CHECK(opence_dist_object(&v, 0, &o) == 1);
            CHECK((uint32_t)o.object_id == 0x81231fff && o.change == p[0]);
            if (!o.change) {
                CHECK((uint32_t)o.definition_id == 0x9abc4567 && o.owner_team == -1);
                CHECK(o.position[2] == 3 && o.velocity[0] == -0.25f);
                CHECK(o.colors[3][2] == 0.75f && o.region_permutations[7] == 247);
            }
            for (i = 0; i < 132; ++i) {
                v.size = i; o = saved;
                CHECK(opence_dist_object(&v, 0, &o) < 0 && !memcmp(&o, &saved, sizeof(o)));
            }
            v.size = 132; p[0] = 2; CHECK(opence_dist_object(&v, 0, &o) < 0);
        } else if (type == 'U') {
            opence_unit_state_t u;
            size_t offset = 0, i;
            v.kind = 2;
            CHECK(opence_dist_unit(&v, &offset, &u) == 1 && offset == v.size);
            CHECK(u.player == 127 && u.flags == p[1] && u.parts == p[2]);
            if(u.flags==(OPENCE_UNIT_ALIVE|OPENCE_UNIT_PLACED) && !(u.parts&OPENCE_UNIT_RIDING)) {
                uint8_t encoded[64];
                CHECK(opence_dist_encode_prediction(encoded,sizeof encoded,&u)==v.size && !memcmp(encoded,p,v.size));
                for(size_t shortcap=0;shortcap<v.size;shortcap++) {
                    memset(encoded,0x39,sizeof encoded);
                    CHECK(!opence_dist_encode_prediction(encoded,shortcap,&u) && encoded[0]==0x39);
                }
            }
            if (u.flags & 1) {
                CHECK((uint32_t)u.unit_id == 0x81231fff && u.body == 65535 && u.shield == 16384);
                CHECK(u.vehicle_id == ((u.parts & 1) ? 0x12340009 : -1));
                CHECK(u.seat == ((u.parts & 1) ? 5 : -1));
                CHECK(u.up[2] == ((u.parts & 2) ? 0 : 32767));
                if (u.flags & 2) CHECK(u.position[2] == 3 && u.velocity[1] == -1024 && u.forward[0] == 32767);
                if (u.flags & 128) CHECK(u.predicted_tick == -12345);
                if (u.parts & 4) CHECK(u.damage[0] == 16384 && u.damage[3] == 65535);
                if (u.parts & 8) CHECK(u.powerup_ticks[0] == 17 && u.powerup_ticks[1] == 1234);
                if (u.parts & 16) CHECK(u.unit_flags == 3 && u.camouflage == 111);
            } else CHECK(u.unit_id == -1 && u.killer == ((u.parts & 32) ? 17 : 255));
            for (i = 0; i < v.size; ++i) {
                size_t full = v.size; v.size = i; offset = 0;
                CHECK(opence_dist_unit(&v, &offset, &u) < 0 && offset == 0); v.size = full;
            }
        } else if (type == 'I') {
            uint8_t encoded[52]; opence_player_input_t a = input();
            CHECK(length == 52 && opence_dist_encode_input(encoded, sizeof(encoded), &a) == 52);
            CHECK(!memcmp(encoded, p, 52));
        } else if (type == 'H') {
            uint8_t encoded[108]; opence_hit_report_t b = hit();
            CHECK(length == 108 && opence_dist_encode_hit(encoded, sizeof(encoded), &b) == 108);
            CHECK(!memcmp(encoded, p, 108));
        } else if (type == 'F') {
            uint8_t encoded[8];opence_fire_origin_t origin={127,{-1024,512,256}};
            CHECK(length==8 && opence_dist_encode_fire_origin(encoded,sizeof encoded,&origin)==8);
            CHECK(!memcmp(encoded,p,8));
        } else if (type == 'V') {
            opence_inventory_t inv;
            v.kind = 4;
            CHECK(opence_dist_inventory(&v, 0, &inv) == 1);
            CHECK((uint32_t)inv.unit_id == 0x81231fff && inv.grenades[1] == 16 && inv.current_weapon == 3);
            CHECK(inv.weapon_ids[0] == -1 && (uint32_t)inv.weapon_ids[3] == 0xabcd0009);
            CHECK(inv.rounds_total[3][1] == 1234 && inv.rounds_loaded[3][1] == -3 && inv.age[3] == 65535);
        } else if (type == 'S') {
            opence_player_statistics_t s;
            v.kind = 3;
            CHECK(opence_dist_statistics(&v, 0, &s) == 1);
            CHECK(s.player == 127 && s.sort_key == -123 && s.games_played == 321 && s.games_won == 11);
            CHECK(s.kills_in_a_row == 9 && s.multiple_kills == 3 && s.last_kill_time == 12345);
            CHECK(s.kills[3] == 333 && s.assists[2] == 222 && s.friendly_fire_kills == 5);
            CHECK(s.deaths == 99 && s.suicides == 2 && s.shots_fired == INT32_MAX && s.shots_hit == 1234567);
            CHECK(s.seconds_online == 7654321 && s.killed_teammate_since_death == 1 && s.custom_data_size == 2);
            CHECK(s.multiplayer[0] == 0x34 && s.multiplayer[1] == 0x12);
        } else if (type == 'A') {
            opence_relayed_action_t a;
            uint8_t payload[24]; size_t offset = 0, i;
            put32(payload, 0x12345678); memcpy(payload + 4, p, (size_t)length);
            v.kind = 15; v.entries = payload; v.size += 4;
            CHECK(opence_dist_action(&v, &offset, &a) == 1 && offset == v.size);
            CHECK(a.host_update == 0x12345678 && a.player == 127 && a.parts == p[1]);
            CHECK(a.weapon == 3 && a.grenade == 1 && a.zoom == -1 && a.yaw == -12345 && a.pitch == 23456);
            CHECK(a.throttle[0] == -127 && a.throttle[1] == 127 && a.trigger == 231 && a.buttons[0] == 0x8505);
            for (i = 1; i < 4; ++i)
                CHECK(a.buttons[i] == ((a.parts & (1u << (i - 1))) ? (uint16_t)(a.buttons[i - 1] ^ (1u << i)) : a.buttons[i - 1]));
            for (i = 0; i < v.size; ++i) {
                size_t full = v.size; v.size = i; offset = 0;
                CHECK(opence_dist_action(&v, &offset, &a) < 0 && offset == 0); v.size = full;
            }
        } else if (type == 'T') {
            opence_object_state_t s;
            v.kind = 6;
            CHECK(opence_dist_object_state(&v, 0, &s) == 1);
            CHECK((uint32_t)s.object_id == 0x81231fff && s.flags == p[4] && s.predicted_tick == -12345);
            CHECK(s.position[2] == 3 && s.forward[0] == 32767 && s.up[2] == 32767 &&
                  s.velocity[1] == -1024 && s.angular_velocity[2] == 4096);
        } else if (type == 'D') {
            opence_damage_event_t d;
            v.kind = 10;
            CHECK(opence_dist_damage(&v, 0, &d) == 1);
            CHECK(d.kind == p[0] && d.player == 127 && d.object_id == (d.kind == 0 ? -1 : (int32_t)0x81231fffU));
            CHECK((uint32_t)d.damage.definition_id == 0x9abc4567 && d.damage.origin[2] == 3);
            CHECK(d.damage.owner_player == 255 && d.damage.owner_object_id == -1 && d.damage.owner_team == -1);
            CHECK(d.damage.direction[1] == 1 && d.damage.scale == 2.5f && d.damage.multiplier == 3.5f);
            CHECK(d.being_damaged_flags == 0x12345678 && d.shield_damage == 0.5f && d.body_damage == 0.25f);
            CHECK(d.body_multiplier == 1.25f && d.total_damage == 3 && d.body_part == -1 && d.node == -1);
            CHECK(d.region == 7 && d.material == 123 && d.killer_score == -456);
        } else if (type == 'R') {
            opence_slayer_player_t s;
            v.kind = 7; v.count = 0;
            CHECK(opence_dist_slayer(&v, 127, 3, OPENCE_RULES_UNKNOWN, &s) == OPENCE_DIST_UNSUPPORTED);
            CHECK(opence_dist_slayer(&v, 127, 3, OPENCE_RULES_STANDARD_SLAYER, &s) == 1);
            CHECK(s.postgame_state == 3 && s.team_score == -123 && s.individual_score == 987 && s.target == 17 && s.speed == 65535);
            CHECK(opence_dist_slayer(&v, 0, 0, OPENCE_RULES_STANDARD_SLAYER, &s) == 1 && s.speed == 0 && s.target == 255);
            CHECK(opence_dist_slayer(&v, 128, 0, OPENCE_RULES_STANDARD_SLAYER, &s) < 0);
        } else if (type == 'P') {
            opence_player_ping_t ping;
            v.kind = 19;
            CHECK(opence_dist_ping(&v, 0, &ping) == 1 && ping.player == 127 && ping.milliseconds == 65535);
        } else if (type == 'M') {
            opence_aim_assist_policy_t policy;
            v.kind = 90;
            CHECK(opence_dist_aim_assist(&v, &policy) == 1 && policy.block_mouse == p[0]);
        } else if (type == 'E') {
            opence_shield_effects_policy_t policy;
            v.kind = 91;
            CHECK(opence_dist_shield_effects(&v, &policy) == 1 && policy.effects == p[0]);
        } else if (type == 'K') {
            opence_pickup_t pickup;
            v.kind = 13;
            CHECK(opence_dist_pickup(&v, 0, &pickup) == 1);
            CHECK(pickup.player == 127 && pickup.kind == p[1] && (uint32_t)pickup.definition_id == 0x9abc4567);
            CHECK(pickup.count == (pickup.kind == OPENCE_PICKUP_AMMUNITION ? 120 : 0));
        } else if (type == 'N') {
            opence_host_notice_t notice;
            v.kind = 17; v.count = 0;
            CHECK(opence_dist_notice(&v, &notice) == 1);
            CHECK(!strcmp(notice.text, length == 1 ? "" : "Hi??"));
        } else CHECK(0);
        ++count;
    }
    CHECK(!ferror(f)); fclose(f);
    CHECK(count == 137); /* Original102 +18 host-state +9 policies +5 pickups +2 notices +1 fire origin. */
    {
        opence_dist_iter_t it; opence_dist_view_t v; unsigned received = 0;
        header(mixed, mixed_size, 16, 0, 8);
        CHECK(opence_dist_init(&it, mixed, mixed_size, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) == 1);
        CHECK(it.tick == 8);
        while (opence_dist_next(&it, &v) == 1) {
            CHECK(v.tick == 7); ++received;
            switch (v.kind) {
            case 2: {opence_unit_state_t s; size_t off = 0; CHECK(opence_dist_unit(&v, &off, &s) == 1); break;}
            case 3: {opence_player_statistics_t s; CHECK(opence_dist_statistics(&v, 0, &s) == 1); break;}
            case 4: {opence_inventory_t s; CHECK(opence_dist_inventory(&v, 0, &s) == 1); break;}
            case 6: {opence_object_state_t s; CHECK(opence_dist_object_state(&v, 0, &s) == 1); break;}
            case 10: {opence_damage_event_t s; CHECK(opence_dist_damage(&v, 0, &s) == 1); break;}
            case 15: {opence_relayed_action_t s; size_t off = 0; CHECK(opence_dist_action(&v, &off, &s) == 1); break;}
            case 19: {opence_player_ping_t s; CHECK(opence_dist_ping(&v, 0, &s) == 1); break;}
            default: CHECK(0);
            }
        }
        CHECK(received == mixed_count && mixed_count == 18);
        CHECK(opence_dist_init(&it, mixed, mixed_size, OPENCE_DIST_UDP, OPENCE_DIST_FROM_CLIENT) == OPENCE_DIST_ROUTE);
        header(mixed, mixed_size - 1, 16, 0, 8);
        CHECK(opence_dist_init(&it, mixed, mixed_size - 1, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) < 0);
    }
    printf("native oracle records %u\n", count);
}
static void fuzz(void)
{
    uint8_t p[1200]; uint32_t rng = 1; size_t run, i;
    for (run = 0; run < 10000; ++run) {
        opence_dist_iter_t it; opence_dist_view_t v; size_t size, count = 0;
        rng = rng * 1664525u + 1013904223u; size = 8 + rng % 1193;
        for (i = 0; i < size; ++i) { rng = rng * 1664525u + 1013904223u; p[i] = (uint8_t)(rng >> 24); }
        header(p, size, (unsigned)(run % 17), p[3], (int32_t)run);
        if (opence_dist_init(&it, p, size, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) == 1) {
            while (opence_dist_next(&it, &v) == 1) {
                ++count;
                if (v.kind == 2) {
                    opence_unit_state_t u; size_t offset = 0;
                    for (i = 0; i < v.count; ++i)
                        if (opence_dist_unit(&v, &offset, &u) != 1) break;
                }
            }
        }
        CHECK(count <= 149);
    }
}
static void test_fire_origins(void)
{
    opence_fire_origin_t origin={0,{0,0,0}};
    uint8_t bytes[16],before[16];memset(bytes,0x36,sizeof bytes);memcpy(before,bytes,sizeof bytes);
    for(size_t cap=0;cap<8;cap++)CHECK(!opence_dist_encode_fire_origin(bytes,cap,&origin) && !memcmp(bytes,before,sizeof bytes));
    origin.player=128;CHECK(!opence_dist_encode_fire_origin(bytes,sizeof bytes,&origin));origin.player=127;
    origin.offset[0]=1638;CHECK(opence_dist_encode_fire_origin(bytes,sizeof bytes,&origin)==8 && bytes[1]==0);
    origin.offset[0]=1639;CHECK(!opence_dist_encode_fire_origin(bytes,sizeof bytes,&origin));
    origin.offset[0]=-1639;CHECK(!opence_dist_encode_fire_origin(bytes,sizeof bytes,&origin));
    origin.offset[0]=1024;origin.offset[1]=1024;origin.offset[2]=1024;
    CHECK(!opence_dist_encode_fire_origin(bytes,sizeof bytes,&origin));
    origin.offset[2]=0;CHECK(opence_dist_encode_fire_origin(bytes+8,8,&origin)==8);
    CHECK(opence_dist_frame(bytes,sizeof bytes,OPENCE_DIST_FIRE_ORIGINS,1,123,bytes+8,8,
          OPENCE_DIST_UDP,OPENCE_DIST_FROM_CLIENT)==16);
    opence_dist_iter_t it;opence_dist_view_t view;
    CHECK(opence_dist_init(&it,bytes,16,OPENCE_DIST_UDP,OPENCE_DIST_FROM_CLIENT)==1 &&
          opence_dist_next(&it,&view)==1 && view.kind==93 && view.tick==123 && view.size==8);
    CHECK(opence_dist_init(&it,bytes,16,OPENCE_DIST_TCP,OPENCE_DIST_FROM_CLIENT)==OPENCE_DIST_ROUTE);
    CHECK(opence_dist_init(&it,bytes,16,OPENCE_DIST_UDP,OPENCE_DIST_FROM_HOST)==OPENCE_DIST_ROUTE);
    bytes[3]=2;CHECK(opence_dist_init(&it,bytes,16,OPENCE_DIST_UDP,OPENCE_DIST_FROM_CLIENT)==OPENCE_DIST_INVALID);
}
int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--vectors")) { vectors(); return 0; }
    test_frames(); test_batch(); test_numbers(); test_every_float(); test_units(); test_delta(); test_host_bounds(); test_policies(); test_fire_origins(); fuzz();
    if (argc == 3 && !strcmp(argv[1], "--oracle")) oracle(argv[2]);
    printf("sizes iterator=%zu view=%zu object=%zu unit=%zu input=%zu hit=%zu\n",
           sizeof(opence_dist_iter_t), sizeof(opence_dist_view_t), sizeof(opence_object_change_t),
           sizeof(opence_unit_state_t), sizeof(opence_player_input_t), sizeof(opence_hit_report_t));
    printf("host sizes inventory=%zu statistics=%zu action=%zu objectstate=%zu damage=%zu slayer=%zu ping=%zu\n",
           sizeof(opence_inventory_t), sizeof(opence_player_statistics_t), sizeof(opence_relayed_action_t),
           sizeof(opence_object_state_t), sizeof(opence_damage_event_t), sizeof(opence_slayer_player_t),
           sizeof(opence_player_ping_t));
    printf("policy sizes aim=%zu shield=%zu pickup=%zu notice=%zu\n", sizeof(opence_aim_assist_policy_t),
           sizeof(opence_shield_effects_policy_t), sizeof(opence_pickup_t), sizeof(opence_host_notice_t));
    printf("opence_distributed: %u failures / %u checks\n", failures, checks);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
