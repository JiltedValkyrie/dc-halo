/* a30 start vs the crashed pod (docs/archive/feature/VEHICLES.md "a30 start inside pod_of_death"). Host build:
 * gcc -O1 -Dmemalign\(a,n\)=malloc\(n\) -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/pod_start_test.c src/objcoll.c src/collision.c src/bipmove.c -lm
 * usage: pod_start_test <a30_a.dcc> <objcoll.pak> <scenery.txt: model_tag x y z yaw pitch roll per line> <mode> <sx> <sy> <sz>
 * mode 0 no scenery, 1 all scenery (src/level.c add_object_collision order), 2 only model 29 (lifepod_crashed).
 * prints 16 lines "reach <deg> <wu>": how far the body slides from the start in 8 wu along that heading (rotation() of level.c).
 * K2: with an 8th argument (a30_a.dcm) the body is the PLAYER ON OPENCE'S MOVER as the game runs it (level.c player_walk_bip: amove_player_step; the scenery is a feature source of the
 * same collision_move_pill pass, stage 6: the 9th argument is objfeat.pak, loaded like level.c does; no door panel here, so no clip and NO STEP of any kind); without the 8th the old
 * two-sphere slide (the fallback mover, no step-up since K2). Needs also src/actor_mover.c src/bipmove.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.h"
#include "collision.h"
#include "objcoll.h"

static void rotation(float yaw, float pitch, float roll, float *r) {   /* level.c rotation(): Rz(yaw) Ry(pitch) Rx(roll) */
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    r[0] = cy * cp; r[1] = cy * sp * sr - sy * cr; r[2] = cy * sp * cr + sy * sr;
    r[3] = sy * cp; r[4] = sy * sp * sr + cy * cr; r[5] = sy * sp * cr - cy * sr;
    r[6] = -sp;     r[7] = cp * sr;                r[8] = cp * cr;
}

int main(int argc, char **argv) {
    if (argc < 8) return 2;
    if (coll_load(argv[1]) || objcoll_load(argv[2])) return 3;
    FILE *f = fopen(argv[3], "r");
    if (!f) return 4;
    int mode = atoi(argv[4]), tag;
    float p[6], s[3] = { (float)atof(argv[5]), (float)atof(argv[6]), (float)atof(argv[7]) };
    while (fscanf(f, "%d %f %f %f %f %f %f", &tag, p, p + 1, p + 2, p + 3, p + 4, p + 5) == 7) {
        int e = objcoll_find_model((uint32_t)tag);
        if (e < 0 || mode == 0 || (mode == 2 && tag != 29)) continue;
        float r[9];
        rotation(p[3], p[4], p[5], r);
        objcoll_add(e, p, r, 1.0f, 0);
    }
    fclose(f);
    objcoll_build();
    coll_set_extra(objcoll_trace);
    s[2] += COLL_RADIUS + 0.01f;   /* feet sphere centre over the floor */
    int use_mover = argc > 8;
    if (use_mover) {
        amove_set_enabled(1);
        if (argc > 9 && mode != 0 && objcoll_load_features(argv[9])) return 7;
        if (amove_load(argv[8])) return 5;
    } else {
        coll_set_extra(objcoll_trace);
    }
    for (int d = 0; d < 16; d++) {
        float ang = (float)d * 3.14159265f / 8.0f, q[3] = { s[0], s[1], s[2] };
        if (use_mover) {
            float hx = cosf(ang), hy = sinf(ang), fall = 0.0f;
            int grounded = 0;
            amove_reset_all();
            amove_player_in_t in = { { 0, 0 }, { hx, hy }, 1.0f / 30.0f, 0.0f, 0.0f, 1, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
            amove_player_out_t out;
            for (int k = 0; k < 12 + 150; k++) {   /* 12 frames to land on the floor, then 8 wu at the game's 1.6 wu/s */
                in.delta[0] = k < 12 ? 0.0f : hx * 1.6f / 30.0f; in.delta[1] = k < 12 ? 0.0f : hy * 1.6f / 30.0f;
                in.fall_speed = fall; in.airborne = !grounded;
                if (amove_player_step(&in, q, &out)) return 6;
                fall = out.fall_speed; grounded = out.grounded;
                if (k == 11) { s[0] = q[0]; s[1] = q[1]; s[2] = q[2]; }   /* the start is where the body came to rest */
            }
            printf("reach %.1f %.2f\n", (double)d * 22.5, (double)hypotf(q[0] - s[0], q[1] - s[1]));
            continue;
        }
        coll_ground(q, 1.0f);
        for (int k = 0; k < 80; k++) {
            float dl[3] = { cosf(ang) * 0.1f, sinf(ang) * 0.1f, 0.0f };
            coll_slide(q, dl);
            coll_ground(q, 0.5f);
        }
        printf("reach %.1f %.2f\n", (double)d * 22.5, (double)hypotf(q[0] - s[0], q[1] - s[1]));
    }
    return 0;
}
