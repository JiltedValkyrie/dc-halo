/* Host test for src/hud_scope.c: the scope pictures' triangles (sniper rounded box, pistol round spot): counts, areas, which side of the window each lies on.
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/hud_scope_test.c src/hud_scope.c -lm */
#include <math.h>
#include <stdio.h>
#include "hud_scope.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static float area(const hud_scope_tri_t *t) {
    return 0.5f * fabsf((t->x[1] - t->x[0]) * (t->y[2] - t->y[0]) - (t->x[2] - t->x[0]) * (t->y[1] - t->y[0]));
}

/* inside the shape's rounded rectangle grown by `grow` (negative shrinks) */
static int inside(const hud_scope_shape_t *s, float x, float y, float grow) {
    float x0 = s->x0 - grow, y0 = s->y0 - grow, x1 = s->x1 + grow, y1 = s->y1 + grow, r = s->radius + grow;
    if (x < x0 || x > x1 || y < y0 || y > y1) return 0;
    float cx = x < x0 + r ? x0 + r : x > x1 - r ? x1 - r : x, cy = y < y0 + r ? y0 + r : y > y1 - r ? y1 - r : y;
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r + 0.01f;
}

static float centroid_x(const hud_scope_tri_t *t) { return (t->x[0] + t->x[1] + t->x[2]) / 3.0f; }
static float centroid_y(const hud_scope_tri_t *t) { return (t->y[0] + t->y[1] + t->y[2]) / 3.0f; }

int main(void) {
    static hud_scope_t g;
    for (int shape = 0; shape < HUD_SCOPE_SHAPES; shape++) {
        const hud_scope_shape_t *s = &hud_scope_shapes[shape];
        for (int wide = 0; wide < 2; wide++) {
            float fx0 = wide ? -80.0f : 0.0f, fx1 = wide ? 720.0f : 640.0f;
            hud_scope_build(&g, shape, fx0, fx1);
            CHECK(g.outside_count == 8 + 4 * s->segs && g.outline_count == 8 * (s->segs + 1) && g.fill_count == 4 * (s->segs + 1));
            CHECK(g.outside_count <= HUD_SCOPE_MAX_OUTSIDE && g.outline_count <= HUD_SCOPE_MAX_OUTLINE && g.fill_count <= HUD_SCOPE_MAX_FILL);
            double out_area = 0, outline_area = 0, fill_area = 0;
            for (int i = 0; i < g.outside_count; i++) {
                CHECK(!inside(s, centroid_x(&g.outside[i]), centroid_y(&g.outside[i]), -0.5f));   /* every outside triangle lies outside the window */
                for (int v = 0; v < 3; v++) CHECK(g.outside[i].x[v] >= fx0 - 0.01f && g.outside[i].x[v] <= fx1 + 0.01f && g.outside[i].y[v] >= -0.01f && g.outside[i].y[v] <= 480.01f);
                out_area += area(&g.outside[i]);
            }
            for (int i = 0; i < g.outline_count; i++) {
                float cx = centroid_x(&g.outline[i]), cy = centroid_y(&g.outline[i]);
                CHECK(inside(s, cx, cy, 0.01f) && !inside(s, cx, cy, -s->outline - 0.3f));   /* the ring: inside the edge, outside the inset polygon */
                outline_area += area(&g.outline[i]);
            }
            for (int i = 0; i < g.fill_count; i++) {
                CHECK(inside(s, centroid_x(&g.fill[i]), centroid_y(&g.fill[i]), 0.01f));
                fill_area += area(&g.fill[i]);
            }
            /* rounded rectangle area = w*h - (4 - pi) r^2 (the arcs are polygons, a hair smaller) */
            const double w = s->x1 - s->x0, h = s->y1 - s->y0, r = s->radius;
            const double box = w * h - (4.0 - 3.14159265) * r * r;
            CHECK(fabs(fill_area - box) < 0.002 * box + 2.0);
            CHECK(fabs(out_area + fill_area - (double)(fx1 - fx0) * 480.0) < 0.002 * box + 2.0);   /* outside + inside tile the screen */
            const double perimeter = 2.0 * (w + h) - (8.0 - 2.0 * 3.14159265) * r;
            CHECK(outline_area > 0.9 * s->outline * perimeter && outline_area < 1.02 * s->outline * perimeter);
        }
    }
    /* sniper: 112 triangles without the green, 148 with it (the mockup D counts); the pistol is a circle: radius = half the size, centred 320,240 */
    hud_scope_build(&g, HUD_SCOPE_SNIPER, 0, 640);
    CHECK(g.outside_count + g.outline_count == 112 && g.outside_count + g.outline_count + g.fill_count == 148);
    const hud_scope_shape_t *p = &hud_scope_shapes[HUD_SCOPE_PISTOL];
    CHECK(p->radius == (p->x1 - p->x0) / 2.0f && p->radius == (p->y1 - p->y0) / 2.0f && (p->x0 + p->x1) / 2.0f == 320.0f && (p->y0 + p->y1) / 2.0f == 240.0f);
    printf(failures ? "hud_scope_test: FAILED\n" : "hud_scope_test: ok\n");
    return failures != 0;
}
