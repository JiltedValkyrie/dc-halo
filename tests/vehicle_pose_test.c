/* Host test: the Warthog's node poses from the REAL assets_build/<map> data (models.pak, anims.pak), the sequence of src/level.c pose_vehicle
 * (bind orientations, steering grid cell, ground-speed, the four suspensions, anim_world, rig_skin) driven by the DCVS side blob.
 *   gcc -std=gnu17 -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -Isrc tests/vehicle_pose_test.c src/anim.c third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm
 * usage: vehicle_pose_test <assets_build/a30> [model tag]; run by tests/test_vehicle_pose.py.  Bug it pins (2026-10-18 screenshot): the baked vehicle
 * overlay clips carried every node's default (rest) value as an offset, so each overlay ADDED the bind pose again and the wheels, the turret and
 * the gun were drawn at twice their distance from the chassis.  OpenCE overlay_animation_apply uses only the nodes the antr flags. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n);
    if (fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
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

enum { MAXN = 64 };
static anim_set_t set;
static rig_t rig;
static int nn;
static anim_mat_t bind_world[MAXN];

typedef struct { int steer, speed, susp_n, susp[8], steer_frames; } dcvs_t;

/* level.c pose_vehicle; a negative steer_frame / speed_value skips that overlay, a NULL susp skips the suspensions */
static void pose(const dcvs_t *v, float steer_frame, float speed_value, const float susp[4], anim_mat_t world[], anim_mat_t skin[], const uint8_t *nodes) {
    anim_orient_t o[MAXN];
    anim_mat_t root;
    anim_orient_bind(nodes, nn, o);
    if (steer_frame >= 0) anim_orient_overlay_continuous(&set, v->steer, steer_frame, 1.0f, o);
    if (speed_value >= 0) {
        int n = anim_frame_count(&set, v->speed);
        anim_orient_overlay_continuous(&set, v->speed, speed_value * (float)n, 1.0f, o);
    }
    for (int s = 0; susp && s < v->susp_n; s++) {
        int n = anim_frame_count(&set, v->susp[s]);
        anim_orient_overlay_continuous(&set, v->susp[s], susp[s] * (float)(n - 1), 1.0f, o);
    }
    anim_mat_identity(&root);
    anim_world(&set, o, &root, world);
    rig_skin(&rig, world, skin);
}

static float dist(const anim_mat_t *a, const anim_mat_t *b) {
    float x = a->elem[9] - b->elem[9], y = a->elem[10] - b->elem[10], z = a->elem[11] - b->elem[11];
    return sqrtf(x * x + y * y + z * z);
}

static float skin_dev(const anim_mat_t *s) {
    float d = 0;
    for (int k = 0; k < 12; k++) d = fmaxf(d, fabsf(s->elem[k] - ((k == 0 || k == 4 || k == 8) ? 1.0f : 0.0f)));
    return d;
}

static int is_descendant(const uint8_t *nodes, int n, int ancestor) {
    for (int guard = 0; guard < MAXN && n >= 0; guard++) {
        if (n == ancestor) return 1;
        int16_t p;
        memcpy(&p, nodes + 44 * n, 2);
        n = p;
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: vehicle_pose_test <assets dir> [model tag]\n"); return 2; }
    char path[512];
    size_t size;
    snprintf(path, sizeof(path), "%s/models.pak", argv[1]);
    uint8_t *mp = slurp(path, &size);
    snprintf(path, sizeof(path), "%s/anims.pak", argv[1]);
    uint8_t *ap = slurp(path, &size);
    if (!mp || !ap) { printf("no assets\n"); return 2; }
    uint32_t tag = argc > 2 ? (uint32_t)atoi(argv[2]) : 1310, ms, as, gs, vs;
    const uint8_t *m = pak_find(mp, tag, &ms), *map = pak_find(ap, tag, &as);
    if (!m || !map) { printf("no model %u\n", tag); return 2; }
    uint32_t antr, off[9];
    memcpy(&antr, map + 4, 4);
    const uint8_t *g = pak_find(ap, 0x80000000u | antr, &gs), *vc = pak_find(ap, 0x20000000u | antr, &vs);
    uint16_t n16;
    memcpy(&n16, m + 4, 2);
    nn = n16;
    memcpy(off, m + 36, sizeof(off));
    const uint8_t *nodes = m + off[0];
    CHECK(g && vc && !memcmp(vc, "DCVS", 4), "graph and DCVS present");
    if (!g || !vc) return 1;
    CHECK(anim_set_init(&set, g, gs) == 0, "graph init");
    CHECK(set.node_count == nn, "graph nodes %d == model nodes %d", set.node_count, nn);
    CHECK(rig_init(&rig, nodes, nn, map + 12) == 0, "rig init");
    for (int i = 0; i < nn; i++) CHECK(rig.map[i] == i, "identity node map %d -> %d", i, rig.map[i]);
    for (int i = 0; i < nn; i++) {
        int16_t p;
        memcpy(&p, nodes + 44 * i, 2);
        CHECK(set.parent[i] == p, "graph parent %d = %d, model %d", i, set.parent[i], p);
    }

    dcvs_t v;
    memset(&v, 0, sizeof(v));
    int16_t t16;
    uint16_t u16;
    memcpy(&t16, vc + 8, 2); v.steer = t16;
    memcpy(&t16, vc + 10, 2); v.speed = t16;
    memcpy(&u16, vc + 12, 2); v.susp_n = u16;
    memcpy(&u16, vc + 16, 2); v.steer_frames = u16;
    for (int s = 0; s < v.susp_n && s < 8; s++) { memcpy(&t16, vc + 26 + 4 * s, 2); v.susp[s] = t16; }
    CHECK(v.steer >= 0 && v.speed >= 0 && v.susp_n == 4, "DCVS steer %d speed %d susp %d", v.steer, v.speed, v.susp_n);
    if (v.steer < 0 || v.speed < 0 || v.susp_n != 4) return 1;

    /* the bind world, composed independently from the model's own nodes */
    for (int i = 0; i < nn; i++) {
        anim_orient_t o;
        int16_t p;
        anim_mat_t local;
        anim_orient_bind(nodes + 44 * i, 1, &o);
        memcpy(&p, nodes + 44 * i, 2);
        anim_mat_from(o.rot, o.pos, &local);
        if (p >= 0) anim_mat_mul(&bind_world[p], &local, &bind_world[i]); else bind_world[i] = local;
    }

    anim_mat_t world[MAXN], skin[MAXN];
    /* 1. no overlay: every node at its bind position, the skin is the identity (the mesh is not deformed) */
    pose(&v, -1.0f, -1.0f, NULL, world, skin, nodes);
    for (int i = 0; i < nn; i++) {
        CHECK(dist(&world[i], &bind_world[i]) < 1e-3f, "rest node %d is %.4f wu from its bind position", i, dist(&world[i], &bind_world[i]));
        CHECK(skin_dev(&skin[i]) < 1e-3f, "rest skin %d deviates %.4f from identity", i, skin_dev(&skin[i]));
    }

    /* 2. steering at the centre cell: nothing moves */
    float centre = (float)(v.steer_frames - 1) * 0.5f;
    pose(&v, centre, -1.0f, NULL, world, skin, nodes);
    for (int i = 0; i < nn; i++) CHECK(dist(&world[i], &bind_world[i]) < 1e-3f, "centred steering moved node %d by %.4f", i, dist(&world[i], &bind_world[i]));

    /* 3. steering at either end: only the steering wheel (6) and the four steered hubs (9..12) and what hangs under them turn; they turn about their own origin */
    for (int side = 0; side < 2; side++) {
        pose(&v, side ? (float)(v.steer_frames - 1) : 0.0f, -1.0f, NULL, world, skin, nodes);
        for (int i = 0; i < nn; i++) {
            int under = is_descendant(nodes, i, 6) || is_descendant(nodes, i, 9) || is_descendant(nodes, i, 10) || is_descendant(nodes, i, 11) || is_descendant(nodes, i, 12);
            float d = dist(&world[i], &bind_world[i]);
            CHECK(under || d < 1e-3f, "steering end %d moved node %d (not a steering node) by %.4f", side, i, d);
            CHECK(d < 0.2f, "steering end %d moved node %d by %.4f wu", side, i, d);
        }
    }

    /* 4. ground speed: pure rotation of the four wheel hubs, no node leaves its bind position */
    for (int k = 0; k <= 8; k++) {
        pose(&v, -1.0f, (float)k / 8.0f, NULL, world, skin, nodes);
        for (int i = 0; i < nn; i++) CHECK(dist(&world[i], &bind_world[i]) < 1e-3f, "wheel spin %d/8 moved node %d by %.4f", k, i, dist(&world[i], &bind_world[i]));
    }

    /* 5. each suspension alone, at both ends of its travel: it turns its own arm (the arm's origin stays), only the arm's descendants move */
    static const int arm[4] = { 2, 4, 3, 5 };   /* DCVS rows: left back (clip 5, arm 2), right back (7, arm 4), left front (6, arm 3), right front (8, arm 5) */
    for (int s = 0; s < v.susp_n; s++) {
        for (int end = 0; end < 2; end++) {
            anim_orient_t o[MAXN];
            anim_mat_t root, w2[MAXN];
            anim_orient_bind(nodes, nn, o);
            int n = anim_frame_count(&set, v.susp[s]);
            anim_orient_overlay_continuous(&set, v.susp[s], (float)end * (float)(n - 1), 1.0f, o);
            anim_mat_identity(&root);
            anim_world(&set, o, &root, w2);
            for (int i = 0; i < nn; i++) {
                float d = dist(&w2[i], &bind_world[i]);
                int below = is_descendant(nodes, i, arm[s]);
                CHECK(below || d < 1e-3f, "suspension %d end %d moved node %d (not under arm %d) by %.4f", s, end, i, arm[s], d);
                CHECK(d < 0.25f, "suspension %d end %d moved node %d by %.4f wu", s, end, i, d);
                if (i == arm[s]) CHECK(d < 1e-3f, "suspension %d moved the origin of its arm %d by %.4f", s, i, d);
            }
        }
    }

    /* 6. everything at once, at the extremes: nothing leaves a sane envelope around its bind position (the bug flung nodes 0.4 to 1.3 wu) */
    for (int mask = 0; mask < 64; mask++) {
        float sv[4];
        for (int s = 0; s < 4; s++) sv[s] = (mask >> s) & 1 ? 1.0f : 0.0f;
        pose(&v, (mask >> 4) & 1 ? 0.0f : (float)(v.steer_frames - 1), (mask >> 5) & 1 ? 0.5f : 0.0f, sv, world, skin, nodes);
        for (int i = 0; i < nn; i++) CHECK(dist(&world[i], &bind_world[i]) < 0.35f, "mask %d node %d is %.3f wu from its bind position", mask, i, dist(&world[i], &bind_world[i]));
    }

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
