/* tests/menu_perf_test <fonts.pak>: what makes the title menu fast on the SH4 (docs/archive/ui/MENU_LAYOUT.md "Speed"): no division in a per pixel loop, an exact rect blend, the glow
 * outside the frame, a cache that redraws only what changed, and a redraw cost that stays small. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "div255.h"
#include "font.h"
#include "menu.h"
#include "menu_cache.h"
#include "menu_draw.h"
#include "menu_sink_frame.h"
#ifdef _WIN32
#include <windows.h>
static double now_ms(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart * 1000.0 / (double)f.QuadPart; }
#else
#include <time.h>
static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6; }
#endif

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "menu_perf check failed at line %d: %s\n", __LINE__, #condition); \
        return 2; \
    } \
} while (0)

/* the rect blend as it was before the tables: a division by 255 a channel a pixel */
static uint16_t reference_blend(uint16_t d, uint32_t argb) {
    const unsigned a = argb >> 24, sr = (argb >> 16) & 255, sg = (argb >> 8) & 255, sb = argb & 255;
    if (a == 255 || !(d >> 12)) return (uint16_t)(((a >> 4) << 12) | (((argb >> 20) & 15) << 8) | (((argb >> 12) & 15) << 4) | ((argb >> 4) & 15));
    const unsigned dr = ((d >> 8) & 15) * 17, dg = ((d >> 4) & 15) * 17, db = (d & 15) * 17;
    const unsigned r = (dr * (255 - a) + sr * a + 127) / 255, g = (dg * (255 - a) + sg * a + 127) / 255, b = (db * (255 - a) + sb * a + 127) / 255;
    return (uint16_t)(15 << 12 | (r >> 4) << 8 | (g >> 4) << 4 | (b >> 4));
}

static int glow_calls, glow_rects;
static int slab_top(const uint16_t *frame) {   /* UI-11: the selected row is a full-width bar in the panel: the first row of column 6 (inside the bar's left end) that differs from the panel's black under the top hairline (MAIN's at 300, 11-05) */
    const uint16_t bg = frame[304 * 640 + 6];
    for (int y = 305; y < 464; y++) if (frame[y * 640 + 6] != bg) return y;
    return -1;
}
static void g_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)argb; glow_rects++; }
static void g_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) { (void)u; (void)f; (void)x; (void)b; (void)s; (void)argb; (void)pct; }
static int g_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; (void)f; (void)pct; return (int)strlen(s) * 8; }
static void g_glow(void *u, int x, int y, int w, int h) { (void)u; (void)x; (void)y; (void)w; (void)h; glow_calls++; }

static const char *section_name(unsigned s) { return s == 0 ? "BEGINNING" : "FINAL"; }

int main(int argc, char **argv) {
    CHECK(argc >= 2);
    CHECK(font_load(argv[1]) == 0);

    /* div255_round is (n + 127) / 255 for every n the blends make */
    for (unsigned n = 0; n <= 65025; n++) CHECK(div255_round(n) == (n + 127) / 255);

    /* the rect blend (tables, hoisted words) equals the division formula for every frame pixel word, every alpha 1..255 and a spread of colours */
    static uint16_t pixel[1];
    menu_frame_t surface = { pixel, 1, 1, 0, 0, 0, 0, 0 };
    mw_sink_t sink;
    menu_frame_sink(&sink, &surface);
    static const uint32_t colours[] = { 0x000000, 0xffffff, 0x78cdf5, 0x040c18, 0x80ff00, 0x0a0e14, 0xd73c3c, 0x123456 };
    for (unsigned c = 0; c < sizeof(colours) / sizeof(colours[0]); c++)
        for (unsigned a = 1; a <= 255; a++)
            for (unsigned d = 0; d < 65536; d += 3) {   /* every third word: all alpha nibbles, and every colour nibble pattern recurs */
                const uint32_t argb = a << 24 | colours[c];
                pixel[0] = (uint16_t)d;
                sink.rect(sink.user, 0, 0, 1, 1, argb);
                if (pixel[0] != reference_blend((uint16_t)d, argb)) { fprintf(stderr, "blend mismatch: dest %04x argb %08x -> %04x, expected %04x\n", d, argb, pixel[0], reference_blend((uint16_t)d, argb)); return 2; }
            }
    sink.rect(sink.user, 0, 0, 1, 1, 0);   /* alpha 0 draws nothing */
    pixel[0] = 0x1234;
    sink.rect(sink.user, 0, 0, 1, 1, 0x00ffffffu);
    CHECK(pixel[0] == 0x1234);
    sink.rect(sink.user, -5, -5, 3, 3, 0xffffffffu);   /* wholly outside: untouched */
    CHECK(pixel[0] == 0x1234);

    /* an opaque rect fills every pixel it covers and no other, at every start alignment and width (the SH4ZAM 8 byte body, the head and the tail) */
    static uint16_t strip[3 * 128] __attribute__((aligned(32)));
    menu_frame_t strip_frame = { strip, 128, 3, 0, 0, 0, 0, 0 };
    mw_sink_t strip_sink;
    menu_frame_sink(&strip_sink, &strip_frame);
    for (int x = 0; x < 12; x++)
        for (int w = 1; w <= 70; w++) {
            for (int i = 0; i < 3 * 128; i++) strip[i] = 0x1111;
            strip_sink.rect(strip_sink.user, x, 1, w, 1, 0xff102030u);
            const uint16_t solid = menu_argb4444(0xff102030u);
            for (int i = 0; i < 3 * 128; i++) {
                const int row = i / 128, col = i % 128;
                const uint16_t expect = row == 1 && col >= x && col < x + w ? solid : 0x1111;
                if (strip[i] != expect) { fprintf(stderr, "fill mismatch at x %d w %d pixel %d,%d: %04x want %04x\n", x, w, col, row, strip[i], expect); return 2; }
            }
        }

    /* the glow is the PVR's: a sink with a glow callback gets it and no rect of that area; one without draws a plain rect; the accent bar stays a rect */
    mw_sink_t with = { NULL, g_rect, g_text, g_width, g_glow, NULL, NULL, NULL }, without = { NULL, g_rect, g_text, g_width, NULL, NULL, NULL, NULL };
    glow_calls = glow_rects = 0;
    mw_selected_bar(&with, 30, 100, 244, 25, 20);
    CHECK(glow_calls == 1 && glow_rects == 1);
    glow_calls = glow_rects = 0;
    mw_selected_bar(&without, 30, 100, 244, 25, 20);
    CHECK(glow_calls == 0 && glow_rects == 2);
    for (uint64_t t = 0; t < 1700; t += 7) {
        const int a = mw_glow_alpha(t);
        CHECK(a >= 0x38 && a <= 0x48);
        CHECK(mw_glow_alpha(t) == mw_glow_alpha(t + 800));      /* 800 ms period */
    }
    CHECK(mw_glow_alpha(0) == 0x38 && mw_glow_alpha(400) == 0x38 + 50 / 3);

    /* a list page's selected row is the ice tick in the frame (FEET FIRST pass 1, was the slab); the glow quad is not used; a page without a selection has none */
    static uint16_t frame[640 * 480];
    menu_frame_t shown = { frame, 640, 480, 0, 0, 0, 0, 0 };
    menu_frame_sink(&sink, &shown);
    static menu_t m;
    menu_draw_info_t info = { 1, 0, 0, 1, 1, 0, 1000, "0.3.8", "", section_name, 0 };
    menu_init(&m);
    m.page = PAGE_MAIN; m.main_row = 2;
    CHECK(menu_draw_page(&sink, &m, &info) == 1);
    CHECK(!shown.glow_on);
    const int row2 = slab_top(frame);
    CHECK(row2 > 140 && row2 < 400);
    m.main_row = 3;
    shown.glow_on = 0;
    memset(frame, 0, sizeof(frame));
    menu_draw_page(&sink, &m, &info);
    CHECK(slab_top(frame) > row2);
    menu_init(&m);
    m.page = PAGE_TITLE;
    shown.glow_on = 0;
    memset(frame, 0, sizeof(frame));
    menu_draw_page(&sink, &m, &info);
    CHECK(!shown.glow_on && slab_top(frame) < 0);

    /* the time key: the title's PRESS START steps (9 of them over 1280 ms), the wide test counts seconds, every other page is still */
    unsigned seen[16] = { 0 }, steps = 0;
    for (uint64_t t = 0; t < 1280; t += 8) {
        m.page = PAGE_TITLE;
        const unsigned k = menu_draw_time_key(&m, t);
        CHECK(k <= 8);
        if (!seen[k]) { seen[k] = 1; steps++; }
    }
    CHECK(steps == 9);
    for (int page = PAGE_MAIN; page <= PAGE_VMU; page++) { m.page = (menu_page_t)page; CHECK(menu_draw_time_key(&m, 12345) == 0 && menu_draw_time_key(&m, 999999) == 0); }
    m.page = PAGE_WIDE_TEST; m.wide_deadline = 10000;
    CHECK(menu_draw_time_key(&m, 0) == 10 && menu_draw_time_key(&m, 8999) == 2 && menu_draw_time_key(&m, 9001) == 1 && menu_draw_time_key(&m, 10001) == 0);

    /* the cache: nothing changed = no redraw; every kind of change = redraw; invalidate = redraw */
    static menu_cache_t cache;
    menu_init(&m);
    m.page = PAGE_VIDEO;
    info.now = 5000;
    CHECK(menu_cache_changed(&cache, &m, &info) == 1);                       /* nothing drawn yet */
    CHECK(menu_cache_changed(&cache, &m, &info) == 0);
    info.now = 5000 + 60000;                                                 /* the clock alone: a page with no clock content keeps its frame */
    CHECK(menu_cache_changed(&cache, &m, &info) == 0);
    m.video_row++;                                                           /* a press */
    CHECK(menu_cache_changed(&cache, &m, &info) == 1 && menu_cache_changed(&cache, &m, &info) == 0);
    m.video.object_detail ^= 1;                                              /* a value */
    CHECK(menu_cache_changed(&cache, &m, &info) == 1 && menu_cache_changed(&cache, &m, &info) == 0);
    m.page = PAGE_MAIN;
    CHECK(menu_cache_changed(&cache, &m, &info) == 1 && menu_cache_changed(&cache, &m, &info) == 0);
    snprintf(m.objective, sizeof(m.objective), "Get to the bridge.");       /* text in the menu */
    CHECK(menu_cache_changed(&cache, &m, &info) == 1);
    info.controller = 0;                                                     /* the pad unplugged */
    CHECK(menu_cache_changed(&cache, &m, &info) == 1 && menu_cache_changed(&cache, &m, &info) == 0);
    info.saved_ok ^= 1;
    CHECK(menu_cache_changed(&cache, &m, &info) == 1);
    info.music_ready ^= 1;
    CHECK(menu_cache_changed(&cache, &m, &info) == 1);
    info.music_muted ^= 1;
    CHECK(menu_cache_changed(&cache, &m, &info) == 1);
    info.level_paused ^= 1;
    CHECK(menu_cache_changed(&cache, &m, &info) == 1 && menu_cache_changed(&cache, &m, &info) == 0);
    CHECK(menu_cache_changed(&cache, &m, &info) == 0);                       /* no load error */
    menu_show_load_error(&m, "NO DISC");                                     /* the pop-up appears: the frame is drawn again */
    CHECK(menu_cache_changed(&cache, &m, &info) == 1 && menu_cache_changed(&cache, &m, &info) == 0);
    m.load_error[0] = 0;
    CHECK(menu_cache_changed(&cache, &m, &info) == 1 && menu_cache_changed(&cache, &m, &info) == 0);   /* dismissed: drawn again */
    info.save_message = "Saved.";
    CHECK(menu_cache_changed(&cache, &m, &info) == 1 && menu_cache_changed(&cache, &m, &info) == 0);
    m.page = PAGE_TITLE;                                                     /* a page with a clock: PRESS START steps */
    info.now = 0;
    CHECK(menu_cache_changed(&cache, &m, &info) == 1 && menu_cache_changed(&cache, &m, &info) == 0);
    info.now = 8 * 11;                                                       /* 88 ms: the next step */
    CHECK(menu_cache_changed(&cache, &m, &info) == 1);
    info.now = 8 * 12;                                                       /* 96 ms: still that step */
    CHECK(menu_cache_changed(&cache, &m, &info) == 0);
    menu_cache_invalidate(&cache);
    CHECK(menu_cache_changed(&cache, &m, &info) == 1 && menu_cache_changed(&cache, &m, &info) == 0);

    /* the cost of a full redraw on the host (a ms here is about 15 to 25 on the SH4): every page, over a cleared frame (the scene shows through) and over the backdrop;
     * the budget is loose (a loaded machine) but an order of magnitude from the divisions and the per pixel loops of the old drawing */
    static const struct { menu_page_t page; int row; } pages[] = {
        { PAGE_TITLE, 0 }, { PAGE_MAIN, 5 }, { PAGE_CAMPAIGN, 2 }, { PAGE_SETTINGS, 3 }, { PAGE_CONTROLS, 0 }, { PAGE_VMU, 1 }, { PAGE_PAUSE, 0 }, { PAGE_VIDEO_CONFIRM, 0 },
        { PAGE_HELP, 0 }, { PAGE_GUIDE, 0 }, { PAGE_VIDEO, 0 }, { PAGE_REMAP, 9 }, { PAGE_WIDE_TEST, 0 },
    };
    double worst = 0.0;
    for (unsigned p = 0; p < sizeof(pages) / sizeof(pages[0]); p++) {
        menu_init(&m);
        m.page = pages[p].page; m.main_row = m.campaign_row = m.settings_row = pages[p].row; m.remap_row = pages[p].row; m.wide_deadline = 20000;
        snprintf(m.help, sizeof(m.help), "RESTORE THE POWER\nFind the three power cells.\n\nPress X to use a device.");
        const int rounds = 40;
        const double t0 = now_ms();
        for (int i = 0; i < rounds; i++) { memset(frame, 0, sizeof(frame)); menu_draw_page(&sink, &m, &info); }
        const double each = (now_ms() - t0) / rounds;
        if (each > worst) worst = each;
    }
    fprintf(stderr, "menu_perf: worst full redraw %.3f ms on the host\n", worst);
    CHECK(worst < 4.0);

    puts("menu_perf_test: ok");
    return 0;
}
