/* FAIRY's cone tip stays under the heel (user 2026-10-24). A marine's foot (the a10 marine's foot node sphere: radius 0.061 wu, measured with
 * model_bounds_build's rule on assets_build/a10/models.pak), fairy_capture's heel (FAIRY_HEEL_BACK radii behind the sphere's centre along the facing) and
 * cone radius (FAIRY_FOOT_SCALE x the radius, clamped), through the production shadow_foot_quad and shadow_foot_texture. The footprint: the floor disc under
 * the foot sphere (its centre dropped on the floor, its radius). The tip: every texel of the cone with more than 5% shade within FAIRY_TIP_BAND cone radii
 * of the start (its first texel row at the longest cone; past it the cone is the shadow itself, which may run beyond the heel away from the light). Asserted at every yaw (0..350 in 10 degree steps), standing and mid-stride (the foot raised and moved), under the light straight down, at 45 degrees
 * and low (the cone growing 3 .. 9 radii) from 8 directions round the marine: no shaded texel on the light side of the heel, every tip texel in the footprint.
 * tests/test_fairy.py passes level.c's FAIRY_* numbers as -D. */
#include <math.h>
#include <stdio.h>
#include "shadow.h"

#define FAIRY_TIP_BAND 0.25f
#ifndef FAIRY_HEEL_BACK
#error "FAIRY_HEEL_BACK comes from level.c (tests/test_fairy.py)"
#endif

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; if (failures < 8) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

int main(void) {
    static uint16_t tex[SHADOW_TEXTURE * SHADOW_TEXTURE];
    shadow_foot_texture(tex, SHADOW_TEXTURE);
    const float R = 0.061f;   /* the marine's foot sphere */
    float cone_r = R * FAIRY_FOOT_SCALE;
    cone_r = cone_r < FAIRY_FOOT_MIN ? FAIRY_FOOT_MIN : cone_r > FAIRY_FOOT_MAX ? FAIRY_FOOT_MAX : cone_r;
    const float floor_pt[3] = { 0, 0, 0 }, up[3] = { 0, 0, 1 };
    const float lights[3][2] = { { 0.0f, 1.0f }, { 0.7071f, 0.7071f }, { 0.96f, 0.28f } };   /* (across, down): overhead, 45 degrees, low (slope past the cap) */
    unsigned cases = 0, tips = 0;
    float worst = 0.0f, len_lo = 1e9f, len_hi = 0.0f;
    for (int stride = 0; stride < 3; stride++) {
        const float lift = stride == 0 ? 0.04f : stride == 1 ? 0.12f : 0.25f;   /* the sphere centre's height: standing, mid-stride, the foot well up */
        const float shift = 0.15f * (float)stride;                               /* and moved forward along the walk */
        for (int deg = 0; deg < 360; deg += 10) {
            const float a = (float)deg * 0.01745329f, fx = cosf(a), fy = sinf(a);
            const float C[3] = { 1.0f + shift * fx + 0.09f * -fy, 2.0f + shift * fy + 0.09f * fx, lift };   /* the left foot, 9 cm beside the marine's centre */
            for (int li = 0; li < 3; li++)
                for (int az = 0; az < 8; az++) {
                    const float b = (float)az * 0.7853982f;
                    shadow_foot_t f;
                    f.foot[0] = C[0] - fx * FAIRY_HEEL_BACK * R;   /* fairy_capture: back along the facing (x, y), the height kept */
                    f.foot[1] = C[1] - fy * FAIRY_HEEL_BACK * R;
                    f.foot[2] = C[2];
                    f.away[0] = lights[li][0] * cosf(b); f.away[1] = lights[li][0] * sinf(b); f.away[2] = -lights[li][1];
                    f.radius = cone_r;
                    const float hint[3] = { fx, fy, 0.0f };
                    float q[4][3];
                    const float fade = shadow_foot_quad(&f, hint, floor_pt, up, q);
                    if (fade <= 0.0f) continue;   /* the foot too high: no cone */
                    cases++;
                    const float ax = q[2][0] - q[0][0], ay = q[2][1] - q[0][1];   /* TL -> BL: along the cone */
                    const float len = sqrtf(ax * ax + ay * ay);
                    if (len < len_lo) len_lo = len;
                    if (len > len_hi) len_hi = len;
                    const float ux = ax / len, uy = ay / len;
                    const float hx = f.foot[0], hy = f.foot[1];   /* the heel on the floor */
                    for (unsigned ty = 0; ty < SHADOW_TEXTURE; ty++)
                        for (unsigned tx = 0; tx < SHADOW_TEXTURE; tx++) {
                            if ((float)(tex[ty * SHADOW_TEXTURE + tx] >> 11) / 31.0f <= 0.05f) continue;
                            const float s = ((float)tx + 0.5f) / SHADOW_TEXTURE, t = ((float)ty + 0.5f) / SHADOW_TEXTURE;
                            const float px = q[0][0] + (q[1][0] - q[0][0]) * s + (q[2][0] - q[0][0]) * t;
                            const float py = q[0][1] + (q[1][1] - q[0][1]) * s + (q[2][1] - q[0][1]) * t;
                            const float along = (px - hx) * ux + (py - hy) * uy;
                            CHECK(along >= -1e-4f, "yaw %d light %d az %d stride %d: shade %.4f wu on the light side of the heel", deg, li, az, stride, -along);
                            if (along <= FAIRY_TIP_BAND * cone_r) {
                                const float d = sqrtf((px - C[0]) * (px - C[0]) + (py - C[1]) * (py - C[1]));
                                tips++;
                                if (d > worst) worst = d;
                                CHECK(d <= R + 1e-4f, "yaw %d light %d az %d stride %d: the tip %.4f wu from the foot's centre, footprint %.3f", deg, li, az, stride, d, R);
                            }
                        }
                }
        }
    }
    printf("cases %u, tip texels %u, the farthest tip texel %.4f wu from the centre (footprint %.3f, %.0f%%), cone length %.3f .. %.3f wu (%.1f .. %.1f radii)\n",
           cases, tips, worst, R, 100.0f * worst / R, len_lo, len_hi, len_lo / cone_r, len_hi / cone_r);
    if (!cases || !tips) failures++;
    if (failures) { printf("%d failures\n", failures); return 1; }
    puts("fairy_tip_test: ok");
    return 0;
}
