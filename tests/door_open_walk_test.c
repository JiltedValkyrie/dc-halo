/* What an OPEN door leaves at floor level for the walking body (docs/PERF_NOTES.md "K2: the player on OpenCE's mover", "K2-C3").
 *   door_open_walk_test <doorcoll.pak> <models.pak> <anims.pak> [verbose] [floor_machine_tags] [skip_tags]
 * level.c used to carry device_step, a second step-up invention that raised the body COLL_STEP over a low door lip. The player now walks on OpenCE's mover (src/actor_mover.c)
 * and the door panels only clip the finished step (level.c player_clip: devices_trace of the feet and the head sphere), so a lip left by an open door would be a wall.
 *
 * The panels are posed with the REAL device overlay, exactly as level.c pose_device / devices_refresh_poses do (and tests/bridge_test.c pose()): the model's rig from models.pak, the
 * baked `device position` clip of anims.pak at frame position * (frames - 1) (position 1 = the last frame = open, 0 = the first = closed), the rig skin, devices_box_pose. EVERY node
 * of the model is kept (no lift, no hiding). It then walks the body (feet sphere at the floor of the model origin, head sphere COLL_HEAD above, radius COLL_RADIUS) 0.3 wu in eight
 * headings from a 0.1 wu lattice over every model's bounds plus one wu and counts the sweeps that start free and are blocked, per pose: closed (the control: an empty model would
 * pass trivially), open (position 1) and three part-open poses (0.25 0.5 0.75: panels in motion). A model whose graph has no device position clip cannot be posed: it is counted as
 * `unposed` and listed, never silently passed.
 *
 * The a30 torpedo bridge (model 1924, 80% of the sweeps of the old headline number) is a floor machine and not a door: it is reported on its own line and left out of the headline.
 * Her fall-through-the-lift boot report, 2026-10-29: every lift/elevator machine (b40/c40's b40_lift1600 / b40_lift4800 / b40_towerlift, c10's lift, d40's elevator) is the same
 * floor-machine shape -- a horizontal travel slab, not a vertical door panel -- so the headline's horizontal "closed centre passes" sweep legitimately passes over it from the
 * side regardless of pose (the test's door-shaped assumption, not a collider bug: see tests/test_door_collision.py). floor_machine_tags (comma-separated model tags, argv[5], one
 * number per map since a lift's tag differs per package) adds them to the bridge's own reported line and out of the headline, the same carve-out BRIDGE_MODEL already gets.
 * Exit status: 1 when a pose could not be built or a pak could not be read; a blocked open pose is not a failure of this program (the python test holds the numbers). */
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "collision.h"
#include "devices.h"

#define BRIDGE_MODEL 1924u
#define MAX_FLOOR_MACHINES 16

typedef struct { uint32_t tag, first, count; } entry_t;
typedef struct { float to_node[12]; uint32_t offset, size; int32_t node; uint32_t pad; float lo[3], hi[3]; } part_t;

static devices_t D;
static coll_model_t models[8];
static uint32_t floor_machine_tags[MAX_FLOOR_MACHINES];
static unsigned floor_machine_count;
static uint32_t skip_tags[MAX_FLOOR_MACHINES];   /* argv[6]: machines that are neither door panels nor decks (pistons, louvres, lights): a collider the sweep has no invariant for */
static unsigned skip_count;

static int is_floor_machine(uint32_t tag) {
    if (tag == BRIDGE_MODEL) return 1;
    for (unsigned i = 0; i < floor_machine_count; i++) if (floor_machine_tags[i] == tag) return 1;
    return 0;
}

static uint8_t *slurp(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = memalign(32, (size_t)n + 1);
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

static float trace(float x, float y, float z, float dx, float dy) {
    float n[3], hn[3], a[3] = { x, y, z }, b[3] = { x + dx, y + dy, z }, ha[3] = { x, y, z + COLL_HEAD }, hb[3] = { x + dx, y + dy, z + COLL_HEAD };
    float f = devices_trace(&D, a, b, COLL_RADIUS, n), hf = devices_trace(&D, ha, hb, COLL_RADIUS, hn);
    return hf < f ? hf : f;
}

/* pose_device + devices_refresh_poses (tests/bridge_test.c pose()) */
static void pose(const rig_t *rig, const anim_set_t *set, const uint8_t *model, const uint32_t off[9], unsigned nodes, int clip, int frames, float position) {
    anim_orient_t o[ANIM_MAX_NODES];
    anim_mat_t world[ANIM_MAX_NODES], skin[ANIM_MAX_NODES], root;
    anim_orient_bind(model + off[0], (int)nodes, o);
    anim_orient_overlay_continuous(set, clip, position * (float)(frames - 1), 1.0f, o);   /* pose_device: not looping, not reversed, not discrete */
    anim_mat_identity(&root);
    anim_world(set, o, &root, world);
    rig_skin(rig, world, skin);
    for (unsigned b = 0; b < D.count; b++) {
        const float *sm = skin[D.boxes[b].node].elem;
        float row[12], inv[12];
        for (int r = 0; r < 3; r++) { for (int c = 0; c < 3; c++) row[r * 4 + c] = sm[c * 3 + r]; row[r * 4 + 3] = sm[9 + r]; }
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) inv[r * 4 + c] = row[c * 4 + r];
        for (int r = 0; r < 3; r++) inv[r * 4 + 3] = -(inv[r * 4] * row[3] + inv[r * 4 + 1] * row[7] + inv[r * 4 + 2] * row[11]);
        devices_box_pose(&D, b, inv, row);
    }
}

/* The sweeps of one pose. blocked = a start that is free whose 0.3 wu walk is stopped (a panel standing beside the opening is a wall: it counts).
 * Door axis: a walk along the door's own axis (+x / -x, the panels are thin in x), the model's length plus 2 wu from outside to outside, started on a 0.05 wu line across the width the
 * panels cover when closed (so every line is shut in the closed pose): `lines` = the free starts, `passes` = the lines that get through, `lip` = the lines that do NOT get through but
 * do when the whole body is raised by LIP_RAISE: a threshold edge lower than that is what the deleted device_step (a COLL_STEP raise) used to climb. */
#define LIP_RAISE 0.12f
/* CORNER_WU: the floor-level ends of a panel. The coll tag of a small or mustering door is a convex hull whose end faces slant (its planes are the coll tag's own, convert_collision
 * DCCB), so a body's feet sphere at the floor clears the lowest corner of the hull; the lines within CORNER_WU of the bounds' ends may pass a closed door, the centre may not.
 * `centre` counts the closed passes that are at least CORNER_WU inside the bounds. */
#define CORNER_WU 0.25f
typedef struct { long tried, blocked, lip, lines, passes, centre; } sweeps_t;
static void sweep(const float lo[3], const float hi[3], sweeps_t *s) {
    float z = COLL_RADIUS + 0.01f;
    for (float x = lo[0] - 1.0f; x <= hi[0] + 1.0f; x += 0.1f)
        for (float y = lo[1] - 1.0f; y <= hi[1] + 1.0f; y += 0.1f)
            for (int h = 0; h < 8; h++) {
                float a = h * 0.78539816f;
                if (trace(x, y, z, 0.002f * cosf(a), 0.002f * sinf(a)) < 1.0f) continue;   /* the start touches the model */
                s->tried++;
                if (trace(x, y, z, 0.3f * cosf(a), 0.3f * sinf(a)) < 1.0f) s->blocked++;
            }
    for (int dir = 0; dir < 2; dir++)
        for (float y = lo[1]; y <= hi[1]; y += 0.05f) {
            float x = dir ? hi[0] + 1.0f : lo[0] - 1.0f, run = (dir ? -1.0f : 1.0f) * (hi[0] - lo[0] + 2.0f);
            if (trace(x, y, z, 0.002f * (run > 0 ? 1.0f : -1.0f), 0.0f) < 1.0f) continue;
            s->lines++;
            if (trace(x, y, z, run, 0.0f) >= 1.0f) {
                s->passes++;
                if (y >= lo[1] + CORNER_WU && y <= hi[1] - CORNER_WU) s->centre++;
            }
            else if (trace(x, y, z + LIP_RAISE, run, 0.0f) >= 1.0f) s->lip++;
        }
}

enum { POSE_CLOSED, POSE_OPEN, POSE_QUARTER, POSE_HALF, POSE_THREE_QUARTERS, POSES };
static const float POSITION[POSES] = { 0.0f, 1.0f, 0.25f, 0.5f, 0.75f };
static const char *POSE_NAME[POSES] = { "closed", "open", "quarter", "half", "three-quarters" };

int main(int argc, char **argv) {
    uint8_t *buf = argc > 3 ? slurp(argv[1]) : NULL, *models_pak = argc > 3 ? slurp(argv[2]) : NULL, *anims_pak = argc > 3 ? slurp(argv[3]) : NULL;
    if (!buf) { printf("no doorcoll.pak, skipped\n"); return 0; }
    if (!models_pak || !anims_pak || memcmp(buf, "DCD2", 4)) { printf("FAIL: pak read (doorcoll.pak DCD2, models.pak, anims.pak)\n"); return 1; }
    int verbose = argc > 4;
    if (argc > 5) {
        for (const char *p = argv[5]; *p && floor_machine_count < MAX_FLOOR_MACHINES; ) {
            floor_machine_tags[floor_machine_count++] = (uint32_t)strtoul(p, NULL, 10);
            p = strchr(p, ',');
            if (!p) break;
            p++;
        }
    }
    if (argc > 6) {
        for (const char *p = argv[6]; *p && skip_count < MAX_FLOOR_MACHINES; ) {
            skip_tags[skip_count++] = (uint32_t)strtoul(p, NULL, 10);
            p = strchr(p, ',');
            if (!p) break;
            p++;
        }
    }
    uint32_t count;
    memcpy(&count, buf + 4, 4);
    const entry_t *entries = (const entry_t *)(buf + 8);
    const part_t *parts = (const part_t *)(buf + 8 + count * 12);
    float pos[3] = { 0, 0, 0 }, rot[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    int failures = 0;
    sweeps_t total[POSES], bridge[POSES];
    long models_posed = 0, unposed = 0, bridge_seen = 0, closed_through_open = 0, shut_models = 0;
    memset(total, 0, sizeof total);
    memset(bridge, 0, sizeof bridge);
    for (uint32_t e = 0; e < count; e++) {
        const entry_t *en = &entries[e];
        if (!en->count || en->count > 8) continue;
        { int skip = 0; for (unsigned q = 0; q < skip_count; q++) skip |= skip_tags[q] == en->tag; if (skip) continue; }
        uint32_t msz, asz, gsz, dsz;
        const uint8_t *m = pak_find(models_pak, en->tag, &msz), *map = pak_find(anims_pak, en->tag, &asz);
        const uint8_t *graph = NULL, *dv = NULL;
        uint32_t antr = 0;
        if (m && map && !memcmp(map, "DCAR", 4)) {
            memcpy(&antr, map + 4, 4);
            graph = pak_find(anims_pak, 0x80000000u | antr, &gsz);
            dv = pak_find(anims_pak, ANIM_DEVICE_KEY | antr, &dsz);
        }
        uint16_t nodes = 0;
        uint32_t off[9] = { 0 };
        anim_set_t set;
        rig_t rig;
        int16_t dpos = -1, dpow = -1;
        int posable = m && graph && dv;
        if (posable) {
            memcpy(&nodes, m + 4, 2);
            memcpy(off, m + 36, sizeof(off));
            posable = !anim_set_init(&set, graph, gsz) && !rig_init(&rig, m + off[0], nodes, map + 12) && !anim_device_find(dv, dsz, &dpos, &dpow) && dpos >= 0;
        }
        if (!posable) { unposed++; if (verbose) printf("model %u: no device position clip, NOT posed\n", en->tag); continue; }
        int frames = anim_frame_count(&set, dpos);
        long closed_passes = 0;
        for (int p = 0; p < POSES; p++) {
            devices_init(&D);
            float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
            for (uint32_t j = 0; j < en->count; j++) {
                const part_t *pt = &parts[en->first + j];
                if (coll_model_parse(buf + pt->offset, pt->size, &models[j])) { printf("FAIL: model %u part %u parse\n", en->tag, j); failures++; continue; }
                devices_add_model(&D, 4, pos, rot, &models[j], pt->to_node, pt->node, pt->lo, pt->hi);
                for (int k = 0; k < 3; k++) { if (pt->lo[k] < lo[k]) lo[k] = pt->lo[k]; if (pt->hi[k] > hi[k]) hi[k] = pt->hi[k]; }
            }
            pose(&rig, &set, m, off, nodes, dpos, frames, POSITION[p]);
            sweeps_t s;
            memset(&s, 0, sizeof s);
            sweep(lo, hi, &s);
            sweeps_t *sum = is_floor_machine(en->tag) ? &bridge[p] : &total[p];
            sum->tried += s.tried; sum->blocked += s.blocked; sum->lip += s.lip; sum->lines += s.lines; sum->passes += s.passes; sum->centre += s.centre;
            if (p == POSE_CLOSED) closed_passes = s.passes;
            if (p == POSE_OPEN && !is_floor_machine(en->tag)) {
                shut_models += closed_passes == 0;
                closed_through_open += closed_passes == 0 && s.passes > 0;
                if (closed_passes == 0 && s.passes == 0) printf("shut no passage model %u\n", en->tag);   /* listed by name: the python test pins them */
            }
            if (verbose) printf("model %u %s: tried %ld blocked %ld lip %ld, door axis lines %ld pass %ld\n", en->tag, POSE_NAME[p], s.tried, s.blocked, s.lip, s.lines, s.passes);
        }
        if (is_floor_machine(en->tag)) bridge_seen++; else models_posed++;
    }
    for (int p = 0; p < POSES; p++)
        printf("pose %s tried %ld blocked %ld lip %ld door-axis lines %ld pass %ld\n", POSE_NAME[p], total[p].tried, total[p].blocked, total[p].lip, total[p].lines, total[p].passes);
    printf("closed centre passes %ld (the passes of the closed pose at least %.2f wu inside the panel ends)\n", total[POSE_CLOSED].centre, CORNER_WU);
    printf("doors: %ld models posed, %ld unposed (no device position clip), %ld of %ld closed-shut models open a passage along their axis\n", models_posed, unposed, closed_through_open, shut_models);
    if (bridge_seen)
        printf("bridge (floor machine, not in the headline): closed blocked %ld of %ld, open blocked %ld of %ld, lip %ld\n", bridge[POSE_CLOSED].blocked, bridge[POSE_CLOSED].tried, bridge[POSE_OPEN].blocked, bridge[POSE_OPEN].tried, bridge[POSE_OPEN].lip);
    if (failures) printf("FAILED (%d)\n", failures);
    free(buf); free(models_pak); free(anims_pak);
    return failures != 0;
}
