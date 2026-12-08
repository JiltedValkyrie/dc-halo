/* The a30 torpedo bridge (levels\a30\devices\torpedo_bridge, mach tag 1923, model 1924) against its baked OpenCE coll tag and the cave's BSP:
 *   gcc -std=gnu17 -Wall -Wextra -Werror -Dmemalign(a,n)=malloc(n) -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/bridge_test.c src/devices.c src/collision.c \
 *       src/anim.c third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm -o bridge_test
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
#include "actor_mover.h"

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

/* level.c player_clip: both spheres of the pill swept through the machines */
static float player_clip(void *user, const float a[3], const float b[3], float height, float normal[3]) {
    float f = 1.0f;
    (void)user;
    for (int s = 0; s < 2; s++) {
        float pa[3] = { a[0], a[1], a[2] + (s ? height : 0.0f) }, pb[3] = { b[0], b[1], b[2] + (s ? height : 0.0f) }, n[3];
        float df = devices_trace(&D, pa, pb, amove_player_radius(), n);
        if (df < f) { f = df; memcpy(normal, n, 12); }
    }
    return f;
}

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

    /* K2: the PLAYER ON OPENCE'S MOVER as level.c player_walk_bip runs it (amove_player_step, then the machines clip the finished step with both spheres of the pill and a deck the body
     * lands on is its floor): with the a30_a .dcm (5th argument) it walks the extended bridge from the west ledge to the east one at three frame rates, grounded the whole way, on the deck's
     * height, with no airborne frame over the span. The deck is not in the BSP, so this is the only test of the support the clip gives the mover. */
    if (argc > 5) {
        amove_set_enabled(1);
        CHECK(amove_load(argv[5]) == 0, "the mover loads the a30_a .dcm");
        static const float fps_list[3] = { 30.0f, 15.0f, 60.0f };
        for (int fi = 0; fi < 3 && amove_on(); fi++) {
            float dt = 1.0f / fps_list[fi], step = 1.6f * dt, feet[3] = { PLACE[0] - 24.0f, PLACE[1], PLACE[2] + floor_z + COLL_RADIUS + 0.02f }, fall = 0.0f, zmin = 1e9f, zmax = -1e9f;
            int grounded = 0, airborne_on_deck = 0;
            amove_reset(AMOVE_PLAYER_BODY);
            for (int it = 0; it < (int)(60.0f / step); it++) {
                amove_player_in_t in = { { step, 0.0f }, { 1.0f, 0.0f }, dt, 0.0f, fall, !grounded, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
                amove_player_out_t out;
                if (amove_player_step(&in, feet, &out)) break;
                float origin[3];
                memcpy(origin, out.start, 12);
                fall = out.fall_speed; grounded = out.grounded;
                amove_clip_t clip;
                amove_player_clip(origin, feet, 0.0f, player_clip, NULL, &clip);
                if (clip.on_floor) { fall = 0.0f; grounded = 1; amove_player_on_floor(clip.floor_normal); }
                if (feet[0] > PLACE[0] - 9.0f && feet[0] < PLACE[0] + 9.0f) {
                    airborne_on_deck += !grounded;
                    if (feet[2] < zmin) zmin = feet[2];
                    if (feet[2] > zmax) zmax = feet[2];
                }
            }
            CHECK(feet[0] > PLACE[0] + 30.0f, "the player on the mover crosses the extended bridge at %.0f fps: ended at x %+.2f (target +24 and beyond)", fps_list[fi], feet[0] - PLACE[0]);
            CHECK(airborne_on_deck == 0, "no airborne frame over the span at %.0f fps (%d)", fps_list[fi], airborne_on_deck);
            CHECK(zmax - zmin < 0.05f && fabsf(zmin - (PLACE[2] + floor_z + COLL_RADIUS)) < 0.1f, "the deck keeps the body level at %.0f fps: z %.3f .. %.3f", fps_list[fi], zmin, zmax);
        }

        /* Settle ON THE DECK (K2 review B): the deck is not in the BSP, so the mover finds no support under it (bipmove sets airborne with depths_of_hell) and relies on the clip's
         * on_floor to ground it again. Drop the body onto the baked deck (devices_trace is the sweep, as in level.c player_clip), let it settle, then 120 frames standing and 120 walking
         * (4 s at 30 fps, the same time at the other rates): it must stay grounded every frame, keep its height within 0.02 wu of the settled one, and never flicker (no airborne frame,
         * no landing event after the settle). Spots over the arms and either side of the seam where they meet (x 0, +-0.35: the seam itself is a ZERO WIDTH crack of devices_trace, see below); the walk goes towards
         * and over the middle so the span stays on the deck. */
        static const float spots[6] = { -6.0f, -3.0f, -0.35f, 0.35f, 3.0f, 6.0f };
        for (int fi = 0; fi < 3 && amove_on(); fi++)
            for (int si = 0; si < 6; si++) {
                float dt = 1.0f / fps_list[fi], speed = 1.6f;
                int frames = (int)(4.0f * fps_list[fi] + 0.5f);
                float deck = support(spots[si], NULL);
                float feet[3] = { PLACE[0] + spots[si], PLACE[1], PLACE[2] + deck + COLL_RADIUS + 0.25f }, fall = 0.0f;
                int grounded = 0, settled_at = -1, flicker = 0, lands = 0, airborne = 0, was = 0;
                float z0 = 0.0f, zlo = 1e9f, zhi = -1e9f;
                amove_reset(AMOVE_PLAYER_BODY);
                for (int it = 0; it < 90 + 2 * frames; it++) {
                    int walking = settled_at >= 0 && it >= settled_at + frames;
                    float dir = spots[si] > 0.0f ? -1.0f : 1.0f;
                    amove_player_in_t in = { { walking ? dir * speed * dt : 0.0f, 0.0f }, { dir, 0.0f }, dt, 0.0f, fall, !grounded, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
                    amove_player_out_t out;
                    if (amove_player_step(&in, feet, &out)) break;
                    float origin[3];
                    memcpy(origin, out.start, 12);
                    fall = out.fall_speed; grounded = out.grounded;
                    amove_clip_t clip;
                    amove_player_clip(origin, feet, 0.0f, player_clip, NULL, &clip);
                    if (clip.on_floor) { fall = 0.0f; grounded = 1; amove_player_on_floor(clip.floor_normal); }
                    if (settled_at < 0) {
                        if (grounded && it > 2) { settled_at = it; z0 = feet[2]; zlo = zhi = z0; }
                        continue;
                    }
                    airborne += !grounded;
                    lands += out.landed && was;   /* a landing event after a frame that had been grounded: the body left the deck and came back */
                    flicker += grounded != was && it > settled_at + 1;
                    was = grounded;
                    if (feet[2] < zlo) zlo = feet[2];
                    if (feet[2] > zhi) zhi = feet[2];
                    if (it >= settled_at + 2 * frames) break;
                }
                CHECK(settled_at >= 0 && settled_at < 90, "the body dropped onto the deck at x %+.1f settles (%d) at %.0f fps", spots[si], settled_at, fps_list[fi]);
                CHECK(airborne == 0 && flicker == 0 && lands == 0, "deck x %+.1f at %.0f fps: %d airborne frames, %d grounded flips, %d landings after the settle", spots[si], fps_list[fi], airborne, flicker, lands);
                CHECK(zhi - zlo < 0.02f, "deck x %+.1f at %.0f fps: the body's height moves %.4f wu over %d standing + walking frames (z %.4f .. %.4f)", spots[si], fps_list[fi], zhi - zlo, 2 * frames, zlo, zhi);
                if (fi == 1 && getenv("VERBOSE")) printf("deck_settle x %+.1f settled_after %d frames z %.4f range %.5f\n", spots[si], settled_at, z0, zhi - zlo);
            }
    }

    printf(failures ? "FAILED (%d)\n" : "ok\n", failures);
    return failures != 0;
}
