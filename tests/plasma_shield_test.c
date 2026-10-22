/* plasma_shield.h on the host: parse shield.bin (argv[1]), then the OpenCE numbers for the cyborg's shield hit. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "plasma_shield.h"

#define NEAR(a, b) (fabsf((a) - (b)) < 1e-3f)

int main(int argc, char **argv) {
    static plasma_shield_t s;
    assert(argc > 1 && plasma_shield_load(&s, argv[1]) == 0);
    assert(NEAR(s.intensity_exponent, 1.0f) && NEAR(s.offset_exponent, 2.0f) && NEAR(s.damage_exponent, 0.25f) && NEAR(s.offset_amount, 0.03f));
    assert(NEAR(s.map[0].inv_period, 1.0f / 2.2f) && NEAR(s.map[1].scale, 6.0f) && NEAR(s.map[0].dir[2], -0.3f));
    plasma_frame_t f;
    assert(!plasma_shield_frame(&s, 0.0f, 3.0f, &f));                       /* rasterizer_xbox_models.c:1648: value 0 draws nothing */
    assert(plasma_shield_frame(&s, 1.0f, 0.0f, &f));                        /* a hit: B = 1 ^ 0.25 */
    assert(NEAR(f.intensity, 1.0f) && NEAR(f.offset, PLASMA_SHIELD_ARMS_OFFSET) && NEAR(f.scroll[0].x, 0.0f));   /* the 0.03 offset is capped on the arms */
    assert(plasma_shield_frame(&s, 0.0625f, 1.1f, &f));                      /* 0.0625 ^ 0.25 = 0.5: intensity 0.5, offset 0.25 x cap */
    assert(NEAR(plasma_pow(0.0625f, 0.25f), 0.5f) && NEAR(plasma_pow(0.3f, 2.0f), 0.09f));
    assert(NEAR(f.intensity, 0.5f) && NEAR(f.offset, 0.25f * PLASMA_SHIELD_ARMS_OFFSET));
    assert(NEAR(f.scroll[0].x, fmodf(1.1f / 2.2f * 2.0f, 1.0f)) && NEAR(f.scroll[1].y, fmodf(1.1f / 3.0f * 2.0f, 1.0f)));
    float uv[2], rgba[4];
    plasma_frame_t one = { 1.0f, 0.0f, { shz_vec2_init(0, 0), shz_vec2_init(0, 0) } };
    plasma_shield_vertex(&s, &one, shz_vec3_init(0, 0, 0), shz_vec3_init(0, 0, 1), shz_vec3_init(0, 0, 1), uv, rgba);   /* face on: the perpendicular colour */
    assert(NEAR(rgba[0], s.perpendicular[0]) && NEAR(rgba[1], s.perpendicular[1]));
    plasma_shield_vertex(&s, &one, shz_vec3_init(0, 0, 0), shz_vec3_init(1, 0, 0), shz_vec3_init(0, 0, 1), uv, rgba);   /* edge on: the parallel colour */
    assert(NEAR(rgba[2], s.parallel[2]) && NEAR(rgba[0], s.parallel[0]));
    assert(rgba[3] >= 0.0f && rgba[3] <= 1.0f);
    uint8_t bad[PLASMA_SHIELD_SIZE] = { 0 };
    assert(plasma_shield_parse(&s, bad, sizeof(bad)) < 0 && plasma_shield_parse(&s, bad, 10) < 0);
    puts("plasma_shield OK");
    return 0;
}
