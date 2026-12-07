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
    CHECK(listed == 12 + (PVR_FX_SUBSET ? 4 : 0));   /* the rows with a figure (ANTI-ALIASING left the tabs with #510/#511, 2026-12-07; #307: the SHINE rows left the menu; OBJECT LIGHTING is back, #437; BLOOM, GODRAYS, VIGNETTE, GRAIN are On / Off rows (EYE ADAPT's figure left with #218, 2026-12-02) of the SH4DER subset); QUALITY, SCREEN SHAPE, HUD MARGIN, RESTORE DEFAULTS, CHEST MOTION, FLASHLIGHT, FLASHLIGHT SENSITIVITY, ARMOUR DETAIL, BRIGHTNESS, CONTRAST, FOV have none */
    { video_cost_t c; CHECK(!video_cost_value(VROW_AGE, 0, &c) && !video_cost_value(VROW_QUALITY, 0, &c) && !video_cost_value(VROW_FLASHLIGHT, 0, &c)); }

#if PVR_FX_SUBSET
    {   /* the On / Off effect rows: Off costs nothing, On costs something, and PERFORMANCE holds every one Off (#311: no full-screen layer, so no pip) */
        static const video_row_id_t fx[] = { VROW_BLOOM_ON, VROW_GODRAYS_ON, VROW_FX_VIG, VROW_FX_GRAIN };
        video_t perf; memset(&perf, 0, sizeof perf); video_apply_preset(&perf, VIDEO_PRESET_PERFORMANCE);
        for (unsigned k = 0; k < sizeof(fx) / sizeof(fx[0]); k++) {
            video_cost_t off, on, now;
            CHECK(video_cost_values(fx[k]) == 2 && video_cost_value(fx[k], 0, &off) && video_cost_value(fx[k], 1, &on));
            CHECK(off.cpu == 0 && off.gpu == 0 && off.vram == 0);
            CHECK(on.cpu + on.gpu + on.vram > 0 && on.cpu <= 4 && on.vram <= 1);   /* the maps are 8 - 17 KB: VRAM 1 */
            CHECK(video_cost_of(&perf, fx[k], &now) && now.cpu == 0 && now.gpu == 0 && now.vram == 0);
        }
        video_t on = perf; on.fx_bloom_on = 1; on.fx_vig = 1;
        { video_cost_t c; CHECK(video_cost_of(&on, VROW_BLOOM_ON, &c) && c.gpu == 2 && video_cost_of(&on, VROW_FX_VIG, &c) && c.gpu == 1 && video_cost_of(&on, VROW_GODRAYS_ON, &c) && c.gpu == 0); }
    }
#endif
    /* the distance rows are their area rule */
    for (int i = 0; i < VIDEO_DRAW_COUNT; i++) {
        video_cost_t c; CHECK(video_cost_value(VROW_DRAW_DISTANCE, i, &c));
        const double pct = 30.0 + 5.0 * i;
        CHECK(c.cpu == ceil_area(pct, 100.0) && c.gpu == c.cpu && c.vram == 0);
    }
    for (int i = 1; i < VIDEO_DETAIL_DISTANCE_COUNT; i++) {
        video_cost_t c; CHECK(video_cost_value(VROW_DETAIL_DISTANCE, i, &c));
        CHECK(c.cpu == ceil_area(video_detail_distance[i], 24.0) && c.gpu == c.cpu && c.vram == 1);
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
    /* the ordered rows never get cheaper going up the menu's order (the stored order of every row but the shadows and the wall shine, which the menu steps differently, and
     * OBJECT DETAIL and OBJECT LIGHTING, checked in their own order below) */
    static const video_row_id_t ordered[] = { VROW_RESOLUTION, VROW_FRAME_RATE, VROW_ANTI_ALIASING, VROW_DRAW_DISTANCE, VROW_DETAIL_DISTANCE, VROW_OBJECT_DISTANCE, VROW_FAR_PROPS,
                                              VROW_CUTSCENE_DETAIL, VROW_REFLECTION_DISTANCE, VROW_VEHICLE_REFLECTIONS, VROW_ARMOUR_REFLECTIONS, VROW_PARTICLES };
    for (unsigned k = 0; k < sizeof(ordered) / sizeof(ordered[0]); k++)
        for (int v = 1; v < video_cost_values(ordered[k]); v++) {
            video_cost_t a, b; video_cost_value(ordered[k], v - 1, &a); video_cost_value(ordered[k], v, &b);
            CHECK(b.cpu >= a.cpu && b.gpu >= a.gpu && b.vram >= a.vram);
        }
    for (int i = 1; i < VIDEO_LIGHTING_MENU; i++) {   /* OBJECT LIGHTING in the menu's order (video_lighting_order: SIMPLE, FULL; #282) */
        video_cost_t a, b; video_cost_value(VROW_OBJECT_LIGHTING, video_lighting_order[i - 1], &a); video_cost_value(VROW_OBJECT_LIGHTING, video_lighting_order[i], &b);
        CHECK(b.cpu >= a.cpu && b.gpu >= a.gpu && b.vram >= a.vram);
    }
    for (int i = 1; i < VIDEO_OBJECT_MENU; i++) {   /* OBJECT DETAIL in the menu's order (video_object_order: DYNAMIC, LOW since her rule 2026-11-15) */
        video_cost_t a, b; video_cost_value(VROW_OBJECT_DETAIL, video_object_order[i - 1], &a); video_cost_value(VROW_OBJECT_DETAIL, video_object_order[i], &b);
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
        /* ANTI-ALIASING left the menu (#510/#511, 2026-12-07): no cost row to read */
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
    {   /* DYNAMIC rows animate (her ask 2026-10-29): LOW, up to MID, hold, up to HIGH, back to LOW, looping; pip_level_dynamic is pure */
        const uint32_t P = VIP_DYNAMIC_PERIOD_MS;
        CHECK(P >= 6000u && P <= 8000u);                                       /* about 6-8 s a loop */
        CHECK(pip_level_dynamic(0, 4) == 0);                                    /* low at t = 0 */
        CHECK(pip_level_dynamic(P, 4) == 0 && pip_level_dynamic(P * 3, 4) == 0);   /* the loop returns to low */
        CHECK(pip_level_dynamic(1000, 0) == 0 && pip_level_dynamic(1000, -3) == 0);
        int peak = 0, plateau_ms = 0, prev = 0, first_high = -1, last_high = -1;
        for (uint32_t t = 0; t < P; t++) {
            for (int mp = 1; mp <= 4; mp++) { const int v = pip_level_dynamic(t, mp); CHECK(v >= 0 && v <= mp); }   /* bounded */
            const int v = pip_level_dynamic(t, 4);
            CHECK(v - prev <= 1 && prev - v <= 1);                                 /* the pips fill and unfill one at a time */
            if (v > peak) peak = v;
            if (v == 2 && t >= 1500u && t < 3000u) plateau_ms++;
            if (v == 4) { if (first_high < 0) first_high = (int)t; last_high = (int)t; }
            prev = v;
        }
        CHECK(peak == 4);                                                       /* the peak is HIGH */
        CHECK(plateau_ms == 1500);                                              /* the MID hold lasts 1.5 s */
        CHECK(pip_level_dynamic(2250, 4) == 2 && pip_level_dynamic(2250, 2) == 1);   /* mid is half of the row's own maximum */
        for (uint32_t t = 1; t <= 4300u; t++) CHECK(pip_level_dynamic(t, 4) >= pip_level_dynamic(t - 1, 4));      /* monotone up */
        for (uint32_t t = 4601; t < P; t++) CHECK(pip_level_dynamic(t, 4) <= pip_level_dynamic(t - 1, 4));         /* monotone down */
        CHECK(first_high >= 3000 && last_high < 5300);   /* HIGH holds through the peak and its first ease down */
        /* video_cost_animate: only a DYNAMIC DRAW DISTANCE / OBJECT DETAIL moves, CPU and GPU, VRAM and every other row static */
        video_t v; menu_t m; menu_init(&m); v = m.video;
        video_cost_t fixed, anim;
        v.draw_distance = VIDEO_DRAW_DYNAMIC;
        CHECK(video_cost_of(&v, VROW_DRAW_DISTANCE, &fixed) && fixed.cpu == 4 && fixed.gpu == 4);   /* the table's worst case = the peak */
        CHECK(video_cost_animate(&v, VROW_DRAW_DISTANCE, 0, &anim) && anim.cpu == 0 && anim.gpu == 0 && anim.vram == fixed.vram);
        CHECK(video_cost_animate(&v, VROW_DRAW_DISTANCE, 2250, &anim) && anim.cpu == 2 && anim.gpu == 2);
        CHECK(video_cost_animate(&v, VROW_DRAW_DISTANCE, 4400, &anim) && anim.cpu == 4 && anim.gpu == 4);
        v.draw_distance = 3;   /* a fixed value: static at every time */
        CHECK(video_cost_of(&v, VROW_DRAW_DISTANCE, &fixed));
        for (uint32_t t = 0; t < P; t += 333) { CHECK(video_cost_animate(&v, VROW_DRAW_DISTANCE, t, &anim) && anim.cpu == fixed.cpu && anim.gpu == fixed.gpu && anim.vram == fixed.vram); }
        v.object_detail = VIDEO_OBJECT_DYNAMIC;
        if (video_cost_of(&v, VROW_OBJECT_DETAIL, &fixed) && fixed.cpu > 0) { CHECK(video_cost_animate(&v, VROW_OBJECT_DETAIL, 0, &anim) && anim.cpu == 0); }
        v.particles = 2;   /* another row: static */
        CHECK(video_cost_of(&v, VROW_PARTICLES, &fixed));
        CHECK(video_cost_animate(&v, VROW_PARTICLES, 1234, &anim) && anim.cpu == fixed.cpu && anim.gpu == fixed.gpu);
    }
    return 0;
}
