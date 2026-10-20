/* Host test of src/env_probe.c (the RAM copy of a reflection sphere map for the fake environment reflection). Built by tests/test_depth_cues.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "env_probe.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)
#define NEAR(a, b, eps) (fabsf((a) - (b)) <= (eps))

static unsigned spread(unsigned v) { unsigned r = 0; for (unsigned b = 0; b < 5; b++) r |= ((v >> b) & 1u) << (2 * b); return r; }

int main(void) {
    /* the level offset: 6 byte pad + 1x1 .. 16x16 = 688 for any twiddled mipmapped RGB565 square of 32 or more */
    CHECK(env_probe_level_offset(128, 1, 5, 0, 43702) == 688, "128 px chain");
    CHECK(env_probe_level_offset(256, 1, 5, 0, 174774) == 688, "256 px chain");
    CHECK(env_probe_level_offset(128, 1, 7, 0, 43702) < 0, "VQ refused");
    CHECK(env_probe_level_offset(128, 1, 1, 0, 43702) < 0, "no mips refused");
    CHECK(env_probe_level_offset(128, 2, 5, 0, 43702) < 0, "ARGB4444 refused");
    CHECK(env_probe_level_offset(128, 1, 5, 64, 43702) < 0, "rectangle refused");
    CHECK(env_probe_level_offset(16, 1, 5, 0, 600) < 0, "smaller than 32 refused");
    CHECK(env_probe_level_offset(128, 1, 5, 0, 688 + 2047) < 0, "truncated entry refused");

    /* a level with red rising along x and blue along y, twiddled x odd / y even as convert_bitmaps.py writes it */
    unsigned char level[ENV_PROBE_BYTES];
    for (unsigned y = 0; y < ENV_PROBE_SIDE; y++)
        for (unsigned x = 0; x < ENV_PROBE_SIDE; x++) {
            unsigned px = (x << 11) | (y & 31u), t = (spread(x) << 1) | spread(y);
            level[2 * t] = (unsigned char)px;
            level[2 * t + 1] = (unsigned char)(px >> 8);
        }
    static env_probe_t p;
    env_probe_build(&p, level);
    CHECK(((p.rgb[0 * 32 + 31] >> 16) & 255) == 255 && (p.rgb[31 * 32 + 0] & 255) == 255 && p.rgb[0] == 0, "untwiddled: x is red, y is blue");
    float rgb[3];
    env_probe_sample(&p, 0.0f, 0.0f, rgb);
    CHECK(rgb[0] == 0.0f && rgb[2] == 0.0f, "corner (%g %g)", rgb[0], rgb[2]);
    env_probe_sample(&p, 1.0f, 1.0f, rgb);
    CHECK(NEAR(rgb[0], 1.0f, 1e-5f) && NEAR(rgb[2], 1.0f, 1e-5f), "far corner (%g %g)", rgb[0], rgb[2]);
    env_probe_sample(&p, 0.5f, 0.25f, rgb);   /* between texels 15 and 16 in x: 15.5 x 8.226 / 255 */
    CHECK(NEAR(rgb[0], (((15u << 3) | (15u >> 2)) + ((16u << 3) | (16u >> 2))) * 0.5f / 255.0f, 1e-4f), "bilinear in x (%g)", rgb[0]);
    CHECK(NEAR(p.mean[0], 0.5f, 0.02f) && NEAR(p.mean[2], 0.5f, 0.02f) && p.mean[1] == 0.0f, "disc mean (%g %g %g)", p.mean[0], p.mean[1], p.mean[2]);

    /* a uniform map: every sample and the mean are the colour */
    for (unsigned i = 0; i < ENV_PROBE_SIDE * ENV_PROBE_SIDE; i++) {
        unsigned px = (16u << 11) | (32u << 5) | 8u;
        level[2 * i] = (unsigned char)px;
        level[2 * i + 1] = (unsigned char)(px >> 8);
    }
    env_probe_build(&p, level);
    env_probe_sample(&p, 0.37f, 0.81f, rgb);
    CHECK(NEAR(rgb[0], p.mean[0], 1e-5f) && NEAR(rgb[1], p.mean[1], 1e-5f) && NEAR(rgb[2], p.mean[2], 1e-5f), "uniform map");
    CHECK(env_probe_pack(1.0f, 0.5f, 0.0f) == 0x00ff8000u && env_probe_pack(2.0f, -1.0f, 0.25f) == 0x00ff0040u, "pack %08x", env_probe_pack(1.0f, 0.5f, 0.0f));

    if (failures) {
        printf("%d failures\n", failures);
        return 1;
    }
    puts("env_probe_test: ok");
    return 0;
}
