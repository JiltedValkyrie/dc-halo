/* tests/video_costs_test: the CPU / GPU / VRAM pips table (src/video_costs.c): every figure 0..4 or -1, each listed row has a source and its documented shape (the distance
 * rows follow their area rule, the others are non-decreasing in the order the menu steps through them), the current value is read through the same stored index the menu uses. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "video_costs.h"

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "video_costs check failed at line %d: %s\n", __LINE__, #condition); return 2; } } while (0)

static int ceil_area(double value, double largest) { int p = (int)ceil(4.0 * (value / largest) * (value / largest) - 1e-9); return p < 1 ? 1 : p; }

int main(void) {
    int listed = 0;
    for (int tab = 0; tab < VIDEO_TABS; tab++)
        for (int r = 0; r < video_tab_row_count[tab]; r++) {
            const video_row_id_t row = video_tab_rows[tab][r];
            const int n = video_cost_values(row);
            if (!n) continue;
            listed++;
            CHECK(video_cost_source(row)[0] != 0);
            for (int v = 0; v < n; v++) {
                video_cost_t c;
                CHECK(video_cost_value(row, v, &c));
                CHECK(c.cpu >= -1 && c.cpu <= 4 && c.gpu >= -1 && c.gpu <= 4 && c.vram >= -1 && c.vram <= 4);
            }
            video_cost_t c;
            CHECK(!video_cost_value(row, n, &c) && !video_cost_value(row, -1, &c));
        }
    CHECK(listed == 17);   /* the rows with a figure; QUALITY, SCREEN SHAPE, HUD MARGIN, RESTORE DEFAULTS, CHEST MOTION, FLASHLIGHT, FLASHLIGHT SENSITIVITY, ARMOUR DETAIL have none */
    { video_cost_t c; CHECK(!video_cost_value(VROW_AGE, 0, &c) && !video_cost_value(VROW_QUALITY, 0, &c) && !video_cost_value(VROW_FLASHLIGHT, 0, &c)); }

    /* the distance rows are their area rule */
    for (int i = 0; i < VIDEO_DRAW_COUNT; i++) {
        video_cost_t c; CHECK(video_cost_value(VROW_DRAW_DISTANCE, i, &c));
        const double pct = 30.0 + 5.0 * i;
        CHECK(c.cpu == ceil_area(pct, 100.0) && c.gpu == c.cpu && c.vram == 0);
    }
    for (int i = 1; i < VIDEO_DETAIL_DISTANCE_COUNT; i++) {
        video_cost_t c, b; CHECK(video_cost_value(VROW_DETAIL_DISTANCE, i, &c) && video_cost_value(VROW_BUMP, i, &b));
        CHECK(c.cpu == ceil_area(video_detail_distance[i], 24.0) && c.gpu == c.cpu && c.vram == 1);
        CHECK(b.cpu == ceil_area(video_bump_distance[i], 24.0) && b.gpu == b.cpu && b.vram == 1);
    }
    for (int i = 0; i < VIDEO_REFLECTION_DISTANCE_COUNT; i++) {
        video_cost_t c; CHECK(video_cost_value(VROW_REFLECTION_DISTANCE, i, &c));
        CHECK(c.cpu == ceil_area(video_reflection_distance[i], 32.0) && c.gpu == c.cpu && c.vram == 0);
    }
    for (int i = 0; i < VIDEO_OBJECT_DISTANCE_COUNT; i++) {
        video_cost_t c; CHECK(video_cost_value(VROW_OBJECT_DISTANCE, i, &c));
        const double d = video_object_distance[i] > 0.0f ? video_object_distance[i] : 55.0;
        CHECK(c.cpu == (int)ceil(4.0 * d / 55.0 - 1e-9) && c.gpu == -1);
    }
    /* the ordered rows never get cheaper going up the menu's order (the stored order of every row but the shadows and the wall shine, which the menu steps differently) */
    static const video_row_id_t ordered[] = { VROW_RESOLUTION, VROW_FRAME_RATE, VROW_ANTI_ALIASING, VROW_DRAW_DISTANCE, VROW_DETAIL_DISTANCE, VROW_BUMP, VROW_OBJECT_DISTANCE, VROW_FAR_PROPS,
                                              VROW_OBJECT_DETAIL, VROW_CUTSCENE_DETAIL, VROW_OBJECT_LIGHTING, VROW_REFLECTION_DISTANCE, VROW_VEHICLE_REFLECTIONS, VROW_ARMOUR_REFLECTIONS, VROW_PARTICLES };
    for (unsigned k = 0; k < sizeof(ordered) / sizeof(ordered[0]); k++)
        for (int v = 1; v < video_cost_values(ordered[k]); v++) {
            video_cost_t a, b; video_cost_value(ordered[k], v - 1, &a); video_cost_value(ordered[k], v, &b);
            CHECK(b.cpu >= a.cpu && b.gpu >= a.gpu && b.vram >= a.vram);
        }
    /* shadows in the menu's cheapest-first order; wall shine in video_wall_order */
    for (int i = 1; i < VIDEO_SHADOW_MENU; i++) {
        video_cost_t a, b; video_cost_value(VROW_OBJECT_SHADOWS, video_shadow_order[i - 1], &a); video_cost_value(VROW_OBJECT_SHADOWS, video_shadow_order[i], &b);
        CHECK(b.cpu + (b.gpu > 0 ? b.gpu : 0) + b.vram >= a.cpu + (a.gpu > 0 ? a.gpu : 0) + a.vram);   /* the total, not each: FOGGY HILL has more CPU than HEDGEHOG (LOW), which spends VRAM */
    }
    for (int i = 1; i < VIDEO_WALL_COUNT; i++) {
        video_cost_t a, b; video_cost_value(VROW_WALL_REFLECTIONS, video_wall_order[i - 1], &a); video_cost_value(VROW_WALL_REFLECTIONS, video_wall_order[i], &b);
        CHECK(b.cpu >= a.cpu);
    }
    /* the current value goes through the stored index the menu uses */
    {
        video_t v; memset(&v, 0, sizeof(v));
        video_cost_t c;
        v.object_shadows = VIDEO_SHADOW_SOFT; CHECK(video_cost_of(&v, VROW_OBJECT_SHADOWS, &c) && c.cpu == 2 && c.gpu == 1);   /* a deprecated value reads as FOGGY HILL */
        v.reflection_environment = VIDEO_WALL_GLASS; CHECK(video_cost_of(&v, VROW_WALL_REFLECTIONS, &c) && c.cpu == 1);
        v.anti_aliasing = VIDEO_AA_2X; CHECK(video_cost_of(&v, VROW_ANTI_ALIASING, &c) && c.gpu == 4 && c.vram == 4);
        CHECK(!video_cost_of(&v, VROW_AGE, &c));
    }
    {   /* OBJECT DETAIL (HALOCFG v39): a pip set per menu value, DYNAMIC first; DYNAMIC costs MEDIUM's at most (its models are MEDIUM's, lighter while frames are slow) */
        CHECK(video_cost_values(VROW_OBJECT_DETAIL) == VIDEO_OBJECT_DETAIL_LEVELS && video_cost_values(VROW_CUTSCENE_DETAIL) == VIDEO_DETAIL_LEVELS);
        video_cost_t d, med;
        CHECK(video_cost_value(VROW_OBJECT_DETAIL, VIDEO_OBJECT_DYNAMIC, &d) && video_cost_value(VROW_OBJECT_DETAIL, VIDEO_OBJECT_BALANCED, &med));
        CHECK(d.cpu <= med.cpu && d.gpu <= med.gpu && d.vram == med.vram);
        for (int t = 0; t < VIDEO_DETAIL_LEVELS; t++) {   /* LOW .. SUPER HIGH keep their figures one value up, the same as CUTSCENE DETAIL's tiers */
            video_cost_t o, cu;
            CHECK(video_cost_value(VROW_OBJECT_DETAIL, t + 1, &o) && video_cost_value(VROW_CUTSCENE_DETAIL, t, &cu));
            CHECK(o.cpu == cu.cpu && o.gpu == cu.gpu && o.vram == cu.vram);
        }
    }
    puts("video_costs_test: ok");
    return 0;
}
