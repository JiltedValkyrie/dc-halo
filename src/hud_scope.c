#include "hud_scope.h"
#include <sh4zam/shz_sh4zam.h>

#define N (HUD_SCOPE_SEGS + 1)

/* The rounded box's outline, clockwise from the top edge's right end: four arcs of N points (corner centres at the box corners pulled in by the radius). */
static void rounded(float pts[4 * N][2], float inset) {
    const float r = HUD_SCOPE_RADIUS - inset;
    const float x0 = HUD_SCOPE_X0 + inset, y0 = HUD_SCOPE_Y0 + inset, x1 = HUD_SCOPE_X1 - inset, y1 = HUD_SCOPE_Y1 - inset;
    const float cx[4] = { x1 - r, x1 - r, x0 + r, x0 + r }, cy[4] = { y0 + r, y1 - r, y1 - r, y0 + r };
    const float start[4] = { -1.5707963f, 0.0f, 1.5707963f, 3.1415927f };   /* top right, bottom right, bottom left, top left */
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < N; i++) {
            float a = start[c] + 1.5707963f * (float)i / (float)HUD_SCOPE_SEGS;
            pts[c * N + i][0] = cx[c] + r * shz_cosf(a);
            pts[c * N + i][1] = cy[c] + r * shz_sinf(a);
        }
}

static void tri(hud_scope_tri_t *t, float ax, float ay, float bx, float by, float cx, float cy) {
    t->x[0] = ax; t->y[0] = ay; t->x[1] = bx; t->y[1] = by; t->x[2] = cx; t->y[2] = cy;
}

void hud_scope_build(hud_scope_t *out, float full_x0, float full_x1) {
    float edge[4 * N][2], inner[4 * N][2];
    rounded(edge, 0.0f);
    rounded(inner, HUD_SCOPE_OUTLINE);
    int k = 0;
    /* outside: the four bands around the box rectangle, then a fan per corner from the square corner to the arc */
    const float x0 = HUD_SCOPE_X0, y0 = HUD_SCOPE_Y0, x1 = HUD_SCOPE_X1, y1 = HUD_SCOPE_Y1;
    const float bands[4][4] = { { full_x0, 0, full_x1, y0 }, { full_x0, y1, full_x1, 480 }, { full_x0, y0, x0, y1 }, { x1, y0, full_x1, y1 } };
    for (int b = 0; b < 4; b++) {
        tri(&out->outside[k++], bands[b][0], bands[b][1], bands[b][2], bands[b][1], bands[b][2], bands[b][3]);
        tri(&out->outside[k++], bands[b][0], bands[b][1], bands[b][2], bands[b][3], bands[b][0], bands[b][3]);
    }
    const float corner[4][2] = { { x1, y0 }, { x1, y1 }, { x0, y1 }, { x0, y0 } };
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < HUD_SCOPE_SEGS; i++)
            tri(&out->outside[k++], corner[c][0], corner[c][1], edge[c * N + i][0], edge[c * N + i][1], edge[c * N + i + 1][0], edge[c * N + i + 1][1]);
    /* outline: a quad (two triangles) per segment between the edge and the inset polygon, including the straight sides that join the arcs */
    k = 0;
    for (int i = 0; i < 4 * N; i++) {
        int j = (i + 1) % (4 * N);
        tri(&out->outline[k++], edge[i][0], edge[i][1], edge[j][0], edge[j][1], inner[j][0], inner[j][1]);
        tri(&out->outline[k++], edge[i][0], edge[i][1], inner[j][0], inner[j][1], inner[i][0], inner[i][1]);
    }
    /* fill: a fan from the centre over the whole polygon */
    k = 0;
    for (int i = 0; i < 4 * N; i++) {
        int j = (i + 1) % (4 * N);
        tri(&out->fill[k++], 320.0f, 240.0f, edge[i][0], edge[i][1], edge[j][0], edge[j][1]);
    }
}
