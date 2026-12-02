#include "video_costs.h"
#include <sh4zam/shz_sh4zam.h>

/* Every figure is cpu, gpu, vram (0..4, -1 none) of one STORED value of the row (the order of the arrays is the order of the stored value, as menu.h names it).
 * The source line of each block says where the numbers come from; "estimate" means no measurement exists and the figure is the ordering the row's own hint text gives
 * (little / more / most) or a count ratio. Distance rows scale a surface the distance reaches: ceil(4 * (value / largest)^2), at least 1 for any value above off. */
/* Menu text pass 2026-10-24: the README, docs/CONTROLS.md and the value notes no longer carry cost wording (the pips ARE the cost). The wording these figures were first read from ("little CPU", "frees VRAM", "a quarter less texture memory", ...) is recorded in docs/PERF_NOTES.md "Video menu text pass"; the figures and their reasons below stand. */
#define MAXV 17

typedef struct { video_row_id_t row; int count; const char *source; video_cost_t cost[MAXV]; } row_cost_t;

static const row_cost_t table[] = {
    /* RESOLUTION 320x240, 640x480, 768x480 WIDE. CPU: none (the game does the same work). GPU and VRAM follow the picture's pixels (76,800 / 307,200 / 368,640, relative to the
     * largest: round(4 * share), at least 1). SOURCE: README Video settings (320x240 "frees VRAM and fill", 768x480 "a quarter less texture memory"). */
    { VROW_RESOLUTION, 3, "README Video settings: pixel counts", { { 0, 1, 1 }, { 0, 3, 3 }, { 0, 4, 4 } } },
    /* FRAME RATE 30 CAP, UNCAPPED. UNCAPPED draws a frame every refresh (up to 60) instead of every second one: twice the frames (CPU and GPU), no memory.
     * SOURCE: README Frame rate row. */
    { VROW_FRAME_RATE, 2, "README Frame rate row: up to 60 against 30 frames a second", { { 0, 0, 0 }, { 4, 4, 0 } } },
    /* ANTI-ALIASING OFF, 2X. 2X draws every frame at twice the width (the video chip blends each pair): twice the pixels for the GPU, a double wide picture buffer.
     * SOURCE: README Anti-aliasing row ("2x graphics chip + picture VRAM"). */
    { VROW_ANTI_ALIASING, 2, "README Anti-aliasing row: twice the width", { { 0, 0, 0 }, { 0, 4, 4 } } },
    /* DRAW DISTANCE 30 .. 100 % in 5 % steps: the far clip, so the world surface (area, ceil(4 * pct^2)) that is submitted: CPU per transformed vertex and the GPU's polygons.
     * No memory. SOURCE: README Draw distance paragraph; PERF_NOTES "BSP is ~1.4-1.7 us per transformed vertex"; the area rule is an estimate. */
    { VROW_DRAW_DISTANCE, 17, "PERF_NOTES BSP per vertex cost; area rule is an estimate; both DYNAMIC values (up to 90%) are shown as the dearest step",
      { { 1, 1, 0 }, { 1, 1, 0 }, { 1, 1, 0 }, { 1, 1, 0 }, { 1, 1, 0 }, { 2, 2, 0 }, { 2, 2, 0 }, { 2, 2, 0 }, { 2, 2, 0 }, { 3, 3, 0 }, { 3, 3, 0 }, { 3, 3, 0 }, { 4, 4, 0 }, { 4, 4, 0 }, { 4, 4, 0 }, { 4, 4, 0 }, { 4, 4, 0 } } },
    /* DETAIL DISTANCE off, 3, 6, 9, 12, 16, 24 wu: each wall in range gets one more pass (README): area rule, ceil(4 * (d / 24)^2). VRAM: about 8 KB per VQ detail map
     * (docs/archive/graphics/DETAIL_MAPS.md), a few maps: 1 for any distance above off. */
    { VROW_DETAIL_DISTANCE, 7, "README Detail distance row; docs/archive/graphics/DETAIL_MAPS.md 8 KB per map; area rule is an estimate",
      { { 0, 0, 0 }, { 1, 1, 1 }, { 1, 1, 1 }, { 1, 1, 1 }, { 1, 1, 1 }, { 2, 2, 1 }, { 4, 4, 1 } } },
    /* OBJECT DISTANCE 12, 16, 24, 36, 55 wu, FAR: props, vehicles and allies drawn that far. They are sparse, so the CPU (models: 2.0-3.2 us per vertex, PERF_NOTES) follows
     * the reach linearly: ceil(4 * d / 55), FAR = 4. No GPU figure, no memory. SOURCE: README Object distance row; the linear rule is an estimate. */
    { VROW_OBJECT_DISTANCE, 6, "PERF_NOTES models 2.0-3.2 us per vertex; the linear rule is an estimate",
      { { 1, -1, 0 }, { 2, -1, 0 }, { 2, -1, 0 }, { 3, -1, 0 }, { 4, -1, 0 }, { 4, -1, 0 } } },
    /* FAR PROPS OFF, ON: ON loads the far trees' cross-quads and the hand-cut far rocks (a few cards of a 128x128 atlas, about 1800 vertices a frame at most: XFAR_VERTEX_SHARE,
     * estimate 1.5 ms on the SH-4, PERF_NOTES) and holds their VRAM and RAM for the level. A little of each: 1. */
    { VROW_FAR_PROPS, 2, "level.c XFAR_VERTEX_SHARE 1800 vertices; an estimate", { { 0, 0, 0 }, { 1, 1, 1 } } },
    /* OBJECT DETAIL LOW .. SUPER HIGH: model triangles. Per level the mean of the Chief (653 / 1134 / 1605 / 1767), the Warthog (588 / 924 / 1772 / 2798) and the first
     * person arms (990 / 1300 / 1618 / 1618) against the top level: round(4 * share) = 2, 2, 3, 4. CPU per model vertex 2.0-3.2 us (PERF_NOTES), GPU per triangle.
     * VRAM: no figure (the model textures do not change with the level, the cutscene exceptions are in the README). SOURCE: README presets table.
     * DYNAMIC (menu value 0, HALOCFG v39): MEDIUM's models, lighter only while frames are slow (level.c FRAME FAR): shown as MEDIUM, its dearest case. */
    { VROW_OBJECT_DETAIL, 6, "README presets table: triangle counts; both DYNAMIC values shown as MEDIUM (their dearest case)", { { 2, 2, -1 }, { 2, 2, -1 }, { 2, 2, -1 }, { 3, 3, -1 }, { 4, 4, -1 }, { 2, 2, -1 } } },
    /* OBJECT LIGHTING by STORED value (#282, her order 2026-11-11: the menu offers SIMPLE 1 and FULL 3; 0 FIXED SUN, 2 ROOM + LAMPS and 4 LAMPS are retired, never held
     * (menu_sanitize), their rows kept so the table stays indexed by the stored value). SIMPLE is one lightmap lookup a model ("little CPU"). FULL lights every wall vertex
     * in a lamp's radius at the BSP's 1.2-2.1 us a vertex (PERF_NOTES), no cap: the dearest row. GPU and VRAM: none (vertex colours; SIMPLE's lamp glow is baked). */
    { VROW_CUTSCENE_DETAIL, 4, "as OBJECT DETAIL's LOW .. SUPER HIGH (cutscenes only)", { { 2, 2, -1 }, { 2, 2, -1 }, { 3, 3, -1 }, { 4, 4, -1 } } },
    { VROW_OBJECT_LIGHTING, 5, "PERF_NOTES BSP per vertex; FULL has no wall cap (#282); the retired 0, 2, 4 rows as they were",
      { { 0, 0, 0 }, { 1, 0, 0 }, { 2, 0, 0 }, { 4, 0, 0 }, { 3, 0, 0 } } },   /* #437: 2 is ROOM + WEAPONS again: SIMPLE + up to 4 muzzle / 2 sword lights on the walls in reach */
    /* OBJECT SHADOWS by stored value (2026-10-25: the menu offers seven, OFF, ITALIAN, FAIRY, FOGGY HILL (LOW) (10) / (HIGH) (9), CALIBUR (13, the former CALIBUR (HIGH)), WORLD SERIES (12, the former COLOUR); the older names below describe the rows of the deprecated values, which load as those two). (1, 2, 5, 6, 7, 8, 11, 14 are never shown.) The hint text of each value gives the figure: ITALIAN 1 floor ray + one small quad each
     * (16 casters); FAIRY 6 characters, two quads each; CALIBUR (stored 7; 5 and 6, the old HEDGEHOG LOW / MED, load as it) "CPU: medium", 70-262 KB VRAM (cutscenes only, characters within 3 wu: the mesh walk of the one to three bodies in range, FAIRY's cones beyond); FOGGY HILL "CPU: medium", GPU 1: FAIRY's foot cones for the 6 nearest characters plus the blobs, up to 22 small quads a frame against 16 (2 KB, always uploaded); WORLD SERIES
     * (LOW) "CPU: high", 70-262 KB; WORLD SERIES (COLOUR) (12) as (LOW) with the floor's detail halved (GPU) and the vehicles' volumes; CALIBUR (HIGH) (13) and WORLD SERIES (HIGH) (14) add the vehicles' volumes to (LOW) ("CPU: high": a vehicle's far mesh walked, 24-1,000 vertices, only within 1 wu of its hull). 70-262 KB is the dearest memory of the row: 3. The modifier volumes' GPU
     * cost is not measured: -1. */
    { VROW_OBJECT_SHADOWS, 17, "the value hints in menu_draw.c video_row_text (CPU / GPU / KB figures)",
      { { 0, 0, 0 }, { 1, 1, 0 }, { 1, 1, 0 }, { 1, 1, 0 }, { 1, 1, 0 }, { 2, -1, 3 }, { 2, -1, 3 }, { 2, -1, 3 }, { 2, 1, 0 }, { 3, 1, 0 }, { 2, 1, 0 }, { 3, -1, 3 }, { 3, 3, 3 }, { 1, 1, 1 }, { 3, -1, 3 },
        { 1, 1, 1 }, { 1, 1, 1 } } },   /* 16 SHADOW MAP HIGH: as 13 plus a 64 x 64 depth map (8 KB of heap, cutscenes only; cost not measured); 13 SH4DOW MAP (2026-11-27; between FAIRY and ROCKFORT in the menu's cost order): one 16 x 16 mask a nearby character, up to 6 small quads, about 6 KB of VRAM; ESTIMATE, the VERBOSE row SHADOW MAP ms replaces it. 15 (YOKOSUKA) is retired and loads as 13 */
    /* WALL + GLASS SHINE by stored value: 0 OFF, 1 CHROME, 2 TINTED CHROME, 3 REAL MAP, 4 GLASS ONLY. Hints: chrome slides on metal walls "3000 verts", tinted "6000 verts",
     * real "most CPU + VRAM", glass only "little CPU". The chrome picture is the 8 KB matcap (PERF_NOTES "matcap"), one additive pass (GPU 1 glass only, 2 chrome / tinted). The
     * real maps' size is not measured (VRAM 4 from the hint: "Most CPU + VRAM"; GPU 4 an estimate). */
    { VROW_WALL_REFLECTIONS, 5, "the value hints (3000 / 6000 vertices); PERF_NOTES matcap 8 KB",
      { { 0, 0, 0 }, { 2, 2, 1 }, { 3, 2, 1 }, { 4, 4, 4 }, { 1, 1, 1 } } },
    /* REFLECTION DISTANCE 6, 9, 12, 16, 24, 32 wu: how far the wall pass reaches; area rule ceil(4 * (d / 32)^2), at least 1. No memory. */
    { VROW_REFLECTION_DISTANCE, 6, "README Reflection distance row (more CPU); area rule is an estimate",
      { { 1, 1, 0 }, { 1, 1, 0 }, { 1, 1, 0 }, { 1, 1, 0 }, { 3, 3, 0 }, { 4, 4, 0 } } },
    /* VEHICLE SHINE OFF, CHROME YOURS, REAL NEAR, REAL ALL. Hints: chrome "little CPU, no VRAM" (shares the 4000 vertex chrome allowance), real near "more CPU + VRAM", real
     * all "most CPU + VRAM". GPU follows the CPU (an estimate). */
    { VROW_VEHICLE_REFLECTIONS, 4, "the value hints (little / more / most CPU, VRAM)", { { 0, 0, 0 }, { 1, 1, 0 }, { 3, 3, 3 }, { 4, 4, 4 } } },
    /* CHARACTER SHINE OFF, LIGHT, FINE + FOES, FINEST + FOES. Hints: little CPU / more CPU / most CPU. The meshes are finer (4x, 16x): CPU only; GPU and VRAM have no figure. */
    { VROW_ARMOUR_REFLECTIONS, 4, "the value hints (little / more / most CPU)", { { 0, -1, -1 }, { 1, -1, -1 }, { 3, -1, -1 }, { 4, -1, -1 } } },
    /* PARTICLES 32, 64, 128, 256 + all emitters: live sprites. CPU and GPU by the sprite count against 256, round(4 * share), at least 1. No memory.
     * SOURCE: README presets table (32 / 64 / 128 / 256); the emitters and scorches are not weighed. */
    { VROW_PARTICLES, 4, "README presets table: sprite counts", { { 1, 1, 0 }, { 1, 1, 0 }, { 2, 2, 0 }, { 4, 4, 0 } } },
#if PVR_FX_SUBSET
    /* The On / Off effect rows (her spec 2026-11-12; #311: all five are OFF on Performance, so the preset draws no full-screen layer). Off = nothing; On by the VRAM and passes of docs/plans/FEATURE_GAPS.md
     * F-EFFECTS-CAMERA-LIGHTING (Cortana's estimates, none measured on hardware): BLOOM the 17 KB glow map and its box passes, GODRAYS the ray copies (they read the frame back: CPU 1; the 16 KB SH4FTS map is DIFFRACTION's row),
     * EYE ADAPT the frame read and one full-screen quad, VIGNETTE one mesh of quads, GRAIN the 8 KB tile and one full-screen quad. VRAM 1 = under 20 KB (the 8 KB matcap is 1 too); AICA 0. */
    { VROW_BLOOM_ON, 2, "F-EFFECTS-CAMERA-LIGHTING: 17 KB glow map, box passes; an estimate", { { 0, 0, 0 }, { 1, 2, 1 } } },
    { VROW_GODRAYS_ON, 2, "F-EFFECTS-CAMERA-LIGHTING: ray copies and the frame read; an estimate", { { 0, 0, 0 }, { 1, 2, 0 } } },
    { VROW_EYE_ADAPT, 2, "F-EFFECTS-CAMERA-LIGHTING: frame read, one full-screen quad; an estimate", { { 0, 0, 0 }, { 1, 1, 0 } } },
    { VROW_FX_VIG, 2, "F-EFFECTS-CAMERA-LIGHTING: one mesh of quads; an estimate", { { 0, 0, 0 }, { 0, 1, 0 } } },
    { VROW_FX_GRAIN, 2, "F-EFFECTS-CAMERA-LIGHTING: 8 KB tile, one full-screen quad; an estimate", { { 0, 0, 0 }, { 0, 1, 1 } } },
    /* DIFFRACTION (her spec 2026-11-20): the SH4FTS pass at 0.65 with GODRAYS on: its 16 KB shade map and one more pass over the frame. An estimate, none measured.
     * (her spec 2026-11-20: the SH4FTS map is counted here only, not in the GODRAYS row). */
    { VROW_DIFFRACTION, 2, "F-EFFECTS-CAMERA-LIGHTING: SH4FTS 16 KB shade map, one pass; an estimate", { { 0, 0, 0 }, { 0, 1, 1 } } },
    /* NORMAL MAPS (her spec 2026-11-20, F-TORCH-BUMP-B40): b40 only, at most 240 KB of VRAM there (NOT measured, the fit ladder pays it); 0 on every other map. Scale 3 is the Lead's call. */
    { VROW_NORMAL_MAPS, 2, "F-TORCH-BUMP-B40: at most 240 KB on b40 only; not measured", { { 0, 0, 0 }, { 0, 0, 3 } } },
#endif
};

static const row_cost_t *find(video_row_id_t row) {
    for (unsigned i = 0; i < sizeof(table) / sizeof(table[0]); i++) if (table[i].row == row) return &table[i];
    return NULL;
}

/* The curve (ms into the loop): 0 - 1500 LOW up to MID, 1500 - 3000 hold MID, 3000 - 4300 up to HIGH, 4300 - 4600 hold HIGH, 4600 - 7000 back down to LOW; each ramp a smoothstep (sine-like
 * ease), so the pips fill and unfill one at a time with no jump. */
static float vip_smooth(float x) { x = shz_saturatef(x); return shz_smoothstepf(x, 0.0f, 1.0f); }
int pip_level_dynamic(uint32_t t_ms, int max_pips) {
    if (max_pips <= 0) return 0;
    const uint32_t t = t_ms % VIP_DYNAMIC_PERIOD_MS;
    float f;
    if (t < 1500u) f = 0.5f * vip_smooth((float)t / 1500.0f);
    else if (t < 3000u) f = 0.5f;
    else if (t < 4300u) f = 0.5f + 0.5f * vip_smooth((float)(t - 3000u) / 1300.0f);
    else if (t < 4600u) f = 1.0f;
    else f = 1.0f - vip_smooth((float)(t - 4600u) / 2400.0f);
    int level = (int)(f * (float)max_pips + 0.5f);
    return level < 0 ? 0 : level > max_pips ? max_pips : level;
}

int video_cost_values(video_row_id_t row) { const row_cost_t *r = find(row); return r ? r->count : 0; }

int video_cost_value(video_row_id_t row, int value, video_cost_t *cost) {
    const row_cost_t *r = find(row);
    if (!r || value < 0 || value >= r->count) return 0;
    *cost = r->cost[value];
    return 1;
}

const char *video_cost_source(video_row_id_t row) { const row_cost_t *r = find(row); return r ? r->source : ""; }

int video_cost_of(const video_t *v, video_row_id_t row, video_cost_t *cost) {
    int value;
    switch (row) {
        case VROW_RESOLUTION: value = video_res_effective(v); break;   /* #199: what the level runs (320x240 with REC ROOM) */
        case VROW_FRAME_RATE: value = v->frame_rate; break;
        case VROW_ANTI_ALIASING: value = video_aa_on(v); break;   /* #199: what the level runs (0 with AERIALS, at 768x480) */
        case VROW_DRAW_DISTANCE: value = v->draw_distance; break;
        case VROW_DETAIL_DISTANCE: value = v->detail_distance; break;
        case VROW_OBJECT_DISTANCE: value = v->object_distance; break;
        case VROW_FAR_PROPS: value = v->far_props != 0; break;
        case VROW_OBJECT_DETAIL: value = v->object_detail; break;
        case VROW_CUTSCENE_DETAIL: value = v->cutscene_detail; break;
        case VROW_OBJECT_LIGHTING: value = v->object_lighting; break;
        case VROW_OBJECT_SHADOWS: value = v->object_shadows >= 0 && v->object_shadows < VIDEO_SHADOW_COUNT ? video_shadow_kept[v->object_shadows] : 0; break;   /* a deprecated value reads as its replacement */
        case VROW_WALL_REFLECTIONS: value = v->reflection_environment; break;
        case VROW_REFLECTION_DISTANCE: value = v->reflection_distance; break;
        case VROW_VEHICLE_REFLECTIONS: value = v->reflection_vehicles; break;
        case VROW_ARMOUR_REFLECTIONS: value = v->reflection_armour; break;
        case VROW_PARTICLES: value = v->particles; break;
#if PVR_FX_SUBSET
        case VROW_BLOOM_ON: value = v->fx_bloom_on == 1; break;   /* -1 (a save without it) is settled by settings_unpack before any row is drawn */
        case VROW_GODRAYS_ON: value = v->fx_rays_on == 1; break;
        case VROW_EYE_ADAPT: value = v->eye_adapt == 1; break;
        case VROW_FX_VIG: value = v->fx_vig != 0; break;
        case VROW_FX_GRAIN: value = v->fx_grain != 0; break;
        case VROW_DIFFRACTION: value = v->fx_rays_on == 1 && v->fx_diffraction == 1; break;   /* her spec 2026-11-20: only with GODRAYS */
        case VROW_NORMAL_MAPS: value = v->fx_normal == 1; break;
#endif
        default: return 0;
    }
    return video_cost_value(row, value, cost);
}

int video_cost_animate(const video_t *v, video_row_id_t row, uint32_t now_ms, video_cost_t *cost) {
    if (!video_cost_of(v, row, cost)) return 0;
    const int dynamic = (row == VROW_DRAW_DISTANCE && video_draw_dynamic(v->draw_distance)) || (row == VROW_OBJECT_DETAIL && video_object_dynamic(v->object_detail));
    if (dynamic) {   /* the worst case the table holds is the peak of the loop; a resource with no figure (-1) and the VRAM stay as they are */
        if (cost->cpu > 0) cost->cpu = (int8_t)pip_level_dynamic(now_ms, cost->cpu);
        if (cost->gpu > 0) cost->gpu = (int8_t)pip_level_dynamic(now_ms, cost->gpu);
    }
    return 1;
}
