/* Host test of src/env_reflect.h (the Chief visor reflection per vertex maths). Two modes:
 *   env_reflect_test            self checks that need no oracle (mapping inverse, poles, fraction, fresnel ends)
 *   env_reflect_test <file>     reads rows of 28 floats and prints "u v r g b" per row; tests/test_env_reflect.py compares them with the numpy
 *                               oracle (tools/assets/env_reflect.py, which mirrors the decoded vertex program 9).
 *   row: n(3) e(3) axes(9) mask perp_tint(3) perp_brightness para_tint(3) para_brightness fraction light_alpha light_rgb mask_scale */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "env_reflect.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static const shz_vec3_t IDENT[3] = { { .x = 1, .y = 0, .z = 0 }, { .x = 0, .y = 1, .z = 0 }, { .x = 0, .y = 0, .z = 1 } };

static float frand(unsigned *s) {
    *s = *s * 1664525u + 1013904223u;
    return ((*s >> 8) & 0xFFFF) / 32768.0f - 1.0f;
}

static shz_vec3_t unit_random(unsigned *s) {
    for (;;) {
        shz_vec3_t v = shz_vec3_init(frand(s), frand(s), frand(s));
        float l = shz_vec3_dot(v, v);
        if (l > 0.05f && l <= 1.0f)
            return shz_vec3_scale(v, 1.0f / sqrtf(l));
    }
}

static env_shade_t visor_shade(void) {   /* the visor soso: perpendicular 1 (1,1,1), parallel 1 (0.447,0.439,0.561), default lighting */
    static const float perp[3] = { 1.0f, 1.0f, 1.0f }, para[3] = { 0.447059f, 0.439216f, 0.560784f };
    env_shade_t s;
    env_shade_init(&s, perp, 1.0f, para, 1.0f, 1.0f, ENV_LIGHT_ALPHA, ENV_LIGHT_RGB, 1.0f);
    return s;
}

static void self_checks(void) {
    env_shade_t s = visor_shade();
    /* fraction: cutoff 0 is always 1 (the visor), else the ramp */
    CHECK(env_reflection_fraction(5.0f, 0.0f, 0.0f) == 1.0f, "fraction cutoff 0");
    CHECK(fabsf(env_reflection_fraction(15.0f, 20.0f, 10.0f) - 0.5f) < 1e-6f, "fraction mid");
    CHECK(env_reflection_fraction(2.0f, 20.0f, 10.0f) == 0.0f && env_reflection_fraction(40.0f, 20.0f, 10.0f) == 1.0f, "fraction ends");
    CHECK(env_reflection_fraction(11.0f, 5.0f, 10.0f) == 0.0f, "fraction falloff < cutoff (negative span) pins");
    /* facing the camera: cos 1 -> the perpendicular tint (1,1,1) x alpha 0.5; the reflection of the eye is the eye: centre of the map for +Z */
    env_vertex_t v = env_vertex(shz_vec3_init(0, 0, 1), shz_vec3_init(0, 0, 3), IDENT, &s, 255);
    CHECK(fabsf(v.u - 0.5f) < 1e-5f && fabsf(v.v - 0.5f) < 1e-5f, "centre uv %f %f", v.u, v.v);
    CHECK(fabsf(v.r - 0.5f) < 1e-5f && fabsf(v.g - 0.5f) < 1e-5f && fabsf(v.b - 0.5f) < 1e-5f, "face on colour %f %f %f", v.r, v.g, v.b);
    /* the mask byte scales it, 0 is nothing */
    v = env_vertex(shz_vec3_init(0, 0, 1), shz_vec3_init(0, 0, 3), IDENT, &s, 0);
    CHECK(v.r == 0.0f && v.g == 0.0f && v.b == 0.0f, "mask 0");
    v = env_vertex(shz_vec3_init(0, 0, 1), shz_vec3_init(0, 0, 3), IDENT, &s, 128);
    CHECK(fabsf(v.r - 0.5f * 128.0f / 255.0f) < 1e-5f, "mask 128");
    /* grazing: n perpendicular to e -> the parallel tint (0.447, 0.439, 0.561) x 0.5 */
    v = env_vertex(shz_vec3_init(1, 0, 0), shz_vec3_init(0, 0, -2), IDENT, &s, 255);   /* R = +Z: away from the -Z cap */
    CHECK(fabsf(v.r - 0.447059f * 0.5f) < 1e-5f && fabsf(v.g - 0.439216f * 0.5f) < 1e-5f && fabsf(v.b - 0.560784f * 0.5f) < 1e-5f, "grazing colour %f %f %f", v.r, v.g, v.b);
    /* the reflection of an eye straight below: the -Z pole. uv stays finite and inside the map (the singular direction) */
    v = env_vertex(shz_vec3_init(0, 0, 1), shz_vec3_init(0, 0, -3), IDENT, &s, 255);
    CHECK(v.u >= 0.0f && v.u <= 1.0f && v.v >= 0.0f && v.v <= 1.0f, "pole uv %f %f", v.u, v.v);
    /* the pole cap fades out (review follow-up): n = -Z, e straight below, cos 1 and R = e = the pole: face-on colour 0.5 x fade 0 */
    v = env_vertex(shz_vec3_init(0, 0, -1), shz_vec3_init(0, 0, -3), IDENT, &s, 255);
    CHECK(v.r == 0.0f && v.g == 0.0f && v.b == 0.0f, "pole cap fades out: %f %f %f", v.r, v.g, v.b);
    /* the fade: 0 at R.z/|R| = -0.97, 1 from -0.80, linear between, untouched above. n = -Z and e = (sx, 0, sz) 3 give R = (-sx, 0, sz) 3 and cos -sz */
    {
        const float zl[5] = { -0.99f, -0.97f, -0.885f, -0.80f, -0.3f }, want[5] = { 0.0f, 0.0f, 0.5f, 1.0f, 1.0f };
        for (int i = 0; i < 5; i++) {
            float sz = zl[i], sx = sqrtf(1.0f - sz * sz);
            v = env_vertex(shz_vec3_init(0, 0, -1), shz_vec3_init(sx * 3.0f, 0, sz * 3.0f), IDENT, &s, 255);
            float base = shz_saturatef(s.para[0] - sz * s.delta[0]) * shz_saturatef(s.para[3] - sz * s.delta[3]);
            CHECK(fabsf(v.r - base * want[i]) < 2e-3f, "fade at %f: %f want %f", sz, v.r, base * want[i]);
        }
    }
    /* a normal facing away from the eye (cos < 0): the lerp is clamped, like oD1 */
    v = env_vertex(shz_vec3_init(0, 0, -1), shz_vec3_init(0, 0, 3), IDENT, &s, 255);
    CHECK(v.r >= 0.0f && v.r <= 1.0f, "backfacing colour %f", v.r);
    /* the mapping inverse: with n the half vector of e and d (unit), R = d; the inverse of the map gives d back */
    unsigned seed = 12345;
    float worst = 0.0f;
    for (int i = 0; i < 4000; i++) {
        shz_vec3_t e = unit_random(&seed), d = unit_random(&seed);
        shz_vec3_t h = shz_vec3_add(e, d);
        float hl = shz_vec3_dot(h, h);
        if (hl < 0.01f || d.z < -0.98f)
            continue;
        shz_vec3_t n = shz_vec3_scale(h, 1.0f / sqrtf(hl));
        v = env_vertex(n, e, IDENT, &s, 255);
        float sx = 2.0f * (v.u - 0.5f), sy = 2.0f * (v.v - 0.5f), r2 = sx * sx + sy * sy;
        float k = 2.0f * sqrtf(fmaxf(1.0f - r2, 0.0f));
        shz_vec3_t back = shz_vec3_init(sx * k, sy * k, 1.0f - 2.0f * r2);
        float err = sqrtf((back.x - d.x) * (back.x - d.x) + (back.y - d.y) * (back.y - d.y) + (back.z - d.z) * (back.z - d.z));
        if (err > worst)
            worst = err;
    }
    CHECK(worst < 2e-3f, "sphere map inverse error %g", worst);
    /* axes: a view space whose z axis is the world's -x: R rotated into the world */
    {
        const shz_vec3_t axes[3] = { { .x = 0, .y = 1, .z = 0 }, { .x = 0, .y = 0, .z = 1 }, { .x = -1, .y = 0, .z = 0 } };
        env_vertex_t a = env_vertex(shz_vec3_init(0, 0, 1), shz_vec3_init(0, 0, 2), axes, &s, 255);   /* R = e = view z = world -x */
        env_vertex_t b = env_vertex(shz_vec3_init(-1, 0, 0), shz_vec3_init(-2, 0, 0), IDENT, &s, 255);
        CHECK(fabsf(a.u - b.u) < 1e-5f && fabsf(a.v - b.v) < 1e-5f, "axes %f %f vs %f %f", a.u, a.v, b.u, b.v);
    }
}

static int rows_mode(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        printf("FAIL cannot open %s\n", path);
        return 1;
    }
    float in[28];
    for (;;) {
        int n = 0;
        while (n < 28 && fscanf(f, "%f", &in[n]) == 1)
            n++;
        if (n < 28)
            break;
        shz_vec3_t axes[3] = { shz_vec3_init(in[6], in[7], in[8]), shz_vec3_init(in[9], in[10], in[11]), shz_vec3_init(in[12], in[13], in[14]) };
        env_shade_t s;
        env_shade_init(&s, &in[16], in[19], &in[20], in[23], in[24], in[25], in[26], in[27]);
        env_vertex_t v = env_vertex(shz_vec3_init(in[0], in[1], in[2]), shz_vec3_init(in[3], in[4], in[5]), axes, &s, (uint32_t)in[15]);
        printf("%.7f %.7f %.7f %.7f %.7f\n", v.u, v.v, v.r, v.g, v.b);
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1)
        return rows_mode(argv[1]);
    self_checks();
    if (failures) {
        printf("env_reflect_test: %d FAIL\n", failures);
        return 1;
    }
    printf("env_reflect_test: ok\n");
    return 0;
}
