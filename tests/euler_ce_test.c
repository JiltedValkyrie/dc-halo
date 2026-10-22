/* euler_ce.h on the host against OpenCE's matrix4x3_rotation_from_angles (math/matrix_math.c:656-686), written out. */
#include <math.h>
#include <stdio.h>
#include "euler_ce.h"

static int failures;

static void closed_form(float yaw, float pitch, float roll, float n[3][3]) {
    const float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    const float v[3][3] = { { cy * cp, sy * cr - cy * sp * sr, cy * sp * cr + sy * sr },
                            { -sy * cp, sy * sp * sr + cy * cr, cy * sr - sy * sp * cr },
                            { -sp, -cp * sr, cp * cr } };
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) n[i][j] = v[i][j];
}

int main(void) {
    const float angles[][3] = { { 0, 0, 0 }, { -1.57f, 1.57f, 0 }, { 0, 1.57f, 0 }, { 1.57f, -0.52f, -0.24f }, { 1.38f, -0.3f, 0 }, { -0.09f, 0, -1.05f },
                                { 0.5f, 0.7f, 0.9f }, { 3.0f, -2.0f, 1.0f } };
    for (unsigned a = 0; a < sizeof(angles) / sizeof(angles[0]); a++) {
        float r[9], n[3][3];
        euler_ce_rotation(angles[a][0], angles[a][1], angles[a][2], 0.0f, r);
        closed_form(angles[a][0], angles[a][1], angles[a][2], n);
        for (int axis = 0; axis < 3; axis++)          /* axis `axis` (forward, left, up) is column `axis` of r and row `axis` of n */
            for (int k = 0; k < 3; k++)
                if (fabsf(r[3 * k + axis] - n[axis][k]) > 2e-3f) {
                    printf("FAIL angles %u axis %d component %d: %f vs %f\n", a, axis, k, r[3 * k + axis], n[axis][k]);
                    failures++;
                }
    }
    /* x30's halo_closeup plane (the model's +Y normal is the left axis): the placement (-1.57, 1.57, 0) lies flat facing up, the other (0, 1.57, 0) stands facing +Y */
    float r[9];
    euler_ce_rotation(-1.57f, 1.57f, 0.0f, 0.0f, r);
    if (!(fabsf(r[1]) < 2e-3f && fabsf(r[4]) < 2e-3f && r[7] > 0.99f)) { printf("FAIL closeup 363 normal (%f %f %f)\n", r[1], r[4], r[7]); failures++; }
    euler_ce_rotation(0.0f, 1.57f, 0.0f, 0.0f, r);
    if (!(fabsf(r[1]) < 2e-3f && r[4] > 0.99f && fabsf(r[7]) < 2e-3f)) { printf("FAIL closeup 365 normal (%f %f %f)\n", r[1], r[4], r[7]); failures++; }
    /* the world yaw is the outermost turn: (yaw 0, pitch 0, roll 0) + world yaw 90 degrees turns forward from +x to +y */
    euler_ce_rotation(0.0f, 0.0f, 0.0f, 1.5707963f, r);
    if (!(fabsf(r[0]) < 2e-3f && r[3] > 0.99f && r[8] > 0.99f)) { printf("FAIL world yaw (%f %f %f)\n", r[0], r[3], r[8]); failures++; }
    puts(failures ? "euler_ce FAILED" : "euler_ce OK");
    return failures != 0;
}
