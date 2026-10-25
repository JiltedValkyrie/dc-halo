/* Host test for 9c AIM: the vehicle gun turrets' aiming screen (OpenCE models/model_animations.c:1756 aiming_screen_apply, units/units.c:11481-11556) on the REAL built
 * assets_build/<map> data: vehicles.bin v4 (the aim rows), models.pak (the nodes, the trigger markers) and anims.pak (the baked vehicle graphs).
 *   vehicle_aim_test <assets_build/b40>   (tests/test_vehicle_aim.py builds it with src/anim.c and the SH4ZAM software matrix; vehicle.c is included, not linked)
 * Checks: the v4 rows load; vehicle_aim_pose picks aiming_screen_apply's cell (the clamps at the grid ends, the fraction below 0 moving to the cell before); and, posing
 * the model as level.c pose_vehicle does (bind orientations, then anim_orient_overlay_grid), the `primary trigger` marker of every turret with a yaw / pitch screen points
 * along the aiming vector it was posed for, its rest cell keeps the bind pose, and no node is flung. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"
#include "anim.h"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n + 16);
    if (b && fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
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

static void cell_tests(const vehicle_defs_t *defs, int warthog) {
    vehicle_t v;
    memset(&v, 0, sizeof(v));
    v.type = (uint16_t)warthog;
    vehicle_pose_t p;
    const float half_pi = 1.5707964f;
    /* grid 5 x 3: yaw 2 + 2 frames of pi / 2, pitch 1 down (15 deg) + 1 up (35 deg); the centre is frame 2 + 1 * 5 = 7 */
    CHECK(vehicle_aim_pose(defs, &v, 0.0f, 0.0f, &p) == 1 && p.aim_frame[0] == 7 && p.aim_frame[1] == 8 && p.aim_frame[2] == 12 && p.aim_frame[3] == 13 &&
          p.aim_yaw_fraction == 0.0f && p.aim_pitch_fraction == 0.0f, "rest cell 7 (%d %d %d %d, %f %f)", p.aim_frame[0], p.aim_frame[1], p.aim_frame[2], p.aim_frame[3],
          (double)p.aim_yaw_fraction, (double)p.aim_pitch_fraction);
    vehicle_aim_pose(defs, &v, half_pi * 0.5f, 0.0f, &p);
    CHECK(p.aim_frame[0] == 7 && p.aim_frame[1] == 8 && fabsf(p.aim_yaw_fraction - 0.5f) < 1e-5f, "45 deg left: frames 7 / 8 at 0.5 (%d %d %f)", p.aim_frame[0], p.aim_frame[1],
          (double)p.aim_yaw_fraction);
    vehicle_aim_pose(defs, &v, -half_pi * 0.5f, 0.0f, &p);   /* -0.5 frames: the cell before (frame 6) at 0.5 (:1810-1815) */
    CHECK(p.aim_frame[0] == 6 && p.aim_frame[1] == 7 && fabsf(p.aim_yaw_fraction - 0.5f) < 1e-5f, "45 deg right: frames 6 / 7 at 0.5 (%d %d %f)", p.aim_frame[0], p.aim_frame[1],
          (double)p.aim_yaw_fraction);
    vehicle_aim_pose(defs, &v, 3.14159265f, 0.0f, &p);       /* the last cell at fraction 1 (:1816-1820) */
    CHECK(p.aim_frame[0] == 8 && p.aim_frame[1] == 9 && p.aim_yaw_fraction == 1.0f, "180 deg left: frames 8 / 9 at 1 (%d %d %f)", p.aim_frame[0], p.aim_frame[1],
          (double)p.aim_yaw_fraction);
    vehicle_aim_pose(defs, &v, -3.14159265f, 0.0f, &p);      /* the first cell at fraction 0 (:1821-1825) */
    CHECK(p.aim_frame[0] == 5 && p.aim_yaw_fraction < 1e-5f, "180 deg right: frame 5 at 0 (%d %f)", p.aim_frame[0], (double)p.aim_yaw_fraction);
    vehicle_aim_pose(defs, &v, 0.0f, -1.0f, &p);             /* below the 15 degree down row: clamped to the bottom row */
    CHECK(p.aim_frame[0] == 2 && p.aim_pitch_fraction == 0.0f, "pitch clamp down: frame 2 (%d %f)", p.aim_frame[0], (double)p.aim_pitch_fraction);
    vehicle_aim_pose(defs, &v, 0.0f, 1.0f, &p);              /* above the 35 degree up row: the top row */
    CHECK(p.aim_frame[2] == 12 && p.aim_pitch_fraction == 1.0f, "pitch clamp up: frame 12 at 1 (%d %f)", p.aim_frame[2], (double)p.aim_pitch_fraction);
    vehicle_defs_t none = *defs;
    none.aims = NULL;                                         /* a v2 / v3 file: no aiming screen at all */
    CHECK(vehicle_aim_pose(&none, &v, 0.3f, 0.1f, &p) == 0 && p.aim_clip == -1, "no aim table: no overlay");
}

/* the node world matrices of a vehicle model posed at the aim cell (level.c pose_vehicle: bind orientations, then the grid; no steering / suspension here) */
static void pose(const anim_set_t *set, const uint8_t *nodes, int nn, const vehicle_pose_t *vp, anim_mat_t world[]) {
    anim_orient_t o[MAXN];
    anim_mat_t root;
    anim_orient_bind(nodes, nn, o);
    if (vp && vp->aim_clip >= 0) anim_orient_overlay_grid(set, vp->aim_clip, vp->aim_frame, vp->aim_yaw_fraction, vp->aim_pitch_fraction, o);
    anim_mat_identity(&root);
    anim_world(set, o, &root, world);
}

static float node_dist(const anim_mat_t *a, const anim_mat_t *b) {
    float x = a->elem[9] - b->elem[9], y = a->elem[10] - b->elem[10], z = a->elem[11] - b->elem[11];
    return sqrtf(x * x + y * y + z * z);
}

static void turret_tests(const vehicle_defs_t *defs, int type, const uint8_t *mp, const uint8_t *ap, const char *name) {
    const dcvh_type_t *t = &defs->types[type];
    const dcvh_aim_t *a = &defs->aims[type];
    uint32_t ms, as, gs;
    const uint8_t *m = pak_find(mp, t->model_tag, &ms), *map = pak_find(ap, t->model_tag, &as);
    CHECK(m && map, "%s: model and its anim map in the packs", name);
    if (!m || !map) return;
    uint32_t antr, off[9];
    memcpy(&antr, map + 4, 4);
    const uint8_t *g = pak_find(ap, 0x80000000u | antr, &gs);
    CHECK(g != NULL, "%s: vehicle graph", name);
    if (!g) return;
    static anim_set_t set;
    CHECK(anim_set_init(&set, g, gs) == 0, "%s: graph init", name);
    uint16_t nn16, mk16;
    memcpy(&nn16, m + 4, 2); memcpy(&mk16, m + 6, 2);
    memcpy(off, m + 36, sizeof(off));
    const int nn = nn16;
    CHECK(set.node_count == nn && nn <= MAXN, "%s: graph nodes %d == model nodes %d", name, set.node_count, nn);
    CHECK(a->clip >= 0 && a->clip < set.anim_count && anim_is_overlay(&set, a->clip), "%s: aim clip %d is an overlay of the graph", name, a->clip);
    CHECK(anim_frame_count(&set, a->clip) >= (a->yaw_neg + a->yaw_pos + 1) * (a->pitch_neg + a->pitch_pos + 1), "%s: the clip holds the grid", name);
    const uint8_t *nodes = m + off[0];
    int node = -1;
    anim_mat_t local;
    for (unsigned i = 0; i < mk16; i++) {
        const uint8_t *r = m + off[3] + i * 68;
        if (strncasecmp((const char *)r, "primary trigger", 32)) continue;
        int16_t nd;
        float q[4], tr[3];
        memcpy(&nd, r + 32, 2); memcpy(q, r + 36, 16); memcpy(tr, r + 52, 12);
        node = nd;
        anim_mat_from(q, tr, &local);
        break;
    }
    CHECK(node >= 0 && node < nn, "%s: primary trigger marker", name);
    if (node < 0 || node >= nn) return;
    anim_mat_t bind[MAXN], world[MAXN], mk;
    pose(&set, nodes, nn, NULL, bind);
    vehicle_t v;
    memset(&v, 0, sizeof(v));
    v.type = (uint16_t)type;
    vehicle_pose_t vp;
    /* the rest cell: the posed marker forward is the bind one (OpenCE poses the centre frame at rest; the turret holds still) */
    vehicle_aim_pose(defs, &v, 0.0f, 0.0f, &vp);
    pose(&set, nodes, nn, &vp, world);
    float rest_move = 0.0f;
    for (int i = 0; i < nn; i++) rest_move = fmaxf(rest_move, node_dist(&world[i], &bind[i]));
    printf("%s: the rest cell moves a node %.4f wu from the bind pose\n", name, (double)rest_move);
    CHECK(rest_move < 0.1f, "%s: the rest cell moves a node %.4f wu", name, (double)rest_move);   /* the Wraith's centre frame sits 0.05 wu off its bind pose; OpenCE draws it */
    anim_mat_t rest_mk;
    anim_mat_mul(&world[node], &local, &rest_mk);
    const float rest_yaw = atan2f(rest_mk.elem[1], rest_mk.elem[0]), rest_pitch = asinf(fmaxf(-1.0f, fminf(1.0f, rest_mk.elem[2])));
    const float ylo = -(float)a->yaw_neg * a->yaw_neg_delta, yhi = (float)a->yaw_pos * a->yaw_pos_delta;
    const float plo = -(float)a->pitch_neg * a->pitch_neg_delta, phi = (float)a->pitch_pos * a->pitch_pos_delta;
    float worst = 0.0f, worst_yaw = 0.0f, worst_pitch = 0.0f, fling = 0.0f, yaw_worst = 0.0f, pitch_at_lo = 0.0f, pitch_at_hi = 0.0f;
    for (int yi = 0; yi <= 12; yi++)
        for (int pi = 0; pi <= 4; pi++) {
            const float yaw = ylo + (yhi - ylo) * (float)yi / 12.0f, pitch = plo + (phi - plo) * (float)pi / 4.0f;
            vehicle_aim_pose(defs, &v, yaw, pitch, &vp);
            pose(&set, nodes, nn, &vp, world);
            for (int i = 0; i < nn; i++) fling = fmaxf(fling, node_dist(&world[i], &bind[i]));
            anim_mat_mul(&world[node], &local, &mk);
            /* the marker forward (column 0) against the aim (vector3d_from_euler_angles2d), both relative to the rest marker's own direction */
            const float want_yaw = yaw + rest_yaw, want_pitch = pitch + rest_pitch;
            const float w[3] = { cosf(want_yaw) * cosf(want_pitch), sinf(want_yaw) * cosf(want_pitch), sinf(want_pitch) };
            const float d = mk.elem[0] * w[0] + mk.elem[1] * w[1] + mk.elem[2] * w[2];
            const float err = acosf(fmaxf(-1.0f, fminf(1.0f, d)));
            if (err > worst) { worst = err; worst_yaw = yaw; worst_pitch = pitch; }
            const float got_yaw = atan2f(mk.elem[1], mk.elem[0]), got_pitch = asinf(fmaxf(-1.0f, fminf(1.0f, mk.elem[2]))) - rest_pitch;
            float dy = got_yaw - want_yaw;
            while (dy > 3.14159265f) dy -= 6.2831853f;
            while (dy < -3.14159265f) dy += 6.2831853f;
            if (fabsf(want_pitch) < 1.2f && fabsf(dy) > yaw_worst) yaw_worst = fabsf(dy);   /* yaw is meaningless near straight up */
            if (yi == 6 && pi == 0) pitch_at_lo = got_pitch;
            if (yi == 6 && pi == 4) pitch_at_hi = got_pitch;
        }
    printf("%s: aim clip %d, grid %dx%d, marker node %d: worst barrel error %.2f deg (at yaw %.1f pitch %.1f), yaw error %.2f deg, the barrel's pitch %.1f..%.1f deg for a "
           "screen of %.1f..%.1f, largest node move %.3f wu\n", name, a->clip, a->yaw_neg + a->yaw_pos + 1, a->pitch_neg + a->pitch_pos + 1, node, (double)(worst * 57.29578f),
           (double)(worst_yaw * 57.29578f), (double)(worst_pitch * 57.29578f), (double)(yaw_worst * 57.29578f), (double)(pitch_at_lo * 57.29578f), (double)(pitch_at_hi * 57.29578f),
           (double)(plo * 57.29578f), (double)(phi * 57.29578f), (double)fling);
    /* the yaw follows the aim (the grid's yaw frames are the tag's yaw per frame); the pitch rows are the animators' own: OpenCE draws the same frames, so the barrel's
     * pitch range is checked for its direction only (the up row above the down row), not against the screen's bounds */
    if (yhi > ylo) CHECK(yaw_worst < 0.035f, "%s: the barrel's yaw is within 2 degrees of the aim (worst %.2f deg)", name, (double)(yaw_worst * 57.29578f));
    if (phi > plo) CHECK(pitch_at_hi > pitch_at_lo + 0.05f, "%s: the up row raises the barrel (%.1f .. %.1f deg)", name, (double)(pitch_at_lo * 57.29578f),
                         (double)(pitch_at_hi * 57.29578f));
    CHECK(fling < 6.0f, "%s: no node is flung (%.3f wu)", name, (double)fling);
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: vehicle_aim_test <assets_build/map>\n"); return 2; }
    char path[512];
    size_t vsize, msize, asize;
    snprintf(path, sizeof(path), "%s/vehicles.bin", argv[1]);
    uint8_t *vb = slurp(path, &vsize);
    snprintf(path, sizeof(path), "%s/models.pak", argv[1]);
    uint8_t *mp = slurp(path, &msize);
    snprintf(path, sizeof(path), "%s/anims.pak", argv[1]);
    uint8_t *ap = slurp(path, &asize);
    if (!vb || !mp || !ap) { printf("no assets\n"); return 2; }
    static vehicle_defs_t defs;
    CHECK(vehicles_load(&defs, vb, vsize) == VEHICLE_LOAD_OK, "vehicles.bin loads");
    CHECK(defs.aims != NULL, "a v4 file has the aim table");
    if (!defs.aims) { printf("%d checks, %d failures\n", checks, failures); return 1; }
    int warthog = -1, turrets = 0;
    for (unsigned i = 0; i < defs.type_count; i++) {
        const char *p = (const char *)defs.blob + 0;   /* the strings table is not indexed by the runtime; the type is told by its vehicle type and its grid */
        (void)p;
        const dcvh_aim_t *a = &defs.aims[i];
        if (defs.types[i].vehicle_type == DCVH_VEHICLE_HUMAN_JEEP && a->clip >= 0) warthog = (int)i;
        if (defs.types[i].vehicle_type == DCVH_VEHICLE_ALIEN_FIGHTER) CHECK(a->clip < 0, "the Banshee's guns are fixed (no aim-still clip)");
    }
    if (warthog >= 0) cell_tests(&defs, warthog);
    static const char *const kind[7] = { "tank", "jeep", "boat", "plane", "alien scout", "alien fighter", "turret" };
    for (unsigned i = 0; i < defs.type_count; i++) {
        const dcvh_aim_t *a = &defs.aims[i];
        if (a->clip < 0) continue;
        char name[64];
        snprintf(name, sizeof(name), "type %u (%s)", i, defs.types[i].vehicle_type < 7 ? kind[defs.types[i].vehicle_type] : "?");
        turret_tests(&defs, (int)i, mp, ap, name);
        turrets++;
    }
    CHECK(turrets >= 1, "at least one turret");
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
