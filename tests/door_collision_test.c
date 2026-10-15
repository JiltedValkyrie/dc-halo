/* The baked OpenCE coll tag of door blast half (assets_build/a10/campaign/doorcoll.pak): crouched Chief fits under, standing does not. */
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "collision.h"
#include "devices.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

#define HALF_GATE_MODEL 2268u   /* levels\a10\devices\doors\door blast half\door blast half, model tag */
#define CLOSED_MODEL 2251u

typedef struct { uint32_t tag, first, count; } entry_t;
typedef struct { float to_node[12]; uint32_t offset, size; } part_t;

int main(int argc, char **argv) {
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : NULL;
    if (!f) { printf("no doorcoll.pak, skipped\n"); return 0; }
    fseek(f, 0, SEEK_END); long size = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *buf = memalign(32, (size_t)size);
    CHECK(buf && fread(buf, 1, (size_t)size, f) == (size_t)size && !memcmp(buf, "DCDC", 4), "pak read");
    fclose(f);
    uint32_t count; memcpy(&count, buf + 4, 4);
    const entry_t *entries = (const entry_t *)(buf + 8);
    const part_t *parts = (const part_t *)(buf + 8 + count * 12);

    float pos[3] = { 0, 0, 0.01f }, rot[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, lo[3] = { -.3f, -1.5f, -.7f }, hi[3] = { .3f, 1.5f, 1.4f }, nrm[3];
    for (unsigned model = 0; model < 2; model++) {
        uint32_t tag = model ? CLOSED_MODEL : HALF_GATE_MODEL;
        devices_t d;
        devices_init(&d);
        coll_model_t models[8];
        const entry_t *e = NULL;
        for (uint32_t i = 0; i < count; i++) if (entries[i].tag == tag) e = &entries[i];
        CHECK(e && e->count && e->count <= 8, "model %u missing", tag);
        if (!e) continue;
        for (uint32_t j = 0; j < e->count; j++) {
            const part_t *p = &parts[e->first + j];
            CHECK(!coll_model_parse(buf + p->offset, p->size, &models[j]), "parse part %u", j);
            devices_add_model(&d, 4, pos, rot, lo, hi, &models[j], p->to_node);
        }
        float feet = pos[2] + COLL_RADIUS;
        float a[3] = { -2, 0, feet }, b[3] = { 2, 0, feet };
        float crouched = devices_trace(&d, (float[3]){ -2, 0, feet + COLL_CROUCH_HEAD }, (float[3]){ 2, 0, feet + COLL_CROUCH_HEAD }, COLL_RADIUS, nrm);
        float standing = devices_trace(&d, (float[3]){ -2, 0, feet + COLL_HEAD }, (float[3]){ 2, 0, feet + COLL_HEAD }, COLL_RADIUS, nrm);
        float walk = devices_trace(&d, a, b, COLL_RADIUS, nrm);
        if (model == 0) {
            CHECK(walk == 1, "feet sphere blocked by half gate (%.3f)", walk);
            CHECK(crouched == 1, "crouched head blocked by half gate (%.3f)", crouched);
            CHECK(standing < 0.6f && nrm[0] < -0.5f, "standing head passed under half gate (%.3f, n.x %.2f)", standing, nrm[0]);
        } else {
            CHECK(walk < 0.6f && crouched < 0.6f && standing < 0.6f, "closed door lets the body through");
        }
    }
    free(buf);
    printf(failures ? "FAILED (%d)\n" : "door collision passed\n", failures);
    return failures != 0;
}
