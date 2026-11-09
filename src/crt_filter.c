/* VIDEO FILTER (#155): the PVR half. src/crt_filter.h has the look, the departure and the numbers.
 * VRAM: 128 B (line texture) + 2,048 B (corner mask, DAD'S TV only), made on the first draw after a PVR start; none at OFF. A failed allocation leaves that part out.
 * TA: 5 quads (FLATSCREEN), 9 (DAD'S TV), 20 / 36 vertices a frame. */
#include <kos.h>
#include <string.h>
#include "crt_filter.h"

static int crt_mode;
static pvr_ptr_t line_mem, corner_mem;
static pvr_poly_hdr_t line_hdr, haze_hdr, corner_hdr;
static uint8_t line_ready, corner_ready;   /* 1 made, 2 no VRAM: not tried again until the next PVR start */

void crt_filter_forget(void) { line_mem = corner_mem = NULL; line_ready = corner_ready = 0; }
void crt_filter_set(int mode) { crt_mode = mode == 1 || mode == 2 ? mode : 0; }
int crt_filter_mode(void) { return crt_mode; }

static int line_make(void) {
    if (line_ready) return line_ready == 1;
    line_ready = 2;
    uint16_t px[CRT_LINE_SIDE * CRT_LINE_SIDE] __attribute__((aligned(32)));
    for (unsigned y = 0; y < CRT_LINE_SIDE; y++)
        for (unsigned x = 0; x < CRT_LINE_SIDE; x++) px[y * CRT_LINE_SIDE + x] = crt_line_texel(y);
    if (!(line_mem = pvr_mem_malloc(sizeof(px)))) return 0;
    pvr_txr_load(px, line_mem, sizeof(px));
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, CRT_LINE_SIDE, CRT_LINE_SIDE, line_mem, PVR_FILTER_NONE);   /* point: each row exact */
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_INVSRCALPHA;
    c.txr.env = PVR_TXRENV_MODULATEALPHA;
    pvr_poly_compile(&line_hdr, &c);
    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);   /* the haze: vertex colour only, added */
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.shading = PVR_SHADE_GOURAUD;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_ONE;
    pvr_poly_compile(&haze_hdr, &c);
    line_ready = 1;
    return 1;
}

static int corner_make(void) {
    if (corner_ready) return corner_ready == 1;
    corner_ready = 2;
    uint16_t px[CRT_CORNER_SIDE * CRT_CORNER_SIDE] __attribute__((aligned(32)));
    for (unsigned y = 0; y < CRT_CORNER_SIDE; y++)
        for (unsigned x = 0; x < CRT_CORNER_SIDE; x++) px[y * CRT_CORNER_SIDE + x] = crt_corner_texel(x, y);
    if (!(corner_mem = pvr_mem_malloc(sizeof(px)))) return 0;
    pvr_txr_load(px, corner_mem, sizeof(px));
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, CRT_CORNER_SIDE, CRT_CORNER_SIDE, corner_mem, PVR_FILTER_BILINEAR);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_INVSRCALPHA;
    c.txr.env = PVR_TXRENV_MODULATEALPHA;
    c.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile(&corner_hdr, &c);
    corner_ready = 1;
    return 1;
}

/* One quad: corners (x0, y0) (x1, y1), uv (u0, v0) (u1, v1), a colour a corner (top-left, top-right, bottom-left, bottom-right). */
static void quad(const pvr_poly_hdr_t *h, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const uint32_t argb[4]) {
    pvr_prim((void *)h, sizeof(*h));
    pvr_vertex_t v = { 0 };
    v.z = CRT_Z;
    v.flags = PVR_CMD_VERTEX; v.x = x0; v.y = y0; v.u = u0; v.v = v0; v.argb = argb[0]; pvr_prim(&v, sizeof(v));
    v.x = x1; v.u = u1; v.argb = argb[1]; pvr_prim(&v, sizeof(v));
    v.x = x0; v.y = y1; v.u = u0; v.v = v1; v.argb = argb[2]; pvr_prim(&v, sizeof(v));
    v.flags = PVR_CMD_VERTEX_EOL; v.x = x1; v.u = u1; v.argb = argb[3]; pvr_prim(&v, sizeof(v));
}

void crt_filter_draw(float x0, float w, float h) {
    if (!crt_mode || !line_make()) return;
    static const uint32_t white[4] = { 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu };
    const float x1 = x0 + w;
    quad(&line_hdr, x0, 0.0f, x1, h, 0.0f, 0.0f, w / (float)CRT_LINE_SIDE, h / (float)CRT_LINE_SIDE, white);   /* one texel a pixel: a dark row every second row */
    const float s = h / 480.0f, e = CRT_HAZE_PX * s;
    const uint32_t on = CRT_HAZE_ALPHA << 24 | CRT_HAZE_RGB, off = CRT_HAZE_RGB;
    const uint32_t top[4] = { on, on, off, off }, bottom[4] = { off, off, on, on }, left[4] = { on, off, on, off }, right[4] = { off, on, off, on };
    quad(&haze_hdr, x0, 0.0f, x1, e, 0, 0, 0, 0, top);
    quad(&haze_hdr, x0, h - e, x1, h, 0, 0, 0, 0, bottom);
    quad(&haze_hdr, x0, 0.0f, x0 + e, h, 0, 0, 0, 0, left);
    quad(&haze_hdr, x1 - e, 0.0f, x1, h, 0, 0, 0, 0, right);
    if (crt_mode != 2 || !corner_make()) return;
    const float r = (float)CRT_CORNER_SIDE * s;   /* the mask's top-left corner, flipped by uv for the other three */
    quad(&corner_hdr, x0, 0.0f, x0 + r, r, 0, 0, 1, 1, white);
    quad(&corner_hdr, x1 - r, 0.0f, x1, r, 1, 0, 0, 1, white);
    quad(&corner_hdr, x0, h - r, x0 + r, h, 0, 1, 1, 0, white);
    quad(&corner_hdr, x1 - r, h - r, x1, h, 1, 1, 0, 0, white);
}
