/* Host test for src/hud_scope.c: the sniper scope picture's triangles (counts, areas, which side of the rounded box each lies on).
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Isrc -Ithird_party/sh4zam/include tests/hud_scope_test.c src/hud_scope.c -lm */
#include <math.h>
#include <stdio.h>
#include "hud_scope.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static float area(const hud_scope_tri_t *t) {
    return 0.5f * fabsf((t->x[1] - t->x[0]) * (t->y[2] - t->y[0]) - (t->x[2] - t->x[0]) * (t->y[1] - t->y[0]));
}

/* inside the rounded rectangle grown by `grow` (negative shrinks) */
static int inside(float x, float y, float grow) {
    float x0 = HUD_SCOPE_X0 - grow, y0 = HUD_SCOPE_Y0 - grow, x1 = HUD_SCOPE_X1 + grow, y1 = HUD_SCOPE_Y1 + grow, r = HUD_SCOPE_RADIUS + grow;
    if (x < x0 || x > x1 || y < y0 || y > y1) return 0;
    float cx = x < x0 + r ? x0 + r : x > x1 - r ? x1 - r : x, cy = y < y0 + r ? y0 + r : y > y1 - r ? y1 - r : y;
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r + 0.01f;
}

int main(void) {
    static hud_scope_t g;
    for (int wide = 0; wide < 2; wide++) {
        float fx0 = wide ? -80.0f : 0.0f, fx1 = wide ? 720.0f : 640.0f;
        hud_scope_build(&g, fx0, fx1);
        double out_area = 0, outline_area = 0, fill_area = 0;
        for (int i = 0; i < HUD_SCOPE_OUTSIDE_TRIS; i++) {
            float cx = (g.outside[i].x[0] + g.outside[i].x[1] + g.outside[i].x[2]) / 3.0f, cy = (g.outside[i].y[0] + g.outside[i].y[1] + g.outside[i].y[2]) / 3.0f;
            CHECK(!inside(cx, cy, -0.5f));   /* every outside triangle lies outside the box */
            for (int v = 0; v < 3; v++) CHECK(g.outside[i].x[v] >= fx0 - 0.01f && g.outside[i].x[v] <= fx1 + 0.01f && g.outside[i].y[v] >= -0.01f && g.outside[i].y[v] <= 480.01f);
            out_area += area(&g.outside[i]);
        }
        for (int i = 0; i < HUD_SCOPE_OUTLINE_TRIS; i++) {
            float cx = (g.outline[i].x[0] + g.outline[i].x[1] + g.outline[i].x[2]) / 3.0f, cy = (g.outline[i].y[0] + g.outline[i].y[1] + g.outline[i].y[2]) / 3.0f;
            CHECK(inside(cx, cy, 0.01f) && !inside(cx, cy, -HUD_SCOPE_OUTLINE - 0.3f));   /* the ring: inside the edge, outside the inset polygon */
            outline_area += area(&g.outline[i]);
        }
        for (int i = 0; i < HUD_SCOPE_FILL_TRIS; i++) {
            float cx = (g.fill[i].x[0] + g.fill[i].x[1] + g.fill[i].x[2]) / 3.0f, cy = (g.fill[i].y[0] + g.fill[i].y[1] + g.fill[i].y[2]) / 3.0f;
            CHECK(inside(cx, cy, 0.01f));
            fill_area += area(&g.fill[i]);
        }
        /* rounded rectangle area = w*h - (4 - pi) r^2 (the arcs are 8-segment polygons, a hair smaller) */
        const double w = HUD_SCOPE_X1 - HUD_SCOPE_X0, h = HUD_SCOPE_Y1 - HUD_SCOPE_Y0, r = HUD_SCOPE_RADIUS;
        const double box = w * h - (4.0 - 3.14159265) * r * r;
        CHECK(fabs(fill_area - box) < 6.0);
        CHECK(fabs(out_area + fill_area - (double)(fx1 - fx0) * 480.0) < 6.0);   /* outside + inside tile the screen */
        CHECK(outline_area > 0.8 * 2.0 * 2.0 * (w + h) && outline_area < 1.05 * 2.0 * 2.0 * (w + h));
    }
    CHECK(HUD_SCOPE_OUTSIDE_TRIS + HUD_SCOPE_OUTLINE_TRIS == 112 && HUD_SCOPE_OUTSIDE_TRIS + HUD_SCOPE_OUTLINE_TRIS + HUD_SCOPE_FILL_TRIS == 148);
    printf(failures ? "hud_scope_test: FAILED\n" : "hud_scope_test: ok\n");
    return failures != 0;
}
