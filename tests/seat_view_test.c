/* src/seat_view.h: the seat camera rule, the yaw arc and the exit gate (OpenCE director.c :328, player_control.c :1972, bipeds.c :4251). */
#include <math.h>
#include <stdio.h>
#include "seat_view.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
#define DEG 0.017453292f

int main(void) {
    /* the Pelican's passenger seats are 0x420: first person; the Warthog driver 0x14 and gunner 0x198 follow; its passenger 0x60 follows only while entering or leaving */
    CHECK(!seat_view_follows(0x420u, 1));
    CHECK(!seat_view_follows(0x420u, 0));
    CHECK(!seat_view_follows(0x80000420u, 1));
    CHECK(seat_view_follows(0x14u, 1));
    CHECK(seat_view_follows(0x198u, 1));
    CHECK(!seat_view_follows(0x60u, 1));
    CHECK(seat_view_follows(0x60u, 0));

    /* the left front rider: -90 .. +80 degrees around the marker; the vehicle faces yaw 1.0 */
    const float mid = 1.0f, lo = -90.0f * DEG, hi = 80.0f * DEG;
    CHECK(fabsf(seat_view_clamp_yaw(mid, mid, lo, hi) - mid) < 1e-5f);                        /* ahead stays */
    CHECK(fabsf(seat_view_clamp_yaw(mid + 1.0f, mid, lo, hi) - (mid + 1.0f)) < 1e-5f);        /* 57 degrees left of the marker: inside */
    CHECK(fabsf(seat_view_clamp_yaw(mid + 2.0f, mid, lo, hi) - (mid + hi)) < 1e-4f);          /* 115 degrees: pinned to the maximum */
    CHECK(fabsf(seat_view_clamp_yaw(mid - 2.0f, mid, lo, hi) - (mid + lo)) < 1e-4f);          /* -115 degrees: the minimum */
    CHECK(fabsf(seat_view_clamp_yaw(mid + 3.14159f, mid, lo, hi) - (mid + lo)) < 1e-3f || fabsf(seat_view_clamp_yaw(mid + 3.14159f, mid, lo, hi) - (mid + hi)) < 1e-3f);   /* behind: an end */
    CHECK(seat_view_clamp_yaw(5.0f, mid, 0.0f, 0.0f) == 5.0f);                                /* no range: free */
    /* the Pelican turns with the player's yaw left behind: the arc drags the view */
    float y = 0.0f;
    for (int i = 0; i < 100; i++) { const float m = i * 0.03f; y = seat_view_clamp_yaw(y, m, lo, hi); }
    { const float off = seat_view_angle_diff(2.97f, y); CHECK(off >= lo - 1e-3f && off <= hi + 1e-3f); }   /* the view is held inside the arc of the turned marker */
    CHECK(fabsf(seat_view_angle_diff(0.0f, y)) > 1.0f);   /* and it was dragged round with the vehicle */

    /* shz_fmodf (#132 b9): on the SH-4 its quotient is an fsrra divide, so trunc may land one turn off when b - a sits next to a whole turn;
     * the two wrap steps catch either side. Every difference over four turns each way against libm fmodf: same angle inside 2e-6 rad (or the
     * same point at +-pi), always inside [-pi, pi]. */
    for (int i = -40000; i <= 40000; i++) {
        const float a = 0.37f, b = a + i * (4.0f * 6.2831853f / 40000.0f);
        float r = fmodf(b - a, 6.2831853f);
        if (r > 3.1415927f) r -= 6.2831853f;
        else if (r < -3.1415927f) r += 6.2831853f;
        const float d = seat_view_angle_diff(a, b), e = fabsf(d - r);
        if (!(d >= -3.1415930f && d <= 3.1415930f && (e < 2e-6f || fabsf(e - 6.2831853f) < 2e-6f))) { CHECK(!"angle diff off libm"); break; }
    }
    /* the turn-off case itself: a quotient one ulp past a whole turn either way gives the same wrapped angle as libm */
    { const float t = 6.2831853f; CHECK(fabsf(seat_view_angle_diff(0.0f, t * 0.9999999f)) < 2e-6f); CHECK(fabsf(seat_view_angle_diff(0.0f, t * 1.0000001f)) < 2e-6f); }

    /* the exit */
    CHECK(seat_exit_ok(1, 0, 0, 0, 0));
    CHECK(!seat_exit_ok(0, 0, 0, 0, 0));    /* entering or leaving */
    CHECK(!seat_exit_ok(1, 1, 0, 0, 0));    /* dead */
    CHECK(!seat_exit_ok(1, 0, 1, 0, 0));    /* player_enable_input false */
    CHECK(!seat_exit_ok(1, 0, 0, 1, 0));    /* cinematic_start */
    CHECK(!seat_exit_ok(1, 0, 0, 0, 1));    /* camera_control true */
    if (fails) return 1;
    printf("seat_view ok\n");
    return 0;
}
