/* Edge test for the lerps in src/perception.h perception_vision_distances (full and partial distance between the central angle and the max angle), now shz_lerpf:
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/perception_lerp_test.c -lm
 * The old form (1 - t) * a + t * b is the reference, evaluated in double. A target is seen when its distance is under the value, so only a distance inside the gap between the two
 * floats can change an outcome; the gap must stay at most 2 ulp of the larger end point (a lerp a + (b - a) t is exact to that, not to a small result near the other end), the value must stay inside [min(a, b), max(a, b)] (1 ulp), and the angles that are exactly the span ends (t = 0 and t = 1) must
 * keep their exact end values to 1 ulp. Prints the largest gap seen. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "perception.h"

static int failures, samples;
static double worst_ulp;

static double ulp_of(float v) { return (double)(nextafterf(fabsf(v), INFINITY) - fabsf(v)); }

static void check(float got, double a, double b, double t, const char *what, float angle) {
    const double ref = (1.0 - t) * a + t * b, lo = a < b ? a : b, hi = a < b ? b : a, u = ulp_of((float)(fabs(a) > fabs(b) ? a : b)) > 0 ? ulp_of((float)(fabs(a) > fabs(b) ? a : b)) : 1e-30;   /* a + (b - a) t is exact to the larger end point, not to a small result */
    const double gap = fabs((double)got - ref) / u;
    samples++;
    if (gap > worst_ulp) worst_ulp = gap;
    if (gap > 2.0 || (double)got < lo - u || (double)got > hi + u) { failures++; printf("FAIL %s angle %.6f: got %.9g ref %.9g gap %.2f ulp [%g, %g]\n", what, angle, got, ref, gap, lo, hi); }
}

int main(void) {
    static const float maxima[] = { 5.0f, 18.0f, 24.0f, 40.0f, 60.0f, 100.0f };
    static const float peripherals[] = { 0.0f, 2.0f, 6.0f, 12.0f };
    static const float factors[] = { 1.0f, 0.5f, 0.2f };
    wpn_percep_t p;
    memset(&p, 0, sizeof(p));
    p.central_angle = 0.873f; p.max_angle = 1.222f; p.peripheral_angle = 2.094f;
    for (unsigned mi = 0; mi < sizeof maxima / sizeof *maxima; mi++)
        for (unsigned pi = 0; pi < sizeof peripherals / sizeof *peripherals; pi++)
            for (unsigned fi = 0; fi < sizeof factors / sizeof *factors; fi++) {
                p.peripheral_distance = peripherals[pi];
                const float maximum = maxima[mi] * factors[fi], factor = factors[fi];
                const float md = maximum * factor, per = factor * p.peripheral_distance;
                float min_partial = PERCEPTION_FULL_DISTANCE * per;
                if (min_partial > PERCEPTION_MIN_PARTIAL_CAP) min_partial = PERCEPTION_MIN_PARTIAL_CAP;
                const float full_angle = PERCEPTION_FULL_ANGLE * p.central_angle;
                for (int k = 0; k <= 2048; k++) {
                    float angle = 2.094f * (float)k / 2048.0f, full, partial;
                    if (k == 2049) angle = 0.0f;
                    perception_vision_distances(&p, maximum, factor, angle, &full, &partial);
                    if (angle > p.max_angle || angle < p.central_angle) continue;   /* beyond the cone / inside the flat part: no lerp */
                    check(partial, md, per, perception_span(angle, p.central_angle, p.max_angle), "partial", angle);
                    if (angle >= full_angle) check(full, PERCEPTION_FULL_DISTANCE * md, min_partial, perception_span(angle, full_angle, p.max_angle), "full", angle);
                }
                /* the span ends exactly */
                float full, partial;
                perception_vision_distances(&p, maximum, factor, p.central_angle, &full, &partial);
                check(partial, md, per, 0.0, "partial at central", p.central_angle);
                perception_vision_distances(&p, maximum, factor, p.max_angle, &full, &partial);
                check(partial, md, per, 1.0, "partial at max", p.max_angle);
                check(full, PERCEPTION_FULL_DISTANCE * md, min_partial, 1.0, "full at max", p.max_angle);
            }
    printf("perception lerp: %d samples, worst %.2f ulp, %d failures\n", samples, worst_ulp, failures);
    return failures ? 1 : 0;
}
