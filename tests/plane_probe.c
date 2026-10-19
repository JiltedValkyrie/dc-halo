/* P-C1 evidence harness: the real runtime collision BSP (bsp/<name>.dcc, src/collision.c) for the offline plane port in
 * tools/assets/recorded_paths.py.  Built as a host DLL by recorded_paths.PlaneProbe and called through ctypes.
 *
 *   pp_load(path)                       -> 0 ok
 *   pp_ground(pts, radii, n, out)       -> the SAME ground adapter as src/vehicle.c ground_probe (spec D7 adaptation 3): one vertical point
 *                                          ray from p + z*radius down to p - z*radius through coll_trace; out is n * 5 floats
 *                                          (hit, depth, nx, ny, nz); hit 0 = no ground contact (no hit, a wall or a ceiling under the ray).
 *   pp_clearance(pts, n, out)           -> n floats: the distance from each point to the nearest surface, whichever side the point is on
 *                                          (coll_point_leaf < 0 = solid; 26 directions, 0.1 wu steps, 6.0 = nothing within 6 wu).
 * Host only. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "collision.h"

#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif

EXPORT int pp_load(const char *path) { coll_free(); return coll_load(path); }

EXPORT void pp_ground(const float *pts, const float *radii, int n, float *out) {
    for (int i = 0; i < n; i++) {
        float *o = out + 5 * i;
        o[0] = 0.0f; o[1] = -1.0f; o[2] = o[3] = 0.0f; o[4] = 1.0f;
        const float *p = pts + 3 * i;
        float r = radii[i];
        float a[3] = { p[0], p[1], p[2] + r }, b[3] = { p[0], p[1], p[2] - r };
        coll_trace_t t;
        t.fraction = 1.0f; t.normal[0] = t.normal[1] = 0.0f; t.normal[2] = 1.0f;
        if (!coll_trace(a, b, 0.0f, &t) || t.fraction >= 1.0f) continue;
        float len2 = t.normal[0] * t.normal[0] + t.normal[1] * t.normal[1] + t.normal[2] * t.normal[2];
        int valid = len2 > 0.5f && len2 < 1.5f && t.normal[2] > 0.05f;
        if (t.fraction <= 0.0f) {
            o[0] = 1.0f; o[1] = r;
            if (valid) { o[2] = t.normal[0]; o[3] = t.normal[1]; o[4] = t.normal[2]; }
            continue;
        }
        if (!valid) continue;
        float height = p[2] - (a[2] + (b[2] - a[2]) * t.fraction);
        o[0] = 1.0f; o[1] = r - height * t.normal[2];
        o[2] = t.normal[0]; o[3] = t.normal[1]; o[4] = t.normal[2];
    }
}

/* P-C5: the antigrav probe of a lifepod's powered mass point (physics.c :2050): ONE ray straight down of `length` wu from p through coll_trace.
 * out: hit (0 / 1), fraction of the length, the plane normal (nx, ny, nz). */
EXPORT void pp_down(const float *p, float length, float *out) {
    out[0] = 0.0f; out[1] = 1.0f; out[2] = out[3] = 0.0f; out[4] = 1.0f;
    float a[3] = { p[0], p[1], p[2] }, b[3] = { p[0], p[1], p[2] - length };
    coll_trace_t t;
    t.fraction = 1.0f; t.normal[0] = t.normal[1] = 0.0f; t.normal[2] = 1.0f;
    if (!coll_trace(a, b, 0.0f, &t) || t.fraction >= 1.0f) return;
    out[0] = 1.0f; out[1] = t.fraction < 0.0f ? 0.0f : t.fraction;
    out[2] = t.normal[0]; out[3] = t.normal[1]; out[4] = t.normal[2];
}

EXPORT void pp_clearance(const float *pts, int n, float *out) {
    float dirs[26][3];
    int k = 0;
    for (int x = -1; x <= 1; x++) for (int y = -1; y <= 1; y++) for (int z = -1; z <= 1; z++) {
        if (!x && !y && !z) continue;
        float l = sqrtf((float)(x * x + y * y + z * z));
        dirs[k][0] = x / l; dirs[k][1] = y / l; dirs[k][2] = z / l; k++;
    }
    for (int i = 0; i < n; i++) {
        const float *q = pts + 3 * i;
        float best = 6.0f;
        int solid0 = coll_point_leaf(q) < 0;
        for (int d = 0; d < 26; d++)
            for (float t = 0.1f; t < best; t += 0.1f) {
                float p[3] = { q[0] + dirs[d][0] * t, q[1] + dirs[d][1] * t, q[2] + dirs[d][2] * t };
                if ((coll_point_leaf(p) < 0) != solid0) { best = t; break; }
            }
        out[i] = best;
    }
}
