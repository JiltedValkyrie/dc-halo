/* src/outpost_import_icon.h (Halo: DCE DEPARTURE, docs/archive/outpost/OUTPOST_SHARE_CODE.md section 5): a counting sink sees exactly 11 rects per icon, the 16 x 16 size at scale 1, the colours and the alpha,
 * and the 9 shape rects rasterise to the plan's 10 x 10 ASCII art (this program prints the raster as "ROW <cells>" lines, tests/test_outpost_share.py compares them with the plan's block). */
#include <stdio.h>
#include <string.h>
#include "outpost_import_icon.h"

typedef struct { int x, y, w, h; uint32_t argb; } rec_t;
static rec_t recs[64];
static int rec_n;
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; if (rec_n < 64) recs[rec_n++] = (rec_t){ x, y, w, h, argb }; }
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) { (void)u; (void)f; (void)x; (void)b; (void)s; (void)argb; (void)pct; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; (void)f; (void)s; (void)pct; return 0; }

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "outpost_import_icon_test: line %d: %s\n", __LINE__, #c); failures++; } } while (0)

int main(void) {
    const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL };
    CHECK(OPI_QUADS == 2 + OPI_SHAPE_N && OPI_SHAPE_N == 9);
    CHECK(opi_size(1) == 16 && opi_size(2) == 26 && opi_size(0) == 16);
    for (int scale = 1; scale <= 3; scale++) {
        rec_n = 0;
        opi_draw(&sink, 100, 50, scale, 1.0f);
        CHECK(rec_n == OPI_QUADS);   /* exactly 11 quads: the border, the plate, 9 shape rects */
        const int size = opi_size(scale);
        CHECK(recs[0].x == 100 && recs[0].y == 50 && recs[0].w == size && recs[0].h == size && recs[0].argb == 0xff60c8ffu);   /* the border: the accent blue */
        CHECK(recs[1].x == 101 && recs[1].y == 51 && recs[1].w == size - 2 && recs[1].h == size - 2 && recs[1].argb == 0xd10a1018u);   /* the plate: dark at 82 % */
        for (int i = 2; i < rec_n; i++) {   /* the shape stays inside the plate */
            CHECK(recs[i].x >= 103 && recs[i].y >= 53 && recs[i].x + recs[i].w <= 100 + size - 3 && recs[i].y + recs[i].h <= 50 + size - 3);
            CHECK(recs[i].argb == 0xffe8eef4u || recs[i].argb == 0xff60c8ffu);
        }
    }
    rec_n = 0;
    opi_draw(&sink, 0, 0, 1, 0.5f);
    CHECK(rec_n == OPI_QUADS && (recs[0].argb >> 24) == 128u && (recs[1].argb >> 24) == 105u && (recs[2].argb >> 24) == 128u);   /* alpha scales every quad */
    rec_n = 0;
    opi_draw(&sink, 0, 0, 1, 0.0f);
    CHECK(rec_n == OPI_QUADS && (recs[0].argb >> 24) == 0u);
    rec_n = 0;
    opi_draw(&sink, 0, 0, 1, 7.0f);
    CHECK(rec_n == OPI_QUADS && (recs[0].argb >> 24) == 255u);   /* clamped */
    /* the raster at scale 1: '#' silhouette, '>' the plus mark, '.' empty; the art is the plan's */
    rec_n = 0;
    opi_draw(&sink, 0, 0, 1, 1.0f);
    char grid[OPI_GRID][OPI_GRID + 1];
    memset(grid, '.', sizeof(grid));
    for (int y = 0; y < OPI_GRID; y++) grid[y][OPI_GRID] = 0;
    for (int i = 2; i < rec_n; i++)
        for (int y = recs[i].y - 3; y < recs[i].y - 3 + recs[i].h; y++)
            for (int x = recs[i].x - 3; x < recs[i].x - 3 + recs[i].w; x++) {
                CHECK(x >= 0 && x < OPI_GRID && y >= 0 && y < OPI_GRID);
                if (x >= 0 && x < OPI_GRID && y >= 0 && y < OPI_GRID) { CHECK(grid[y][x] == '.'); grid[y][x] = recs[i].argb == 0xff60c8ffu ? '>' : '#'; }   /* no rect overlaps another */
            }
    for (int y = 0; y < OPI_GRID; y++) printf("ROW %s\n", grid[y]);
    if (failures) return 1;
    puts("outpost_import_icon_test: ok");
    return 0;
}
