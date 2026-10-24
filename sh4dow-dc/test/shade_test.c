/* Host check of the plain-C path. Not part of the Dreamcast link. */
#include <stdio.h>
#include "../include/sh4dow_dc.h"

static int near(float a, float b) {
    float d = a - b;
    if (d < 0.0f) d = -d;
    return d < 0.02f;
}

static int fail(const char *msg) {
    fprintf(stderr, "FAIL %s\n", msg);
    return 1;
}

int main(void) {
    sh4dow_frame_t frame;
    sh4dow_limb_t limb;
    float down[3] = { 0.0f, 0.0f, -1.0f };
    float xyz[3];
    float rgb[3];
    uint8_t bone;
    int n;

    limb.position[0] = limb.position[1] = limb.position[2] = 0.0f;
    limb.radius = 1.0f;
    limb.bone = 3;
    limb.flags = 0;
    n = sh4dow_prepare(&frame, NULL, &limb, 1, down);
    if (n != 1) return fail("prepare");

    xyz[0] = 0.0f; xyz[1] = 0.0f; xyz[2] = -1.0f; /* past the joint, along the shadow */
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
    bone = 1;
    sh4dow_shade(&frame, xyz, sizeof xyz, &bone, 1, rgb, sizeof rgb, 1);
    if (!near(rgb[0], 1.0f - SH4DOW_DARK)) return fail("core dark");

    xyz[2] = 1.0f; /* lit side */
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
    sh4dow_shade(&frame, xyz, sizeof xyz, &bone, 1, rgb, sizeof rgb, 1);
    if (!near(rgb[0], 1.0f)) return fail("lit side");

    xyz[2] = -1.0f;
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
    bone = 3; /* the limb's own first bone */
    sh4dow_shade(&frame, xyz, sizeof xyz, &bone, 1, rgb, sizeof rgb, 1);
    if (!near(rgb[0], 1.0f)) return fail("own bone");

    printf("ok\n");
    return 0;
}
