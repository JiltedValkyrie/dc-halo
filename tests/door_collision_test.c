/* The baked OpenCE coll tag of the a10 doors (assets_build/a10/campaign/doorcoll.pak, DCD2): crouched Chief fits under the half
 * gate, standing does not; a node posed away (devices_box_pose with a synthetic skin, as level.c devices_refresh_poses does from
 * pose_device) moves its collision with it, so an open half gate lets the standing head pass, a closed blast door blocks and a
 * half-open one (inner pair away, outer pair still across) blocks the centre. */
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
#define BLAST_MODEL 2239u       /* door blast: four panel nodes 1..4 */

typedef struct { uint32_t tag, first, count; } entry_t;
typedef struct { float to_node[12]; uint32_t offset, size; int32_t node; uint32_t pad; float lo[3], hi[3]; } part_t;
_Static_assert(sizeof(part_t) == 88, "DCD2 part is 88 bytes");

int main(int argc, char **argv) {
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : NULL;
    if (!f) { printf("no doorcoll.pak, skipped\n"); return 0; }
    fseek(f, 0, SEEK_END); long size = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *buf = memalign(32, (size_t)size);
    CHECK(buf && fread(buf, 1, (size_t)size, f) == (size_t)size && !memcmp(buf, "DCD2", 4), "pak read");
    fclose(f);
    uint32_t count; memcpy(&count, buf + 4, 4);
    const entry_t *entries = (const entry_t *)(buf + 8);
    const part_t *parts = (const part_t *)(buf + 8 + count * 12);

    float pos[3] = { 0, 0, 0.01f }, rot[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, nrm[3];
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
            CHECK(p->node >= 0 && p->lo[0] <= p->hi[0] && p->lo[1] <= p->hi[1] && p->lo[2] <= p->hi[2], "part %u node/bounds", j);
            devices_add_model(&d, 4, pos, rot, &models[j], p->to_node, p->node, p->lo, p->hi);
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

    /* posed collision: skin = 3x4 row major, bind -> posed model space; inv_skin its rigid inverse (a pure lift here) */
    {
        const entry_t *half = NULL, *blast = NULL;
        for (uint32_t i = 0; i < count; i++) { if (entries[i].tag == HALF_GATE_MODEL) half = &entries[i]; if (entries[i].tag == BLAST_MODEL) blast = &entries[i]; }
        CHECK(half && blast && blast->count == 4 && blast->count <= 8, "posed models missing");
        if (half && blast) {
            for (unsigned pass = 0; pass < 4; pass++) {
                const entry_t *e = pass < 1 ? half : blast;
                devices_t d;
                devices_init(&d);
                coll_model_t models[8];
                for (uint32_t j = 0; j < e->count; j++) {
                    const part_t *p = &parts[e->first + j];
                    CHECK(!coll_model_parse(buf + p->offset, p->size, &models[j]), "posed parse part %u", j);
                    devices_add_model(&d, 4, pos, rot, &models[j], p->to_node, p->node, p->lo, p->hi);
                }
                /* lift[n] = how far node n is raised: the half gate rises clear; blast pass 1 all away, 2 inner pair (1,2) only, 3 none */
                for (unsigned b = 0; b < d.count; b++) {
                    float lift = 0;
                    if (pass == 0) lift = 3.0f;
                    else if (pass == 1) lift = 3.0f;
                    else if (pass == 2) lift = d.boxes[b].node <= 2 ? 3.0f : 0;
                    float skin[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, lift }, inv[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -lift };
                    devices_box_pose(&d, b, inv, skin);
                }
                float feet = pos[2] + COLL_RADIUS;
                if (pass == 0) {
                    float standing = devices_trace(&d, (float[3]){ -2, 0, feet + COLL_HEAD }, (float[3]){ 2, 0, feet + COLL_HEAD }, COLL_RADIUS, nrm);
                    CHECK(standing == 1, "standing head blocked by an open half gate (%.3f)", standing);
                } else {
                    float mid = devices_trace(&d, (float[3]){ -2, 0, .7f }, (float[3]){ 2, 0, .7f }, COLL_RADIUS, nrm);
                    if (pass == 1) CHECK(mid == 1, "open blast door still blocks (%.3f)", mid);
                    else CHECK(mid < 0.6f, "blast door centre passes with the %s pair across (%.3f)", pass == 2 ? "outer" : "both", mid);
                }
            }
        }
    }
    free(buf);
    printf(failures ? "FAILED (%d)\n" : "door collision passed\n", failures);
    return failures != 0;
}
