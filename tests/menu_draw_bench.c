/* Host timing of menu_draw_page for every page through the frame sink: tests/menu_draw_bench <fonts.pak> [iterations]
 * Prints, per page, the milliseconds of one full redraw (the 640 x 480 ARGB4444 frame cleared, then the page drawn: what draw_menu does when the page changed) over a
 * transparent frame (the title scene is loaded: the 3D scene shows through) and over the opaque backdrop (no scene), plus the pixels the rects fill and the text
 * glyph quads the resident (pause) path would submit. The SH4 is 15 to 25 times slower than the host: a page should cost well under 0.4 ms here, and an unchanged
 * frame (main.c's page cache) nothing at all. Host only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "menu.h"
#include "menu_draw.h"
#include "menu_sink_frame.h"
#ifdef _WIN32
#include <windows.h>
static double now_ms(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart * 1000.0 / (double)f.QuadPart; }
#else
#include <time.h>
static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6; }
#endif

#define W 640
#define H 480
static uint16_t frame[W * H], back[W * H];

static const mw_sink_t *real;
static unsigned long rect_pixels, glyphs, texts;
static void count_rect(void *u, int x, int y, int w, int h, uint32_t argb) { rect_pixels += (unsigned long)w * (unsigned long)h; real->rect(u, x, y, w, h, argb); }
static void count_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) { texts++; glyphs += strlen(s); real->text(u, f, x, b, s, argb, pct); }

static const char *section_name(unsigned s) {
    static const char *const names[] = { "BEGINNING", "LIFEPOD", "CRYO", "BRIDGE", "ESCAPE", "FINAL" };
    return s < 6 ? names[s] : "?";
}

static const char help[] = "RESTORE THE POWER\nFind the three power cells and carry them to the lift.\n\nPress X to use a device.\nPress Y to switch weapons.\nHold the left trigger to zoom the rifle.\nThe motion tracker shows moving things near you.\nShields recharge when you are not hit.\nHealth packs heal the Chief.\nGrenades: L throws, B switches.\nMelee with the right trigger up close.\nA checkpoint saves your place.\nFind cover and breathe.";

static const char *scenario(int n, menu_t *m, menu_draw_info_t *info) {
    menu_init(m);
    m->controls.look_sens = 5;
    info->level_paused = 0; info->controller = 1;
    switch (n) {
        case 0: m->page = PAGE_TITLE; return "title";
        case 1: m->page = PAGE_MAIN; m->main_row = 5; return "main";
        case 2: m->page = PAGE_CAMPAIGN; m->campaign_row = 3; m->save_present = 1; m->save_map = 3; m->level = 2; m->difficulty = 1; return "level";
        case 3: m->page = PAGE_CAMPAIGN; m->campaign_active = 1; m->campaign_row = 3; m->level = 8; return "level_active";
        case 4: m->page = PAGE_SETTINGS; m->settings_row = 3; m->debug_info = 2; return "settings";
        case 5: m->page = PAGE_VMU; m->vmu_row = 1; return "vmu";
        case 6: m->page = PAGE_CONTROLS; return "controls";
        case 7: m->page = PAGE_PAUSE; strcpy(m->objective, "Get to the bridge. Find Captain Keyes. Cortana is waiting for you."); return "pause";
        case 8: m->page = PAGE_VIDEO_CONFIRM; return "confirm";
        case 9: m->page = PAGE_HELP; snprintf(m->help, sizeof(m->help), "%s", help); m->help_scroll = 2; return "help";
        case 10: m->page = PAGE_GUIDE; return "guide";
        case 11: m->page = PAGE_FIREFIGHT; return "outpost_firefight";
        case 12: case 13: case 14: case 15: case 16:
            m->page = PAGE_VIDEO; video_apply_preset(&m->video, 1); m->video_tab = n - 12; m->video_row = n == 13 ? 1 : 0;
            return n == 12 ? "video_display" : n == 13 ? "video_world" : n == 14 ? "video_objects" : n == 15 ? "video_reflections" : "video_effects";
        case 17: m->page = PAGE_REMAP; m->remap_row = 9; return "remap";
        case 18: m->page = PAGE_REMAP; m->remap_row = 3; m->remap_slot = 1; m->remap_capture = 1; return "remap_capture";
        default: return NULL;
    }
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: menu_draw_bench fonts.pak [iterations]\n"); return 2; }
    if (font_load(argv[1]) != 0) { fprintf(stderr, "fonts.pak not loaded\n"); return 1; }
    const int iterations = argc > 2 ? atoi(argv[2]) : 300;
    for (int i = 0; i < W * H; i++) back[i] = (uint16_t)(0xf000 | ((3 + i / W / 80) >> 4) << 8 | ((8 + i / W / 40) >> 4) << 4 | ((18 + i / W / 18) >> 4));
    mw_sink_t sink;
    menu_frame_t surface = { frame, W, H, 0, 0, 0, 0, 0 };
    menu_frame_sink(&sink, &surface);
    real = &sink;
    mw_sink_t counted = { sink.user, count_rect, count_text, sink.width, sink.glow, NULL, NULL, NULL };
    static menu_t m;
    menu_draw_info_t info = { 1, 0, 0, 1, 1, 0, 400, "0.3.8  b440  6267085", "", section_name, 0 };
    double worst = 0.0, sum = 0.0;
    int pages = 0;
    printf("%-15s %9s %9s %10s %7s %6s\n", "page", "clear ms", "opaque ms", "rect px", "texts", "chars");
    for (int n = 0; ; n++) {
        const char *name = scenario(n, &m, &info);
        if (!name) break;
        double t0 = now_ms();
        for (int i = 0; i < iterations; i++) { memset(frame, 0, sizeof(frame)); menu_draw_page(&sink, &m, &info); }
        const double transparent = (now_ms() - t0) / iterations;
        t0 = now_ms();
        for (int i = 0; i < iterations; i++) { memcpy(frame, back, sizeof(frame)); menu_draw_page(&sink, &m, &info); }
        const double opaque = (now_ms() - t0) / iterations;
        t0 = now_ms();
        for (int i = 0; i < iterations; i++) memset(frame, 0, sizeof(frame));
        const double clear = (now_ms() - t0) / iterations;
        rect_pixels = glyphs = texts = 0;
        menu_draw_page(&counted, &m, &info);
        printf("%-15s %9.3f %9.3f %10lu %7lu %6lu   (clear alone %.3f)\n", name, transparent, opaque, rect_pixels, texts, glyphs, clear);
        if (transparent > worst) worst = transparent;
        if (opaque > worst) worst = opaque;
        sum += transparent;
        pages++;
    }
    printf("pages %d, mean %.3f ms (transparent frame), worst %.3f ms\n", pages, sum / pages, worst);
    return 0;
}
