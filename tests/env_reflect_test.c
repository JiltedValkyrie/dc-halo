/* Host test of src/env_reflect.h (the Chief visor reflection per vertex maths). Two modes:
 *   env_reflect_test            self checks that need no oracle (mapping inverse, poles, fraction, fresnel ends)
 *   env_reflect_test <file>     reads rows of 29 floats and prints "u v r g b" per row; tests/test_env_reflect.py compares them with the numpy
 *                               oracle (tools/assets/env_reflect.py, which mirrors the decoded vertex program 9).
 *   row: n(3) e(3) axes(9) mask perp_tint(3) perp_brightness para_tint(3) para_brightness fraction light_alpha light_rgb mask_scale mesh
 *   (mesh 0 the part itself, 1 and 2 its tessellations: env_shade_pole) */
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

/* The quality levels (src/env_levels.h): which preset draws what. */
static void level_checks(void) {
    CHECK(env_record_min_level(0) == ENV_LEVEL_VISOR, "an old record (ext 0) is the visor, level 1");
    CHECK(env_record_min_level(3) == ENV_LEVEL_FULL && env_record_min_level(0xFFFFFF01u) == 1, "ext bits 0..7 only");
    CHECK(env_level_draws(1, 1) && !env_level_draws(1, 3) && !env_level_draws(2, 3) && env_level_draws(3, 3), "the armor (min level 3) needs the full level");
    CHECK(!env_level_draws(0, 1) && !env_level_draws(3, 0) && !env_level_draws(3, 4), "levels outside 1..3 draw nothing");
    /* env_mesh_for_level: 0 the part, 1 / 2 its alternatives; a missing alternative falls back to the next lower one, an old pak has none */
    CHECK(env_mesh_for_level(1, 1, 1) == 0 && env_mesh_for_level(2, 1, 1) == 1 && env_mesh_for_level(3, 1, 1) == 2, "mesh per level");
    CHECK(env_mesh_for_level(3, 1, 0) == 1 && env_mesh_for_level(3, 0, 1) == 2 && env_mesh_for_level(2, 0, 1) == 0, "missing alternative: next lower (level 3 may take alt 2 without alt 1)");
    CHECK(env_mesh_for_level(3, 0, 0) == 0 && env_mesh_for_level(2, 0, 0) == 0, "an old pak draws the base mesh at any level");
    /* env_level_for: a cutscene is always full; a seated gameplay driver never gets the armor; out of range clamps */
    CHECK(env_level_for(1, 1, 0) == 3 && env_level_for(2, 1, 1) == 3, "cutscene: full");
    CHECK(env_level_for(3, 0, 0) == 3 && env_level_for(3, 0, 1) == 2 && env_level_for(2, 0, 1) == 2 && env_level_for(1, 0, 1) == 1, "seated driver capped at the visor tessellation");
    CHECK(env_level_for(0, 0, 0) == 1 && env_level_for(9, 0, 0) == 3, "preset level clamps to 1..3");
    /* the pole fade of each mesh: base 0.97 / 0.17, then 0.99 / 0.05 and 0.995 / 0.03 (full weight above start - 1/slope) */
    env_shade_t s = visor_shade();
    const float zs[3] = { 0.97f, 0.99f, 0.995f }, ws[3] = { 0.17f, 0.05f, 0.03f };
    for (unsigned mesh = 0; mesh < 3; mesh++) {
        env_shade_pole(&s, mesh);
        CHECK(fabsf(s.pole_start - zs[mesh]) < 1e-6f && fabsf(1.0f / s.pole_slope - ws[mesh]) < 1e-5f, "pole params of mesh %u: %f %f", mesh, s.pole_start, 1.0f / s.pole_slope);
        for (int i = 0; i < 3; i++) {   /* n = -Z, e = (sx, 0, sz) 3: R.z / |R| = sz; zero at -start, full from -start + width, half between */
            float zl = i == 0 ? -zs[mesh] - 0.002f : i == 1 ? -zs[mesh] + 0.5f * ws[mesh] : -zs[mesh] + ws[mesh] + 0.01f, sx = sqrtf(1.0f - zl * zl);
            env_vertex_t v = env_vertex(shz_vec3_init(0, 0, -1), shz_vec3_init(sx * 3.0f, 0, zl * 3.0f), IDENT, &s, 255);
            float base = shz_saturatef(s.para[0] - zl * s.delta[0]) * shz_saturatef(s.para[3] - zl * s.delta[3]), want = i == 0 ? 0.0f : i == 1 ? 0.5f : 1.0f;
            CHECK(fabsf(v.r - base * want) < 3e-3f, "mesh %u fade at %f: %f want %f", mesh, zl, v.r, base * want);
        }
    }
    env_shade_init(&s, (const float[3]){ 1, 1, 1 }, 1.0f, (const float[3]){ 1, 1, 1 }, 1.0f, 1.0f, ENV_LIGHT_ALPHA, ENV_LIGHT_RGB, 1.0f);
    CHECK(s.pole_start == ENV_POLE_START && s.pole_slope == ENV_POLE_SLOPE, "env_shade_init defaults to the base mesh's fade");
    /* the armor shader (perpendicular = parallel = white, brightness 1): no fresnel, the colour is mask x 0.5 at any angle */
    for (int i = 0; i < 4; i++) {
        env_vertex_t v = env_vertex(shz_vec3_init(0, 0, 1), shz_vec3_init(i * 0.7f, 0.2f, 2.0f), IDENT, &s, 255);
        CHECK(fabsf(v.r - 0.5f) < 1e-5f && fabsf(v.b - 0.5f) < 1e-5f, "armor colour is flat: %f", v.r);
    }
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
    float in[29];
    for (;;) {
        int n = 0;
        while (n < 29 && fscanf(f, "%f", &in[n]) == 1)
            n++;
        if (n < 29)
            break;
        shz_vec3_t axes[3] = { shz_vec3_init(in[6], in[7], in[8]), shz_vec3_init(in[9], in[10], in[11]), shz_vec3_init(in[12], in[13], in[14]) };
        env_shade_t s;
        env_shade_init(&s, &in[16], in[19], &in[20], in[23], in[24], in[25], in[26], in[27]);
        env_shade_pole(&s, (unsigned)in[28]);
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
    level_checks();
    if (failures) {
        printf("env_reflect_test: %d FAIL\n", failures);
        return 1;
    }
    printf("env_reflect_test: ok\n");
    return 0;
}
