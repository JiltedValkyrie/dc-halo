/* tests/firefight_hits_test: src/firefight_hits.h (the hit direction arrows of OUTPOST FIREFIGHT): the slots (one arrow per source direction, the merge, the oldest replaced, the expiry), the fade,
 * the bearing from the render camera in first and third person, the place on the screen edge and the triangle shapes inside the 640 x 480 layout. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "firefight_hits.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static int count_used(const fhit_t *h) { int n = 0; for (int i = 0; i < FHIT_MAX; i++) n += h->s[i].used; return n; }

int main(void) {
    /* the world: x forward-ish, the camera looks along +x; right is -y (a right handed z up world: forward x, left y) */
    const float cam[3] = { 0.0f, 0.0f, 1.0f }, right[3] = { 0.0f, -1.0f, 0.0f }, fwd[3] = { 1.0f, 0.0f, 0.0f };
    const float player[3] = { 0.0f, 0.0f, 0.0f };

    /* the slots */
    fhit_t h;
    fhit_reset(&h);
    const float ahead[3] = { 10.0f, 0.0f, 0.0f }, behind[3] = { -10.0f, 0.0f, 0.0f }, to_right[3] = { 0.0f, -10.0f, 0.0f }, to_left[3] = { 0.0f, 10.0f, 0.0f };
    CHECK(fhit_add(&h, ahead, player) == 1 && count_used(&h) == 1);
    const float ahead2[3] = { 12.0f, 1.0f, 0.0f };   /* about 5 degrees off: the same direction */
    CHECK(fhit_add(&h, ahead2, player) == 1 && count_used(&h) == 1);   /* refreshed, not a second arrow */
    CHECK(fhit_add(&h, behind, player) && fhit_add(&h, to_right, player) && fhit_add(&h, to_left, player) && count_used(&h) == FHIT_MAX);
    const float diag[3] = { 7.0f, -7.0f, 0.0f };   /* 45 degrees right of ahead: no live arrow within 20 degrees (ahead and right are 45 away): a fifth direction: replaces the oldest */
    h.s[1].age = 0.9f;   /* behind is the oldest */
    CHECK(fhit_add(&h, diag, player) && count_used(&h) == FHIT_MAX && fabsf(h.s[1].pos[0] - 7.0f) < 1e-5f);
    const float under[3] = { 3.0f, 4.0f, -2.0f };
    CHECK(fhit_add(&h, player, player) == 0);   /* no source: nothing */
    const float on[3] = { 0.01f, 0.0f, 3.0f };
    CHECK(fhit_add(&h, on, player) == 0);        /* straight over the player: no bearing */
    (void)under;
    /* the merge refreshes the age */
    fhit_reset(&h);
    fhit_add(&h, ahead, player);
    fhit_tick(&h, 0.8f);
    CHECK(fabsf(h.s[0].age - 0.8f) < 1e-5f);
    fhit_add(&h, ahead2, player);
    CHECK(h.s[0].age == 0.0f && count_used(&h) == 1);
    /* the expiry: full to 1.0 s, then fading, gone at 1.5 s */
    CHECK(fhit_alpha(0.0f) == 1.0f && fhit_alpha(1.0f) == 1.0f && fabsf(fhit_alpha(1.25f) - 0.5f) < 1e-5f && fhit_alpha(1.5f) == 0.0f && fhit_alpha(9.0f) == 0.0f);
    fhit_tick(&h, 1.4f);
    CHECK(count_used(&h) == 1);
    fhit_tick(&h, 0.2f);
    CHECK(count_used(&h) == 0);
    fhit_arrow_t a[FHIT_MAX];
    CHECK(fhit_arrows(&h, cam, right, fwd, a) == 0);

    /* the bearing and the place: ahead is the top middle, right the right middle, behind the bottom middle, left the left middle */
    fhit_reset(&h);
    fhit_add(&h, ahead, player);
    CHECK(fhit_arrows(&h, cam, right, fwd, a) == 1 && fabsf(a[0].bearing) < 1e-4f && fabsf(a[0].x - 320.0f) < 0.01f && fabsf(a[0].y - (240.0f - FHIT_RY)) < 0.01f && a[0].dy < -0.99f);
    fhit_reset(&h); fhit_add(&h, to_right, player);
    CHECK(fhit_arrows(&h, cam, right, fwd, a) == 1 && fabsf(a[0].bearing - 1.5707963f) < 1e-3f && fabsf(a[0].x - (320.0f + FHIT_RX)) < 0.05f && fabsf(a[0].y - 240.0f) < 0.05f && a[0].dx > 0.99f);
    fhit_reset(&h); fhit_add(&h, behind, player);
    CHECK(fhit_arrows(&h, cam, right, fwd, a) == 1 && fabsf(fabsf(a[0].bearing) - 3.1415927f) < 1e-3f && fabsf(a[0].x - 320.0f) < 0.1f && fabsf(a[0].y - (240.0f + FHIT_RY)) < 0.05f && a[0].dy > 0.99f);
    fhit_reset(&h); fhit_add(&h, to_left, player);
    CHECK(fhit_arrows(&h, cam, right, fwd, a) == 1 && fabsf(a[0].bearing + 1.5707963f) < 1e-3f && fabsf(a[0].x - (320.0f - FHIT_RX)) < 0.05f && a[0].dx < -0.99f);
    /* the camera turns: the arrow follows (the camera now looks along +y, right is +x): the source that was to the left is straight ahead */
    {
        const float r2[3] = { 1.0f, 0.0f, 0.0f }, f2[3] = { 0.0f, 1.0f, 0.0f };
        CHECK(fhit_arrows(&h, cam, r2, f2, a) == 1 && fabsf(a[0].bearing) < 1e-3f && fabsf(a[0].x - 320.0f) < 0.05f);
        /* third person: the camera 3 wu behind the player: a source 10 wu ahead of the player is 13 ahead of the camera, a source 2 wu behind the player is still behind the player but ahead of the camera */
        const float tp_cam[3] = { -3.0f, 0.0f, 1.5f }, close_behind[3] = { -2.0f, 0.0f, 0.0f };
        fhit_reset(&h); fhit_add(&h, close_behind, player);
        CHECK(fhit_arrows(&h, tp_cam, right, fwd, a) == 1 && fabsf(a[0].bearing) < 1e-3f);   /* ahead of the camera, as the player sees it */
        fhit_reset(&h); fhit_add(&h, close_behind, player);
        CHECK(fhit_arrows(&h, cam, right, fwd, a) == 1 && fabsf(fabsf(a[0].bearing) - 3.1415927f) < 1e-3f);   /* from the first person eye it is behind */
    }
    /* straight over the camera: skipped */
    {
        fhit_reset(&h);
        h.s[0].used = 1; h.s[0].age = 0.0f; h.s[0].pos[0] = 0.0f; h.s[0].pos[1] = 0.0f; h.s[0].pos[2] = 9.0f;
        CHECK(fhit_arrows(&h, cam, right, fwd, a) == 0);
    }
    /* the fade reaches the arrow, the age sets it */
    fhit_reset(&h); fhit_add(&h, ahead, player); fhit_tick(&h, 1.25f);
    CHECK(fhit_arrows(&h, cam, right, fwd, a) == 1 && fabsf(a[0].alpha - 0.5f) < 1e-4f);

    /* the shapes: every arrow of every bearing, the triangle and its outline, stay inside the 640 x 480 layout; the tip points outward */
    for (int deg = 0; deg < 360; deg += 5) {
        const float r = (float)deg * 0.0174532925f;
        const float src[3] = { cosf(r) * 10.0f, -sinf(r) * 10.0f, 0.0f };   /* a bearing of `deg` right of ahead */
        fhit_reset(&h);
        fhit_add(&h, src, player);
        CHECK(fhit_arrows(&h, cam, right, fwd, a) == 1);
        for (int outline = 0; outline < 2; outline++) {
            float x[3], y[3];
            fhit_triangle(&a[0], outline ? 3.0f : 0.0f, x, y);
            for (int k = 0; k < 3; k++) CHECK(x[k] >= 0.0f && x[k] <= 640.0f && y[k] >= 0.0f && y[k] <= 480.0f);
            const float tip_out = (x[0] - 320.0f) * (x[0] - 320.0f) + (y[0] - 240.0f) * (y[0] - 240.0f), base_out = (x[1] - 320.0f) * (x[1] - 320.0f) + (y[1] - 240.0f) * (y[1] - 240.0f);
            CHECK(tip_out > base_out);   /* the tip is the point farther from the centre */
        }
        /* the arrow's centre is on the ellipse */
        const float ex = (a[0].x - 320.0f) / FHIT_RX, ey = (a[0].y - 240.0f) / FHIT_RY;
        CHECK(fabsf(ex * ex + ey * ey - 1.0f) < 1e-3f);
    }
    /* the colour helper */
    CHECK(fhit_argb(FHIT_RED, 0.5f) >> 24 == 0x80 && (fhit_argb(FHIT_RED, 0.5f) & 0xffffffu) == (FHIT_RED & 0xffffffu) && fhit_argb(FHIT_RED, 0.0f) >> 24 == 0 && fhit_argb(FHIT_RED, 2.0f) == FHIT_RED);

    if (failures) { printf("firefight_hits_test: %d failures\n", failures); return 1; }
    printf("firefight_hits_test: ok\n");
    return 0;
}
