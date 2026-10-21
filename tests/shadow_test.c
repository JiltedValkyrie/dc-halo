/* Host test of src/shadow.c (OpenCE object shadow fade and colour, the Dreamcast quad). Built by tests/test_depth_cues.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "shadow.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)
#define NEAR(a, b, eps) (fabsf((a) - (b)) <= (eps))

int main(void) {
    const float black[3] = { 0.03f, 0.03f, 0.03f }, light[3] = { 0.85f, 0.85f, 0.85f }, mid[3] = { 0.75f, 0.75f, 0.75f };
    /* render_objects.c:1136-1150: nothing at or under 30 px or 0.19 darkness, full from 45 px and 0.30 */
    CHECK(shadow_intensity(30.0f, black, 0.0f) == 0.0f, "30 px: none");
    CHECK(NEAR(shadow_intensity(37.5f, black, 0.0f), 0.5f, 1e-5f), "37.5 px: half (%g)", shadow_intensity(37.5f, black, 0.0f));
    CHECK(shadow_intensity(400.0f, black, 0.0f) == 1.0f, "big and dark: full");
    CHECK(shadow_intensity(400.0f, light, 0.0f) == 0.0f, "darkness 0.15: none");
    CHECK(NEAR(shadow_intensity(400.0f, mid, 0.0f), (0.25f - 0.19f) * 9.0909081f, 1e-4f), "darkness 0.25 (%g)", shadow_intensity(400.0f, mid, 0.0f));
    CHECK(NEAR(shadow_intensity(400.0f, black, 0.75f), 0.25f, 1e-6f), "camouflage scales it");
    CHECK(shadow_intensity(1e30f, black, 0.0f) == 1.0f, "a movie star (REAL_MAX pixels)");

    /* the vertex colour: dst x (1 - c) = lerp(dst, dst x shadow, intensity) */
    CHECK(shadow_argb(black, 1.0f) == 0xfff7f7f7u, "full black-ish shadow %08x", shadow_argb(black, 1.0f));
    CHECK(shadow_argb(black, 0.0f) == 0xff000000u, "no intensity: no darkening");
    const float tint[3] = { 1.0f, 0.5f, 0.0f };
    CHECK(shadow_argb(tint, 1.0f) == 0xff0080ffu, "per channel %08x", shadow_argb(tint, 1.0f));

    /* the disc: white middle, black corners and edge, symmetric */
    uint16_t tex[SHADOW_TEXTURE * SHADOW_TEXTURE];
    shadow_disc_texture(tex, SHADOW_TEXTURE);
    CHECK(tex[16 * SHADOW_TEXTURE + 16] == 0xffffu && tex[0] == 0 && tex[SHADOW_TEXTURE * SHADOW_TEXTURE - 1] == 0 && tex[16 * SHADOW_TEXTURE] == 0,
          "disc centre %04x corner %04x edge %04x", tex[16 * SHADOW_TEXTURE + 16], tex[0], tex[16 * SHADOW_TEXTURE]);
    CHECK(tex[5 * SHADOW_TEXTURE + 9] == tex[9 * SHADOW_TEXTURE + 5] && tex[5 * SHADOW_TEXTURE + 9] == tex[26 * SHADOW_TEXTURE + 22], "symmetric");

    /* the vehicle box: full across most of the box (where the disc has already faded), black at the edge, symmetric */
    uint16_t box[SHADOW_TEXTURE * SHADOW_TEXTURE];
    shadow_box_texture(box, SHADOW_TEXTURE);
    CHECK(box[16 * SHADOW_TEXTURE + 16] == 0xffffu && (box[16 * SHADOW_TEXTURE] >> 5 & 0x3f) <= 1 && box[0] == 0, "box centre %04x edge %04x", box[16 * SHADOW_TEXTURE + 16], box[16 * SHADOW_TEXTURE]);
    CHECK(box[16 * SHADOW_TEXTURE + 24] == 0xffffu && (box[24 * SHADOW_TEXTURE + 24] & 0x1f) > (tex[24 * SHADOW_TEXTURE + 24] & 0x1f),
          "box: full at half way along an axis, darker than the disc toward the corner (%04x vs %04x)", box[24 * SHADOW_TEXTURE + 24], tex[24 * SHADOW_TEXTURE + 24]);
    CHECK(box[5 * SHADOW_TEXTURE + 9] == box[9 * SHADOW_TEXTURE + 5] && box[5 * SHADOW_TEXTURE + 9] == box[26 * SHADOW_TEXTURE + 22], "box symmetric");

    /* a biped 0.5 above a floor at z 0, light straight down: the quad is its footprint on the floor, lifted */
    shadow_caster_t c = { { 1.0f, 2.0f, 0.5f }, 0.5f, { 0.3f, 0.0f, 0.0f }, { 0.0f, 0.2f, 0.0f }, { 0.0f, 0.0f, -1.0f } };
    float end[3], quad[4][3];
    shadow_ray(&c, end);
    CHECK(NEAR(end[2], 0.5f - 2.0f, 1e-6f), "ray 4 r down");
    float floor_p[3] = { 1.0f, 2.0f, 0.0f }, up[3] = { 0.0f, 0.0f, 1.0f };
    float fade = shadow_quad(&c, floor_p, up, 0.25f, quad);
    CHECK(fade == 1.0f, "feet on the floor: full (%g)", fade);
    CHECK(NEAR(quad[0][0], 0.7f, 1e-5f) && NEAR(quad[0][1], 2.2f, 1e-5f) && NEAR(quad[3][0], 1.3f, 1e-5f) && NEAR(quad[3][1], 1.8f, 1e-5f) &&
          NEAR(quad[0][2], SHADOW_LIFT, 1e-6f), "footprint TL (%g %g %g) BR (%g %g)", quad[0][0], quad[0][1], quad[0][2], quad[3][0], quad[3][1]);

    /* light at 45 degrees along +x: the footprint slides +x by its height over the floor, so the shadow leans away from the light */
    c.dir[0] = 0.70710678f; c.dir[2] = -0.70710678f;
    fade = shadow_quad(&c, floor_p, up, 0.35f, quad);
    CHECK(fade == 1.0f && NEAR(quad[0][0], 0.7f + 0.5f - SHADOW_LIFT, 1e-3f), "leaning shadow (%g)", quad[0][0]);

    /* far below: fades out at 4 r */
    c.dir[0] = 0.0f; c.dir[2] = -1.0f;
    CHECK(NEAR(shadow_quad(&c, floor_p, up, 0.6875f, quad), 0.5f, 1e-5f), "2.75 r below: half (%g)", shadow_quad(&c, floor_p, up, 0.6875f, quad));
    CHECK(shadow_quad(&c, floor_p, up, 1.0f, quad) == 0.0f, "4 r below: none");
    /* a wall the vector grazes: none */
    float wall[3] = { 1.0f, 0.0f, 0.0f };
    CHECK(shadow_quad(&c, floor_p, wall, 0.2f, quad) == 0.0f, "grazed wall: no quad");

    if (failures) {
        printf("%d failures\n", failures);
        return 1;
    }
    puts("shadow_test: ok");
    return 0;
}
