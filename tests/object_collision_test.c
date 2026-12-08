/* Host test for src/objcoll.c with a synthetic objcoll.pak (DCOC v2, DCCB v3 box blobs):
 * gcc -O2 -Dmemalign\(a,n\)=malloc\(n\) -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/object_collision_test.c src/objcoll.c src/collision.c -lm */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "collision.h"
#include "objcoll.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

#define BOULDER 1001u   /* model tag: one part, box -0.5..0.5 x -0.5..0.5 x 0..1, to_node identity */
#define SHIFTED 1002u   /* one part, the same box in node space, to_node = model - (1 0 0): model box 0.5..1.5 in x */
#define LOG     1003u   /* one part, long box -0.2..0.2 x -1..1 x 0..1 */
#define NOCOLL  1004u   /* zero parts */

/* DCCB v3 solid box: six outward planes chained by their back sides; front of each is the empty leaf, the last back is solid. */
static size_t box_blob(uint8_t *out, const float lo[3], const float hi[3]) {
    uint32_t h[4] = { 0x42434344u, 3, 6, 6 };
    uint32_t nodes[20] = { 0 };   /* 6 x 12 B, padded to 80 */
    float planes[6][4] = { { 1, 0, 0, hi[0] }, { -1, 0, 0, -lo[0] }, { 0, 1, 0, hi[1] }, { 0, -1, 0, -lo[1] },
                           { 0, 0, 1, hi[2] }, { 0, 0, -1, -lo[2] } };
    for (uint32_t i = 0; i < 6; i++) {
        nodes[i * 3] = i;
        nodes[i * 3 + 1] = i < 5 ? i + 1 : 0xFFFFFFFFu;
        nodes[i * 3 + 2] = 0x80000000u;
    }
    uint32_t sheets[4] = { 0, 0, 0, 0 };
    size_t n = 0;
    memcpy(out + n, h, 16); n += 16;
    memcpy(out + n, nodes, 80); n += 80;
    memcpy(out + n, planes, 96); n += 96;
    memcpy(out + n, sheets, 16); n += 16;
    return n;   /* 208 */
}

static int write_pak(const char *path, int corrupt) {
    static uint8_t buf[4096];
    memset(buf, 0, sizeof(buf));
    const uint32_t tags[4] = { BOULDER, SHIFTED, LOG, NOCOLL }, parts[4] = { 1, 1, 1, 0 };
    const float box_lo[3][3] = { { -.5f, -.5f, 0 }, { -.5f, -.5f, 0 }, { -.2f, -1, 0 } };
    const float box_hi[3][3] = { { .5f, .5f, 1 }, { .5f, .5f, 1 }, { .2f, 1, 1 } };
    const float model_lo[4][3] = { { -.5f, -.5f, 0 }, { .5f, -.5f, 0 }, { -.2f, -1, 0 }, { 0, 0, 0 } };
    const float model_hi[4][3] = { { .5f, .5f, 1 }, { 1.5f, .5f, 1 }, { .2f, 1, 1 }, { 0, 0, 0 } };
    uint32_t h[4] = { 0x434F4344u, 2, 4, corrupt == 2 ? 1000u : 1u };   /* DCOC; one script-created boulder */
    memcpy(buf, h, 16);
    size_t at = 16;
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t first = i < 3 ? i : 3;
        memcpy(buf + at, &tags[i], 4); memcpy(buf + at + 4, &first, 4); memcpy(buf + at + 8, &parts[i], 4);
        memcpy(buf + at + 12, model_lo[i], 12); memcpy(buf + at + 24, model_hi[i], 12);
        at += 36;
    }
    const float script_pos[3] = { 30, 0, 0 };   /* a 'not automatic' boulder placement */
    memcpy(buf + at, &tags[0], 4); memcpy(buf + at + 4, script_pos, 12);
    at += 16;
    size_t parts_at = at, blob = (parts_at + 3 * 56 + 15) & ~(size_t)15;
    for (uint32_t i = 0; i < 3; i++) {
        float to_node[12] = { 1, 0, 0, i == 1 ? -1.0f : 0.0f, 0, 1, 0, 0, 0, 0, 1, 0 };
        uint32_t size = (uint32_t)box_blob(buf + blob, box_lo[i], box_hi[i]), offset = (uint32_t)blob;
        if (corrupt == 1 && i == 2) offset = 4000;
        memcpy(buf + parts_at + i * 56, to_node, 48);
        memcpy(buf + parts_at + i * 56 + 48, &offset, 4); memcpy(buf + parts_at + i * 56 + 52, &size, 4);
        blob += size;
    }
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int ok = fwrite(buf, 1, blob, f) == blob;
    return fclose(f) == 0 && ok ? 0 : -1;
}

static const float ident[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };

static int calls;
static int counting_hook(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    calls++;
    coll_trace_t inner;
    coll_trace(a, b, radius, &inner);   /* re-entry must not call the hook again */
    return objcoll_trace(a, b, radius, t);
}

int main(int argc, char **argv) {
    (void)argc;
    char path[1024];
    snprintf(path, sizeof(path), "%s.objcoll-test.pak", argv[0]);

    CHECK(write_pak(path, 1) == 0, "write corrupt pak");
    CHECK(objcoll_load(path) != 0 && !objcoll_loaded(), "corrupt pak accepted");
    CHECK(write_pak(path, 2) == 0, "write pak with a script count past the end");
    CHECK(objcoll_load(path) != 0 && !objcoll_loaded(), "oversized script table accepted");
    CHECK(write_pak(path, 0) == 0, "write pak");
    CHECK(objcoll_load(path) == 0 && objcoll_loaded(), "load pak");

    int boulder = objcoll_find_model(BOULDER), shifted = objcoll_find_model(SHIFTED), log = objcoll_find_model(LOG);
    CHECK(boulder == 0 && shifted == 1 && log == 2, "model lookup %d %d %d", boulder, shifted, log);
    CHECK(objcoll_find_model(NOCOLL) == -1 && objcoll_find_model(7) == -1, "model without parts found");
    /* script-created list: model tag and position (OpenCE not automatic placements) */
    CHECK(objcoll_script_created(BOULDER, (float[3]){ 30, 0, 0 }) && objcoll_script_created(BOULDER, (float[3]){ 30.01f, 0, 0 }),
          "script-created boulder not found");
    CHECK(!objcoll_script_created(BOULDER, (float[3]){ 5, 0, 0 }) && !objcoll_script_created(LOG, (float[3]){ 30, 0, 0 }),
          "automatic placement listed as script-created");

    coll_trace_t t;
    float a[3] = { 3, 0, .5f }, b[3] = { 7, 0, .5f };
    CHECK(!objcoll_trace(a, b, .2f, &t) && t.fraction == 1, "trace before build hit");

    /* a boulder at (5 0 0), a far one so the grid spans many cells, a rotated log, a shifted model */
    int rock = objcoll_add(boulder, (float[3]){ 5, 0, 0 }, ident, 1, 10);
    objcoll_add(boulder, (float[3]){ 120, 90, 0 }, ident, 1, 11);
    const float yaw90[9] = { 0, -1, 0, 1, 0, 0, 0, 0, 1 };   /* model x -> world y, model y -> world -x */
    objcoll_add(log, (float[3]){ 0, 10, 0 }, yaw90, 1, 12);
    objcoll_add(shifted, (float[3]){ 0, -10, 0 }, ident, 1, 13);
    CHECK(objcoll_add(-1, a, ident, 1, 0) == -1 && objcoll_add(99, a, ident, 1, 0) == -1, "bad entry added");
    CHECK(objcoll_build() == 0 && objcoll_count() == 4, "build");
    CHECK(objcoll_find_instance(12) == 2 && objcoll_find_instance(99) == -1, "instance lookup");

    /* boulder blocks a sweep: face at x 4.5, sphere 0.2 -> stops at x 4.3 of 3..7 */
    CHECK(objcoll_trace(a, b, .2f, &t) && fabsf(t.fraction - .325f) < .01f && t.normal[0] < -.99f,
          "boulder sweep %.3f n %.2f", t.fraction, t.normal[0]);
    float pass[3] = { 3, 1, .5f }, pass_end[3] = { 7, 1, .5f };
    CHECK(!objcoll_trace(pass, pass_end, .2f, &t), "sweep beside the boulder hit");

    /* hidden instance ignored, then back */
    objcoll_set_hidden(rock, 1);
    CHECK(!objcoll_trace(a, b, .2f, &t), "hidden boulder blocked");
    objcoll_set_hidden(rock, 0);
    CHECK(objcoll_trace(a, b, .2f, &t), "unhidden boulder clear");

    /* #142: a shield model's two states. objcoll_trace_entry tests another row on the instance and leaves it as it was (the log box, x -0.2..0.2: face 4.8 -> 4.6 of 3..7 = 0.4) */
    CHECK(fabsf(objcoll_trace_entry(rock, log, a, b, .2f) - .4f) < .01f && fabsf(objcoll_trace_entry(rock, boulder, a, b, .2f) - .325f) < .01f, "trace by entry");
    CHECK(objcoll_trace(a, b, .2f, &t) && fabsf(t.fraction - .325f) < .01f, "trace by entry changed the instance %.3f", t.fraction);
    CHECK(objcoll_trace_entry(rock, 99, a, b, .2f) == 1.0f && objcoll_trace_entry(99, boulder, a, b, .2f) == 1.0f, "trace by a bad entry or instance hit");
    CHECK(objcoll_set_entry(rock, log) == 0 && objcoll_trace(a, b, .2f, &t) && fabsf(t.fraction - .4f) < .01f, "set entry %.3f", t.fraction);
    CHECK(objcoll_set_entry(rock, 99) == -1 && objcoll_set_entry(99, boulder) == -1 && objcoll_instance((unsigned)rock)->entry == (uint32_t)log, "bad set entry applied");
    CHECK(objcoll_set_entry(rock, boulder) == 0 && objcoll_trace(a, b, .2f, &t) && fabsf(t.fraction - .325f) < .01f, "set entry back %.3f", t.fraction);

    /* rotated log: its long axis runs along world x, so a sweep along y at x 0.8 hits its -y face (y 9.8) with world normal -y */
    float ra[3] = { .8f, 8, .5f }, rb[3] = { .8f, 12, .5f };
    CHECK(objcoll_trace(ra, rb, .2f, &t) && fabsf(t.fraction - .4f) < .01f && t.normal[1] < -.99f,
          "rotated log %.3f n %.2f %.2f", t.fraction, t.normal[0], t.normal[1]);
    ra[0] = rb[0] = 1.5f;
    CHECK(!objcoll_trace(ra, rb, .2f, &t), "rotated log reached past its end");

    /* to_node: the shifted model's box sits at x 0.5..1.5 in model space */
    float sa[3] = { -1, -10, .5f }, sb[3] = { 3, -10, .5f };
    CHECK(objcoll_trace(sa, sb, .2f, &t) && fabsf(t.fraction - .325f) < .01f && t.normal[0] < -.99f,
          "to_node shift %.3f", t.fraction);

    /* long diagonal ray across the grid finds the far boulder */
    float la[3] = { 0, -30, .5f }, lb[3] = { 240, 210, .5f };
    CHECK(objcoll_trace(la, lb, 0, &t) && t.fraction < .53f && t.fraction > .48f, "long ray %.3f", t.fraction);

    /* through coll_trace (no level BSP loaded): the hook alone, ground on top of the boulder */
    coll_set_extra(objcoll_trace);
    float feet[3] = { 5, 0, 2 };
    CHECK(coll_ground(feet, 3) && fabsf(feet[2] - (1 + COLL_RADIUS)) < .01f, "ground on boulder z %.3f", feet[2]);
    float walk[3] = { 3, 0, .2f + .01f }, step[3] = { 2.5f, 0, 0 };
    CHECK(coll_slide(walk, step) && walk[0] < 4.31f, "slide into boulder x %.3f", walk[0]);

    /* the hook runs once per coll_trace (not again from inside itself), never from coll_model_trace */
    coll_set_extra(counting_hook);
    calls = 0;
    CHECK(coll_trace(a, b, .2f, &t) && calls == 1, "hook calls %d", calls);
    coll_set_extra(NULL);
    calls = 0;
    CHECK(!coll_trace(a, b, .2f, &t) && calls == 0, "cleared hook still used");

    objcoll_clear();
    CHECK(objcoll_count() == 0 && !objcoll_trace(a, b, .2f, &t), "clear");
    objcoll_free();
    CHECK(!objcoll_loaded() && objcoll_find_model(BOULDER) == -1 && !objcoll_script_created(BOULDER, (float[3]){ 30, 0, 0 }),
          "free");
    remove(path);
    printf(failures ? "FAILED (%d)\n" : "object collision passed\n", failures);
    return failures != 0;
}
