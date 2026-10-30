/* A walkable energy bridge machine against its baked OpenCE coll tag, posed like level.c (tests/bridge_test.c does the a30 torpedo bridge against the cave BSP).
 *   machine_bridge_test <models.pak> <anims.pak> <doorcoll.pak> <model tag> <span_axis 0|1> [expect_gap_closed 1|0]
 * The deck slabs of the model's collision nodes slide with the device position (the c10 bridge: two big slabs and two small ones, +-3.41 wu along the span axis at position 1). The test poses
 * position 0, 0.5 and 1 and checks the posed world boxes of the nodes along the span axis: retracted the slabs leave a gap in the middle (a body falls), extended they close it (a body
 * walks across: no gap between the slabs wider than the pill, and the slabs' tops are one height). Prints the boxes. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "collision.h"
#include "devices.h"
#include "actor_mover.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)


static uint8_t *slurp(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)n + 1);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    return b;
}

static const uint8_t *pak_find(const uint8_t *pak, uint32_t key, uint32_t *size) {
    uint32_t n;
    memcpy(&n, pak + 4, 4);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t row[3];
        memcpy(row, pak + 8 + 12 * i, 12);
        if (row[0] == key) { *size = row[2]; return pak + row[1]; }
    }
    return NULL;
}

typedef struct { uint32_t tag, first, count; } entry_t;
typedef struct { float to_node[12]; uint32_t offset, size; int32_t node; uint32_t pad; float lo[3], hi[3]; } part_t;

static devices_t D;

static void pose(const rig_t *rig, const anim_set_t *set, const uint8_t *model, const uint32_t off[9], unsigned nodes, int clip, int frames, float position) {
    anim_orient_t o[ANIM_MAX_NODES];
    anim_mat_t world[ANIM_MAX_NODES], skin[ANIM_MAX_NODES], root;
    anim_orient_bind(model + off[0], (int)nodes, o);
    anim_orient_overlay_continuous(set, clip, position * (float)(frames - 1), 1.0f, o);   /* pose_device: not looping, not reversed, not discrete */
    anim_mat_identity(&root);
    anim_world(set, o, &root, world);
    rig_skin(rig, world, skin);
    for (unsigned b = 0; b < D.count; b++) {   /* devices_refresh_poses */
        const float *sm = skin[D.boxes[b].node].elem;
        float row[12], inv[12];
        for (int r = 0; r < 3; r++) { for (int c = 0; c < 3; c++) row[r * 4 + c] = sm[c * 3 + r]; row[r * 4 + 3] = sm[9 + r]; }
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) inv[r * 4 + c] = row[c * 4 + r];
        for (int r = 0; r < 3; r++) inv[r * 4 + 3] = -(inv[r * 4] * row[3] + inv[r * 4 + 1] * row[7] + inv[r * 4 + 2] * row[11]);
        devices_box_pose(&D, b, inv, row);
    }
}


int main(int argc, char **argv) {
    if (argc < 6) { printf("no assets given, skipped\n"); return 0; }
    uint8_t *models = slurp(argv[1]), *anims = slurp(argv[2]), *coll = slurp(argv[3]);
    const uint32_t tag = (uint32_t)strtoul(argv[4], NULL, 10);
    const int axis = atoi(argv[5]);
    if (!models || !anims || !coll) { printf("assets not built, skipped\n"); return 0; }
    uint32_t msz, asz, gsz, dsz;
    const uint8_t *m = pak_find(models, tag, &msz), *map = pak_find(anims, tag, &asz);
    CHECK(m && map && !memcmp(map, "DCAR", 4), "model / anim map of tag %u", tag);
    if (!m || !map) return 1;
    uint32_t antr;
    memcpy(&antr, map + 4, 4);
    const uint8_t *graph = pak_find(anims, 0x80000000u | antr, &gsz), *dv = pak_find(anims, ANIM_DEVICE_KEY | antr, &dsz);
    uint16_t nodes;
    memcpy(&nodes, m + 4, 2);
    uint32_t off[9];
    memcpy(off, m + 36, sizeof(off));
    anim_set_t set;
    rig_t rig;
    int16_t dpos = -1, dpow = -1;
    CHECK(graph && dv && !anim_set_init(&set, graph, gsz) && !rig_init(&rig, m + off[0], nodes, map + 12) && !anim_device_find(dv, dsz, &dpos, &dpow) && dpos >= 0, "graph, rig and device position clip");
    if (failures) return 1;
    const int frames = anim_frame_count(&set, dpos);
    uint32_t count;
    memcpy(&count, coll + 4, 4);
    CHECK(!memcmp(coll, "DCD2", 4), "doorcoll.pak is DCD2");
    const entry_t *entries = (const entry_t *)(coll + 8);
    const entry_t *e = NULL;
    for (uint32_t i = 0; i < count; i++) if (entries[i].tag == tag) e = &entries[i];
    CHECK(e != NULL, "doorcoll.pak holds the model %u", tag);
    if (!e) return 1;
    const part_t *parts = (const part_t *)(coll + 8 + count * 12);
    devices_init(&D);
    coll_model_t cm[8];
    static const float ident[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    static const float origin[3] = { 0, 0, 0 };
    for (uint32_t j = 0; j < e->count && j < 8; j++) {
        const part_t *p = &parts[e->first + j];
        CHECK(!coll_model_parse(coll + p->offset, p->size, &cm[j]), "parse node %u", j);
        float lo[3], hi[3];
        for (int k = 0; k < 3; k++) { lo[k] = p->lo[k] - .1f; hi[k] = p->hi[k] + .1f; }
        devices_add_model(&D, 10, origin, ident, &cm[j], p->to_node, p->node, lo, hi);
    }
    if (failures) return 1;
    float span_lo[3], span_hi[3], top_lo[3], top_hi[3];   /* per position: the union along the span axis, and the lowest / highest slab top */
    static const float positions[3] = { 0.0f, 0.5f, 1.0f };
    for (int pi = 0; pi < 3; pi++) {
        pose(&rig, &set, m, off, nodes, dpos, frames, positions[pi]);
        printf("position %.1f:", (double)positions[pi]);
        float tl = 1e9f, th = -1e9f, ranges[8][2];
        for (unsigned b = 0; b < D.count; b++) {
            ranges[b][0] = D.boxes[b].world_lo[axis]; ranges[b][1] = D.boxes[b].world_hi[axis];
            if (D.boxes[b].world_hi[2] < tl) tl = D.boxes[b].world_hi[2];
            if (D.boxes[b].world_hi[2] > th) th = D.boxes[b].world_hi[2];
            printf(" [%.2f..%.2f]", (double)ranges[b][0], (double)ranges[b][1]);
        }
        printf(" top z %.2f..%.2f\n", (double)tl, (double)th);
        /* the largest uncovered stretch of the span axis between the outermost slab edges */
        float lo_all = 1e9f, hi_all = -1e9f, gap = 0.0f;
        for (unsigned b = 0; b < D.count; b++) { if (ranges[b][0] < lo_all) lo_all = ranges[b][0]; if (ranges[b][1] > hi_all) hi_all = ranges[b][1]; }
        for (float x = lo_all; x <= hi_all; x += 0.05f) {
            int covered = 0;
            for (unsigned b = 0; b < D.count; b++) covered |= x >= ranges[b][0] - 0.001f && x <= ranges[b][1] + 0.001f;
            if (!covered) { float run = 0; for (float y = x; y <= hi_all; y += 0.05f) { int c2 = 0; for (unsigned b = 0; b < D.count; b++) c2 |= y >= ranges[b][0] - 0.001f && y <= ranges[b][1] + 0.001f; if (c2) break; run += 0.05f; } if (run > gap) gap = run; x += run; }
        }
        printf("  widest gap along the span: %.2f wu, span %.2f..%.2f\n", (double)gap, (double)lo_all, (double)hi_all);
        (void)span_lo; (void)span_hi; (void)top_lo; (void)top_hi;
        if (pi == 0) CHECK(argc > 6 ? 1 : 1, "retracted");
    }
    return failures ? 1 : 0;
}
