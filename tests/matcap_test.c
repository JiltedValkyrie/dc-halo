/* Host test of src/matcap.c / matcap.h (the cheap metal reflection's picture and per vertex uv). Built by tests/test_depth_cues.py.
 * MATCAP_DUMP=path writes the picture as a binary PGM to look at. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "matcap.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)
#define NEAR(a, b, eps) (fabsf((a) - (b)) <= (eps))

static uint16_t img[MATCAP_SIDE * MATCAP_SIDE];

static float grey(unsigned i, unsigned j) { return (float)((img[j * MATCAP_SIDE + i] >> 5) & 63u) / 63.0f; }

static unsigned seed = 12345u;
static float rnd(void) { seed = seed * 1103515245u + 12345u; return (float)((seed >> 8) & 0xFFFFu) / 65535.0f * 2.0f - 1.0f; }

int main(void) {
    matcap_texture(img, MATCAP_SIDE);
    const char *dump = getenv("MATCAP_DUMP");
    if (dump) {
        FILE *f = fopen(dump, "wb");
        if (f) {
            fprintf(f, "P5\n%d %d\n255\n", MATCAP_SIDE, MATCAP_SIDE);
            for (unsigned k = 0; k < MATCAP_SIDE * MATCAP_SIDE; k++) fputc((int)(((img[k] >> 5) & 63u) * 255u / 63u), f);
            fclose(f);
        }
    }
    /* grey: red and blue equal, green the same level at 6 bits */
    int grey_ok = 1;
    for (unsigned k = 0; k < MATCAP_SIDE * MATCAP_SIDE; k++) {
        unsigned r5 = img[k] >> 11, g6 = (img[k] >> 5) & 63u, b5 = img[k] & 31u;
        if (r5 != b5 || abs((int)(2 * r5) - (int)g6) > 2) grey_ok = 0;   /* two roundings */
    }
    CHECK(grey_ok, "not grey");
    float sum = 0.0f, rim = -1.0f, best = -1.0f;
    unsigned n = 0, bi = 0, bj = 0;
    int rim_ok = 1;
    for (unsigned j = 0; j < MATCAP_SIDE; j++)
        for (unsigned i = 0; i < MATCAP_SIDE; i++) {
            float x = ((float)i + 0.5f) / 32.0f - 1.0f, y = 1.0f - ((float)j + 0.5f) / 32.0f, rho = sqrtf(x * x + y * y);
            float g = grey(i, j);
            if (rho < 1.0f) { sum += g; n++; }
            if (rho > 0.92f) { if (rim < 0.0f) rim = g; else if (!NEAR(g, rim, 1.5f / 63.0f)) rim_ok = 0; }
            if (g > best) { best = g; bi = i; bj = j; }
        }
    CHECK(rim_ok, "rim not one colour");
    float mean = sum / (float)n;
    CHECK(mean > 0.40f && mean < 0.60f, "disc mean %g", mean);
    CHECK(grey(32, 12) > grey(32, 52), "sky above ground (%g %g)", grey(32, 12), grey(32, 52));
    CHECK(bi < 32 && bj < 32, "hot spot up and left (%u %u)", bi, bj);

    /* matcap_vertex = env_vertex with R mapped to (x, -y, -z) and +z the pole: the same sphere map turned to face the camera */
    env_shade_t s;
    const float perp[3] = { 0.9f, 0.8f, 0.7f }, para[3] = { 0.3f, 0.4f, 0.5f };
    env_shade_init(&s, perp, 0.8f, para, 0.4f, 1.0f, 1.0f, 1.0f, 1.0f);
    s.pole_start = 2.0f;   /* no rim fade: env_vertex's cap fade is on the other pole */
    const shz_vec3_t flip[3] = { shz_vec3_init(1, 0, 0), shz_vec3_init(0, -1, 0), shz_vec3_init(0, 0, -1) };
    env_shade_t se = s;
    se.pole_start = 2.0f;
    int same = 1, world_same = 1;
    for (int t = 0; t < 200; t++) {
        shz_vec3_t nn = shz_vec3_normalize(shz_vec3_init(rnd(), rnd(), rnd()));
        shz_vec3_t p = shz_vec3_init(rnd() * 5.0f, rnd() * 5.0f, 1.0f + 5.0f * fabsf(rnd()));
        if (shz_vec3_dot(nn, p) > 0.0f) nn = shz_vec3_scale(nn, -1.0f);   /* a front face */
        shz_vec3_t e = shz_vec3_scale(p, -1.0f);
        matcap_vertex_t mv = matcap_vertex(nn, p, NULL, &s, 200);
        env_vertex_t ev = env_vertex(nn, e, flip, &se, 200);
        if (!NEAR(mv.u, ev.u, 1e-4f) || !NEAR(mv.v, ev.v, 1e-4f) || !NEAR(mv.r, ev.r, 1e-4f) || !NEAR(mv.g, ev.g, 1e-4f) || !NEAR(mv.b, ev.b, 1e-4f))
            same = 0;
        const shz_vec3_t world[3] = { shz_vec3_normalize(shz_vec3_init(0.6f, 0.8f, 0.0f)), shz_vec3_init(0, 0, 1), shz_vec3_normalize(shz_vec3_init(0.8f, -0.6f, 0.0f)) };
        matcap_vertex_t mw = matcap_vertex(nn, p, world, &s, 200);
        env_vertex_t ew = env_vertex(nn, e, world, &se, 200);
        if (!NEAR(mw.wu, ew.u, 1e-4f) || !NEAR(mw.wv, ew.v, 1e-4f) || !NEAR(mw.len, sqrtf(shz_vec3_dot(p, p)), 1e-3f))
            world_same = 0;
    }
    CHECK(same, "matcap_vertex != env_vertex turned to the camera");
    CHECK(world_same, "world uv != env_vertex's");

    /* a wall facing the camera head on: the centre */
    matcap_vertex_t c = matcap_vertex(shz_vec3_init(0, 0, -1), shz_vec3_init(0, 0, 5), NULL, &s, 255);
    CHECK(NEAR(c.u, 0.5f, 1e-4f) && NEAR(c.v, 0.5f, 1e-4f), "head on (%g %g)", c.u, c.v);
    /* a floor below the eye reflects upward: the sky, the top half of the picture */
    matcap_vertex_t fl = matcap_vertex(shz_vec3_init(0, 1, 0), shz_vec3_init(0, -1, 3), NULL, &s, 255);
    CHECK(fl.v < 0.5f, "floor shows the sky (v %g)", fl.v);
    /* the round trip: the direction a texel shows comes back to that texel through a head on view of a mirror ball */
    int trip = 1;
    for (unsigned j = 4; j < 60; j += 7)
        for (unsigned i = 4; i < 60; i += 7) {
            float x = ((float)i + 0.5f) / 32.0f - 1.0f, y = 1.0f - ((float)j + 0.5f) / 32.0f;
            if (x * x + y * y >= 0.9f) continue;
            float r[3];
            matcap_direction(x, y, r);
            float sz = sqrtf(1.0f - x * x - y * y);
            shz_vec3_t rr = shz_vec3_normalize(shz_vec3_reflect(shz_vec3_init(0, 0, 1000.0f), shz_vec3_init(x, y, -sz)));   /* what matcap_vertex reflects */
            if (!NEAR(rr.x, r[0], 1e-3f) || !NEAR(rr.y, r[1], 1e-3f) || !NEAR(rr.z, r[2], 1e-3f)) trip = 0;   /* the picture shows that direction */
            matcap_vertex_t b = matcap_vertex(shz_vec3_init(x, y, -sz), shz_vec3_init(0, 0, 1000.0f), NULL, &s, 255);
            /* p far along +z: the view ray is +z, as matcap_direction assumes */
            if ((unsigned)(b.u * MATCAP_SIDE) != i || (unsigned)(b.v * MATCAP_SIDE) != j) trip = 0;
        }
    CHECK(trip, "texel round trip");
    /* the rim fade: R straight away from the camera (a grazing wall) is dark */
    env_shade_t sp = s;
    sp.pole_start = MATCAP_POLE_START;
    sp.pole_slope = MATCAP_POLE_SLOPE;
    matcap_vertex_t g = matcap_vertex(shz_vec3_init(1, 0, 0), shz_vec3_init(-0.001f, 0, 5), NULL, &sp, 255);
    CHECK(g.r == 0.0f && g.g == 0.0f && g.b == 0.0f, "grazing fades (%g)", g.r);
    {   /* matcap_sheen: head on full at the centre, either normal; grazing none; spec values at cos .15 */
        float su, sv;
        float sw = matcap_sheen(shz_vec3_init(0, 0, -1), shz_vec3_init(0, 0, 5), &su, &sv);
        CHECK(NEAR(sw, 1.0f, 1e-4f) && NEAR(su, 0.5f, 1e-4f) && NEAR(sv, 0.5f, 1e-4f), "sheen head on (%g %g %g)", sw, su, sv);
        float fw = matcap_sheen(shz_vec3_init(0, 0, 1), shz_vec3_init(0, 0, 5), &su, &sv);
        CHECK(NEAR(fw, 1.0f, 1e-4f), "sheen flipped normal (%g)", fw);
        float gw = matcap_sheen(shz_vec3_init(1, 0, 0), shz_vec3_init(0, 0, 5), &su, &sv);
        CHECK(gw == 0.0f, "sheen grazing (%g)", gw);
        float mw = matcap_sheen(shz_vec3_init(0.9886859f, 0, -0.15f), shz_vec3_init(0, 0, 5), &su, &sv);
        CHECK(NEAR(mw, 0.5f, 1e-3f), "sheen mid fade (%g)", mw);
    }

    if (!failures) printf("matcap_test: ok\n");
    return failures != 0;
}
