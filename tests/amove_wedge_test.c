/* Host test of the airborne wall redo's budget (src/actor_mover.c amove_player_step_aim; Halo: DCE DEPARTURE) over real BSPs. tests/test_actor_mover.py WedgeTests builds it with
 * actor_mover.c INCLUDED (it reads the mover's body state), bipmove.c, collision.c and objcoll.c.
 * usage: amove_wedge_test <a10d.dcc> <a10d.dcm> <objcoll.pak> <objfeat.pak> <a10d_pile_scenery.txt> <b30b.dcc> <b30b.dcm>
 * The a10d oxy tank pile: a start the redo used to wedge for good (it hung at (-59.570, 29.018, 0.245), 0.025 wu of room in 2 s) now leaves within 2 s.
 * The b30b wall at (-13.8, -16.6, -79.141): the redo still keeps the body off it (without the redo it rose 5.2 wu in 1.77 s). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.c"
#include "bipmove.h"
#include "collision.h"
#include "objcoll.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static const float DT = 1.0f / 30.0f, SPEED = 1.6f;
typedef struct { float feet[3], fall; int grounded; } ps_t;

static void rotation(float yaw, float pitch, float roll, float *r) {
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    r[0] = cy * cp; r[1] = cy * sp * sr - sy * cr; r[2] = cy * sp * cr + sy * sr;
    r[3] = sy * cp; r[4] = sy * sp * sr + cy * cr; r[5] = sy * sp * cr - cy * sr;
    r[6] = -sp;     r[7] = cp * sr;                r[8] = cp * cr;
}
static void step(ps_t *s, float hx, float hy, float speed) {
    amove_player_in_t in = { { hx * speed * DT, hy * speed * DT }, { hx, hy }, DT, 0.0f, s->fall, !s->grounded, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
    amove_player_out_t out;
    amove_player_step(&in, s->feet, &out);
    s->fall = out.fall_speed;
    s->grounded = out.grounded;
}
static void settle(ps_t *s, float x, float y, float z) {
    ps_t t = { { x, y, z }, 0, 0 };
    amove_reset(AMOVE_PLAYER_BODY);
    for (int k = 0; k < 15; k++) step(&t, 1, 0, 0);
    *s = t;
}
/* walk heading k / 16 of a turn for secs; the farthest it went and the most it rose above its start */
static float walk(ps_t *s, int k, float secs, float *rise) {
    float a[3], hx = cosf(k * 0.39269908f), hy = sinf(k * 0.39269908f), top = s->feet[2];
    memcpy(a, s->feet, 12);
    for (int f = 0; f < (int)(secs / DT + 0.5f); f++) {
        step(s, hx, hy, SPEED);
        if (s->feet[2] > top) top = s->feet[2];
    }
    if (rise) *rise = top - a[2];
    return hypotf(s->feet[0] - a[0], s->feet[1] - a[1]);
}
/* from the state a walk ended in (body state included), the furthest any of 16 headings gets in 2 s */
static float best_leave(const ps_t *w) {
    const body_t saved = bodies[AMOVE_PLAYER_BODY];
    float best = 0;
    for (int k = 0; k < 16; k++) {
        ps_t e = *w;
        bodies[AMOVE_PLAYER_BODY] = saved;
        const float d = walk(&e, k, 2.0f, NULL);
        if (d > best) best = d;
    }
    bodies[AMOVE_PLAYER_BODY] = saved;
    return best;
}

int main(int argc, char **argv) {
    if (argc < 8) { printf("usage\n"); return 2; }
    amove_set_enabled(1);
    /* the a10d pile */
    if (coll_load(argv[1]) || objcoll_load(argv[3]) || objcoll_load_features(argv[4]) || amove_load(argv[2])) { printf("a10d did not load\n"); return 3; }
    FILE *f = fopen(argv[5], "r");
    if (!f) { printf("no scenery\n"); return 4; }
    int tag;
    float p[6];
    while (fscanf(f, "%d %f %f %f %f %f %f", &tag, p, p + 1, p + 2, p + 3, p + 4, p + 5) == 7) {
        int e = objcoll_find_model((uint32_t)tag);
        if (e < 0) continue;
        float r[9];
        rotation(p[3], p[4], p[5], r);
        objcoll_add(e, p, r, 1.0f, 0);
    }
    fclose(f);
    objcoll_build();
    coll_set_extra(objcoll_trace);
    if (!objcoll_features_loaded()) bipmove_set_objects(NULL, NULL);
    {
        ps_t s;
        float rise;
        settle(&s, -60.13f, 29.29f, 1.01f);
        walk(&s, 13, 1.5f, &rise);
        const float leave = best_leave(&s);
        printf("a10d crease: ended (%.3f %.3f %.3f) grounded %d, best leave %.3f wu in 2 s\n", s.feet[0], s.feet[1], s.feet[2], s.grounded, leave);
        CHECK(leave > 0.3f, "the a10d crease start still wedges: %.3f wu of room in 2 s (0.025 before the budget)", leave);
    }
    amove_unload();
    /* the b30b wall */
    if (coll_load(argv[6]) || amove_load(argv[7])) { printf("b30b did not load\n"); return 5; }
    bipmove_set_objects(NULL, NULL);
    {
        ps_t s;
        float rise;
        settle(&s, -13.8f, -16.6f, -79.141f);
        walk(&s, 0, 1.77f, &rise);
        printf("b30b wall: rose %.3f wu in 53 frames\n", rise);
        CHECK(rise < 0.1f, "the b30b wall is climbed again: %.3f wu (the redo keeps it under 0.1; without it 5.2)", rise);
    }
    if (fails) { printf("amove_wedge_test: %d FAILED\n", fails); return 1; }
    printf("amove_wedge_test: ok\n");
    return 0;
}
