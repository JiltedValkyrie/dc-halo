#include "hud_scope.h"
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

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

static void put(float v[][2], int *k, float x, float y) { v[*k][0] = x; v[*k][1] = y; (*k)++; }
/* ends the strip begun at `start`; a strip of under 3 vertices draws nothing and is dropped. Returns the new count. */
static int close_strip(unsigned char *end, int k, int start) {
    if (k - start < 3) return start;
    end[k - 1] = 1;
    return k;
}

/* Where the ray from the screen centre through p leaves the screen rectangle, and which side it leaves by (0 top, 1 right, 2 bottom, 3 left: clockwise). */
static int to_screen_edge(const float p[2], float full_x0, float full_x1, float out[2]) {
    const float dx = p[0] - 320.0f, dy = p[1] - 240.0f;
    float tx = 1.0e9f, ty = 1.0e9f;
    if (dx > 0.0f) tx = shz_divf(full_x1 - 320.0f, dx); else if (dx < 0.0f) tx = shz_divf(full_x0 - 320.0f, dx);
    if (dy > 0.0f) ty = shz_divf(240.0f, dy); else if (dy < 0.0f) ty = shz_divf(-240.0f, dy);
    int side;
    if (tx < ty) { out[0] = dx > 0.0f ? full_x1 : full_x0; out[1] = 240.0f + dy * tx; side = dx > 0.0f ? 1 : 3; }
    else { out[0] = 320.0f + dx * ty; out[1] = dy > 0.0f ? 480.0f : 0.0f; side = dy > 0.0f ? 2 : 0; }
    /* within 2 px of a screen corner: on it, so the corner's triangle is not a hair-thin sliver along the screen edge */
    if (side & 1) { if (out[1] < 2.0f) out[1] = 0.0f; else if (out[1] > 478.0f) out[1] = 480.0f; }
    else { if (out[0] < full_x0 + 2.0f) out[0] = full_x0; else if (out[0] > full_x1 - 2.0f) out[0] = full_x1; }
    return side;
}

void hud_scope_build(hud_scope_t *out, int shape, float full_x0, float full_x1) {
    const hud_scope_shape_t *s = &hud_scope_shapes[shape];
    const int total = 4 * (s->segs + 1);
    float edge[HUD_SCOPE_MAX_RING][2], inner[HUD_SCOPE_MAX_RING][2], rim[HUD_SCOPE_MAX_RING][2];
    int side[HUD_SCOPE_MAX_RING];
    rounded(s, edge, 0.0f);
    rounded(s, inner, s->outline);
    /* one point where two arcs meet: the pistol's straight sides have no length, so the arcs' end and start points match up to the sine's error,
     * and a pair a hair apart makes hair-thin triangles */
    int m = 0;
    for (int i = 0; i < total; i++) {
        const float *last = m ? edge[m - 1] : edge[total - 1];
        if (i && shz_fabsf(edge[i][0] - last[0]) + shz_fabsf(edge[i][1] - last[1]) < 0.25f) continue;
        if (i == total - 1 && shz_fabsf(edge[i][0] - edge[0][0]) + shz_fabsf(edge[i][1] - edge[0][1]) < 0.25f) continue;
        edge[m][0] = edge[i][0]; edge[m][1] = edge[i][1]; inner[m][0] = inner[i][0]; inner[m][1] = inner[i][1];
        m++;
    }
    dce_memset(out, 0, sizeof(*out));   /* the end flags: only the strip ends are written */
    if (m < 3) return;
    for (int i = 0; i < m; i++) side[i] = to_screen_edge(edge[i], full_x0, full_x1, rim[i]);
    /* outside: a quad from each window segment straight out to the screen edge (rim i, edge i, rim j, edge j ...). Where the screen turns a corner between
     * two rays, the strip ends; the corner region is a fan from edge i, one triangle a strip (a long straight side passes two corners: the sniper's top
     * side, rays from the left side to the right); the next strip starts again at edge i. */
    const float corner[4][2] = { { full_x1, 0.0f }, { full_x1, 480.0f }, { full_x0, 480.0f }, { full_x0, 0.0f } };   /* after top, right, bottom, left */
    int k = 0, start = 0;
    put(out->outside, &k, rim[0][0], rim[0][1]); put(out->outside, &k, edge[0][0], edge[0][1]);
    for (int i = 0; i < m; i++) {
        const int j = i + 1 < m ? i + 1 : 0;
        if (side[j] != side[i]) {
            k = close_strip(out->outside_end, k, start);
            const float *from = rim[i];
            for (int c = side[i]; ; c = (c + 1) & 3) {
                const float *to = c == side[j] ? rim[j] : corner[c];
                put(out->outside, &k, from[0], from[1]); put(out->outside, &k, to[0], to[1]); put(out->outside, &k, edge[i][0], edge[i][1]);
                out->outside_end[k - 1] = 1;
                if (c == side[j]) break;
                from = to;
            }
            start = k;
            put(out->outside, &k, edge[i][0], edge[i][1]);
        }
        put(out->outside, &k, rim[j][0], rim[j][1]); put(out->outside, &k, edge[j][0], edge[j][1]);
    }
    out->outside_count = close_strip(out->outside_end, k, start);
    /* outline: edge and inset point in turn, around and back to the first pair */
    k = 0;
    for (int i = 0; i <= m; i++) {
        const int j = i < m ? i : 0;
        put(out->outline, &k, edge[j][0], edge[j][1]); put(out->outline, &k, inner[j][0], inner[j][1]);
    }
    out->outline_count = close_strip(out->outline_end, k, 0);
    /* fill: a fan from the centre, one triangle a strip */
    k = 0;
    for (int i = 0; i < m; i++) {
        const int j = i + 1 < m ? i + 1 : 0;
        put(out->fill, &k, 320.0f, 240.0f); put(out->fill, &k, edge[i][0], edge[i][1]); put(out->fill, &k, edge[j][0], edge[j][1]);
        out->fill_end[k - 1] = 1;
    }
    out->fill_count = k;
}
