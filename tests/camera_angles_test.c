/* cinematic_camera_angles: OpenCE (yaw, pitch, roll) of a cutscene camera point -> the angles level.c set_camera reads, same forward and up.
 * The oracle is OpenCE's own rotation (math/matrix_math.c:656-686 matrix4x3_rotation_from_angles; camera_scripting.c:288 takes rows 0 and 2).
 * Usage: camera_angles_test            random poses
 *        camera_angles_test cameras.bin  also every point of a real DCCM file (the a10 camera points) */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cinematic.h"

static void opencce_forward_up(double yaw, double pitch, double roll, double f[3], double u[3]) {
    double cy = cos(yaw), sy = sin(yaw), cp = cos(pitch), sp = sin(pitch), cr = cos(roll), sr = sin(roll);
    f[0] = cy * cp; f[1] = sy * cr - cy * sp * sr; f[2] = cy * sp * cr + sy * sr;
    u[0] = -sp;     u[1] = -cp * sr;               u[2] = cp * cr;
}

/* level.c set_camera: forward (cp cy, cp sy, sp), right (sy, -cy, 0), up (-sp cy, -sp sy, cp), then an image roll about forward. */
static void port_forward_up(double yaw, double pitch, double roll, double f[3], double u[3]) {
    double cy = cos(yaw), sy = sin(yaw), cp = cos(pitch), sp = sin(pitch);
    double r0[3] = { sy, -cy, 0 }, u0[3] = { -sp * cy, -sp * sy, cp };
    f[0] = cp * cy; f[1] = cp * sy; f[2] = sp;
    double cr = cos(roll), sr = sin(roll);
    for (int k = 0; k < 3; ++k) u[k] = u0[k] * cr - r0[k] * sr;   /* the roll sign the converter inverts: up rolls toward -right */
}

static int near_vec(const double a[3], const double b[3], double tol) {
    return fabs(a[0] - b[0]) < tol && fabs(a[1] - b[1]) < tol && fabs(a[2] - b[2]) < tol;
}

static double worst;
static int check(double yaw, double pitch, double roll) {
    float out[3];
    cinematic_camera_angles((float)yaw, (float)pitch, (float)roll, out);
    double of[3], ou[3], pf[3], pu[3];
    opencce_forward_up(yaw, pitch, roll, of, ou);
    port_forward_up(out[0], out[1], out[2], pf, pu);
    for (int k = 0; k < 3; ++k) {
        double d1 = fabs(of[k] - pf[k]), d2 = fabs(ou[k] - pu[k]);
        if (d1 > worst) worst = d1;
        if (d2 > worst) worst = d2;
    }
    return near_vec(of, pf, 2e-3) && near_vec(ou, pu, 2e-3);
}

int main(int argc, char **argv) {
    srand(7);
    /* identity at zero pitch and roll: yaw stays */
    float id[3];
    cinematic_camera_angles(1.25f, 0.0f, 0.0f, id);
    if (fabsf(id[0] - 1.25f) > 1e-4f || fabsf(id[1]) > 1e-4f || fabsf(id[2]) > 1e-4f) { printf("identity failed %f %f %f\n", id[0], id[1], id[2]); return 1; }
    for (int i = 0; i < 20000; ++i) {
        double yaw = (rand() / (double)RAND_MAX - 0.5) * 6.2832, pitch = (rand() / (double)RAND_MAX - 0.5) * 3.0, roll = (rand() / (double)RAND_MAX - 0.5) * 6.2832;
        if (!check(yaw, pitch, roll)) { printf("random pose %d failed (%f %f %f)\n", i, yaw, pitch, roll); return 1; }
    }
    /* the cryo exit shot: pitch -0.15 at yaw -2.175 with roll -0.214 looked DOWN in the port and UP (+0.2) in OpenCE */
    float tube[3];
    cinematic_camera_angles(2.22f, -0.11f, 0.14f, tube);
    double f[3], u[3];
    opencce_forward_up(2.22, -0.11, 0.14, f, u);
    if (f[2] < 0.1) { printf("tube_1a forward.z should look up in OpenCE (got %f)\n", f[2]); return 1; }
    if (sin(tube[1]) < 0.1) { printf("converted tube_1a pitch should look up (got %f)\n", tube[1]); return 1; }
    int points = 0;
    if (argc > 1) {
        FILE *file = fopen(argv[1], "rb");
        uint32_t head[2];
        if (!file || fread(head, 4, 2, file) != 2 || memcmp(head, "DCCM", 4) || head[1] > 1024) { printf("bad DCCM\n"); return 1; }
        for (uint32_t i = 0; i < head[1]; ++i) {
            struct { char name[32]; float pos[3], yaw, pitch, roll, fov; } p;
            if (fread(&p, sizeof(p), 1, file) != 1) { printf("short read\n"); return 1; }
            if (!check(p.yaw, p.pitch, p.roll)) { printf("camera point %s failed\n", p.name); return 1; }
            ++points;
        }
        fclose(file);
    }
    /* the real bound with SH4ZAM atan2_refined / asin_refined (2026-11-08): 1.5e-5 over the random poses and the a10 points, as libm atan2f / asinf
     * gave (the float forward / up dominate); the SH-4's fsca step adds up to 9.6e-5 rad to an angle (src/atan2_refined.h), not modelled here */
    if (worst > 5e-5) { printf("worst axis error %.2e over the 5e-5 bound\n", worst); return 1; }
    printf("camera angles ok (%d points, worst %.2e)\n", points, worst);
    return 0;
}
