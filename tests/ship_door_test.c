/* Host test for work item F (ship presentation): unit_open / unit_close of a dropship and object_set_collideable, on the REAL a30 files.
 *   ship_door_test <assets_build/a30>
 * src/vehicle.c is included (the state machine and the pose fields), src/anim.c is linked (anim_orient_state, the code level.c pose_vehicle calls). OpenCE:
 * units/units.c unit_open :5436 / unit_close :5448 -> unit_animation_set_state (:10551: nothing happens when the state does not change; the clip is the `stand` unit
 * seat's animation slot 27 / 28, :10656), unit_animation_update :10419 (opening / closing hold their last frame), unit_animation_compute_interpolation_frame_count
 * :10027 (6 ticks), objects/objects.c object_scripting_set_collideable :763.
 *   gcc -std=gnu17 -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/ship_door_test.c src/anim.c third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"
#include "anim.h"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *p = malloc(*size + 64);
    uintptr_t a = ((uintptr_t)p + 3) & ~(uintptr_t)3;
    if (fread((void *)a, 1, *size, f) != *size) { fclose(f); return NULL; }
    fclose(f);
    return (void *)a;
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

static int no_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) { (void)ctx; (void)a; (void)b; (void)radius; (void)out; return 0; }
static const vehicle_world_t world = { no_trace, NULL };

static vehicle_defs_t defs;
static vehicles_t vs;

enum { DROPSHIP_MODEL = 1647, DROPSHIP_ANTR = 1657 };   /* a30 cache map tag indices: vehicles\c_dropship\c_dropship (mode, antr) */

static float quat_dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]; }
/* the same rotation: q and -q are one orientation */
static int same_rotation(const float *a, const float *b) { return fabsf(quat_dot(a, b)) > 0.999f; }

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: ship_door_test <assets dir>\n"); return 2; }
    char path[512];
    size_t size, vsize;
    snprintf(path, sizeof(path), "%s/vehicles.bin", argv[1]);
    void *vb = slurp(path, &vsize);
    snprintf(path, sizeof(path), "%s/models.pak", argv[1]);
    uint8_t *mp = slurp(path, &size);
    snprintf(path, sizeof(path), "%s/anims.pak", argv[1]);
    uint8_t *ap = slurp(path, &size);
    if (!vb || !mp || !ap) { printf("no assets\n"); return 2; }
    CHECK(vehicles_load(&defs, vb, vsize) == VEHICLE_LOAD_OK, "vehicles.bin loads");

    int ship = -1, warthog = -1, pelican = -1;
    for (unsigned t = 0; t < defs.type_count; t++) {
        if (defs.types[t].model_tag == DROPSHIP_MODEL) ship = (int)t;
        if (defs.types[t].vehicle_type == 1) warthog = (int)t;
        if (defs.types[t].vehicle_type == 3 && defs.types[t].model_tag != DROPSHIP_MODEL) pelican = (int)t;
    }
    CHECK(ship >= 0 && warthog >= 0 && pelican >= 0, "the c_dropship, the Warthog and the Pelican are in the table");
    if (ship < 0 || warthog < 0 || pelican < 0) return 1;
    const dcvh_type_t *st = &defs.types[ship];
    CHECK(st->door_open == 4 && st->door_close == 2, "the dropship's seat animations: opening clip %u, closing clip %u (DCN2 index + 1: 'stand opening' 3, 'stand closing' 1)", st->door_open, st->door_close);
    CHECK(defs.types[warthog].door_open == 0 && defs.types[warthog].door_close == 0, "the Warthog has no door clips");
    CHECK(defs.types[pelican].door_open == 0 && defs.types[pelican].door_close == 0, "the Pelican has no door clips");

    /* the real graph and model of the dropship */
    uint32_t ms, gs;
    const uint8_t *m = pak_find(mp, DROPSHIP_MODEL, &ms), *g = pak_find(ap, 0x80000000u | DROPSHIP_ANTR, &gs);
    CHECK(m && g, "model and graph of the dropship");
    if (!m || !g) return 1;
    anim_set_t set;
    CHECK(anim_set_init(&set, g, gs) == 0 && set.node_count == 3 && set.anim_count == 4, "graph: 3 nodes, 4 clips (idle, closing, hovering, opening)");
    CHECK(anim_find(&set, "stand opening") == st->door_open - 1 && anim_find(&set, "stand closing") == st->door_close - 1,
          "the baked clip indices are the clips named stand opening / stand closing");
    CHECK(anim_frame_count(&set, st->door_open - 1) == 14 && anim_frame_count(&set, st->door_close - 1) == 14, "14 frames each");
    uint16_t nn;
    uint32_t off[9];
    memcpy(&nn, m + 4, 2);
    memcpy(off, m + 36, sizeof(off));
    const uint8_t *nodes = m + off[0];
    CHECK(nn == 3, "model has the 3 nodes of the graph");

    int placement = -1;
    for (unsigned k = 0; k < defs.placement_count && placement < 0; k++) if (defs.placements[k].type == ship) placement = (int)k;
    CHECK(placement >= 0, "a dropship placement");
    vehicles_init(&vs);
    const int vi = vehicle_create(&vs, &defs, &world, placement, NULL, NULL, 0);
    CHECK(vi >= 0, "dropship created");
    if (vi < 0) return 1;
    vehicle_t *v = &vs.v[vi];
    vehicle_pose_t vp;
    vehicle_node_pose(&defs, v, &vp);
    CHECK(vp.door_clip == -1 && vp.door_prev_clip == -1 && vp.door_blend == 1.0f, "a new ship draws its default node orientations (no door state yet)");

    /* the bind pose of the model is NOT the closed pose: the scripts' unit_close right after object_create is what shuts the doors */
    anim_orient_t bind[3], pose[3], closed[3];
    anim_orient_bind(nodes, 3, bind);
    anim_orient_base(&set, 0, 0.0f, closed);   /* clip 0 'idle': the closed pose */
    CHECK(!same_rotation(bind[1].rot, closed[1].rot) && !same_rotation(bind[2].rot, closed[2].rot), "model default door orientations differ from the closed 'idle' pose (bind %.3f %.3f %.3f %.3f, closed %.3f %.3f %.3f %.3f)",
          bind[1].rot[0], bind[1].rot[1], bind[1].rot[2], bind[1].rot[3], closed[1].rot[0], closed[1].rot[1], closed[1].rot[2], closed[1].rot[3]);

    /* unit_close: the state starts, frame 0, blended 1/6 against the default pose */
    vehicle_door(&vs, vi, 0);
    vehicle_node_pose(&defs, v, &vp);
    CHECK(v->door_state == VEH_DOOR_CLOSING && v->door_tick == 0, "closing, tick 0");
    CHECK(vp.door_clip == st->door_close - 1 && vp.door_frame == 0.0f && vp.door_prev_clip == -1, "pose: the closing clip at frame 0, previous pose = the default orientations");
    CHECK(fabsf(vp.door_blend - 1.0f / 6.0f) < 1e-6f, "blend weight (tick + 1) / 6 = %.4f", vp.door_blend);
    vehicle_door(&vs, vi, 0);
    CHECK(v->door_tick == 0 && v->door_prev == VEH_DOOR_IDLE, "unit_close on a closing unit changes nothing (units.c:10598)");
    for (int i = 0; i < 3; i++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    vehicle_node_pose(&defs, v, &vp);
    CHECK(v->door_tick == 3 && vp.door_frame == 3.0f && fabsf(vp.door_blend - 4.0f / 6.0f) < 1e-6f, "3 ticks later: frame 3, weight 4/6 (tick %u, weight %.4f)", v->door_tick, vp.door_blend);
    for (int i = 0; i < 30; i++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    vehicle_node_pose(&defs, v, &vp);
    CHECK(vp.door_blend == 1.0f && vp.door_prev_clip == -1, "after 6 ticks no blend is left");
    memcpy(pose, bind, sizeof(pose));
    anim_orient_state(&set, vp.door_clip, vp.door_frame, vp.door_prev_clip, vp.door_prev_frame, vp.door_blend, pose);
    CHECK(same_rotation(pose[1].rot, closed[1].rot) && same_rotation(pose[2].rot, closed[2].rot), "33 ticks after unit_close the doors are in the closed pose and hold it (clip held at its last frame)");

    /* unit_open from the closed state: blends from the held closing clip, plays the opening clip */
    const unsigned held = v->door_tick;
    vehicle_door(&vs, vi, 1);
    vehicle_node_pose(&defs, v, &vp);
    CHECK(v->door_state == VEH_DOOR_OPENING && v->door_prev == VEH_DOOR_CLOSING && v->door_prev_tick == held, "opening, the closing state remembered with its %u ticks", held);
    CHECK(vp.door_clip == st->door_open - 1 && vp.door_prev_clip == st->door_close - 1 && fabsf(vp.door_blend - 1.0f / 6.0f) < 1e-6f, "pose: opening clip, blended from the closing clip");
    memcpy(pose, bind, sizeof(pose));
    anim_orient_state(&set, vp.door_clip, vp.door_frame, vp.door_prev_clip, vp.door_prev_frame, vp.door_blend, pose);
    CHECK(same_rotation(pose[1].rot, closed[1].rot), "the first frame of the opening clip is the closed pose: no jump when the doors open");
    for (int i = 0; i < 14; i++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    vehicle_node_pose(&defs, v, &vp);
    memcpy(pose, bind, sizeof(pose));
    anim_orient_state(&set, vp.door_clip, vp.door_frame, vp.door_prev_clip, vp.door_prev_frame, vp.door_blend, pose);
    anim_orient_t last[3];
    anim_orient_base(&set, st->door_open - 1, 13.0f, last);
    CHECK(same_rotation(pose[1].rot, last[1].rot) && same_rotation(pose[2].rot, last[2].rot), "14 ticks after unit_open the doors are at the last frame of the opening clip");
    CHECK(!same_rotation(pose[1].rot, closed[1].rot), "and they are open (not the closed pose)");
    for (int i = 0; i < 200; i++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    vehicle_node_pose(&defs, v, &vp);
    memcpy(pose, bind, sizeof(pose));
    anim_orient_state(&set, vp.door_clip, vp.door_frame, vp.door_prev_clip, vp.door_prev_frame, vp.door_blend, pose);
    CHECK(same_rotation(pose[1].rot, last[1].rot), "the opening clip holds its last frame (units.c:10466)");
    vehicle_door(&vs, vi, 0);
    vehicle_node_pose(&defs, v, &vp);
    CHECK(vp.door_prev_clip == st->door_open - 1 && v->door_prev_tick >= 200, "unit_close after unit_open blends from the held opening pose");

    /* a type with no clips: the state is kept, nothing is drawn */
    int wpl = -1;
    for (unsigned k = 0; k < defs.placement_count && wpl < 0; k++) if (defs.placements[k].type == warthog) wpl = (int)k;
    const int wv = vehicle_create(&vs, &defs, &world, wpl, (float[3]){ 0, 0, 5 }, (float[3]){ 0, 0, 0 }, 0);
    CHECK(wv >= 0, "a Warthog");
    vehicle_door(&vs, wv, 1);
    vehicle_node_pose(&defs, &vs.v[wv], &vp);
    CHECK(vp.door_clip == -1 && vp.door_blend == 1.0f, "a Warthog has no door clip: nothing to draw");

    /* a door call on a vehicle that is not there changes nothing */
    vehicle_door(&vs, -1, 1); vehicle_door(&vs, VEHICLE_MAX, 1); vehicle_door(&vs, VEHICLE_MAX - 1, 1);
    vehicle_set_collideable(&vs, -1, 0); vehicle_set_collideable(&vs, VEHICLE_MAX - 1, 0);
    CHECK(!vs.v[VEHICLE_MAX - 1].created && vs.v[VEHICLE_MAX - 1].door_state == 0, "an empty slot stays empty");

    /* object_set_collideable: the flag */
    CHECK(vehicle_collideable(&vs.v[vi]), "collideable by default");
    vehicle_set_collideable(&vs, vi, 0);
    CHECK(!vehicle_collideable(&vs.v[vi]) && (vs.v[vi].flags & VEH_F_NO_COLLISIONS), "object_set_collideable false sets _object_no_collisions_bit");
    CHECK(vehicle_collideable(&vs.v[wv]), "another vehicle is untouched");
    vehicle_set_collideable(&vs, vi, 1);
    CHECK(vehicle_collideable(&vs.v[vi]), "and true clears it");
    CHECK(!(VEH_F_NO_COLLISIONS & (VEH_F_HOVER | VEH_F_CROUCH | VEH_F_BRAKE | VEH_F_UPEND)), "a bit of its own");

    /* the table is copied whole into a checkpoint: the door state travels with it */
    vehicles_t saved;
    vehicle_set_collideable(&vs, vi, 0);
    memcpy(&saved, &vs, sizeof(saved));
    vehicle_door(&vs, vi, 1);
    vehicle_set_collideable(&vs, vi, 1);
    memcpy(&vs, &saved, sizeof(vs));
    CHECK(vs.v[vi].door_state == VEH_DOOR_CLOSING && !vehicle_collideable(&vs.v[vi]), "a restored checkpoint brings the door state and the flag back");

    vehicle_destroy(&vs, vi);
    const int again = vehicle_create(&vs, &defs, &world, placement, NULL, NULL, 0);
    CHECK(again >= 0 && vs.v[again].door_state == 0 && vehicle_collideable(&vs.v[again]), "a new ship in a reused slot starts with default orientations and collisions");

    CHECK(sizeof(vehicles_t) <= VEHICLES_T_MAX_BYTES, "vehicles_t %zu B", sizeof(vehicles_t));
    printf("  ship_door_test: %d checks, %d failures\n", checks, failures);
    printf("%d failures\n", failures);
    return failures ? 1 : 0;
}
