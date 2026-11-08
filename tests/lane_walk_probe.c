/* Lane walk probe (SH4ZAM b9, docs/archive/reference/SH4ZAM_B9_COLLISION.md): the REAL mover (actor_mover.c on bipmove.c), collision.c structure BSP, objcoll.c scenery and the posed
 * door panels (devices.c), on the baked assets_build/<map> files; no mock. Grown from the #121 hatch tube probe. Driven by tools/lane_walk_table.py (tests/lane_walk_table.py).
 *   lane_walk_probe walk <map dir> <bsp> <hidden pl rows csv|-> doorx doory doorz ax ay bx by
 *       walks the player body a -> b (1.6 wu/s, 30 Hz) at nine lateral offsets -0.4 .. +0.4 across the door lane; every door machine within 9 wu is posed OPEN.
 *   lane_walk_probe fall <map dir> <bsp> <hidden pl rows csv|-> x y
 *       drops the body 0.3 wu over the first floor under (x, y), settles it for 90 frames and reports where it stands (a fall-through shows as a z more than 2 wu below the floor).
 * Output: one `LANE ...` line per lane (stable text, compared before / after a change); LANE_VERBOSE=1 adds the scenery rows near the door. */
#include <malloc.h>
#include <sh4zam/shz_sh4zam.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.h"
#include "anim.h"
#include "bipmove.h"
#include "collision.h"
#include "devices.h"
#include "euler_ce.h"
#include "objcoll.h"

static devices_t D;
#define MAX_DOOR_MODELS 64
#define MAX_PL_ROWS 4096
static coll_model_t dmodels[MAX_DOOR_MODELS];
static int ndm;
static int box_row[DEVICE_MAX];   /* pl row per device box */

static uint8_t *slurp(const char *path, long *size) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "no %s\n", path); exit(9); }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)n + 1);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) exit(9);
    fclose(f); if (size) *size = n; return b;
}
static const uint8_t *pak_find(const uint8_t *pak, uint32_t key, uint32_t *size) {
    uint32_t n; memcpy(&n, pak + 4, 4);
    for (uint32_t i = 0; i < n; i++) { uint32_t row[3]; memcpy(row, pak + 8 + 12 * i, 12); if (row[0] == key) { *size = row[2]; return pak + row[1]; } }
    return NULL;
}
typedef struct { uint32_t tag, first, count; } entry_t;
typedef struct { float to_node[12]; uint32_t offset, size; int32_t node; uint32_t pad; float lo[3], hi[3]; } part_t;

/* add one machine row: its doorcoll parts, posed at position (posable) or bind */
static void add_machine(const uint8_t *dc, const uint8_t *mp, const uint8_t *ap, uint32_t tag, const float pos[3], const float rot[9], float position, int row, unsigned id) {
    uint32_t count; memcpy(&count, dc + 4, 4);
    const entry_t *en = (const entry_t *)(dc + 8); const part_t *parts = (const part_t *)(dc + 8 + count * 12);
    int e = -1;
    for (uint32_t i = 0; i < count; i++) if (en[i].tag == tag) e = (int)i;
    if (e < 0) { printf("machine row %d tag %u: no doorcoll entry\n", row, tag); return; }
    unsigned first_box = D.count;
    for (uint32_t j = 0; j < en[e].count; j++) {
        const part_t *pt = &parts[en[e].first + j];
        float lo[3], hi[3];
        for (int k = 0; k < 3; k++) { lo[k] = pt->lo[k] - .1f; hi[k] = pt->hi[k] + .1f; }
        if (ndm >= MAX_DOOR_MODELS) { printf("too many door models\n"); exit(6); }
        if (coll_model_parse(dc + pt->offset, pt->size, &dmodels[ndm])) { printf("parse fail\n"); continue; }
        devices_add_model(&D, id, pos, rot, &dmodels[ndm], pt->to_node, pt->node, lo, hi);
        box_row[D.count - 1] = row; ndm++;
    }
    uint32_t msz, asz, gsz, dsz;
    const uint8_t *m = pak_find(mp, tag, &msz), *map = pak_find(ap, tag, &asz), *graph = NULL, *dv = NULL;
    uint32_t antr = 0;
    if (m && map && !memcmp(map, "DCAR", 4)) { memcpy(&antr, map + 4, 4); graph = pak_find(ap, 0x80000000u | antr, &gsz); dv = pak_find(ap, ANIM_DEVICE_KEY | antr, &dsz); }
    uint16_t nodes = 0; uint32_t off[9] = { 0 }; anim_set_t set; rig_t rig; int16_t dpos = -1, dpow = -1;
    int posable = m && graph && dv;
    if (posable) { memcpy(&nodes, m + 4, 2); memcpy(off, m + 36, sizeof(off)); posable = !anim_set_init(&set, graph, gsz) && !rig_init(&rig, m + off[0], nodes, map + 12) && !anim_device_find(dv, dsz, &dpos, &dpow) && dpos >= 0; }
    printf("machine row %d tag %u parts %u posable %d position %.2f\n", row, tag, en[e].count, posable, position);
    if (!posable) return;
    int frames = anim_frame_count(&set, dpos);
    anim_orient_t o[ANIM_MAX_NODES]; anim_mat_t world[ANIM_MAX_NODES], skin[ANIM_MAX_NODES], root;
    anim_orient_bind(m + off[0], (int)nodes, o);
    anim_orient_overlay_continuous(&set, dpos, position * (float)(frames - 1), 1.0f, o);
    anim_mat_identity(&root); anim_world(&set, o, &root, world); rig_skin(&rig, world, skin);
    for (unsigned b = first_box; b < D.count; b++) {
        const float *sm = skin[D.boxes[b].node].elem;
        float rw[12], inv[12];
        for (int r = 0; r < 3; r++) { for (int c = 0; c < 3; c++) rw[r * 4 + c] = sm[c * 3 + r]; rw[r * 4 + 3] = sm[9 + r]; }
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) inv[r * 4 + c] = rw[c * 4 + r];
        for (int r = 0; r < 3; r++) inv[r * 4 + 3] = -shz_dot6f(inv[r * 4], inv[r * 4 + 1], inv[r * 4 + 2], rw[3], rw[7], rw[11]);
        devices_box_pose(&D, b, inv, rw);
    }
}

static float clip_fn(void *user, const float a[3], const float b[3], float height, float normal[3]) {
    (void)user; float f = 1.0f;
    for (int s = 0; s < 2; s++) {
        float pa[3] = { a[0], a[1], a[2] + (s ? height : 0.0f) }, pb[3] = { b[0], b[1], b[2] + (s ? height : 0.0f) }, n[3];
        float df = devices_trace(&D, pa, pb, amove_player_radius(), n);
        if (df < f) { f = df; memcpy(normal, n, 12); }
    }
    return f;
}

static void ground(float p[3]) {
    float a[3] = { p[0], p[1], p[2] + 0.5f }, b[3] = { p[0], p[1], p[2] - 1.5f };
    coll_trace_t t; memset(&t, 0, sizeof t);
    if (coll_trace_body(a, b, &t)) p[2] = shz_lerpf(a[2], b[2], t.fraction) + 0.005f;
}

/* walk on OpenCE's mover from a to b (xy), 1.6 wu/s at 30 Hz, post clip with the door panels */
static void walk(const char *what, const float a0[3], const float b0[3]) {
    float feet[3] = { a0[0], a0[1], a0[2] }, fall = 0.0f;
    int grounded = 0;
    const shz_vec2_t head = shz_vec2_init(b0[0] - a0[0], b0[1] - a0[1]);
    const float L = shz_vec2_magnitude(head), step = 1.6f / 30.0f;
    const shz_vec2_t hv = shz_vec2_normalize(head);
    const float hx = hv.x, hy = hv.y;
    amove_reset(AMOVE_PLAYER_BODY);
    amove_player_in_t in = { { 0, 0 }, { hx, hy }, 1.0f / 30.0f, 0.0f, 0.0f, 1, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
    amove_player_out_t out;
    float best = 0.0f, stuck[3] = { 0 }; int still = 0;
    int frames = 12 + (int)(L / step) + 30;
    for (int k = 0; k < frames; k++) {
        in.delta[0] = k < 12 ? 0.0f : hx * step; in.delta[1] = k < 12 ? 0.0f : hy * step; in.fall_speed = fall; in.airborne = !grounded;
        float before[3] = { feet[0], feet[1], feet[2] };
        if (amove_player_step(&in, feet, &out)) { printf("LANE walk %s: mover refused at frame %d\n", what, k); return; }
        fall = out.fall_speed; grounded = out.grounded;
        amove_clip_t clip; amove_player_clip(out.start, feet, 0.0f, clip_fn, NULL, &clip);
        if (clip.on_floor) { fall = 0; grounded = 1; amove_player_on_floor(clip.floor_normal); }
        float prog = shz_vec2_dot(shz_vec2_init(feet[0] - a0[0], feet[1] - a0[1]), hv);
        if (prog > best + 0.002f) { best = prog; still = 0; } else if (k >= 12 && ++still == 10) memcpy(stuck, feet, 12);
        if (prog >= L) break;
        (void)before;
    }
    printf("LANE walk %s: walked %.2f of %.2f wu, end %.3f %.3f %.3f grounded %d%s", what, best, L, feet[0], feet[1], feet[2], grounded, best >= L - 0.01f ? " PASS\n" : " BLOCKED");
    if (best < L - 0.01f) printf(" (stuck near %.3f %.3f %.3f)\n", stuck[0], stuck[1], stuck[2]);
}


static void load_world(const char *A, const char *B, const char *hidden_csv, const float focus[3], int mode_verbose) {
    char p[512];
    snprintf(p, sizeof p, "%s/bsp/%s.dcc", A, B); if (coll_load(p)) exit(3);
    amove_set_enabled(1);
    snprintf(p, sizeof p, "%s/campaign/objcoll.pak", A); if (objcoll_load(p)) exit(4);
    snprintf(p, sizeof p, "%s/campaign/objfeat.pak", A); if (objcoll_load_features(p)) exit(4);
    snprintf(p, sizeof p, "%s/bsp/%s.dcm", A, B); if (amove_load(p)) exit(5);
    long n; snprintf(p, sizeof p, "%s/bsp/%s.pl", A, B); uint8_t *pl = slurp(p, &n);
    snprintf(p, sizeof p, "%s/campaign/doorcoll.pak", A); uint8_t *dc = slurp(p, NULL);
    snprintf(p, sizeof p, "%s/models.pak", A); uint8_t *mp = slurp(p, NULL);
    snprintf(p, sizeof p, "%s/anims.pak", A); uint8_t *ap = slurp(p, NULL);
    uint32_t pc; memcpy(&pc, pl + 4, 4);
    static uint8_t hidden[MAX_PL_ROWS];
    if (pc > MAX_PL_ROWS) { printf("too many placement rows\n"); exit(6); }
    if (hidden_csv[0] != '-') for (const char *s = hidden_csv; *s; ) { { int row = atoi(s); if (row >= 0 && row < MAX_PL_ROWS) hidden[row] = 1; } s = strchr(s, ','); if (!s) break; s++; }
    devices_init(&D);
    for (uint32_t i = 0; i < pc; i++) {
        const uint8_t *r = pl + 8 + 48 * i; uint32_t tag; float f[6]; memcpy(&tag, r, 4); memcpy(f, r + 4, 24);
        float rr[9];
        euler_ce_rotation(f[3], f[4], f[5], 0.0f, rr);
        float dd = shz_vec3_distance(shz_vec3_init(f[0], f[1], f[2]), shz_vec3_init(focus[0], focus[1], focus[2]));
        int kind = r[28];
        if (kind == 0 || kind == 6 || kind == 7) {
            int e = objcoll_find_model(tag);
            if (e < 0) continue;
            int inst = objcoll_add(e, f, rr, 1.0f, (int)i);
            int hide = hidden[i];
            if (inst >= 0 && hide) objcoll_set_hidden(inst, 1);
            if (mode_verbose && dd < 4.0f && inst >= 0) {
                const objcoll_instance_t *o = objcoll_instance((unsigned)inst);
                printf("scenery pl row %u tag %u at %.3f %.3f %.3f rot %.2f %.2f %.2f d %.2f %s box %.2f..%.2f %.2f..%.2f %.2f..%.2f\n", i, tag, f[0], f[1], f[2], f[3], f[4], f[5], dd, hide ? "HIDDEN" : "SOLID",
                       o->lo[0], o->hi[0], o->lo[1], o->hi[1], o->lo[2], o->hi[2]);
            }
        } else if (kind == 5 && dd < 9.0f) {
            add_machine(dc, mp, ap, tag, f, rr, 1.0f, (int)i, 4u + i);
        }
    }
    objcoll_build();
    coll_set_extra(objcoll_trace);
}

/* drop 0.3 wu over the first floor under (x, y), stand 90 frames */
static int fall_lane(float x, float y) {
    float a[3] = { x, y, 200.0f }, b[3] = { x, y, -200.0f };
    coll_trace_t t; memset(&t, 0, sizeof t);
    if (!coll_trace_body(a, b, &t)) { printf("LANE fall %.2f %.2f NOFLOOR\n", x, y); return 0; }
    float floor_z = shz_lerpf(a[2], b[2], t.fraction);
    float feet[3] = { x, y, floor_z + 0.3f }, fall = 0.0f;
    int grounded = 0;
    amove_reset(AMOVE_PLAYER_BODY);
    amove_player_in_t in = { { 0, 0 }, { 1, 0 }, 1.0f / 30.0f, 0.0f, 0.0f, 1, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
    amove_player_out_t out;
    for (int k = 0; k < 90; k++) {
        in.delta[0] = in.delta[1] = 0.0f; in.fall_speed = fall; in.airborne = !grounded;
        if (amove_player_step(&in, feet, &out)) { printf("LANE fall %.2f %.2f REFUSED frame %d\n", x, y, k); return 0; }
        fall = out.fall_speed; grounded = out.grounded;
        amove_clip_t clip; amove_player_clip(out.start, feet, 0.0f, clip_fn, NULL, &clip);
        if (clip.on_floor) { fall = 0; grounded = 1; amove_player_on_floor(clip.floor_normal); }
    }
    printf("LANE fall %.2f %.2f %s floor %.3f end %.3f %.3f %.3f grounded %d\n", x, y, (grounded && feet[2] > floor_z - 2.0f) ? "STANDS" : "FELL", floor_z, feet[0], feet[1], feet[2], grounded);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 6) return 2;
    const char *cmd = argv[1], *A = argv[2], *B = argv[3], *hid = argv[4];
    int verbose = getenv("LANE_VERBOSE") != NULL;
    if (!strcmp(cmd, "fall")) {
        float x = (float)atof(argv[5]), y = (float)atof(argv[6]);
        float focus[3] = { x, y, 0.0f };
        load_world(A, B, hid, focus, 0);
        return fall_lane(x, y);
    }
    if (strcmp(cmd, "walk") || argc < 12) return 2;
    const float door[3] = { (float)atof(argv[5]), (float)atof(argv[6]), (float)atof(argv[7]) };
    float A0[2] = { (float)atof(argv[8]), (float)atof(argv[9]) }, B0[2] = { (float)atof(argv[10]), (float)atof(argv[11]) };
    load_world(A, B, hid, door, verbose);
    const shz_vec2_t hv = shz_vec2_normalize(shz_vec2_init(B0[0] - A0[0], B0[1] - A0[1]));
    const float hx = hv.x, hy = hv.y;
    for (float o = -0.4f; o <= 0.401f; o += 0.1f) {
        float a[3] = { A0[0] - hy * o, A0[1] + hx * o, door[2] + 0.3f }, b[3] = { B0[0] - hy * o, B0[1] + hx * o, door[2] + 0.3f };
        ground(a); ground(b);
        char nm[64]; snprintf(nm, sizeof nm, "offset %.2f", o);
        walk(nm, a, b);
    }
    return 0;
}
