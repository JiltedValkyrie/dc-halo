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
    header(p, 8, 4, 0, 1);
    CHECK(opence_dist_init(&it, p, 8, OPENCE_DIST_UDP, OPENCE_DIST_FROM_HOST) == OPENCE_DIST_UNSUPPORTED);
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
static void oracle(const char *path)
{
    FILE *f = fopen(path, "rb");
    uint8_t p[132]; int type, length;
    unsigned count = 0;
    CHECK(f != NULL); if (!f) return;
    while ((type = fgetc(f)) != EOF) {
        opence_dist_view_t v;
        length = fgetc(f);
        CHECK(length > 0 && length <= 132);
        if (length <= 0 || length > 132) break;
        CHECK(fread(p, 1, (size_t)length, f) == (size_t)length);
        memset(&v, 0, sizeof(v)); v.entries = p; v.size = (size_t)length; v.count = 1;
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
        } else CHECK(0);
        ++count;
    }
    CHECK(!ferror(f)); fclose(f);
    CHECK(count == 102); /* 96 alive part combinations, 2 dead, 2 object, input, hit */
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
int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--vectors")) { vectors(); return 0; }
    test_frames(); test_batch(); test_numbers(); test_every_float(); test_units(); fuzz();
    if (argc == 3 && !strcmp(argv[1], "--oracle")) oracle(argv[2]);
    printf("sizes iterator=%zu view=%zu object=%zu unit=%zu input=%zu hit=%zu\n",
           sizeof(opence_dist_iter_t), sizeof(opence_dist_view_t), sizeof(opence_object_change_t),
           sizeof(opence_unit_state_t), sizeof(opence_player_input_t), sizeof(opence_hit_report_t));
    printf("opence_distributed: %u failures / %u checks\n", failures, checks);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
