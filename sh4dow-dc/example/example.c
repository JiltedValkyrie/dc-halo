/* SH4DOW-DC example: a three-limb figure (head, neck, chest), light straight down, Z up.
 * Builds on a host with -DSH4DOW_DC_NO_SH4ZAM (make test), or on the Dreamcast with SH4ZAM.
 * Prints each vertex's colour after the shade. */
#include <stdio.h>
#include "sh4dow_dc.h"

typedef struct {
    float xyz[3];
    float rgb[3];
    uint8_t bone;   /* first bone */
} vertex_t;

int main(void) {
    enum { HEAD = 0, NECK = 1, CHEST = 2 };
    /* 1. the posed joints and their sphere radii, in the vertices' space */
    const sh4dow_limb_t limbs[3] = {
        { { 0.0f, 0.0f, 1.70f }, 0.10f, HEAD,  SH4DOW_LIMB_HEAD },
        { { 0.0f, 0.0f, 1.55f }, 0.06f, NECK,  SH4DOW_LIMB_NECK },
        { { 0.0f, 0.0f, 1.30f }, 0.18f, CHEST, 0 },
    };
    /* 2. lit vertices (white here): a chin, a chest point under the neck, a belly point, a hand out to the side */
    vertex_t v[4] = {
        { { 0.05f, 0.0f, 1.62f }, { 1.0f, 1.0f, 1.0f }, HEAD },
        { { 0.03f, 0.0f, 1.40f }, { 1.0f, 1.0f, 1.0f }, CHEST },
        { { 0.05f, 0.0f, 1.00f }, { 1.0f, 1.0f, 1.0f }, CHEST },
        { { 0.0f, 0.60f, 1.00f }, { 1.0f, 1.0f, 1.0f }, 9 },
    };
    const char *name[4] = { "chin", "upper chest", "belly", "hand" };
    const float down[3] = { 0.0f, 0.0f, -1.0f };
    sh4dow_frame_t frame;
    int i;

    /* 3. once per character per frame */
    if (sh4dow_prepare(&frame, NULL, limbs, 3, down) <= 0) return 1;

    /* 4a. the packaged loop: float rgb, byte strides */
    sh4dow_shade(&frame, v[0].xyz, sizeof v[0], &v[0].bone, sizeof v[0], v[0].rgb, sizeof v[0], 4);
    for (i = 0; i < 4; i++) printf("%-12s rgb %.3f %.3f %.3f\n", name[i], v[i].rgb[0], v[i].rgb[1], v[i].rgb[2]);

    /* 4b. or your own loop (your tint, your colour packing): the strength only, inline */
    {
        const sh4dow_axes_t axes = sh4dow_axes(&frame);
        const float s = sh4dow_strength(&frame, &axes, 0.05f, 0.0f, 1.00f, CHEST);
        printf("belly strength %.3f -> rgb x %.3f\n", s, 1.0f - frame.dark * s);
    }
    return 0;
}
