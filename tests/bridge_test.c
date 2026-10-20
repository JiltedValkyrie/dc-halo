/* The a30 torpedo bridge (levels\a30\devices\torpedo_bridge, mach tag 1923, model 1924) against its baked OpenCE coll tag and the cave's BSP:
 *   gcc -std=gnu17 -Wall -Wextra -Werror -Dmemalign(a,n)=malloc(n) -Isrc -Ithird_party/sh4zam/include tests/bridge_test.c src/devices.c src/collision.c \
 *       src/anim.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm -o bridge_test
 *   bridge_test assets_build/a30/models.pak assets_build/a30/anims.pak assets_build/a30/campaign/doorcoll.pak assets_build/a30/bsp/a30_a.dcc
 * Poses the machine exactly as level.c pose_device / devices_refresh_poses do (the baked `device position` overlay at frame position * (frames - 1), the rig
 * skin, devices_box_pose), then drops a sphere straight down along the bridge's centre line (y = -5) onto the level BSP and the bridge together:
 * retracted (position 0) the cave floor has an open gap, extended (position 1) the deck closes it and a body walks from ledge to ledge.
 * Measured on the real data: the BSP floor (relative to the placement z 30.162) is 1.84, the gap is x -9 .. +9 along the centre line, the deck top is 1.82
 * (1.62 at the seam where the two arms meet). Skips without built assets. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "collision.h"
#include "devices.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

#define BRIDGE_MODEL 1924u
static const float PLACE[3] = { -189.35f, -5.0f, 30.162f };   /* scenario machine `bridge`, rotation 0 */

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

/* The height (relative to the placement) of what a sphere dropped at world x offset dx stands on: the nearer of the BSP and the bridge; -99 when nothing. */
static float support(float dx, int *by_device) {
    float a[3] = { PLACE[0] + dx, PLACE[1], PLACE[2] + 4.0f }, b[3] = { PLACE[0] + dx, PLACE[1], PLACE[2] - 20.0f }, n[3];
    coll_trace_t t;
    float fb = coll_trace(a, b, COLL_RADIUS, &t) ? t.fraction : 1.0f, fd = devices_trace(&D, a, b, COLL_RADIUS, n);
    if (by_device) *by_device = fd < fb;
    float f = fb < fd ? fb : fd;
    return f < 1.0f ? 4.0f - 24.0f * f - COLL_RADIUS : -99.0f;   /* the sphere centre stops COLL_RADIUS above the surface */
}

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
    if (argc < 5) { printf("no a30 assets given, skipped\n"); return 0; }
    uint8_t *models = slurp(argv[1]), *anims = slurp(argv[2]), *coll = slurp(argv[3]);
    if (!models || !anims || !coll || coll_load(argv[4])) { printf("a30 assets not built, skipped\n"); return 0; }
    uint32_t msz, asz, gsz, dsz;
    const uint8_t *m = pak_find(models, BRIDGE_MODEL, &msz), *map = pak_find(anims, BRIDGE_MODEL, &asz);
    CHECK(m && map && !memcmp(map, "DCAR", 4), "bridge model / anim map");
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
    CHECK(graph && dv && !anim_set_init(&set, graph, gsz) && !rig_init(&rig, m + off[0], nodes, map + 12) && !anim_device_find(dv, dsz, &dpos, &dpow) && dpos >= 0,
          "bridge graph, rig and device position clip");
    if (failures) return 1;
    int frames = anim_frame_count(&set, dpos);
    CHECK(nodes == 9 && frames == 250, "bridge has 9 nodes and a 250 frame clip (%u, %d)", nodes, frames);

    uint32_t count;
    memcpy(&count, coll + 4, 4);
    CHECK(!memcmp(coll, "DCD2", 4) && count == 1, "doorcoll.pak: DCD2 with the bridge only (%u models)", count);
    const entry_t *e = (const entry_t *)(coll + 8);
    const part_t *parts = (const part_t *)(coll + 8 + count * 12);
    CHECK(e->tag == BRIDGE_MODEL && e->count == 4, "four collision nodes (%u)", e->count);
    if (failures) return 1;

    devices_init(&D);
    coll_model_t cm[8];
    static const float ident[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    for (uint32_t j = 0; j < e->count && j < 8; j++) {
        const part_t *p = &parts[e->first + j];
        CHECK(!coll_model_parse(coll + p->offset, p->size, &cm[j]), "parse node %u", j);
        float lo[3], hi[3];
        for (int k = 0; k < 3; k++) { lo[k] = p->lo[k] - .1f; hi[k] = p->hi[k] + .1f; }
        devices_add_model(&D, 10, PLACE, ident, &cm[j], p->to_node, p->node, lo, hi);
    }

    /* retracted: the arms rest in the cliffs (the west one at x -36 .. -13 of the placement), so the pose is the bind pose of the model: this is the
     * regression of the baked overlay turning the west half round (rotation offsets only for nodes the tag flags) */
    pose(&rig, &set, m, off, nodes, dpos, frames, 0.0f);
    CHECK(fabsf(D.boxes[1].world_lo[0] - PLACE[0] + 36.2f) < 0.3f && fabsf(D.boxes[1].world_hi[0] - PLACE[0] + 13.3f) < 0.3f,
          "retracted west arm at x %+.1f .. %+.1f (expected -36.2 .. -13.3)", D.boxes[1].world_lo[0] - PLACE[0], D.boxes[1].world_hi[0] - PLACE[0]);
    CHECK(fabsf(D.boxes[3].world_lo[0] - PLACE[0] - 13.3f) < 0.3f && fabsf(D.boxes[3].world_hi[0] - PLACE[0] - 36.2f) < 0.3f, "retracted east arm at +13.3 .. +36.2");
    float floor_z = support(-20.0f, NULL);
    CHECK(fabsf(floor_z - 1.84f) < 0.05f, "cave floor at the west ledge is %.2f above the placement (expected 1.84)", floor_z);
    int gap_closed = 0;
    for (float dx = -7.0f; dx <= 7.0f; dx += 1.0f) gap_closed += support(dx, NULL) > -50.0f;
    CHECK(gap_closed == 0, "retracted: the gap in the cave floor is open (%d of 15 samples stand on something)", gap_closed);

    /* extended: the two arms meet in the middle and close the gap at the height of the floor, so a body walks from the west ledge to the east one */
    pose(&rig, &set, m, off, nodes, dpos, frames, 1.0f);
    CHECK(fabsf(D.boxes[1].world_hi[0] - PLACE[0] - 0.1f) < 0.3f && fabsf(D.boxes[3].world_lo[0] - PLACE[0] + 0.1f) < 0.3f,
          "extended arms meet at the centre (%+.1f, %+.1f)", D.boxes[1].world_hi[0] - PLACE[0], D.boxes[3].world_lo[0] - PLACE[0]);
    int on_deck = 0;
    for (float dx = -30.0f; dx <= 30.0f; dx += 0.5f) {
        int by_device = 0;
        float z = support(dx, &by_device);
        CHECK(z > -50.0f && fabsf(z - floor_z) < 0.25f, "extended: x %+.1f stands at %.2f (floor %.2f)", dx, z, floor_z);
        on_deck += by_device && fabsf(dx) < 8.0f;
    }
    CHECK(on_deck > 20, "extended: the deck itself carries the middle of the span (%d samples)", on_deck);
    float from[3] = { PLACE[0] - 24.0f, PLACE[1], PLACE[2] + floor_z + COLL_RADIUS + 0.05f }, to[3] = { PLACE[0] + 24.0f, PLACE[1], PLACE[2] + floor_z + COLL_RADIUS + 0.05f }, n[3];
    coll_trace_t t;
    CHECK(!coll_trace(from, to, COLL_RADIUS, &t) && devices_trace(&D, from, to, COLL_RADIUS, n) == 1.0f, "a body walks the extended bridge from ledge to ledge unobstructed");

    /* standing on the deck: level.c's fall trace goes COLL_STEP below a resting body; it must meet the deck as a floor (fraction < 1, a walkable normal),
     * not start inside it or pass through, at the arms and at the seam where they meet */
    for (float dx = -12.0f; dx <= 12.0f; dx += 1.5f) {
        int by_device = 0;
        float rest = PLACE[2] + support(dx, &by_device) + COLL_RADIUS + 0.01f;   /* just above where the sphere centre comes to rest */
        if (!by_device) continue;   /* the ledges are the BSP's */
        float top[3] = { PLACE[0] + dx, PLACE[1], rest }, low[3] = { PLACE[0] + dx, PLACE[1], rest - COLL_STEP }, dn[3];
        float f = devices_trace(&D, top, low, COLL_RADIUS, dn);
        CHECK(f < 1.0f && dn[2] >= 0.7f, "resting at x %+.1f: the step trace meets a floor (fraction %.2f, normal z %.2f)", dx, f, dn[2]);
    }

    printf(failures ? "FAILED (%d)\n" : "ok\n", failures);
    return failures != 0;
}
