/* a30 start vs the crashed pod (docs/VEHICLES.md "a30 start inside pod_of_death"). Host build:
 * gcc -O1 -Dmemalign\(a,n\)=malloc\(n\) -Isrc -Ithird_party/sh4zam/include tests/pod_start_test.c src/objcoll.c src/collision.c -lm
 * usage: pod_start_test <a30_a.dcc> <objcoll.pak> <scenery.txt: model_tag x y z yaw pitch roll per line> <mode> <sx> <sy> <sz>
 * mode 0 no scenery, 1 all scenery (src/level.c add_object_collision order), 2 only model 29 (lifepod_crashed).
 * prints 16 lines "reach <deg> <wu>": how far the body slides from the start in 8 wu along that heading (rotation() of level.c). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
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
    for (int d = 0; d < 16; d++) {
        float ang = (float)d * 3.14159265f / 8.0f, q[3] = { s[0], s[1], s[2] };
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
