/* Host test of src/ocean_water.c (F-OCEAN-GALLERY), and with an output path a software render of the water over Zanzibar's daylight sky for the look check (NOT the console:
 * no PVR bloom, a CPU fog model). Usage: ocean_water_test [out.ppm [eye_z_wu [yaw_deg [pitch_down_deg [time_s]]]]] */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/ocean_water.h"

static ocean_vertex_t grid[OCEAN_VERTS];
static uint16_t env[OCEAN_ENV * OCEAN_ENV];
static float pixels[480][640][3], depths[480][640];

static ocean_view_t make_view(float eye_z, float yaw_deg, float pitch_deg, float time) {
    ocean_view_t v;
    const float yaw = yaw_deg * 3.14159265f / 180.0f;
    v.eye[0] = 10.83f; v.eye[1] = 34.70f; v.eye[2] = eye_z;   /* Zanzibar's start (the bake's player start) */
    v.right[0] = sinf(yaw); v.right[1] = -cosf(yaw);
    v.pitch_down = pitch_deg * 3.14159265f / 180.0f;
    v.tan_half_fov_x = 0.70020753821f;   /* level.c: tan(35 degrees) */
    v.time = time;
    return v;
}

static void texel(float u, float v, float rgb[3]) {
    const float fx = u * OCEAN_ENV - 0.5f, fy = v * OCEAN_ENV - 0.5f;
    int ix = (int)floorf(fx), iy = (int)floorf(fy), x, y, c;
    const float a = fx - (float)ix, b = fy - (float)iy;
    for (c = 0; c < 3; ++c) rgb[c] = 0;
    for (y = 0; y < 2; ++y) for (x = 0; x < 2; ++x) {
        int tx = ix + x, ty = iy + y;
        uint16_t p;
        const float w = (x ? a : 1 - a) * (y ? b : 1 - b);
        tx = tx < 0 ? 0 : tx >= OCEAN_ENV ? OCEAN_ENV - 1 : tx; ty = ty < 0 ? 0 : ty >= OCEAN_ENV ? OCEAN_ENV - 1 : ty;
        p = env[ty * OCEAN_ENV + tx];
        rgb[0] += w * (float)(p >> 11) * (1.0f / 31); rgb[1] += w * (float)((p >> 5) & 63) * (1.0f / 63); rgb[2] += w * (float)(p & 31) * (1.0f / 31);
    }
}

typedef struct { float x, y, z, u, v, g; float off[3]; } pv_t;   /* projected: screen x, y, 1/depth, uv, texture weight, offset rgb */

static float edge(const pv_t *a, const pv_t *b, float x, float y) { return (x - a->x) * (b->y - a->y) - (y - a->y) * (b->x - a->x); }

static void tri(const pv_t *a, const pv_t *b, const pv_t *c, const float fog[3]) {
    const float area = edge(a, b, c->x, c->y);
    int x, y, minx, maxx, miny, maxy;
    if (fabsf(area) < 1e-7f) return;
    minx = (int)fmaxf(0, floorf(fminf(a->x, fminf(b->x, c->x)))); maxx = (int)fminf(639, ceilf(fmaxf(a->x, fmaxf(b->x, c->x))));
    miny = (int)fmaxf(0, floorf(fminf(a->y, fminf(b->y, c->y)))); maxy = (int)fminf(479, ceilf(fmaxf(a->y, fmaxf(b->y, c->y))));
    for (y = miny; y <= maxy; ++y) for (x = minx; x <= maxx; ++x) {
        const float inv = 1 / area, wa = edge(b, c, x + 0.5f, y + 0.5f) * inv, wb = edge(c, a, x + 0.5f, y + 0.5f) * inv, wc = 1 - wa - wb;
        float z, t[3], u, v, g, depth, k;
        int ch;
        if (wa < 0 || wb < 0 || wc < 0) continue;
        z = wa * a->z + wb * b->z + wc * c->z;
        if (z < depths[y][x]) continue;
        depths[y][x] = z;
        u = (wa * a->u * a->z + wb * b->u * b->z + wc * c->u * c->z) / z; v = (wa * a->v * a->z + wb * b->v * b->z + wc * c->v * c->z) / z;
        g = wa * a->g + wb * b->g + wc * c->g;
        texel(u, v, t);
        depth = 1 / z;   /* wu */
        k = fminf(1.0f, fmaxf(0.0f, (depth - 3.0f) / 97.0f)) * 0.4f;   /* the hosted sky's outdoor fog: density 0.4, start 3 wu, opaque 100 wu */
        for (ch = 0; ch < 3; ++ch) {
            const float off = wa * a->off[ch] + wb * b->off[ch] + wc * c->off[ch];
            const float col = fminf(1.0f, t[ch] * g + off);
            pixels[y][x][ch] = col * (1 - k) + fog[ch] * k;
        }
    }
}

static void render(const char *path, const ocean_sky_t *sky, const ocean_view_t *view, float yaw_deg, float pitch_deg) {
    const float yaw = yaw_deg * 3.14159265f / 180.0f, pit = pitch_deg * 3.14159265f / 180.0f, focal = 320.0f / view->tan_half_fov_x;
    /* camera axes: forward (cos yaw cos p, sin yaw cos p, -sin p), right (sin yaw, -cos yaw, 0), up = right x forward */
    const float fw[3] = {cosf(yaw) * cosf(pit), sinf(yaw) * cosf(pit), -sinf(pit)}, rt[3] = {sinf(yaw), -cosf(yaw), 0};
    const float up[3] = {rt[1] * fw[2] - rt[2] * fw[1], rt[2] * fw[0] - rt[0] * fw[2], rt[0] * fw[1] - rt[1] * fw[0]};
    static pv_t pv[OCEAN_VERTS];
    unsigned i, x, z;
    FILE *f;
    for (z = 0; z < 480; ++z) for (x = 0; x < 640; ++x) {
        const float sx = ((float)x + 0.5f - 320.0f) / focal, sy = (240.0f - (float)z - 0.5f) / focal;
        const float d[3] = {fw[0] + rt[0] * sx + up[0] * sy, fw[1] + rt[1] * sx + up[1] * sy, fw[2] + rt[2] * sx + up[2] * sy};
        const float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), n[3] = {d[0] / l, d[1] / l, d[2] / l};
        ocean_sky_sample(sky, n, pixels[z][x]);
        depths[z][x] = 0.0001f;
    }
    for (i = 0; i < OCEAN_VERTS; ++i) {
        const float p[3] = {grid[i].x - view->eye[0], grid[i].y - view->eye[1], grid[i].z - view->eye[2]};
        const float cx = p[0] * rt[0] + p[1] * rt[1] + p[2] * rt[2], cy = p[0] * up[0] + p[1] * up[1] + p[2] * up[2], cz = p[0] * fw[0] + p[1] * fw[1] + p[2] * fw[2];
        pv[i].x = 320.0f + focal * cx / (cz > 0.01f ? cz : 0.01f); pv[i].y = 240.0f - focal * cy / (cz > 0.01f ? cz : 0.01f); pv[i].z = 1.0f / (cz > 0.01f ? cz : 0.01f);
        pv[i].u = grid[i].u; pv[i].v = grid[i].v; pv[i].g = (float)((grid[i].argb >> 16) & 255) * (1.0f / 255);
        pv[i].off[0] = (float)((grid[i].oargb >> 16) & 255) * (1.0f / 255); pv[i].off[1] = (float)((grid[i].oargb >> 8) & 255) * (1.0f / 255); pv[i].off[2] = (float)(grid[i].oargb & 255) * (1.0f / 255);
        if (cz <= 0.01f) pv[i].z = -1;   /* behind: the triangle is skipped */
    }
    for (z = 0; z < OCEAN_ROWS; ++z) for (x = 0; x < OCEAN_COLS; ++x) {
        const pv_t *a = &pv[z * (OCEAN_COLS + 1) + x], *b = a + 1, *c = a + OCEAN_COLS + 1, *d = c + 1;
        if (a->z < 0 || b->z < 0 || c->z < 0 || d->z < 0) continue;
        tri(a, c, b, sky->horizon);
        tri(b, c, d, sky->horizon);
    }
    f = fopen(path, "wb");
    assert(f);
    fprintf(f, "P6\n640 480\n255\n");
    for (z = 0; z < 480; ++z) for (x = 0; x < 640; ++x) {
        unsigned char rgb[3]; int c;
        for (c = 0; c < 3; ++c) { float v = pixels[z][x][c]; rgb[c] = (unsigned char)(fminf(1.0f, fmaxf(0.0f, v)) * 255 + 0.5f); }
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char **argv) {
    ocean_sky_t sky;
    ocean_view_t view;
    float len;
    unsigned i, n;
    ocean_sky_zanzibar(&sky);
    len = sqrtf(sky.sun[0] * sky.sun[0] + sky.sun[1] * sky.sun[1] + sky.sun[2] * sky.sun[2]);
    assert(fabsf(len - 1.0f) < 1e-4f);                                                        /* the sun is a unit vector */
    assert(fabsf(asinf(sky.sun[2]) * 180.0f / 3.14159265f - 40.0f) < 0.01f);                  /* the sky tag's pitch 40 degrees */
    assert(fabsf(atan2f(sky.sun[1], sky.sun[0]) * 180.0f / 3.14159265f - 10.0f) < 0.01f);     /* and yaw 10 degrees */
    assert(OCEAN_TRIS == 1000 && OCEAN_VERTS == 546 && OCEAN_STRIP_VERTS == 1040);
    ocean_env_bake(env, &sky);
    { /* the env texture: the horizon ring (centre-out, r2 near 1) is the fog colour, the middle of the map (straight up) the zenith blue, the sun's spot the brightest */
        const unsigned c = OCEAN_ENV / 2;
        const uint16_t up = env[c * OCEAN_ENV + c], edge = env[c * OCEAN_ENV + 2];
        const float upr = (float)(up >> 11) / 31, upb = (float)(up & 31) / 31, edr = (float)(edge >> 11) / 31, edb = (float)(edge & 31) / 31;
        assert(upb > upr + 0.2f);          /* blue overhead */
        assert(edr > edb + 0.1f);          /* warm toward the horizon (the fog colour) */
    }
    view = make_view(2.7f, 0.0f, 0.0f, 3.0f);   /* eye about 0.6 wu over the start's floor, 5.7 wu = 17.4 m over the sea */
    n = ocean_water_build(&sky, &view, grid);
    assert(n == OCEAN_VERTS && fabsf(ocean_water_eye_m() - 17.37f) < 0.05f);
    for (i = 0; i < OCEAN_VERTS; ++i) {
        assert(isfinite(grid[i].x) && isfinite(grid[i].y) && isfinite(grid[i].z));
        assert(fabsf(grid[i].z - sky.sea_z) < 0.3f * (ocean_water_eye_m() / 2.5f) / OCEAN_WU_M);     /* the demo's swell and ripple (0.28 m) x the eye height / 2.5 m */
        assert(grid[i].u >= 0 && grid[i].u <= 1 && grid[i].v >= 0 && grid[i].v <= 1);
    }
    for (i = 0; i < OCEAN_ROWS; ++i) {   /* rows march away from the camera along the view direction */
        const ocean_vertex_t *a = &grid[i * (OCEAN_COLS + 1) + OCEAN_COLS / 2], *b = &grid[(i + 1) * (OCEAN_COLS + 1) + OCEAN_COLS / 2];
        const float da = hypotf(a->x - view.eye[0], a->y - view.eye[1]), db = hypotf(b->x - view.eye[0], b->y - view.eye[1]);
        assert(db > da);
    }
    { /* the nearest row is a quarter of the eye height out; the far row 1,120 eye heights (16.8 km at 15 m) */
        const ocean_vertex_t *mid = &grid[OCEAN_COLS / 2], *far = &grid[OCEAN_ROWS * (OCEAN_COLS + 1) + OCEAN_COLS / 2];
        const float near_m = hypotf(mid->x - view.eye[0], mid->y - view.eye[1]) * OCEAN_WU_M, far_m = hypotf(far->x - view.eye[0], far->y - view.eye[1]) * OCEAN_WU_M;
        assert(fabsf(near_m - 0.25f * ocean_water_eye_m()) < 0.2f && far_m > 1000.0f * ocean_water_eye_m() && far_m < 1250.0f * ocean_water_eye_m());
    }
    assert(ocean_water_build(&sky, &(ocean_view_t){{10.8f, 34.7f, -4.0f}, {1, 0}, 0, 0.7f, 0}, grid) == 0);   /* a camera under the sea: nothing */
    { /* the same inputs: the same vertices; a later time: the swell moved */
        static ocean_vertex_t again[OCEAN_VERTS];
        ocean_water_build(&sky, &view, again);
        assert(!memcmp(grid, again, sizeof(grid)));
        view.time += 1.7f;
        ocean_water_build(&sky, &view, again);
        assert(memcmp(grid, again, sizeof(grid)));
    }
    { /* #515 flat (a30): 600 triangles = 336 vertices (level.c OG_A30_VERTS), every vertex on the sea level, the time changes nothing, the reflection still in range */
        static ocean_vertex_t flat[OCEAN_MAX_VERTS], later[OCEAN_MAX_VERTS];
        ocean_sky_t a30;
        ocean_params_t p;
        unsigned cols, rows;
        ocean_sky_a30(&a30); a30.sea_z = -64.95f;
        ocean_params_default(&p); p.tris = 600; p.flat = 1;
        ocean_view_t fv = make_view(59.2f, 30.0f, 10.0f, 3.0f);
        n = ocean_water_build_p(&a30, &fv, &p, flat, &cols, &rows);
        assert(n == 336 && cols == 20 && rows == 15);
        for (i = 0; i < n; ++i) {
            assert(flat[i].z == a30.sea_z);
            assert(flat[i].u >= 0 && flat[i].u <= 1 && flat[i].v >= 0 && flat[i].v <= 1);
        }
        fv.time += 1.7f;
        ocean_water_build_p(&a30, &fv, &p, later, &cols, &rows);
        assert(!memcmp(flat, later, n * sizeof(flat[0])));
        assert(ocean_water_height(&a30, &p, 12.0f, 40.0f, 5.0f) == a30.sea_z);
        p.flat = 0;
        ocean_water_build_p(&a30, &fv, &p, later, &cols, &rows);
        assert(memcmp(flat, later, n * sizeof(flat[0])));   /* the waves move the sheet off the level */
    }
    puts("ocean_water_test: ok");
    if (argc > 1) {
        const float eye_z = argc > 2 ? (float)atof(argv[2]) : 2.7f, yaw = argc > 3 ? (float)atof(argv[3]) : 0.0f, pit = argc > 4 ? (float)atof(argv[4]) : 0.0f, t = argc > 5 ? (float)atof(argv[5]) : 3.0f;
        view = make_view(eye_z, yaw, pit, t);
        ocean_water_build(&sky, &view, grid);
        render(argv[1], &sky, &view, yaw, pit);
        printf("render: %s (host software render, not console)\n", argv[1]);
    }
    return 0;
}
