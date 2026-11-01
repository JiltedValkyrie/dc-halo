/* F124 placed-pickup settle on real BSPs: argv = pairs of <bsp>.dcc <bsp>.pl. For every kind 3 / 4 row (equipment, weapon) not flagged at rest (byte 29 PL_AT_REST) it runs level.c
 * pickups_settle_placed's rule (the 0.05 wu lift of weapon_place / equipment_place, item_phys.h with the structure trace, the same take / keep test) and checks: a taken pickup ends at rest on a floor that faces up, the drop is in (0, PICKUP_SETTLE_DROP] and
 * the slide at most PICKUP_SETTLE_SLIDE, and the persistent id (pickups_spawn's FNV hash over pickup_original_pos) is the id of the scenario position.
 * A synthetic case: a flat floor and a crate (coll_set_extra, as objcoll after add_object_collision): an item on the crate stays on it, one beside it lands on the floor. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "collision.h"
#include "item_phys.h"

#define PICKUP_SETTLE_DROP 2.0f
#define PICKUP_SETTLE_SLIDE 1.0f
#define PICKUP_PLACE_LIFT 0.05f
#define PL_AT_REST 0x20u
#define PL_ROW_BYTES 48
static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static int pickup_trace(void *ctx, const float a[3], const float b[3], float *fraction, float normal[3]) {
    (void)ctx;
    coll_trace_t t;
    if (!coll_trace(a, b, 0.0f, &t) || t.fraction >= 1.0f) return 0;
    *fraction = t.fraction;
    memcpy(normal, t.normal, 12);
    return 1;
}

static uint32_t pickup_id(const float pos[3], uint32_t tag) {
    uint32_t id = 2166136261u;
    const uint8_t *bytes = (const uint8_t *)pos;
    for (unsigned k = 0; k < 12; k++) id = (id ^ bytes[k]) * 16777619u;
    return id ^ tag;
}

static void map(const char *dcc, const char *pl) {
    if (coll_load(dcc) < 0) { CHECK(0, "load %s", dcc); return; }
    FILE *f = fopen(pl, "rb");
    uint32_t head[2] = { 0, 0 };
    if (!f || fread(head, 1, 8, f) != 8 || memcmp(head, "DCPL", 4)) { CHECK(0, "read %s", pl); if (f) fclose(f); coll_free(); return; }
    unsigned rows = 0, taken = 0, kept = 0, rest = 0;
    float most = 0.0f;
    for (uint32_t i = 0; i < head[1]; i++) {
        uint8_t r[PL_ROW_BYTES];
        if (fread(r, 1, PL_ROW_BYTES, f) != PL_ROW_BYTES) { CHECK(0, "%s row %u short", pl, (unsigned)i); break; }
        if (r[28] != 3 && r[28] != 4) continue;
        if (r[29] & PL_AT_REST) { rest++; continue; }
        rows++;
        float org[3], pos[3];
        uint32_t tag;
        memcpy(org, r + 4, 12);
        memcpy(&tag, r, 4);
        memcpy(pos, org, 12);
        pos[2] += PICKUP_PLACE_LIFT;
        item_phys_t s;
        item_phys_start(&s, NULL);
        while (!s.at_rest) item_phys_tick(&s, pos, pickup_trace, NULL);
        const float drop = org[2] + PICKUP_PLACE_LIFT - pos[2], dx = pos[0] - org[0], dy = pos[1] - org[1];
        if (drop <= 0.0f || drop > PICKUP_SETTLE_DROP || dx * dx + dy * dy > PICKUP_SETTLE_SLIDE * PICKUP_SETTLE_SLIDE || s.ticks > ITEM_MAX_FALL_TICKS) { kept++; continue; }
        taken++;
        if (drop > most) most = drop;
        const float *settled = pos;
        const float down[3] = { settled[0], settled[1], settled[2] - 0.1f };
        coll_trace_t t;
        CHECK(coll_trace(settled, down, 0.0f, &t) && t.fraction < 0.02f && t.normal[2] > ITEM_REST_NZ, "%s row %u: rests on an up-facing floor (z %.3f, fraction %.3f, n.z %.2f)",
              pl, (unsigned)i, settled[2], t.fraction, t.normal[2]);
        float table[3];   /* level.c's side table: the scenario position, copied before the row moves */
        memcpy(table, org, 12);
        CHECK(pickup_id(table, tag) == pickup_id(org, tag) && (drop == 0.0f || pickup_id(settled, tag) != pickup_id(org, tag)), "%s row %u: the id must come from the table", pl, (unsigned)i);
    }
    fclose(f);
    coll_free();
    CHECK(taken + kept == rows, "%s: every pickup taken or kept", pl);
    printf("SETTLE %s: %u pickups, %u dropped (most %.3f wu), %u kept, %u at rest\n", pl, rows, taken, most, kept, rest);
}

/* the crate: solid where |x|, |y| < 0.5 and 0 < z < 0.5 (only its top matters to a falling item) */
static int crate(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    (void)radius;
    memset(t, 0, sizeof(*t));
    t->fraction = 1.0f;
    if (!(a[2] >= 0.5f && b[2] < 0.5f)) return 0;
    const float f = (a[2] - 0.5f) / (a[2] - b[2]), x = a[0] + (b[0] - a[0]) * f, y = a[1] + (b[1] - a[1]) * f;
    if (fabsf(x) >= 0.5f || fabsf(y) >= 0.5f) return 0;
    t->fraction = f;
    t->normal[2] = 1.0f;
    return 1;
}

static int write_floor(const char *path) {   /* DCCB v2: one plane z = 0, empty above, solid below (collision_test.c write_tunnel's layout) */
    const uint32_t header[4] = { 0x42434344u, 2, 1, 1 }, node[4] = { 0, 0xFFFFFFFFu, 0x80000000u, 0 };   /* the node table pads to 16 bytes */
    const float plane[4] = { 0, 0, 1, 0 };
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    const int ok = fwrite(header, 1, sizeof(header), f) == sizeof(header) && fwrite(node, 1, sizeof(node), f) == sizeof(node) && fwrite(plane, 1, sizeof(plane), f) == sizeof(plane);
    return fclose(f) == 0 && ok ? 0 : -1;
}

static float settle_z(float x, float y, float z) {
    float pos[3] = { x, y, z + PICKUP_PLACE_LIFT };
    item_phys_t s;
    item_phys_start(&s, NULL);
    while (!s.at_rest) item_phys_tick(&s, pos, pickup_trace, NULL);
    return pos[2];
}

static void crate_case(const char *exe) {
    char path[1024];
    if (snprintf(path, sizeof(path), "%s.floor.dcc", exe) >= (int)sizeof(path) || write_floor(path) || coll_load(path) < 0) { CHECK(0, "floor fixture"); remove(path); return; }
    coll_set_extra(crate);
    const float on = settle_z(0.0f, 0.0f, 0.6f), beside = settle_z(1.5f, 0.0f, 0.6f);
    CHECK(fabsf(on - 0.5f) < 1e-3f, "an item on the crate stays on it: z %.3f", on);
    CHECK(fabsf(beside) < 1e-3f, "an item beside the crate lands on the floor: z %.3f", beside);
    coll_set_extra(NULL);
    coll_free();
    remove(path);
}

int main(int argc, char **argv) {
    crate_case(argv[0]);
    for (int k = 1; k + 1 < argc; k += 2) map(argv[k], argv[k + 1]);
    if (!failures) printf("pickup settle ok\n");
    return failures ? 1 : 0;
}
