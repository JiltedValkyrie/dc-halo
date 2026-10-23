/* Host screenshots of the credits roll over its carousel: tests/credits_draw_render <fonts.pak> <credits_art.pak> <outdir> [t_seconds ...]
 * Draws credits_draw.c through menu_sink_frame.c (the file the title menu uses) and the pack's own textures decoded by credits_art.c; one PPM per time
 * (credits_<t>.ppm, 640 x 480 only). tools/menu_screens.py turns them into PNGs. Host only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "credits_art.h"
#include "credits_draw.h"
#include "font.h"
#include "menu_sink_frame.h"

#define W 640
#define H 480

static uint16_t frame[W * H];
static uint16_t *texture[CREDITS_ART_MAX];
static unsigned tex_w[CREDITS_ART_MAX], tex_h[CREDITS_ART_MAX];

/* the picture covers the screen: every pixel samples the texture inside the window, bilinear like the PowerVR, blended over the frame at the view's alpha */
static void host_picture(void *user, const credits_view_t *v) {
    (void)user;
    const uint16_t *tex = texture[v->index];
    const unsigned tw = tex_w[v->index], th = tex_h[v->index];
    const unsigned a = (unsigned)(v->alpha * 256.0f + 0.5f);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const float u = (v->u0 + (v->u1 - v->u0) * ((float)x + 0.5f) / (float)W) * (float)tw - 0.5f;
            const float w = (v->v0 + (v->v1 - v->v0) * ((float)y + 0.5f) / (float)H) * (float)th - 0.5f;
            int x0 = (int)u, y0 = (int)w;
            if (u < 0.0f) x0 = 0;
            if (w < 0.0f) y0 = 0;
            if (x0 > (int)tw - 2) x0 = (int)tw - 2;
            if (y0 > (int)th - 2) y0 = (int)th - 2;
            const float fx = u - (float)x0 < 0.0f ? 0.0f : u - (float)x0, fy = w - (float)y0 < 0.0f ? 0.0f : w - (float)y0;
            float rgb[3] = { 0, 0, 0 };
            for (int c = 0; c < 4; c++) {
                const uint16_t p = tex[(unsigned)(y0 + (c >> 1)) * tw + (unsigned)(x0 + (c & 1))];
                const float k = ((c & 1) ? fx : 1.0f - fx) * ((c >> 1) ? fy : 1.0f - fy);
                rgb[0] += (float)(((p >> 11) & 31) * 255 / 31) * k; rgb[1] += (float)(((p >> 5) & 63) * 255 / 63) * k; rgb[2] += (float)((p & 31) * 255 / 31) * k;
            }
            uint16_t *d = frame + y * W + x;
            const unsigned dr = ((*d >> 8) & 15) * 17, dg = ((*d >> 4) & 15) * 17, db = (*d & 15) * 17;
            const unsigned r = (dr * (256 - a) + (unsigned)rgb[0] * a) >> 8, g = (dg * (256 - a) + (unsigned)rgb[1] * a) >> 8, b = (db * (256 - a) + (unsigned)rgb[2] * a) >> 8;
            *d = (uint16_t)(0xf000 | (r >> 4) << 8 | (g >> 4) << 4 | (b >> 4));
        }
}

/* the host has no gradient quad: one strip a pixel, blended like any rect */
static void host_gradient(void *user, int x, int y, int w, int h, uint32_t left, uint32_t right) {
    mw_sink_t base;
    menu_frame_sink(&base, user);
    for (int i = 0; i < w; i++) {
        const unsigned a = (unsigned)((float)(left >> 24) + ((float)(right >> 24) - (float)(left >> 24)) * ((float)i + 0.5f) / (float)w + 0.5f);
        base.rect(base.user, x + i, y, 1, h, a << 24 | (left & 0xffffffu));
    }
}

static uint8_t *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *data = malloc(*size);
    if (data && fread(data, 1, *size, f) != *size) { free(data); data = NULL; }
    fclose(f);
    return data;
}

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: credits_draw_render fonts.pak credits_art.pak outdir [t ...]\n"); return 2; }
    if (font_load(argv[1]) != 0) { fprintf(stderr, "fonts.pak not loaded\n"); return 1; }
    size_t size;
    uint8_t *pack = slurp(argv[2], &size);
    credits_art_t art;
    if (!pack || credits_art_parse(pack, size < CREDITS_ART_HEADER_BYTES ? size : CREDITS_ART_HEADER_BYTES, size, &art)) { fprintf(stderr, "pack not read\n"); return 1; }
    credits_motion_t motion[CREDITS_ART_MAX];
    for (unsigned i = 0; i < art.count; i++) {
        tex_w[i] = art.row[i].width; tex_h[i] = art.row[i].height;
        texture[i] = malloc((size_t)tex_w[i] * tex_h[i] * 2);
        if (credits_art_decode(pack + art.row[i].offset, art.row[i].length, art.row[i].format, tex_w[i], tex_h[i], texture[i])) { fprintf(stderr, "picture %u not decoded\n", i); return 1; }
        memcpy(motion[i].start, art.row[i].start, sizeof(motion[i].start));
        memcpy(motion[i].end, art.row[i].end, sizeof(motion[i].end));
    }
    credits_sink_t sink;
    menu_frame_t surface = { frame, W, H, 0, 0, 0, 0, 0 };
    menu_frame_sink(&sink.base, &surface);
    sink.picture = host_picture;
    sink.gradient = host_gradient;
    sink.text_sub = NULL;   /* the host frame has whole pixels */
    static const float defaults[] = { 4.0f, 30.0f, 52.0f, 68.0f, 100.0f, 145.0f };
    const int n = argc > 4 ? argc - 4 : (int)(sizeof(defaults) / sizeof(defaults[0]));
    for (int i = 0; i < n; i++) {
        const float t = argc > 4 ? (float)atof(argv[4 + i]) : defaults[i];
        credits_frame_t f;
        credits_frame(t, &f);
        for (int p = 0; p < W * H; p++) frame[p] = 0xf000;
        credits_draw_art(&sink, motion, art.count, t, f.background);
        credits_draw_column(&sink, t, f.background);
        char path[512];
        snprintf(path, sizeof(path), "%s/credits_%04d.ppm", argv[3], (int)(t * 10.0f));
        FILE *out = fopen(path, "wb");
        if (!out) { fprintf(stderr, "cannot write %s\n", path); return 1; }
        fprintf(out, "P6\n%d %d\n255\n", W, H);
        for (int p = 0; p < W * H; p++) { unsigned c = frame[p]; fputc(((c >> 8) & 15) * 17, out); fputc(((c >> 4) & 15) * 17, out); fputc((c & 15) * 17, out); }
        fclose(out);
    }
    puts("credits_draw_render: ok");
    return 0;
}
