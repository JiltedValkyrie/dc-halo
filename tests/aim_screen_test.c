/* Host test of src/aim_screen.h and anim.c anim_aim_find (the biped aiming screen; Halo: DCE DEPARTURE for FIREFIGHT, the overlay is OpenCE's).
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/aim_screen_test.c src/anim.c third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "aim_screen.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
#define NEAR(a, b, e) (fabsf((a) - (b)) <= (e))
#define HALF_PI 1.5707964f

static void put_row(uint8_t *dst, int16_t idle, uint8_t yn, uint8_t yp, uint8_t pn, uint8_t pp, float d0, float d1, float d2, float d3) {
    memset(dst, 0, 24);
    memcpy(dst, &idle, 2);
    dst[4] = yn; dst[5] = yp; dst[6] = pn; dst[7] = pp;
    memcpy(dst + 8, &d0, 4); memcpy(dst + 12, &d1, 4); memcpy(dst + 16, &d2, 4); memcpy(dst + 20, &d3, 4);
}

int main(void) {
    /* the blob: two rows */
    uint8_t blob[8 + 48];
    memcpy(blob, "DCAI", 4);
    const uint16_t version = 1, count = 2;
    memcpy(blob + 4, &version, 2); memcpy(blob + 6, &count, 2);
    put_row(blob + 8, 10, 1, 1, 1, 1, HALF_PI, HALF_PI, HALF_PI, HALF_PI);
    put_row(blob + 32, 17, 1, 1, 2, 2, HALF_PI, HALF_PI, 0.785f, 0.785f);
    anim_aim_t a;
    CHECK(anim_aim_find(blob, sizeof(blob), 10, &a) == 0 && a.idle == 10 && a.yaw_neg == 1 && a.pitch_pos == 1 && NEAR(a.yaw_pos_delta, HALF_PI, 1e-5f));
    CHECK(anim_aim_find(blob, sizeof(blob), 17, &a) == 0 && a.pitch_neg == 2 && a.pitch_pos == 2 && NEAR(a.pitch_neg_delta, 0.785f, 1e-5f));
    CHECK(anim_aim_find(blob, sizeof(blob), 11, &a) == -1);
    CHECK(anim_aim_find(blob, sizeof(blob) - 1, 17, &a) == -1);          /* a short blob: the second row does not fit */
    CHECK(anim_aim_find(blob, 4, 10, &a) == -1 && anim_aim_find(NULL, 56, 10, &a) == -1 && anim_aim_find(blob, sizeof(blob), -1, &a) == -1);
    uint8_t bad[sizeof(blob)];
    memcpy(bad, blob, sizeof(bad));
    bad[0] = 'X';
    CHECK(anim_aim_find(bad, sizeof(bad), 10, &a) == -1);
    memcpy(bad, blob, sizeof(bad));
    bad[4] = 2;                                                           /* another version */
    CHECK(anim_aim_find(bad, sizeof(bad), 10, &a) == -1);

    /* the Chief's rifle grid: 3 x 3 cells of 90 degrees */
    anim_aim_t g = { 10, 1, 1, 1, 1, HALF_PI, HALF_PI, HALF_PI, HALF_PI };
    aimscr_cell_t c;
    CHECK(aimscr_cell(&g, 0.0f, 0.0f, &c) && c.frame[0] == 4 && c.frame[1] == 5 && c.frame[2] == 7 && c.frame[3] == 8 && c.yaw_fraction == 0.0f && c.pitch_fraction == 0.0f);   /* straight ahead: the centre cell */
    CHECK(aimscr_cell(&g, 0.7853982f, 0.0f, &c) && c.frame[0] == 4 && c.frame[1] == 5 && NEAR(c.yaw_fraction, 0.5f, 1e-5f));                                                   /* 45 degrees left: halfway to the left cell */
    CHECK(aimscr_cell(&g, HALF_PI, 0.0f, &c) && c.frame[0] == 4 && c.frame[1] == 5 && NEAR(c.yaw_fraction, 1.0f, 1e-5f));                                                      /* 90 degrees left: the left cell */
    CHECK(aimscr_cell(&g, -0.7853982f, 0.0f, &c) && c.frame[0] == 0 + 3 && c.frame[1] == 4 && NEAR(c.yaw_fraction, 0.5f, 1e-5f));                                              /* 45 right: between the right and the centre cell */
    CHECK(aimscr_cell(&g, -3.0f, 0.0f, &c) && c.frame[0] == 3 && c.yaw_fraction == 0.0f);                                                                                       /* past the right edge: clamped to it */
    CHECK(aimscr_cell(&g, 3.0f, 0.0f, &c) && c.frame[1] == 5 && c.yaw_fraction == 1.0f);                                                                                        /* past the left edge */
    CHECK(aimscr_cell(&g, 0.0f, HALF_PI * 0.5f, &c) && c.frame[0] == 4 && c.frame[2] == 7 && NEAR(c.pitch_fraction, 0.5f, 1e-5f));                                            /* 45 up */
    CHECK(aimscr_cell(&g, 0.0f, -HALF_PI * 0.5f, &c) && c.frame[0] == 1 && c.frame[2] == 4 && NEAR(c.pitch_fraction, 0.5f, 1e-5f));                                           /* 45 down */
    anim_aim_t zero = { 10, 0, 0, 0, 0, 0, 0, 0, 0 };                      /* a 1 x 1 grid (no deltas) */
    CHECK(aimscr_cell(&zero, 1.0f, 1.0f, &c) && c.frame[0] == 0 && c.frame[3] == 0);
    anim_aim_t rl = { 17, 1, 1, 2, 2, HALF_PI, HALF_PI, 0.785f, 0.785f };   /* the rocket launcher class: 3 x 5, 45 degrees of pitch a cell */
    CHECK(aimscr_cell(&rl, 0.0f, 0.0f, &c) && c.frame[0] == 2 * 3 + 1);

    /* the angles: yaw left positive, pitch up positive, in the body's frame */
    float yaw, pitch;
    const float east[3] = { 1, 0, 0 }, north[3] = { 0, 1, 0 }, up[3] = { 0, 0, 1 }, west[3] = { -1, 0, 0 }, steep[3] = { 1, 0, 1 }, zeroed[3] = { 0, 0, 0 };
    aimscr_angles(0.0f, east, &yaw, &pitch);
    CHECK(NEAR(yaw, 0.0f, 1e-5f) && NEAR(pitch, 0.0f, 1e-5f));
    aimscr_angles(0.0f, north, &yaw, &pitch);
    CHECK(NEAR(yaw, HALF_PI, 1e-4f) && NEAR(pitch, 0.0f, 1e-5f));          /* +y is the left of a body facing +x */
    aimscr_angles(0.0f, up, &yaw, &pitch);
    CHECK(NEAR(yaw, 0.0f, 1e-5f) && NEAR(pitch, HALF_PI, 1e-4f));
    aimscr_angles(HALF_PI, north, &yaw, &pitch);
    CHECK(NEAR(yaw, 0.0f, 1e-4f));                                          /* facing +y: aiming +y is straight ahead */
    aimscr_angles(HALF_PI, west, &yaw, &pitch);
    CHECK(NEAR(yaw, HALF_PI, 1e-4f));                                       /* the left of a body facing +y is -x */
    aimscr_angles(0.0f, steep, &yaw, &pitch);
    CHECK(NEAR(yaw, 0.0f, 1e-5f) && NEAR(pitch, 0.7853982f, 1e-4f));
    aimscr_angles(0.3f, zeroed, &yaw, &pitch);
    CHECK(yaw == 0.0f && pitch == 0.0f);
    printf(failures ? "aim_screen_test: %d FAILED\n" : "aim_screen_test: ok\n", failures);
    return failures != 0;
}
