#include "hud_scope.h"
#include <sh4zam/shz_sh4zam.h>

/* sniper: black box 63,8 .. 449,248 of 512x256 texels (centre 256,128) -> HUD 127,120 .. 513,360, ring 2 outside it: 125,118 .. 515,362, radius 14 + 2.
 * pistol: black disc radius 119 of 256x256 texels (centre 128,128) -> HUD centre 320,240; ring 2 outside it: radius 121. Numbers read from the
 * original mask RGB (tests/test_hud_scope.py checks them against the real tags). */
const hud_scope_shape_t hud_scope_shapes[HUD_SCOPE_SHAPES] = {
    { 125.0f, 118.0f, 515.0f, 362.0f, 16.0f, 2.0f, 8 },
    { 199.0f, 119.0f, 441.0f, 361.0f, 121.0f, 2.0f, 16 },
};

/* The window's outline, clockwise from the top edge's right end: four arcs of segs + 1 points (corner centres at the corners pulled in by the radius). */
static void rounded(const hud_scope_shape_t *s, float pts[][2], float inset) {
    const int n = s->segs + 1;
    const float r = s->radius - inset;
    const float x0 = s->x0 + inset, y0 = s->y0 + inset, x1 = s->x1 - inset, y1 = s->y1 - inset;
    const float cx[4] = { x1 - r, x1 - r, x0 + r, x0 + r }, cy[4] = { y0 + r, y1 - r, y1 - r, y0 + r };
    const float start[4] = { -1.5707963f, 0.0f, 1.5707963f, 3.1415927f };   /* top right, bottom right, bottom left, top left */
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < n; i++) {
            float a = start[c] + 1.5707963f * (float)i / (float)s->segs;
            pts[c * n + i][0] = cx[c] + r * shz_cosf(a);
            pts[c * n + i][1] = cy[c] + r * shz_sinf(a);
        }
}

static void tri(hud_scope_tri_t *t, float ax, float ay, float bx, float by, float cx, float cy) {
    t->x[0] = ax; t->y[0] = ay; t->x[1] = bx; t->y[1] = by; t->x[2] = cx; t->y[2] = cy;
}

void hud_scope_build(hud_scope_t *out, int shape, float full_x0, float full_x1) {
    const hud_scope_shape_t *s = &hud_scope_shapes[shape];
    const int n = s->segs + 1, total = 4 * n;
    float edge[4 * (HUD_SCOPE_MAX_SEGS + 1)][2], inner[4 * (HUD_SCOPE_MAX_SEGS + 1)][2];
    rounded(s, edge, 0.0f);
    rounded(s, inner, s->outline);
    int k = 0;
    /* outside: the four bands around the window rectangle, then a fan per corner from the square corner to the arc */
    const float x0 = s->x0, y0 = s->y0, x1 = s->x1, y1 = s->y1;
    const float bands[4][4] = { { full_x0, 0, full_x1, y0 }, { full_x0, y1, full_x1, 480 }, { full_x0, y0, x0, y1 }, { x1, y0, full_x1, y1 } };
    for (int b = 0; b < 4; b++) {
        tri(&out->outside[k++], bands[b][0], bands[b][1], bands[b][2], bands[b][1], bands[b][2], bands[b][3]);
        tri(&out->outside[k++], bands[b][0], bands[b][1], bands[b][2], bands[b][3], bands[b][0], bands[b][3]);
    }
    const float corner[4][2] = { { x1, y0 }, { x1, y1 }, { x0, y1 }, { x0, y0 } };
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < s->segs; i++)
            tri(&out->outside[k++], corner[c][0], corner[c][1], edge[c * n + i][0], edge[c * n + i][1], edge[c * n + i + 1][0], edge[c * n + i + 1][1]);
    out->outside_count = k;
    /* outline: a quad (two triangles) per segment between the edge and the inset polygon, including the straight sides that join the arcs */
    k = 0;
    for (int i = 0; i < total; i++) {
        int j = (i + 1) % total;
        tri(&out->outline[k++], edge[i][0], edge[i][1], edge[j][0], edge[j][1], inner[j][0], inner[j][1]);
        tri(&out->outline[k++], edge[i][0], edge[i][1], inner[j][0], inner[j][1], inner[i][0], inner[i][1]);
    }
    out->outline_count = k;
    /* fill: a fan from the centre over the whole polygon */
    k = 0;
    for (int i = 0; i < total; i++) {
        int j = (i + 1) % total;
        tri(&out->fill[k++], 320.0f, 240.0f, edge[i][0], edge[i][1], edge[j][0], edge[j][1]);
    }
    out->fill_count = k;
}
