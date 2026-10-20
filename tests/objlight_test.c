/* Host test of src/objlight.c (object lighting from the object light grid).  Modes:
 *   objlight_test                         self checks on a grid built here (no oracle needed): default fallback, derive formulas, bilinear blend,
 *                                         layer choice, step rule, five point average, smoothing, parse rejections
 *   objlight_test query <file.dcl>        reads rows "P|O x y z radius flags" on stdin, prints "found" + 25 floats per row
 *                                         (ambient 3, light0 colour 3 + dir 3, light1 colour 3 + dir 3, tint 4, = 19; padded) -- tests/test_object_lights.py
 *                                         compares them with the numpy twin in tools/assets/export_object_lights.py
 *   objlight_test damage <file.dcl>       mutates the file (truncations, byte flips) and queries every accepted result: nothing may crash or read
 *                                         outside the exact sized buffer
 *   objlight_test smooth                  reads rows "steps d[19]" ... prints the state after each update (python twin in the test) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "objlight.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)
#define NEAR(a, b, eps) (fabsf((a) - (b)) <= (eps))

/* ---- a tiny DCOL builder (the layout in tools/assets/export_object_lights.py) ---- */
typedef struct { int col; float z; uint8_t lm[3], df[3]; int8_t rn[2], sn[2]; } layer_in_t;

static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static void putf(uint8_t *p, float f) { uint32_t u; memcpy(&u, &f, 4); put32(p, u); }

/* layers must be sorted by column, then highest z first */
static uint8_t *build(unsigned nx, unsigned ny, float cell, float x0, float y0, float z0, const layer_in_t *ly, unsigned n, const float *dflt19, size_t *size) {
    size_t cells = (size_t)nx * ny, total = OBJLIGHT_HEADER_BYTES + (ny + 1) * 4 + cells * 2 + (size_t)n * OBJLIGHT_LAYER_BYTES;
    uint8_t *b = calloc(1, total);
    memcpy(b, "DCOL", 4);
    put32(b + 4, 1);
    put32(b + 8, dflt19 ? 1 : 0);
    put16(b + 12, nx);
    put16(b + 14, ny);
    putf(b + 16, cell);
    putf(b + 20, x0);
    putf(b + 24, y0);
    putf(b + 28, z0);
    put32(b + 32, n);
    put32(b + 36, (uint32_t)cells);
    for (int i = 0; i < 6; i++) putf(b + 40 + 4 * i, 0.0f);
    if (dflt19) for (int i = 0; i < 19; i++) putf(b + 64 + 4 * i, dflt19[i]);
    uint8_t *rows = b + OBJLIGHT_HEADER_BYTES, *cols = rows + (ny + 1) * 4, *recs = cols + cells * 2;
    unsigned first[64 * 64 + 1];
    memset(first, 0, sizeof(first));
    for (unsigned i = 0; i < n; i++) first[ly[i].col + 1]++;
    for (size_t c = 0; c < cells; c++) first[c + 1] += first[c];
    for (unsigned y = 0; y <= ny; y++) put32(rows + y * 4, first[y * nx]);
    for (unsigned y = 0; y < ny; y++)
        for (unsigned x = 0; x < nx; x++) put16(cols + ((size_t)y * nx + x) * 2, first[y * nx + x] - first[y * nx]);
    for (unsigned i = 0; i < n; i++) {
        uint8_t *r = recs + (size_t)i * OBJLIGHT_LAYER_BYTES;
        unsigned zq = (unsigned)lroundf((ly[i].z - z0) * 64.0f);
        put16(r, zq);
        memcpy(r + 2, ly[i].lm, 3);
        memcpy(r + 5, ly[i].df, 3);
        r[8] = (uint8_t)ly[i].rn[0]; r[9] = (uint8_t)ly[i].rn[1];
        r[10] = (uint8_t)ly[i].sn[0]; r[11] = (uint8_t)ly[i].sn[1];
    }
    *size = total;
    return b;
}

static layer_in_t layer(int col, float z, int lm, int df) {
    layer_in_t l = { .col = col, .z = z };
    memset(l.lm, lm, 3);
    memset(l.df, df, 3);
    l.rn[0] = -128; l.rn[1] = -128;   /* none */
    l.sn[0] = 0; l.sn[1] = 0;         /* +Z */
    return l;
}

static void self_checks(void) {
    objlight_lighting_t l;
    float p[3] = { 0.0f, 0.0f, 1.0f }, tint[4];

    /* no grid: default_object_lighting (object_lights.c:469-482) */
    CHECK(objlight_point(NULL, p, 0, &l) == 0, "NULL grid finds nothing");
    CHECK(NEAR(l.reflection_tint[0], 0.5f, 1e-6f) && NEAR(l.reflection_tint[1], 1.0f, 1e-6f), "default tint %g %g", l.reflection_tint[0], l.reflection_tint[1]);
    CHECK(NEAR(l.ambient[0], 0.2f, 1e-6f) && NEAR(l.light0_dir[0], -0.577f, 1e-6f) && NEAR(l.light1_color[2], 0.5f, 1e-6f), "default lights");
    objlight_reflection_tint(NULL, p, 0.4f, tint);
    CHECK(NEAR(tint[0], 0.5f, 1e-6f) && NEAR(tint[3], 1.0f, 1e-6f), "default tint through objlight_reflection_tint");
    objlight_grid_t bad;
    CHECK(objlight_load(&bad, "no_such_file.dcl") < 0, "a missing file is refused");
    CHECK(objlight_point(&bad, p, 0, &l) == 0 && NEAR(l.reflection_tint[0], 0.5f, 1e-6f), "a refused grid answers with the default");

    /* a 3 x 2 grid, cell 1, origin (0, 0): column 0 = lightmap 0.2 / diffuse 0, column 1 = lightmap 1.0 / diffuse 0, column 4 has two layers */
    layer_in_t ly[] = {
        layer(0, 0.0f, 51, 0),      /* column 0 (0,0) */
        layer(1, 0.0f, 255, 0),     /* column 1 (1,0) */
        layer(4, 3.0f, 255, 255),   /* column 4 (1,1): upper deck, lightmap 1, diffuse 1 */
        layer(4, 0.0f, 51, 0),      /*                 the floor below */
    };
    size_t size;
    uint8_t *file = build(3, 2, 1.0f, 0.0f, 0.0f, 0.0f, ly, 4, NULL, &size);
    objlight_grid_t g;
    CHECK(objlight_parse(&g, file, size) == 0, "the built grid parses");
    CHECK(!g.has_default, "no default block");

    /* build_distant_lights on column 0: brightness 0.2: alpha = 1.5 * 0.2 + 0.25 = 0.55, rgb = clamp(0 + 0.5) * clamp(0.4 + 0.25) = 0.325, ambient 0.2 * 0.4 + 0.03 */
    float a = 51.0f / 255.0f;
    float at0[3] = { 0.0f, 0.0f, 0.5f };
    CHECK(objlight_point(&g, at0, 0, &l) == 1, "column 0 hit");
    CHECK(NEAR(l.reflection_tint[0], 1.5f * a + 0.25f, 1e-5f), "alpha %g", l.reflection_tint[0]);
    CHECK(NEAR(l.reflection_tint[1], 0.5f * (2.0f * a + 0.25f), 1e-5f), "rgb %g", l.reflection_tint[1]);
    CHECK(NEAR(l.ambient[1], a * 0.4f + 0.03f, 1e-5f), "ambient %g", l.ambient[1]);
    CHECK(NEAR(l.light0_color[2], a, 1e-6f) && NEAR(l.light1_color[0], 0.0f, 1e-6f), "light colours");
    CHECK(NEAR(l.light1_dir[2], 1.0f, 1e-5f) && l.light0_dir[0] == 0.0f && l.light0_dir[2] == 0.0f, "directions: surface normal +Z, radiosity none");

    /* halfway between columns 0 and 1: derive then blend (alpha is linear in the lightmap until it clamps) */
    float mid[3] = { 0.5f, 0.0f, 0.5f };
    objlight_point(&g, mid, 0, &l);
    CHECK(NEAR(l.reflection_tint[0], 0.5f * (1.5f * a + 0.25f) + 0.5f * 1.0f, 1e-5f), "blend alpha %g", l.reflection_tint[0]);
    CHECK(NEAR(l.ambient[0], 0.5f * (a * 0.4f + 0.03f) + 0.5f * 0.43f, 1e-5f), "blend ambient %g", l.ambient[0]);

    /* column 4 (1,1): an object at z 3.5 stands on the upper deck, at z 2 on the floor below (the ray goes down to the first layer), at z 12 sees nothing within 10 */
    float up[3] = { 1.0f, 1.0f, 3.5f }, low[3] = { 1.0f, 1.0f, 2.0f }, far[3] = { 1.0f, 1.0f, 13.5f }, under[3] = { 1.0f, 1.0f, -0.5f };
    objlight_point(&g, up, 0, &l);
    CHECK(NEAR(l.reflection_tint[0], 1.0f, 1e-6f) && NEAR(l.light1_color[0], 1.0f, 1e-5f), "upper deck lightmap 1 (alpha %g)", l.reflection_tint[0]);
    objlight_point(&g, low, 0, &l);
    CHECK(NEAR(l.reflection_tint[0], 1.5f * a + 0.25f, 1e-5f), "floor below (alpha %g)", l.reflection_tint[0]);
    CHECK(objlight_point(&g, far, 0, &l) == 0 && NEAR(l.reflection_tint[0], 0.5f, 1e-6f), "13.5 above the deck at 3.0: the 10 unit ray misses, default");
    CHECK(objlight_point(&g, under, 0, &l) == 0, "below every layer: no hit");
    CHECK(objlight_point(&g, (float[]){ 40.0f, 40.0f, 1.0f }, 0, &l) == 0 && objlight_point(&g, (float[]){ NAN, 0.0f, 1.0f }, 0, &l) == 0, "outside the grid / NaN: default");

    /* the step rule: at (0.9, 0.9) the nearest column is column 4 (upper layer 3.0) ... an object at z 3.2 uses column 4's deck; the three other columns' layers
     * are at 0, 3.0 away, so they do not join the blend (stairs would, a floor under a deck does not) */
    float edge[3] = { 0.9f, 0.9f, 3.2f };
    objlight_point(&g, edge, 0, &l);
    CHECK(NEAR(l.reflection_tint[0], 1.0f, 1e-6f), "far layers stay out of the blend (alpha %g)", l.reflection_tint[0]);

    /* five point average: the centre on column 0 (lightmap 0.2), the corners (radius 1: 0.707 away) on column 1 for +x ... average of the successful samples */
    float c5[3] = { 0.5f, 0.5f, 0.5f };
    objlight_object(&g, c5, 0.0f, 0, &l);
    float centre_alpha = l.reflection_tint[0];
    objlight_object(&g, c5, 0.4f, 0, &l);
    CHECK(l.reflection_tint[0] >= 0.0f && l.reflection_tint[0] <= 1.0f, "five point tint range");
    float sum = 0.0f;
    int cnt = 0;
    for (int i = 0; i < 5; i++) {
        float q[3] = { c5[0], c5[1], c5[2] };
        if (i) { q[0] += ((i - 1) & 1 ? 0.70710678f : -0.70710678f) * 0.4f; q[1] += ((i - 1) & 2 ? 0.70710678f : -0.70710678f) * 0.4f; }
        objlight_lighting_t s;
        if (objlight_point(&g, q, 0, &s)) { sum += s.reflection_tint[0]; cnt++; }
    }
    CHECK(cnt > 1 && NEAR(l.reflection_tint[0], sum / (float)cnt, 1e-5f), "five point mean %g vs %g", l.reflection_tint[0], sum / (float)cnt);
    (void)centre_alpha;
    float none[3] = { 90.0f, 90.0f, 0.5f };
    objlight_object(&g, none, 0.4f, 0, &l);
    CHECK(NEAR(l.reflection_tint[0], 0.5f, 1e-6f), "no sample: default lighting");

    /* brighten (artificially bright object): alpha 1, rgb brightened by 0.5 (:2376-2383) */
    objlight_point(&g, at0, OBJLIGHT_BRIGHTEN, &l);
    /* rgb 0.325 * 1.5 = 0.4875 is under the fraction 0.5, so the scale becomes 0.5 / 0.325 (:1688-1691) and the largest channel is 0.5 */
    CHECK(NEAR(l.reflection_tint[0], 1.0f, 1e-6f) && NEAR(l.reflection_tint[1], 0.5f, 1e-5f), "brighten tint %g %g", l.reflection_tint[0], l.reflection_tint[1]);

    /* smoothing: first call takes the sample, later ones move at most 0.03 per component per step, directions renormalized */
    objlight_state_t st;
    memset(&st, 0, sizeof(st));
    objlight_lighting_t d1, d2;
    objlight_point(&g, at0, 0, &d1);
    objlight_point(&g, mid, 0, &d2);
    d2.reflection_tint[0] = 1.0f;
    d1.reflection_tint[0] = 0.0f;
    objlight_state_update(&st, &d1, 1);
    CHECK(st.lighting.reflection_tint[0] == 0.0f, "first update takes the sample");
    objlight_state_update(&st, &d2, 1);
    CHECK(NEAR(st.lighting.reflection_tint[0], 0.03f, 1e-6f), "one step moves 0.03 (%g)", st.lighting.reflection_tint[0]);
    objlight_state_update(&st, &d2, 5);
    CHECK(NEAR(st.lighting.reflection_tint[0], 0.18f, 1e-6f), "five steps move 0.15 more (%g)", st.lighting.reflection_tint[0]);
    CHECK(NEAR(st.lighting.light1_dir[2], 1.0f, 1e-5f), "direction stays a unit vector");

    /* a default block in the file replaces default_object_lighting for misses (a10_space: tint 0.8, 0.286, 0.29, 0.306) */
    float block[19] = { 0.17f, 0.18f, 0.15f, 0.8f, 0.286f, 0.29f, 0.306f, 0.47f, 0.48f, 0.31f, 0.0f, 0.0f, -1.0f, 0.1f, 0.2f, 0.3f, 0.0f, 1.0f, 0.0f };
    uint8_t *file2 = build(3, 2, 1.0f, 0.0f, 0.0f, 0.0f, ly, 4, block, &size);
    objlight_grid_t g2;
    CHECK(objlight_parse(&g2, file2, size) == 0 && g2.has_default, "grid with a default block");
    CHECK(objlight_point(&g2, far, 0, &l) == 0 && NEAR(l.reflection_tint[0], 0.8f, 1e-6f) && NEAR(l.reflection_tint[3], 0.306f, 1e-6f) && NEAR(l.light0_dir[2], -1.0f, 1e-6f),
          "a miss answers with the BSP default block");
    free(file2);

    /* parse rejections */
    for (size_t cut = 0; cut < size; cut += size / 17 + 1) {
        objlight_grid_t t;
        CHECK(objlight_parse(&t, file, cut) < 0, "truncated to %zu bytes parses", cut);
    }
    {
        uint8_t *m = malloc(size);
        objlight_grid_t t;
        memcpy(m, file, size); m[0] = 'X';
        CHECK(objlight_parse(&t, m, size) < 0, "bad magic");
        memcpy(m, file, size); put32(m + 4, 2);
        CHECK(objlight_parse(&t, m, size) < 0, "bad version");
        memcpy(m, file, size); put32(m + 36, 7);
        CHECK(objlight_parse(&t, m, size) < 0, "cell count != nx * ny");
        memcpy(m, file, size); putf(m + 16, 0.0f);
        CHECK(objlight_parse(&t, m, size) < 0, "zero cell");
        memcpy(m, file, size); putf(m + 16, NAN);
        CHECK(objlight_parse(&t, m, size) < 0, "NaN cell");
        memcpy(m, file, size); putf(m + 20, INFINITY);
        CHECK(objlight_parse(&t, m, size) < 0, "infinite origin");
        memcpy(m, file, size); put32(m + 32, 5);
        CHECK(objlight_parse(&t, m, size) < 0, "layer count != size");
        memcpy(m, file, size); put32(m + OBJLIGHT_HEADER_BYTES + 4, 9);
        CHECK(objlight_parse(&t, m, size) < 0, "row index past the layer count");
        memcpy(m, file, size); put16(m + OBJLIGHT_HEADER_BYTES + 12 + 2, 7);
        CHECK(objlight_parse(&t, m, size) < 0, "column offset past its row");
        memcpy(m, file, size); put16(m + OBJLIGHT_HEADER_BYTES + 12, 1);
        CHECK(objlight_parse(&t, m, size) < 0, "first column of a row not at 0");
        free(m);
    }
    free(file);
}

/* ---- oracle exchange ---- */
static void print_lighting(int found, const objlight_lighting_t *l) {
    printf("%d", found);
    for (int k = 0; k < 3; k++) printf(" %.9g", l->ambient[k]);
    for (int k = 0; k < 3; k++) printf(" %.9g", l->light0_color[k]);
    for (int k = 0; k < 3; k++) printf(" %.9g", l->light0_dir[k]);
    for (int k = 0; k < 3; k++) printf(" %.9g", l->light1_color[k]);
    for (int k = 0; k < 3; k++) printf(" %.9g", l->light1_dir[k]);
    for (int k = 0; k < 4; k++) printf(" %.9g", l->reflection_tint[k]);
    printf("\n");
}

static int mode_query(const char *path) {
    objlight_grid_t g;
    if (objlight_load(&g, path) < 0) {
        printf("load failed\n");
        return 1;
    }
    char kind;
    float x, y, z, r;
    unsigned flags;
    while (scanf(" %c %f %f %f %f %u", &kind, &x, &y, &z, &r, &flags) == 6) {
        float c[3] = { x, y, z };
        objlight_lighting_t l;
        if (kind == 'P') {
            int found = objlight_point(&g, c, flags, &l);
            print_lighting(found, &l);
        } else {
            objlight_object(&g, c, r, flags, &l);
            print_lighting(1, &l);
        }
    }
    objlight_free(&g);
    return 0;
}

static unsigned lcg(unsigned *s) { *s = *s * 1664525u + 1013904223u; return *s >> 8; }

static int mode_damage(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *orig = malloc((size_t)size);
    if (fread(orig, 1, (size_t)size, f) != (size_t)size) return 1;
    fclose(f);
    unsigned seed = 12345, accepted = 0, rejected = 0;
    for (int round = 0; round < 3000; round++) {
        size_t n = (size_t)size;
        if (round % 5 == 0) n = lcg(&seed) % (size_t)size;   /* truncation */
        uint8_t *m = malloc(n ? n : 1);                       /* exact size: an overread is an ASan/valgrind finding, a wild value is ours */
        memcpy(m, orig, n);
        int flips = 1 + (int)(lcg(&seed) % 4);
        for (int k = 0; k < flips && n; k++) {
            size_t at = round % 2 ? lcg(&seed) % n : lcg(&seed) % (n < 256 ? n : 256);   /* half the rounds hit the header and the start of the indexes */
            m[at] ^= (uint8_t)(1u << (lcg(&seed) & 7));
        }
        objlight_grid_t g;
        if (objlight_parse(&g, m, n) == 0) {
            accepted++;
            for (int q = 0; q < 64; q++) {
                float p[3] = { g.x0 + (float)(lcg(&seed) % 4096) / 4096.0f * g.cell * (float)(g.nx + 2) - g.cell,
                               g.y0 + (float)(lcg(&seed) % 4096) / 4096.0f * g.cell * (float)(g.ny + 2) - g.cell, g.z0 + (float)(lcg(&seed) % 4096) / 64.0f };
                objlight_lighting_t l;
                objlight_object(&g, p, 0.35f, 0, &l);
                if (!isfinite(l.reflection_tint[0]) && g.has_default == 0) { printf("non finite tint\n"); return 1; }
            }
        } else {
            rejected++;
        }
        free(m);
    }
    printf("damage: %u accepted, %u rejected\n", accepted, rejected);
    free(orig);
    return 0;
}

static int mode_smooth(void) {
    /* rows: steps then 19 floats (ambient 3, light0 colour 3, dir 3, light1 colour 3, dir 3, tint 4) */
    objlight_state_t st;
    memset(&st, 0, sizeof(st));
    unsigned steps;
    while (scanf("%u", &steps) == 1) {
        objlight_lighting_t d;
        memset(&d, 0, sizeof(d));   /* the shadow fields are not in the rows */
        float v[19];
        for (int i = 0; i < 19; i++)
            if (scanf("%f", &v[i]) != 1) return 1;
        memcpy(d.ambient, v, 12); memcpy(d.light0_color, v + 3, 12); memcpy(d.light0_dir, v + 6, 12);
        memcpy(d.light1_color, v + 9, 12); memcpy(d.light1_dir, v + 12, 12); memcpy(d.reflection_tint, v + 15, 16);
        objlight_state_update(&st, &d, steps);
        print_lighting(1, &st.lighting);
    }
    return 0;
}

/* build_distant_lights :2354-2375 (accuracy 1), default_object_lighting's shadow, the 0.012 shadow vector step, and the model vertex colour. */
static void shadow_and_vertex_checks(void) {
    objlight_lighting_t l;
    objlight_default_object(&l);
    CHECK(l.shadow_dir[2] == -1.0f && l.shadow_color[0] == 0.0f, "default shadow: straight down, black");

    /* one column, lightmap 0.5 grey, radiosity normal tilted 30 degrees off vertical along +x: light 0 travels down and to -x */
    int8_t rx = 32, ry = 0;   /* octahedral (0.252, 0): the normal (0.252, 0, 0.748) normalized */
    layer_in_t ly[1] = { layer(0, 0.0f, 128, 0) };
    ly[0].rn[0] = rx; ly[0].rn[1] = ry;
    size_t size;
    uint8_t *file = build(1, 1, 1.0f, 0.0f, 0.0f, 0.0f, ly, 1, NULL, &size);
    objlight_grid_t g;
    CHECK(objlight_parse(&g, file, size) == 0, "one column grid");
    float at[3] = { 0.0f, 0.0f, 0.5f };
    CHECK(objlight_point(&g, at, 0, &l) == 1, "the column is hit");
    float lm = 128.0f / 255.0f;
    CHECK(NEAR(l.shadow_color[1], 1.0f - 1.3f * lm, 1e-5f), "shadow colour 1 - 1.3 lightmap (%g)", l.shadow_color[1]);
    CHECK(NEAR(l.shadow_dir[0], l.light0_dir[0], 1e-5f) && l.shadow_dir[0] < 0.0f, "shadow keeps light 0's horizontal part (%g)", l.shadow_dir[0]);
    CHECK(NEAR(l.shadow_dir[2], -sqrtf(1.0f - l.shadow_dir[0] * l.shadow_dir[0]), 1e-5f), "shadow k = -sqrt(1 - h^2) (%g)", l.shadow_dir[2]);
    CHECK(l.light0_dir[2] < 0.0f, "light 0 travels down off a lit floor (%g)", l.light0_dir[2]);

    /* a floor up-facing vertex is lit by light 0, not light 1 (light 1 travels up: it lights what faces down) */
    float up[3] = { 0.0f, 0.0f, 1.0f }, down[3] = { 0.0f, 0.0f, -1.0f }, rgb[3];
    objlight_vertex_colour(&l, up, rgb);
    CHECK(NEAR(rgb[0], l.ambient[0] + l.light0_color[0] * -l.light0_dir[2], 1e-5f), "up normal: ambient + light 0 (%g)", rgb[0]);
    l.light1_color[0] = 0.25f;
    objlight_vertex_colour(&l, down, rgb);
    CHECK(NEAR(rgb[0], l.ambient[0] + 0.25f, 1e-5f), "down normal: ambient + light 1 (%g)", rgb[0]);
    free(file);

    /* a grazing light 0 (radiosity normal nearly horizontal): the shadow stays 45 degrees below the horizon */
    ly[0].rn[0] = 120; ly[0].rn[1] = 0;
    file = build(1, 1, 1.0f, 0.0f, 0.0f, 0.0f, ly, 1, NULL, &size);
    CHECK(objlight_parse(&g, file, size) == 0 && objlight_point(&g, at, 0, &l) == 1, "grazing column");
    CHECK(NEAR(l.shadow_dir[2], -0.707f, 2e-3f) && NEAR(sqrtf(l.shadow_dir[0] * l.shadow_dir[0] + l.shadow_dir[1] * l.shadow_dir[1]), 0.707f, 2e-3f),
          "45 degree clamp (%g %g)", l.shadow_dir[0], l.shadow_dir[2]);
    /* a lightmap over 1/1.3 pins the shadow colour at object_light_ambient_base */
    memset(ly[0].lm, 255, 3);
    free(file);
    file = build(1, 1, 1.0f, 0.0f, 0.0f, 0.0f, ly, 1, NULL, &size);
    CHECK(objlight_parse(&g, file, size) == 0 && objlight_point(&g, at, 0, &l) == 1 && NEAR(l.shadow_color[2], 0.03f, 1e-6f), "shadow colour floor 0.03");
    free(file);

    /* smoothing: the shadow vector moves at most 0.012 per step (render_objects.c:1011-1014) */
    objlight_state_t st;
    memset(&st, 0, sizeof(st));
    objlight_lighting_t a, b;
    objlight_default_object(&a);
    objlight_default_object(&b);
    b.shadow_dir[0] = 0.7f; b.shadow_dir[2] = -0.7f;
    objlight_state_update(&st, &a, 1);
    objlight_state_update(&st, &b, 1);
    CHECK(st.lighting.shadow_dir[0] > 0.0f && st.lighting.shadow_dir[0] <= 0.0122f, "shadow vector step 0.012 (%g)", st.lighting.shadow_dir[0]);
}

int main(int argc, char **argv) {
    if (argc >= 3 && !strcmp(argv[1], "query")) return mode_query(argv[2]);
    if (argc >= 3 && !strcmp(argv[1], "damage")) return mode_damage(argv[2]);
    if (argc >= 2 && !strcmp(argv[1], "smooth")) return mode_smooth();
    self_checks();
    shadow_and_vertex_checks();
    if (failures) {
        printf("%d failures\n", failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}
