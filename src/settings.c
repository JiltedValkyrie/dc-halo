#include "settings.h"
#include "lang.h"
#include <stdlib.h>
#include <string.h>
#include "theatre.h"
#include "video_grade.h"   /* VIDEO BRIGHTNESS / CONTRAST: the step range (plain header) */

#define VERSION 44   /* v44 (her spec 2026-11-20): FIDELITY is a preset again (active: Performance, Balanced, Fidelity); EFFECTS NORMAL MAPS and DIFFRACTION in byte 363 bits 4-5; SH4DER EYE, SH4FTS and BOX at OFF (hidden defaults). Every save before it is dropped: SETTINGS_GENERATION 3 (settings.h), so the defaults load and only the unlocks, RECORDINGS and the MULTIPLAYER name carry over. An older build refuses a v44 save.
                      * v43 (her picks 2026-11-02, F-PRESETS-V43): new presets (menu.c video_presets; the v42 rows are v42_presets), DRAW DISTANCE value DYNAMIC (byte 304 = 102; 101 is now
                      * DYNAMIC (STRONG), the v39-42 DYNAMIC), OBJECT DETAIL value 5 = DYNAMIC (0 is now DYNAMIC (STRONG)), WATER RIPPLES a QUALITY knob, byte 327 bit 2 the
                      * EXPERIENCE question. A v42 (or older) save that is exactly a v42 preset (WATER RIPPLES not compared) takes the v43 preset, its WATER RIPPLES and, when the lens was
                      * the preset's, its FOV; any other mix keeps every value (old DYNAMIC values read STRONG, what they did). AGE is the default 30 again (2026-11-04): a saved AGE is read as saved, none is changed on load. Older saves count the
                      * EXPERIENCE question as answered. An older build refuses a v43 save.
                      * v42 (F-THEME-DOSSIER, 2026-11-02): byte 327 bit 0 theme, bit 1 theme asked; read by version, a v41 test save has GRASS there. Below v42: FEET FIRST, no question.
                      * v41 (user 2026-11-01): WATER RIPPLES in byte 326 (the blob grows to 327 bytes, 329 in the SHADERS_TEST image with GRASS and SNOW; still one VMU block); an older save loads OFF. An older build refuses a v41 save.
                      * v40 (user 2026-10-29): FAR PROPS ON once. Bytes unchanged. A v39 save held FAR PROPS (byte 319 bit 1) when every preset had it OFF, so a save of v39 or older
                      * loads with FAR PROPS ON (the default, all four presets) and every other option kept; set before the "was this save a preset" steps, so a v39 preset save stays
                      * that preset. Only a v40 save's bit is read (settings_unpack). An older build refuses a v40 save (newer version) and keeps its defaults.
                      * v39 (user 2026-10-28): DRAW DISTANCE value DYNAMIC (byte 304 = 101; see draw_byte), the Balanced, Fidelity and Xtreme presets use it. Bytes unchanged. A save of v38 or older that is exactly Balanced, Fidelity or Xtreme with 90% takes DYNAMIC (settings_unpack); any other 90% is a choice and stays. An older build reads 101 as past the last step and clamps it to 100%.
                      * Also v39 (user 2026-10-28): OBJECT DETAIL (byte 305) gains DYNAMIC as value 0 (menu.h VIDEO_OBJECT_*: the Balanced tier + level.c FRAME FAR); LOW / MEDIUM / HIGH /
                      * SUPER HIGH move from 0..3 to 1..4. settings_unpack reads a v38-or-older byte N as N + 1 before every older step (those steps and the v9 table compare new values),
                      * saved_preset_match reads an explicit MEDIUM as the Balanced preset's DYNAMIC, and once: a save that is exactly the old Balanced preset takes DYNAMIC; any hand-picked
                      * value keeps its meaning (old N -> N + 1). CUTSCENE DETAIL keeps the tiers 0..3.
                      * (2026-10-25, no version step, bytes unchanged: the OBJECT SHADOWS menu lost CALIBUR (LOW) and the WORLD SERIES (LOW) / (HIGH) values; a saved 5, 6, 7 reads CALIBUR (13, the former CALIBUR (HIGH)) and 11, 14 read WORLD SERIES (12, the former COLOUR) through menu.c video_shadow_kept, which menu_sanitize applies on every load, so no save can hold a removed value and an older build reads the stored byte as the value it always was.)
                      * (2026-10-23, no version step: a save whose CLASSIC map is still exactly the old default, face buttons looking and the D-pad the action diamond, loads the swapped default; a remapped one is kept, see settings_unpack.)
                      * v38 (user 2026-10-22; v36 was reserved for it, 47's Balanced took v37): AGE 0..99 (0 = OFF) in its own byte 320 (the blob grows from 320 to 321 bytes: a VMU file is 512 byte
                      * blocks, so it stays one block); it replaces v35's CHEST MOTION OFF / NORMAL / HIGH (bits 1-2 of byte 319): v35-37 OFF -> 0, NORMAL -> 30 (the default), HIGH -> 99;
                      * a v30-34 ON -> 30, OFF -> 0; older saves 30. Bits 1-2 of byte 319 are no longer written.
                      * v37 (user 2026-10-22): BALANCED = OBJECT DISTANCE 16 wu (was 24), OBJECT SHADOWS FAIRY (was FOGGY HILL), REFLECTION DISTANCE 12 wu (was 24); every other knob unchanged.
                      * A save that is EXACTLY the old Balanced (all three old values, every other QUALITY knob equal) loads as the new Balanced; any other mix keeps its values (reads CUSTOM
                      * as before). Bytes unchanged. (v38 is the AGE byte.)
                      * v35 (user 2026-10-22): CHEST MOTION OFF / NORMAL / HIGH in bits 1-2 of byte 319 (ARMOUR DETAIL bit 0, FRAME RATE bit 7); a v30-34 ON
                      * (bit 1) reads HIGH, OFF reads OFF; before v30 HIGH (not a QUALITY knob: no preset changes).
                      * v34 (user 2026-10-22): FRAME RATE, bit 7 of byte 319 (0 = 30 CAP, 1 = UNCAPPED); every older save has the bit clear and loads as 30 CAP, which is also what an older build
                      * should read: the default is the 30 CAP for everyone (the game was free-running before, vblank-limited to 60), no migration step. (v33 was set aside for the chest motion rows, which landed as v35.)
                      * v32 (user 2026-10-22): SCREEN SHAPE in byte 11 (VIDEO_SHAPE_*: 0 4:3, 1 16:10, 2 16:9; before it 0 off, 1 on): an older save with the byte set loads as 16:9, a clear byte as 4:3. Byte 12 may now
                      * hold 2 = EXPERIMENTAL 768x480 (VIDEO_RES_WIDE; menu_sanitize turns 2X anti-aliasing off and 4:3 into 16:10 with it).
                      * v31 (user 2026-10-22): OBJECT SHADOWS renamed (ITALIAN, FAIRY, HEDGEHOG (LOW) / (MED) / (HIGH), FOGGY HILL, WORLD SERIES); 4 / 8 blobs and
                      * 16 + SOFT / FULL LIMBS deprecated (menu.h video_shadow_kept: ITALIAN / FOGGY HILL); Performance FOGGY HILL (was 16 + SOFT LIMBS: old_preset_values); bytes unchanged.
                      * v30 (user 2026-10-22): CHEST MOTION, bit 1 of byte 319 (ARMOUR DETAIL's byte: bit 0); a v19-29 save has the bit clear and reads ON (the option is not a QUALITY knob: no preset
                      * changes). v29 (user 2026-10-21): OBJECT SHADOWS Performance 16 + SOFT LIMBS (was OFF), Balanced / Fidelity / Xtreme 16 + LIGHT LIMBS (were 16 + SOFT LIMBS,
                      * 8 VOLUME, 16 VOLUME; old_preset_values, shadows28); bytes unchanged.
                      * v28 (user 2026-10-21): Balanced = draw 40%, detail 16 wu, bump 3 wu, objects 24 wu, 16 + SOFT LIMBS, reflections 24 wu, FULL ARMOUR
                      * (was 60% / 6 / 6 / 36 / 8 blobs / 9 / FINE VISOR: old_preset_values); bytes unchanged.
                      * v27: DRAW DISTANCE 30-100% (byte 304 the percent, as before, now from 30); presets 50 / 60 / 75 / 90% (were 60 / 80 / 100 / 100: old_preset_values).
                      * v26: OBJECT LIGHTING value 3 = ROOM + ALL LAMPS (LIGHTS_FULL, the Xtreme preset's; a v22-25 Xtreme save stored LIGHTS, bytes unchanged;
                      * old_preset_values). v25: presets cheapest -> most expensive (Performance AA OFF + detail 3 wu; Balanced GLASS ONLY (WALL value 4, new), 8 blobs, reflection distance 9 wu; Fidelity bump 12 wu, vehicles REAL NEAR); bytes unchanged. v24: OBJECT SHADOWS 4 / 8 / 16 VOLUME (indices 5 / 6 / 7; Balanced 4 VOLUME, Fidelity 8 VOLUME; v23 index 5 = 16 VOLUME becomes 7). v23: OBJECT SHADOWS value 5 = 16 VOLUME (the Xtreme preset's; a v20-22 Xtreme save stored 16 CAST, bytes unchanged; old_preset_values).
                      * v22: OBJECT LIGHTING value 2 = LIGHTMAP + LIGHTS (the Fidelity / Xtreme presets'; a v21 save stored LIGHTMAP, bytes unchanged).
                      * v21: PARTICLES value 3 = XTREME (the Xtreme preset's: attachment emitters at OpenCE counts; a v20 Xtreme save stored 2 = 128, bytes unchanged).
                      * v20: OBJECT SHADOWS value 4 = 16 CAST (the Fidelity / Xtreme presets'; a v19 Fidelity or Xtreme save stored 3, bytes unchanged). v19: byte 319 ARMOUR DETAIL (the Chief's detail map, on / off). v18: bytes 313-314 the VMU screens, a nibble per VMU (port A first). v17: Performance WALL / VEHICLE REFLECTIONS are OFF, Balanced walls BASIC again (bytes unchanged). v16: Balanced walls were MEDIUM. v15: OBJECT DETAIL 3 = XTREME, the Xtreme preset's (bytes unchanged). v14: byte 318 the OBJECT DISTANCE index.
                      * v13: Balanced detail maps and bump maps are 6 wu (bytes unchanged) */
/* bindings: from byte 16, every scheme, every action, both slots, 16 bit ids, then two chord modifiers per scheme */
/* CLASSIC + MOUSE (SCHEME_CLASSIC_MOUSE, b8) has a FIXED layout: it is not in this table. The save is one VMU block (128 B header + 370 of 512), 14 B are free, a scheme needs 76. */
#define BINDINGS_END (16 + CONTROLS_SCHEMES_LEGACY * ACT_SAVED * CONTROLS_SLOTS * 2 + CONTROLS_SCHEMES_LEGACY * 2 * 2)   /* ACT_SAVED: the table's actions since v2; #276 FLASHLIGHT sits at SETTINGS_SIZE_FLASH_KEYS */
_Static_assert(SETTINGS_SIZE_FLASH_KEYS + CONTROLS_SCHEMES_LEGACY * CONTROLS_SLOTS * 2 == SETTINGS_SIZE_GRADE && SETTINGS_SIZE_GRADE + 2 == SETTINGS_SIZE_FX && SETTINGS_SIZE_FX + 1 == SETTINGS_SIZE_LANG && SETTINGS_SIZE_LANG + 1 == SETTINGS_SIZE_SUBS && SETTINGS_SIZE_SUBS + 1 == SETTINGS_SIZE_ROD && SETTINGS_SIZE_ROD + 4 == SETTINGS_SIZE_TEXFILTER && SETTINGS_SIZE_TEXFILTER + 1 == SETTINGS_SIZE && ACT_SAVED + 1 == ACT_COUNT, "#276 the flashlight bindings, then the two VIDEO BRIGHTNESS / CONTRAST bytes, fill the blob's tail");
#define VIDEO_MORE_AT 304   /* v3 five options; v5 bump (F-BUMP-REMOVE 2026-11-05: byte 309 is read, clamped and written back; no menu row and no preset match, only the a10 monitors screen reads it (level.c bump_screen_far)); v6 reflection quality, selected target, and three target enables; v7 object lighting, shadows; v8 reflection distance;
                               * v9: bytes 6-8 the environment / vehicle / armour reflection levels (6-10 were quality, target, three toggles) */
_Static_assert(BINDINGS_END <= VIDEO_MORE_AT, "bindings overlap the version 3 video options");
_Static_assert(VIDEO_MORE_AT + 16 <= SETTINGS_SIZE, "video options past the blob");
#define OLD_RES_DEFAULT 3   /* versions 1-2: 66% was the default resolution (before pipelined RTT) */
#define OLD_RES_FULL 5      /* versions 1-3: index 5 was 100%; 0-4 were the render-to-texture scales, now the 320x240 video mode */

/* Byte 304, DRAW DISTANCE: the percent, 30 (v27; 50 before) to 100 in steps of 5. Saves before the 5% steps held the index of 60 / 80 / 100% (0, 1, 2),
 * which no percent can be, so either reads without a version step. Anything else reads past the last step (menu_sanitize clamps it). */
static uint8_t draw_byte(int index) {
    if (index == VIDEO_DRAW_DYNAMIC_STRONG) return 101;   /* v39: past 100%, which no percent can be */
    if (index == VIDEO_DRAW_DYNAMIC) return 102;   /* v43 */
    return (uint8_t)(VIDEO_DRAW_PERCENT_MIN + 5 * index);
}

static int draw_index(uint8_t b) {
    if (b <= 2) return VIDEO_DRAW_60 + 4 * b;   /* 60 / 80 / 100% */
    if (b >= VIDEO_DRAW_PERCENT_MIN && b <= 100) return VIDEO_DRAW_INDEX(b);
    if (b == 101) return VIDEO_DRAW_DYNAMIC_STRONG;
    if (b == 102) return VIDEO_DRAW_DYNAMIC;
    return VIDEO_DRAW_VALUES;
}

#define video_presets video_preset_rows   /* #333: settings_unpack's steps read the rows before #333 (menu.c video_presets_saved) */

/* The presets as HALOCFG v42 stored them (WATER RIPPLES was no QUALITY knob: its column is not read). v43_values reads each v42 preset value as the v43 one, so a save older than
 * v43 that was a preset is still that preset for every older step (match_v42) and for the v43 step at the end of settings_unpack. */
/* Balanced's OBJECT SHADOWS is the literal ROCKFORT LOW (VIDEO_SHADOW_FOGGY_HILL), never VIDEO_SHADOW_DEFAULT (2026-12-02, F-SHADOW-MAP-REMOVE): a history row must hold a value menu_sanitize keeps (settings_unpack runs it before the preset steps), or no old save can match it; it is also what that version stored */
static const video_preset_t v42_presets[VIDEO_PRESETS] = {
    { VIDEO_RES_DEFAULT, VIDEO_DRAW_PERFORMANCE, VIDEO_OBJECT_PERFORMANCE, 0, 0, 1, 0, VIDEO_REFL_OFF, VIDEO_REFL_OFF, VIDEO_REFL_BASIC, VIDEO_LIGHTING_SIMPLE, VIDEO_SHADOW_FAIRY, 0, VIDEO_AA_OFF, 1, 0, VIDEO_VEH_PERFORMANCE, VIDEO_CUT_DEFAULT, 1, 0, 1, 0 PVR_FX_PRESET(0) },
    { VIDEO_RES_DEFAULT, VIDEO_DRAW_DYNAMIC_STRONG, VIDEO_OBJECT_DYNAMIC_STRONG, VIDEO_PARTICLE_DEFAULT, 1, VIDEO_DETAIL_DISTANCE_DEFAULT, VIDEO_BUMP_DISTANCE_DEFAULT,
      VIDEO_WALL_GLASS, VIDEO_REFL_BASIC, VIDEO_REFL_FULL, VIDEO_LIGHTING_DEFAULT, VIDEO_SHADOW_FOGGY_HILL, VIDEO_REFLECTION_DISTANCE_DEFAULT, VIDEO_AA_2X, VIDEO_OBJECT_DISTANCE_DEFAULT, 1, VIDEO_VEH_DEFAULT, VIDEO_CUT_DEFAULT, 1, 0, 1, 1 PVR_FX_PRESET(0) },
    { VIDEO_RES_DEFAULT, VIDEO_DRAW_INDEX(90), VIDEO_OBJECT_DYNAMIC_STRONG, 2, 1, 5, 4, VIDEO_REFL_FULL, VIDEO_REFL_MEDIUM, VIDEO_REFL_FULL, VIDEO_LIGHTING_LIGHTS, VIDEO_SHADOW_FOGGY_HILL_HIGH, 3, VIDEO_AA_2X, 4, 1, VIDEO_VEH_FIDELITY, 2, 1, 0, 1, 1 PVR_FX_PRESET(0) },
    { 0, VIDEO_DRAW_XTREME, VIDEO_OBJECT_XTREME, VIDEO_PARTICLE_XTREME, 1, 6, 6, VIDEO_REFL_FULL, VIDEO_REFL_FULL, VIDEO_REFL_FULL, VIDEO_LIGHTING_LIGHTS_FULL, VIDEO_SHADOW_FOGGY_HILL_HIGH, 4, VIDEO_AA_2X, VIDEO_OBJECT_DISTANCE_FAR, 1, VIDEO_VEH_XTREME, 3, 1, 0, 1, 1 PVR_FX_PRESET(0) },
};
static inline int v42_preset_fov(int preset) { return preset < 2 ? 60 : 70; }
static int migrate_v42;   /* settings_unpack: the save is older than v43 */
#define SETTINGS_LIGHTING_CHOSEN 0x80u   /* bit 7 of the lighting byte (VIDEO_MORE_AT + 11): written by this build, the value is the player's */
static int lighting_marked;   /* #437 (her order 2026-11-18: OBJECT LIGHTING is a row again): the saved lighting byte carries bit 7 when it was written by this build; a save without it holds the preset's value, as the saves of the no row days did (video_lighting_from_preset) */

/* Preset p's v42 values read as its v43 ones (the fields v43 moved); WATER RIPPLES becomes the wildcard (no preset held it before v43) */
static void v43_values(video_t *w, int p) {
    const video_preset_t *o = &v42_presets[p], *n = &video_presets[p];
#define V43(f) if (w->f == o->f) w->f = n->f
    V43(draw_distance); V43(object_detail); V43(flash_objects); V43(detail_distance); V43(bump_distance); V43(reflection_environment); V43(reflection_distance); V43(object_distance);
#undef V43
    w->shader_water = VIDEO_WATER_ANY;
}

/* video_preset_match for a save older than v43: also a v42 preset (v43_values) */
static int match_v42(const video_t *v, int ignore_res) {
    const int p = video_preset_match(v, ignore_res);
    if (p != VIDEO_PRESET_CUSTOM || !migrate_v42) return p;
    for (int i = 0; i < VIDEO_PRESETS; i++) {
        video_t w = *v;
        v43_values(&w, i);
        if (video_preset_match(&w, ignore_res) == i) return i;
    }
    return VIDEO_PRESET_CUSTOM;
}

/* Before CUTSCENE DETAIL existed, preset matching must also recognize the
 * previous draw distances while the other settings migrations run. */
/* The OBJECT DETAIL each preset stored through v38 (all three upper presets had 90% draw distance): Performance LOW, Balanced MEDIUM, Fidelity HIGH, Xtreme SUPER HIGH. */
static const uint8_t v38_object[VIDEO_PRESETS] = { VIDEO_OBJECT_PERFORMANCE, VIDEO_OBJECT_BALANCED, VIDEO_OBJECT_FIDELITY, VIDEO_OBJECT_XTREME };
static int saved_preset_match(const video_t *v, int ignore_res) {
    int p = match_v42(v, ignore_res);
    if (p == VIDEO_PRESET_CUSTOM) {   /* v39: a v38 Balanced, Fidelity or Xtreme (draw 90%, OBJECT DETAIL MEDIUM / HIGH / SUPER HIGH) is still that preset for the older steps */
        for (int i = VIDEO_PRESET_DEFAULT; i < VIDEO_PRESETS; i++) {
            if ((v->draw_distance != VIDEO_DRAW_INDEX(90) && v->draw_distance != video_presets[i].draw_distance) || v->object_detail != v38_object[i]) continue;   /* the draw distance may already be today's */
            video_t w = *v;
            w.draw_distance = video_presets[i].draw_distance;
            w.object_detail = video_presets[i].object_detail;
            if (match_v42(&w, ignore_res) == i) return i;
        }
    }
    if (p != VIDEO_PRESET_CUSTOM || v->cutscene_detail != VIDEO_CUT_ANY) return p;
    static const int old_draw[VIDEO_PRESETS] = { 30, 40, 75, 90 };
    for (int i = 0; i < VIDEO_PRESETS; i++) {
        video_t w = *v;
        if (w.draw_distance != VIDEO_DRAW_INDEX(old_draw[i])) continue;
        w.draw_distance = video_presets[i].draw_distance;
        if (match_v42(&w, ignore_res) == i) return i;
    }
    return VIDEO_PRESET_CUSTOM;
}

static int saved_preset_of(const video_t *v) { return saved_preset_match(v, 0); }

/* Version 9 was the three-tier table before Fidelity became the middle tier and Xtreme inherited the old maximum tier. Exact old
 * presets migrate as presets; any custom mix is left exactly as the player saved it. OBJECT DETAIL in v39 menu values (settings_unpack shifts the old byte first). */
static int video_preset_of_v9(const video_t *v) {
    static const video_preset_t old[3] = {
        { 0, VIDEO_DRAW_60, VIDEO_OBJECT_PERFORMANCE, 0, 0, 0, 0, VIDEO_REFL_OFF, VIDEO_REFL_OFF, VIDEO_REFL_BASIC, VIDEO_LIGHTING_SIMPLE, 0, 0, VIDEO_AA_OFF, 0, 0, 0, 0, 0, 0, 0, 0 PVR_FX_PRESET(0) },   /* vehicle particles, anti-aliasing, object distance and armour detail: not compared (version 9 had none) */
        { 1, VIDEO_DRAW_60, VIDEO_OBJECT_BALANCED, 1, 1, 3, 2, VIDEO_REFL_MEDIUM, VIDEO_REFL_MEDIUM, VIDEO_REFL_MEDIUM, VIDEO_LIGHTING_LIGHTMAP, 2, 2, VIDEO_AA_OFF, 0, 0, 0, 0, 0, 0, 0, 0 PVR_FX_PRESET(0) },
        { 1, VIDEO_DRAW_COUNT - 1, VIDEO_OBJECT_FIDELITY, 2, 1, 6, 6, VIDEO_REFL_FULL, VIDEO_REFL_FULL, VIDEO_REFL_FULL, VIDEO_LIGHTING_LIGHTMAP, 3, 3, VIDEO_AA_OFF, 0, 0, 0, 0, 0, 0, 0, 0 PVR_FX_PRESET(0) },
    };
    for (int p = 0; p < 3; p++) {
        const video_preset_t *q = &old[p];
        if (v->res_index == q->res_index && v->draw_distance == q->draw_distance && v->object_detail == q->object_detail &&
            v->particles == q->particles && v->flash_objects == q->flash_objects && v->detail_distance == q->detail_distance &&
            v->bump_distance == q->bump_distance && v->reflection_environment == q->reflection_environment &&
            v->reflection_vehicles == q->reflection_vehicles && v->reflection_armour == q->reflection_armour &&
            v->object_lighting == q->object_lighting && v->object_shadows == q->object_shadows &&
            v->reflection_distance == q->reflection_distance)
            return p;
    }
    return -1;
}

/* OBJECT SHADOWS each preset stored through HALOCFG v28 (Performance OFF, Balanced 16 + SOFT LIMBS, Fidelity 8 VOLUME, Xtreme 16 VOLUME): old_preset_values reads
 * every older value as these, its last line moves them to the current preset's. */
static const uint8_t shadows28[VIDEO_PRESETS] = { 0, VIDEO_SHADOW_SOFT, VIDEO_SHADOW_VOLUME_8, VIDEO_SHADOW_VOLUME };

/* For preset p, undo every later change of a value the preset stores that a save of `version` predates, so an old preset save still reads as that
 * preset. Each HALOCFG step that moves a preset's stored value adds ONE line here (order free: each maps its old value to the preset's current one). */
static void old_preset_values(video_t *w, int p, int version) {
    /* 2026-10-25: Performance's DRAW DISTANCE 50 -> 30% (any older save: the old 50% reads as the preset's, so the later steps still see Performance) */
    if (p == VIDEO_PRESET_PERFORMANCE && w->draw_distance == VIDEO_DRAW_INDEX(50)) w->draw_distance = video_presets[p].draw_distance;
    /* v20: Fidelity and Xtreme stored OBJECT SHADOWS 3 (16), now 16 CAST (Xtreme 16 VOLUME since v23) */
    if (version < 20 && w->object_shadows == 3 && shadows28[p] >= VIDEO_SHADOW_CAST) w->object_shadows = shadows28[p];
    /* v25 (user 2026-10-21: every preset from the cheapest value up): each changed preset value, read as the preset's */
    if (version < 25 && p == VIDEO_PRESET_PERFORMANCE) {
        if (w->anti_aliasing == VIDEO_AA_2X) w->anti_aliasing = video_presets[p].anti_aliasing;
        if (w->detail_distance == 2) w->detail_distance = video_presets[p].detail_distance;
    }
    if (version < 25 && p == VIDEO_PRESET_DEFAULT) {
        if (w->reflection_environment == VIDEO_REFL_BASIC) w->reflection_environment = video_presets[p].reflection_environment;
        if (w->object_shadows == VIDEO_SHADOW_VOLUME_4 || w->object_shadows == 2) w->object_shadows = shadows28[p];
        if (w->reflection_distance == 0) w->reflection_distance = video_presets[p].reflection_distance;
    }
    if (version < 25 && p == VIDEO_PRESET_FIDELITY) {
        if (w->bump_distance == 0) w->bump_distance = video_presets[p].bump_distance;
        if (w->reflection_vehicles == VIDEO_REFL_FULL) w->reflection_vehicles = video_presets[p].reflection_vehicles;
    }
    /* v24: Balanced stored 8 (2), now 4 VOLUME; Fidelity stored 16 CAST, now 8 VOLUME (Xtreme's 16 VOLUME moved from 5 to 7 in the raw remap of
     * settings_unpack, so it needs no line here) */
    if (version < 24 && w->object_shadows == 2 && shadows28[p] == VIDEO_SHADOW_VOLUME_4) w->object_shadows = VIDEO_SHADOW_VOLUME_4;
    if (version < 24 && w->object_shadows == VIDEO_SHADOW_CAST && shadows28[p] == VIDEO_SHADOW_VOLUME_8) w->object_shadows = VIDEO_SHADOW_VOLUME_8;
    /* v23: Xtreme stored 16 CAST, now 16 VOLUME */
    if (version < 23 && w->object_shadows == VIDEO_SHADOW_CAST && shadows28[p] == VIDEO_SHADOW_VOLUME) w->object_shadows = VIDEO_SHADOW_VOLUME;
    /* v21: Xtreme stored PARTICLES 2 (128), now 3 (XTREME) */
    if (version < 21 && w->particles == 2 && video_presets[p].particles == VIDEO_PARTICLE_XTREME) w->particles = VIDEO_PARTICLE_XTREME;
    /* v22: Fidelity and Xtreme stored OBJECT LIGHTING LIGHTMAP, now LIGHTMAP + LIGHTS */
    if (version < 22 && w->object_lighting == VIDEO_LIGHTING_LIGHTMAP && video_presets[p].object_lighting >= VIDEO_LIGHTING_LIGHTS) w->object_lighting = video_presets[p].object_lighting;
    /* v26: Xtreme stored OBJECT LIGHTING LIGHTS (ROOM + LAMPS), now LIGHTS_FULL (ROOM + ALL LAMPS) */
    if (version < 26 && w->object_lighting == VIDEO_LIGHTING_LIGHTS && video_presets[p].object_lighting == VIDEO_LIGHTING_LIGHTS_FULL) w->object_lighting = VIDEO_LIGHTING_LIGHTS_FULL;
    /* v27 (user 2026-10-21): DRAW DISTANCE Performance 60 -> 50%, Balanced 80 -> 60%, Fidelity 100 -> 75%, Xtreme 100 -> 90% */
    static const uint8_t old_draw_pct[VIDEO_PRESETS] = { 60, 80, 100, 100 };
    if (version < 27 && w->draw_distance == VIDEO_DRAW_INDEX(old_draw_pct[p])) w->draw_distance = video_presets[p].draw_distance;
    /* v28 (user 2026-10-21, their framerate picks): Balanced 60% / 6 wu detail / 6 wu bump / 36 wu objects / 8 blobs / 9 wu reflections / FINE VISOR */
    if (version < 28 && p == VIDEO_PRESET_DEFAULT) {
        const video_preset_t *q = &video_presets[p];
        if (w->draw_distance == VIDEO_DRAW_INDEX(60) || (version < 27 && w->draw_distance == VIDEO_DRAW_INDEX(80))) w->draw_distance = q->draw_distance;
        if (w->detail_distance == 2) w->detail_distance = q->detail_distance;
        if (w->bump_distance == 2) w->bump_distance = q->bump_distance;
        if (w->object_distance == 3) w->object_distance = q->object_distance;
        if (w->object_shadows == 2 || (version < 25 && (w->object_shadows == VIDEO_SHADOW_VOLUME_4 || w->object_shadows == 2))) w->object_shadows = shadows28[p];
        if (w->reflection_distance == 1 || (version < 25 && w->reflection_distance == 0)) w->reflection_distance = q->reflection_distance;
        if (w->reflection_armour == VIDEO_REFL_MEDIUM) w->reflection_armour = q->reflection_armour;
    }
    /* v29 (user 2026-10-21): every preset takes the soft limb shadows: Performance 16 + SOFT LIMBS (was OFF), Balanced / Fidelity / Xtreme 16 + LIGHT LIMBS
     * (was 16 + SOFT LIMBS, 8 VOLUME, 16 VOLUME). Every line above reads an old preset value as its v28 value (shadows28), this one on to the current. */
    if (version < 29 && w->object_shadows == shadows28[p]) w->object_shadows = video_presets[p].object_shadows;
    /* v31 (user 2026-10-22): Performance stored 16 + SOFT LIMBS (v29-30, and the line above for older saves), now FOGGY HILL */
    if (version < 31 && p == VIDEO_PRESET_PERFORMANCE && w->object_shadows == VIDEO_SHADOW_SOFT) w->object_shadows = video_presets[p].object_shadows;
}

/* The preset a save of `version` matches once old_preset_values has read its old values as the preset's. */
static int preset_of_saved(const video_t *v, int version) {
    for (int p = 0; p < VIDEO_PRESETS; p++) {
        video_t w = *v;
        old_preset_values(&w, p, version);
        if (saved_preset_of(&w) == p) return p;
    }
    return VIDEO_PRESET_CUSTOM;
}

/* The preset a pre-v20 save matches (its old OBJECT SHADOWS read as the preset's). */
static int preset_of_v19(const video_t *v) {
    return preset_of_saved(v, 19);
}

/* The preset a pre-v19 save matches, whatever its ARMOUR DETAIL (the byte did not exist). */
static int preset_of_v18(const video_t *v) {
    for (int p = 0; p < VIDEO_PRESETS; p++) {
        video_t w = *v;
        w.armour_detail = video_presets[p].armour_detail;
        old_preset_values(&w, p, 18);
        if (saved_preset_of(&w) == p) return p;
    }
    return VIDEO_PRESET_CUSTOM;
}

/* The preset a pre-v15 save matches: OBJECT DETAIL had three levels and the Xtreme preset stored FIDELITY (old 2, v39 value 3); XTREME is new. */
static int preset_of_v14(const video_t *v) {
    video_t w = *v;
    if (w.object_detail == VIDEO_OBJECT_FIDELITY) {
        w.object_detail = video_presets[VIDEO_PRESET_XTREME].object_detail;
        if (preset_of_v18(&w) == VIDEO_PRESET_XTREME) return VIDEO_PRESET_XTREME;
    }
    return preset_of_v18(v);
}

/* The preset a pre-v17 save matches: Performance stored WALL and VEHICLE REFLECTIONS BASIC (OFF since the chrome matcap). */
static int preset_of_v16(const video_t *v) {
    if (v->reflection_environment == VIDEO_REFL_BASIC && v->reflection_vehicles == VIDEO_REFL_BASIC) {
        video_t w = *v;
        w.reflection_environment = video_presets[VIDEO_PRESET_PERFORMANCE].reflection_environment;
        w.reflection_vehicles = video_presets[VIDEO_PRESET_PERFORMANCE].reflection_vehicles;
        if (preset_of_v14(&w) == VIDEO_PRESET_PERFORMANCE) return VIDEO_PRESET_PERFORMANCE;
    }
    return preset_of_v14(v);
}

/* The preset a pre-v14 save matches, whatever its object distance (the byte did not exist; the migrations below compare everything else). */
static int preset_of_v13(const video_t *v) {
    for (int p = 0; p < VIDEO_PRESETS; p++) {
        video_t w = *v;
        w.object_distance = video_presets[p].object_distance;
        if (preset_of_v16(&w) == p) return p;
    }
    return VIDEO_PRESET_CUSTOM;
}

void settings_pack(const menu_t *m, uint8_t out[SETTINGS_SIZE]) {
    memset(out, 0, SETTINGS_SIZE);
    out[324] = (uint8_t)m->video.campaign_fov;
    out[327] = (uint8_t)((m->theme != 0) | (m->theme_asked ? 2 : 0) | (m->experience_asked ? 4 : 0) | (m->mp_crossplay & MENU_XPLAY_SAVED));   /* bit 3: the old MIP BIAS 1.00 (now written 0, read once for a save without byte 370: TEXTURE FILTER); bits 4, 5: UI-13 PC CROSSPLAY, bit 6 LAN XBOX (both ELFs keep them); bit 7: RETIRED (was SKULLS > GRUNT BIRTHDAY PARTY, #33; the skull is a profile skull now: written 0, ignored on read, no version step) */
    for (int i = 0; i < 4; i++) out[330 + i] = (uint8_t)(m->played >> (8 * i));
    memcpy(out + 335, m->mp_name, MENU_MP_NAME_LEN);   /* UI-09 NAME, 8 B, 0 ends it; the campaign ELF writes it too */
    out[SETTINGS_SIZE_OPTIONAL_SHAKE] = (uint8_t)((m->weapon_shake ? 0 : 1) | (m->filter_asked ? 2 : 0) | (m->video.hud_size & 3) << 4 | (m->heartbeat ? 0 : 0x80));   /* bit 6: RETIRED (#276 AUTO FLASHLIGHT, removed 2026-11-11: written 0, ignored on read) */   /* HUD SIZE: bits 4-5 (an older save: 0 = 100 %; an older build reads bits 0-3 only) */   /* #218 EYE ADAPT: bits 2-3 not written since her order 2026-11-20 (an old save's bits are ignored) */   /* #173 WEAPON SHAKE, byte 344 bit 0 = OFF (inverted: a save without the byte reads ON); #212 bit 1 the TV FILTER question answered (a save without it asks once); no version step */
    out[SETTINGS_SIZE_TEXFILTER] = (uint8_t)(128 | (m->video.texture_filter >= 0 && m->video.texture_filter < VIDEO_TF_COUNT ? m->video.texture_filter : VIDEO_TF_FAKE_AF));   /* TEXTURE FILTER */
    out[334] = m->mp_armour;   /* UI-09: written by the campaign ELF too, so a campaign save keeps the MULTIPLAYER armour */
    out[326] = (uint8_t)(m->video.shader_water < 0 ? 0 : m->video.shader_water > VIDEO_WATER_RIPPLE_STEPS ? VIDEO_WATER_RIPPLE_STEPS : m->video.shader_water);
#if SHADERS_TEST
    out[328] = (uint8_t)(m->video.shader_grass < 0 || m->video.shader_grass >= VIDEO_GRASS_VALUES ? 0 : m->video.shader_grass);
    out[329] = (uint8_t)(m->video.shader_snow < 0 || m->video.shader_snow >= VIDEO_SNOW_VALUES ? 0 : m->video.shader_snow);
#endif
    out[SETTINGS_GEN_BYTE] = (uint8_t)(SETTINGS_GEN_MARK | SETTINGS_GENERATION);   /* #283 the settings generation (byte 325 was the FLASHLIGHT SENSITIVITY / AUTO FLASHLIGHT step, retired by #276: an older build reads a value past its steps and clamps it) */
    out[SETTINGS_SIZE_GRADE] = (uint8_t)(video_grade_clamp(m->video.grade_brightness) + VIDEO_GRADE_RANGE);   /* VIDEO BRIGHTNESS / CONTRAST (video_grade.h): step + 10, optional, no version step */
    out[SETTINGS_SIZE_GRADE + 1] = (uint8_t)(video_grade_clamp(m->video.grade_contrast) + VIDEO_GRADE_RANGE);
    out[SETTINGS_SIZE_LANG] = lang_included(m->language) ? m->language : LANG_EN;   /* every ELF writes both (the MP ELF saves too) */
    out[SETTINGS_SIZE_SUBS] = m->subtitles <= MENU_SUBS_ON ? m->subtitles : MENU_SUBS_FOLLOW;
    out[SETTINGS_SIZE_ROD] = (uint8_t)((m->controls.rod_on != 0) | (m->controls.rod_level != 0) << 1 | (m->controls.second_stick > 0 && m->controls.second_stick < STICK2_MODES ? m->controls.second_stick : 0) << 2);   /* FISHING ROD (EXP); #442 SECOND STICK */
    for (int i = 0; i < 3; i++) out[SETTINGS_SIZE_ROD + 1 + i] = (uint8_t)m->controls.rod_rest[i];
#if PVR_FX_SUBSET
    out[SETTINGS_SIZE_FX] = (uint8_t)(128 | (m->video.fx_bloom_on == 1) | (m->video.fx_rays_on == 1) << 1 | (m->video.fx_vig != 0) << 2 | (m->video.fx_grain != 0) << 3 | (m->video.fx_normal == 1) << 4 | (m->video.fx_diffraction == 1) << 5);   /* BLOOM / GODRAYS / VIGNETTE / GRAIN: bit 7 = written; v44: bit 4 NORMAL MAPS, bit 5 DIFFRACTION */
#endif
    out[343] = (uint8_t)(m->video.crt_filter >= 0 && m->video.crt_filter < VIDEO_CRT_COUNT ? m->video.crt_filter : VIDEO_CRT_OFF);   /* FILTER (#155): byte 343, optional, no version step */
    memcpy(out, "HALO", 4);
    out[4] = VERSION;
    out[5] = (uint8_t)m->music_enabled;
    out[6] = (uint8_t)m->music_volume;
    out[7] = (uint8_t)m->effects_enabled;
    out[8] = (uint8_t)m->controls.scheme;
    out[9] = (uint8_t)m->controls.invert_y;
    out[10] = (uint8_t)m->controls.look_sens;
    out[11] = (uint8_t)m->video.widescreen;
    out[12] = (uint8_t)m->video.res_index;
    out[13] = (uint8_t)m->debug_info;   /* old saves hold 0 here = OFF */
    out[14] = (uint8_t)m->video.hud_margin;
    out[15] = (uint8_t)m->video.anti_aliasing;   /* old saves hold 0 here = OFF */
    /* bindings from byte 16: every scheme, every action, both slots, 16 bit input ids; then the two chord modifiers */
    uint8_t *p = out + 16;
    for (int s = 0; s < CONTROLS_SCHEMES_LEGACY; s++)
        for (int a = 0; a < ACT_SAVED; a++)
            for (int k = 0; k < CONTROLS_SLOTS; k++) {
                uint16_t v = m->controls.maps[s].slot[a][k].input;
                *p++ = (uint8_t)v; *p++ = (uint8_t)(v >> 8);
            }
    for (int s = 0; s < CONTROLS_SCHEMES_LEGACY; s++)   /* #276 FLASHLIGHT, in the tail */
        for (int k = 0; k < CONTROLS_SLOTS; k++) {
            uint16_t v = m->controls.maps[s].slot[ACT_FLASHLIGHT][k].input;
            out[SETTINGS_SIZE_FLASH_KEYS + (s * CONTROLS_SLOTS + k) * 2] = (uint8_t)v; out[SETTINGS_SIZE_FLASH_KEYS + (s * CONTROLS_SLOTS + k) * 2 + 1] = (uint8_t)(v >> 8);
        }
    for (int s = 0; s < CONTROLS_SCHEMES_LEGACY; s++)
        for (int i = 0; i < 2; i++) {
            uint16_t v = m->controls.maps[s].slot[i ? ACT_SWITCH_GRENADE : ACT_GRENADE][0].modifier;
            *p++ = (uint8_t)v; *p++ = (uint8_t)(v >> 8);
        }
    out[VIDEO_MORE_AT + 0] = draw_byte(m->video.draw_distance);
    out[VIDEO_MORE_AT + 1] = (uint8_t)m->video.object_detail;
    out[VIDEO_MORE_AT + 2] = (uint8_t)m->video.particles;
    out[VIDEO_MORE_AT + 3] = (uint8_t)m->video.flash_objects;
    out[VIDEO_MORE_AT + 4] = (uint8_t)m->video.detail_distance;
    out[VIDEO_MORE_AT + 5] = (uint8_t)m->video.bump_distance;
    out[VIDEO_MORE_AT + 6] = (uint8_t)m->video.reflection_environment;
    out[VIDEO_MORE_AT + 7] = (uint8_t)m->video.reflection_vehicles;
    out[VIDEO_MORE_AT + 8] = (uint8_t)m->video.reflection_armour;
    out[VIDEO_MORE_AT + 9] = (uint8_t)(m->vmu_screen[0] | m->vmu_screen[1] << 4);    /* v18: the VMU screens, a nibble each */
    out[VIDEO_MORE_AT + 10] = m->vmu_spare;   /* the old VMU 3 / 4 nibbles (two VMUs since F-VMU-LOADOUT, her 11-03): written back as read, or VMU_SPARE_CHOSEN */
    out[VIDEO_MORE_AT + 11] = (uint8_t)(m->video.object_lighting | SETTINGS_LIGHTING_CHOSEN);   /* bit 7: the value is the player's (no version step; an older save has it clear) */
    out[VIDEO_MORE_AT + 12] = (uint8_t)m->video.object_shadows;
    out[VIDEO_MORE_AT + 13] = (uint8_t)m->video.reflection_distance;
    out[VIDEO_MORE_AT + 14] = (uint8_t)m->video.object_distance;
    out[VIDEO_MORE_AT + 15] = (uint8_t)((m->video.armour_detail != 0) | ((m->video.vehicle_particles >= 0 && m->video.vehicle_particles < VIDEO_VEHICLE_PARTICLE_COUNT ? m->video.vehicle_particles + 1 : 0) & 15) << 3 | (m->video.frame_rate != 0) << 7 | (m->video.far_props != 0) << 1);   /* bits 3-6: VEHICLE PARTICLES + 1; bit 1: FAR PROPS (read from v40; v39 wrote it too, v30-37 held AGE here, v38 nothing) */
    out[SETTINGS_SIZE_V35] = (uint8_t)(m->video.age < 0 ? 0 : m->video.age > VIDEO_AGE_MAX ? VIDEO_AGE_MAX : m->video.age);   /* v38: AGE */
    /* Byte 321 (no version step; a 321 byte v38 save lacks it and loads as no unlocks, the default 75 % rumble): bits 0-4 the unlocks and flags (menu.h MENU_UNLOCK_* / MENU_FLAG_*: 1 H2 CHIEF found,
     * 2 control scheme asked, 4 MASTER CHIEF choice, 8 shadow presets ran, 16 DRAW30 ran; MENU_UNLOCK_MASK), bits 5-7 RUMBLE STRENGTH index + 1 (MENU_RUMBLE_SHIFT; 0 never set = the default, 75 %). */
    out[SETTINGS_SIZE_V38] = (uint8_t)((m->unlocks & MENU_UNLOCK_MASK) | (m->rumble_strength >= 0 && m->rumble_strength < RUMBLE_STRENGTH_STEPS ? m->rumble_strength + 1 : 0) << MENU_RUMBLE_SHIFT);
    /* Byte 322 (2026-10-27, no version step, as byte 321: an older build reads the 323 bytes and ignores it; a 322 byte save loads with every DEBUG row OFF): the dev images' DEBUG rows,
     * bit 0 DISABLE VEHICLE CARDS, bit 1 DISABLE ALL CARDS, bit 2 UPFAILS. */
    /* byte 322 bits 3-4 FORCE RAM LADDER, bits 5-7 MEMORY LOG, LOG ON SCREEN, KEEP TAG NAMES; byte 323 the COMPARE and TOOLS toggles (MENU_DBG_HIDE_OFF >> 3 ...) */
    out[SETTINGS_SIZE_V39] = (uint8_t)((m->video.debug_ship_cards != 0) | (m->video.debug_all_cards != 0) << 1 | (m->video.debug_upfails != 0) << 2 |
                                       (m->video.debug_ladder & 3) << 3 | (m->video.debug_bits & 7u) << 5);
    out[SETTINGS_SIZE_V39 + 1] = (uint8_t)((m->video.debug_bits & MENU_DBG_ALL & ~(MENU_DBG_GOD | MENU_DBG_FREEZE | MENU_DBG_VIS_OFF | MENU_DBG_LIFT_OFF | MENU_DBG_PERCEPTION | MENU_DBG_BOULDER_HULLS | MENU_DBG_REJECT_OFF | MENU_DBG_KEEP_ON)) >> 3) |
        (uint8_t)((m->video.cutscene_detail >= 0 && m->video.cutscene_detail < VIDEO_DETAIL_LEVELS ? m->video.cutscene_detail + 1 : 0) << 5);   /* GODMODE and FREEZE AI: this session only; bits 5-7 CUTSCENE DETAIL + 1 (2026-10-28, no version step; 0 = never stored) */
}


/* OBJECT LIGHTING: her decision 2026-11-12 had no row and always the preset's value (the saved byte written and ignored); her order 2026-11-18 (#437) brings the row back with three values, so a save
 * written by this build (byte bit 7, SETTINGS_LIGHTING_CHOSEN) keeps its value. A save without the bit is from the no row days: the value is the preset's whichever preset the rest of
 * the save matches (ROOM LIGHTS on Performance, ROOM + WEAPONS on Balanced); a save matching none takes Balanced's. */
static void video_lighting_from_preset(video_t *v) {
    const video_preset_t *const keep = video_preset_rows;
    for (int old = 0; old < 2; old++) {   /* #333: today's presets, then the rows before #333 (a stored old Performance keeps SIMPLE) */
        video_presets_saved(old);
        for (int p = 0; p < video_presets_active; p++) {
            video_t t = *v;
            t.object_lighting = video_presets[p].object_lighting;
            if (video_preset_match(&t, 1) == p) { v->object_lighting = t.object_lighting; video_preset_rows = keep; return; }
        }
    }
    video_preset_rows = keep;
    v->object_lighting = video_presets[VIDEO_PRESET_DEFAULT].object_lighting;
}

int settings_unpack(menu_t *m, const uint8_t *data, size_t size) {
    if (!data || size < 16 || memcmp(data, "HALO", 4) || data[4] < 1 || data[4] > VERSION)
        return -1;
    int version = data[4];
    migrate_v42 = version < 43;
    lighting_marked = 0;
    if (version >= 2 && size < (version >= 38 ? (size_t)SETTINGS_SIZE_V38 : (size_t)SETTINGS_SIZE_V35)) return -1;   /* versions 2 to 4 share the 320 byte blob */
    const video_preset_t *const rows_in_force = video_preset_rows;
    int shadow_stored = -1;   /* OBJECT SHADOWS as the save holds it (menu_sanitize below moves a removed value before the preset steps see it) */
    video_presets_saved(1);   /* #333: the steps below see the presets the save was made with (the rows before #333); put back before OBJECT LIGHTING and the FIDELITY / XTREME step */
    memset(m->mp_name, 0, sizeof(m->mp_name));
    if (size > 342) { for (int i = 0; i < MENU_MP_NAME_LEN && data[335 + i]; i++) { const char c = (char)data[335 + i]; if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c == '-' && (i == 1 || i == 2)))) break; m->mp_name[i] = c; } }   /* a bad byte ends the name */
    m->mp_armour = size > 334 && (data[334] & 63u) <= 18 ? data[334] : 0;   /* UI-09: 0 not set (a shorter save, or a bad byte); bits 6-7 SEX ride along (11-05) */
    m->played = size >= SETTINGS_SIZE_RECORDINGS ? ((uint32_t)data[330] | (uint32_t)data[331] << 8 | (uint32_t)data[332] << 16 | (uint32_t)data[333] << 24) & RECORDING_MASK : 0;
    m->theme = version >= 42 && size >= SETTINGS_SIZE_V42 ? data[327] & 1 : 0;
    m->theme_asked = version >= 42 && size >= SETTINGS_SIZE_V42 ? data[327] >> 1 & 1 : 1;
    m->mp_crossplay = version >= 42 && size >= SETTINGS_SIZE_V42 ? data[327] & MENU_XPLAY_SAVED : 0;   /* UI-13 (no version step: older saves wrote 0 there): OFF; bit 6 (11-05) likewise: an old LAN ON reads PC */
    m->experience_asked = version >= 43 && size >= SETTINGS_SIZE_V42 ? data[327] >> 2 & 1 : 1;   /* v43; an older save has played: no question */
    m->video.skull_all = 0;   /* #473 ALL SKULLS: session only, never in HALOCFG */
    m->video.skull_party = 0;   /* GRUNT BIRTHDAY PARTY: byte 327 bit 7 is RETIRED (the skull is a profile skull now; an old save's bit is ignored, the writer writes 0). The DEBUG SKULLS row is session only. */
    m->video.texture_filter = size > SETTINGS_SIZE_TEXFILTER && (data[SETTINGS_SIZE_TEXFILTER] & 128) && (data[SETTINGS_SIZE_TEXFILTER] & 127) < VIDEO_TF_COUNT ? data[SETTINGS_SIZE_TEXFILTER] & 127
        : (version >= 43 && size >= SETTINGS_SIZE_V42 && (data[327] >> 3 & 1)) ? VIDEO_TF_BILINEAR : VIDEO_TF_FAKE_AF;   /* TEXTURE FILTER (her order 2026-11-27, no version step): byte 370, else the old MIP BIAS bit read once (1.00 = BILINEAR), else FAKE AF */
    m->video.campaign_fov = VIDEO_FOV_ANY;
    m->video.shader_water = size >= SETTINGS_SIZE_V40 + 1 && data[326] <= VIDEO_WATER_RIPPLE_STEPS ? data[326] : 0;
    m->video.eye_adapt = 0;   /* #218 EYE ADAPT: the row is gone (her order 2026-11-20); an old save's bits 2-3 are ignored */
#if SHADERS_TEST
    m->video.shader_grass = version >= 42 && size >= SETTINGS_SIZE_TEST && data[328] < VIDEO_GRASS_VALUES ? data[328] : 0;
    m->video.shader_snow = version >= 42 && size >= SETTINGS_SIZE_TEST && data[329] < VIDEO_SNOW_VALUES ? data[329] : 0;
#endif
    m->video.grade_brightness = size > SETTINGS_SIZE_GRADE && data[SETTINGS_SIZE_GRADE] <= 2 * VIDEO_GRADE_RANGE ? (int8_t)(data[SETTINGS_SIZE_GRADE] - VIDEO_GRADE_RANGE) : VIDEO_GRADE_BRIGHTNESS_DEFAULT;   /* BRIGHTNESS / CONTRAST: a shorter save, or a byte past 20: the default 50 / 60; a save keeps the pair it holds (50 / 50, the old default 30 / 70: the byte cannot tell a pick from an old default) */
    m->video.grade_contrast = size > SETTINGS_SIZE_GRADE + 1 && data[SETTINGS_SIZE_GRADE + 1] <= 2 * VIDEO_GRADE_RANGE ? (int8_t)(data[SETTINGS_SIZE_GRADE + 1] - VIDEO_GRADE_RANGE) : VIDEO_GRADE_CONTRAST_DEFAULT;
#if PVR_FX_SUBSET
    if (size > SETTINGS_SIZE_FX && (data[SETTINGS_SIZE_FX] & 128)) {   /* her spec 2026-11-12: the player's On / Off rows */
        m->video.fx_bloom_on = data[SETTINGS_SIZE_FX] & 1; m->video.fx_rays_on = data[SETTINGS_SIZE_FX] >> 1 & 1;
        m->video.fx_vig = data[SETTINGS_SIZE_FX] >> 2 & 1; m->video.fx_grain = data[SETTINGS_SIZE_FX] >> 3 & 1;
        m->video.fx_normal = data[SETTINGS_SIZE_FX] >> 4 & 1; m->video.fx_diffraction = data[SETTINGS_SIZE_FX] >> 5 & 1;   /* v44 */
    } else {   /* a save without them: BLOOM / GODRAYS take the QUALITY preset's (below), VIGNETTE and GRAIN OFF (her change 2026-11-12) */
        m->video.fx_bloom_on = m->video.fx_rays_on = VIDEO_EYE_ANY; m->video.fx_vig = m->video.fx_grain = 0;
        m->video.fx_normal = m->video.fx_diffraction = VIDEO_EYE_ANY;   /* v44: the preset's column (below) */
    }
#endif
    m->subtitles = size > SETTINGS_SIZE_SUBS && data[SETTINGS_SIZE_SUBS] <= MENU_SUBS_ON ? data[SETTINGS_SIZE_SUBS] : MENU_SUBS_FOLLOW;   /* a shorter save: follow the language */
    {   /* FISHING ROD (EXP): a shorter save reads OFF and the automatic level */
        const int rod = size >= SETTINGS_SIZE_ROD + 4;
        m->controls.rod_on = rod ? data[SETTINGS_SIZE_ROD] & 1 : 0;
        m->controls.rod_level = rod ? data[SETTINGS_SIZE_ROD] >> 1 & 1 : 0;
        m->controls.second_stick = rod && (data[SETTINGS_SIZE_ROD] >> 2 & 3) < STICK2_MODES ? data[SETTINGS_SIZE_ROD] >> 2 & 3 : STICK2_AUTO;   /* #442: a shorter save, or the unused 3: AUTO */
        controls_second_stick_mode = m->controls.second_stick;
        for (int i = 0; i < 3; i++) m->controls.rod_rest[i] = rod ? (int8_t)data[SETTINGS_SIZE_ROD + 1 + i] : 0;
    }
    m->language = size > SETTINGS_SIZE_LANG && lang_included(data[SETTINGS_SIZE_LANG]) ? data[SETTINGS_SIZE_LANG] : LANG_EN;   /* F-LANG-TABLE: a shorter save, or a language this image does not carry: English */
    m->video.crt_filter = size > 343 && data[343] < VIDEO_CRT_COUNT ? data[343] : VIDEO_CRT_OFF;   /* FILTER (#155): byte 343; a save shorter than 344 bytes reads OFF (#173 byte 344 follows it) */
    m->unlocks = size >= SETTINGS_SIZE_V39 ? data[SETTINGS_SIZE_V38] & MENU_UNLOCK_MASK : 0;
    {   /* DEBUG (byte 322): OFF from a shorter save; menu_sanitize clears them again on a release image */
        const uint8_t d = size > SETTINGS_SIZE_V39 ? data[SETTINGS_SIZE_V39] : 0, e = size >= 324 ? data[SETTINGS_SIZE_V39 + 1] : 0;
        m->video.debug_ship_cards = d & 1; m->video.debug_all_cards = (d >> 1) & 1; m->video.debug_upfails = (d >> 2) & 1;
        m->video.debug_ladder = (d >> 3) & 3;
        m->video.debug_bits = (((unsigned)(d >> 5) & 7u) | (unsigned)(e & 31) << 3) & ~(MENU_DBG_GOD | MENU_DBG_FREEZE | MENU_DBG_VIS_OFF | MENU_DBG_LIFT_OFF | MENU_DBG_PERCEPTION | MENU_DBG_BOULDER_HULLS | MENU_DBG_REJECT_OFF | MENU_DBG_KEEP_ON);
    }
    {   /* RUMBLE STRENGTH (2026-10-25, no version step): byte 321 bits 5-7 hold index + 1; a save without them (0, or a shorter blob) is the default 75 % (her ruling 2026-10-29, was 100 %);
         * a stored value is the player's and is kept, a stored 100 % too: no version step, an untouched old default cannot be told from a chosen 100 % */
        const int stored = size >= SETTINGS_SIZE_V39 ? (data[SETTINGS_SIZE_V38] >> MENU_RUMBLE_SHIFT) & 7 : 0;
        m->rumble_strength = stored >= 1 && stored <= RUMBLE_STRENGTH_STEPS ? stored - 1 : RUMBLE_STRENGTH_DEFAULT;
    }   /* a save from before the byte: nothing found yet */
    m->weapon_shake = size > SETTINGS_SIZE_OPTIONAL_SHAKE ? !(data[SETTINGS_SIZE_OPTIONAL_SHAKE] & 1) : 1;
    m->heartbeat = size > SETTINGS_SIZE_OPTIONAL_SHAKE ? !(data[SETTINGS_SIZE_OPTIONAL_SHAKE] & 0x80) : 1;   /* F-RUMBLE-HEARTBEAT: bit 7 = OFF (inverted: a save without the byte, or an older one, reads ON) */
    m->video.hud_size = size > SETTINGS_SIZE_OPTIONAL_SHAKE && (data[SETTINGS_SIZE_OPTIONAL_SHAKE] >> 4 & 3) <= HUD_SIZE_MAX ? data[SETTINGS_SIZE_OPTIONAL_SHAKE] >> 4 & 3 : 0;   /* HUD SIZE, no version step */
    m->filter_asked = (uint8_t)(size > SETTINGS_SIZE_OPTIONAL_SHAKE && (data[SETTINGS_SIZE_OPTIONAL_SHAKE] & 2));   /* #212: an older save: not asked (the card once at the title) */   /* #173: a save from before the byte: ON */
    m->music_enabled = data[5];
    m->music_volume = data[6];
    m->effects_enabled = data[7];
    m->controls.scheme = version == 1 ? (data[8] ? SCHEME_DUAL_STICK : SCHEME_CLASSIC) : data[8];   /* version 1 held the dual stick flag */
    m->controls.invert_y = data[9];
    m->controls.look_sens = data[10];
    m->video.widescreen = data[11];
    /* Versions 1-3 stored a render scale index (25 33 50 66 80 100%). The scaler is gone: 100% is 640x480, any lower scale the
     * 320x240 video mode. An old save holding the old default (66%) was nobody's choice and becomes 640x480. */
    int res = data[12];
    if (version < 3 && res == OLD_RES_DEFAULT) res = OLD_RES_FULL;
    m->video.res_index = version < 4 ? (res >= OLD_RES_FULL ? 1 : 0) : res;
    m->debug_info = data[13];
    if (version >= 3) {   /* older saves leave the video options as they were (menu_init: the defaults) */
        m->video.cutscene_detail = VIDEO_CUT_ANY;   /* likewise, resolved after VEHICLE PARTICLES */
        m->video.far_props = 1;   /* FAR PROPS: ON (user 2026-10-29); byte 319 bit 1 of a v40 save is read below; a v39 or older save keeps ON (v39 had OFF presets, v30-37 held AGE in bit 1) */
        m->video.vehicle_particles = VIDEO_VEH_ANY;   /* the wildcard until the end of this function: every migration below asks "was this save a preset" and the byte is read last */
        m->video.draw_distance = draw_index(data[VIDEO_MORE_AT + 0]);
        m->video.object_detail = data[VIDEO_MORE_AT + 1];
        if (version < 39 && m->video.object_detail < VIDEO_DETAIL_LEVELS) m->video.object_detail++;   /* v39: DYNAMIC took value 0, the four tiers moved up one; every step below compares v39 values */
        m->video.particles = data[VIDEO_MORE_AT + 2];
        m->video.flash_objects = data[VIDEO_MORE_AT + 3];
        m->video.detail_distance = data[VIDEO_MORE_AT + 4];
        if (version >= 5)
            m->video.bump_distance = data[VIDEO_MORE_AT + 5];
        int old_preset_reflections = 1;   /* versions 6-8: the reflection bytes are what a preset stored (quality BASIC / FULL / FULL, all three on) */
        int old_quality = -1;
        if (version >= 9) {
            m->video.reflection_environment = data[VIDEO_MORE_AT + 6];
            m->video.reflection_vehicles = data[VIDEO_MORE_AT + 7];
            m->video.reflection_armour = data[VIDEO_MORE_AT + 8];
        } else if (version >= 6) {   /* quality OFF / BASIC / FULL and three target toggles -> a level per target */
            int q = data[VIDEO_MORE_AT + 6], env = data[VIDEO_MORE_AT + 8], veh = data[VIDEO_MORE_AT + 9], arm = data[VIDEO_MORE_AT + 10];
            int detail = video_object_tier(m->video.object_detail);   /* the visor tessellation used to follow OBJECT DETAIL (its tier 0..2 then) */
            old_quality = q;
            old_preset_reflections = env && veh && arm;
            m->video.reflection_environment = q == 2 && env ? VIDEO_REFL_FULL : VIDEO_REFL_OFF;
            m->video.reflection_vehicles = q != 0 && veh ? VIDEO_REFL_FULL : VIDEO_REFL_OFF;
            m->video.reflection_armour = q == 0 ? VIDEO_REFL_OFF : detail <= 0 ? VIDEO_REFL_BASIC : detail == 1 || !arm ? VIDEO_REFL_MEDIUM : VIDEO_REFL_FULL;
        }
        if (version >= 7) {
            m->video.object_lighting = data[VIDEO_MORE_AT + 11] & ~SETTINGS_LIGHTING_CHOSEN;
            lighting_marked = (data[VIDEO_MORE_AT + 11] & SETTINGS_LIGHTING_CHOSEN) != 0;
            m->video.object_shadows = shadow_stored = data[VIDEO_MORE_AT + 12];
            if (version == 23 && m->video.object_shadows == 5) m->video.object_shadows = VIDEO_SHADOW_VOLUME;   /* v23's 16 VOLUME was index 5 (5 first existed in v23) */
        }
        if (version >= 8)
            m->video.reflection_distance = data[VIDEO_MORE_AT + 13];
        if (version >= 14)
            m->video.object_distance = data[VIDEO_MORE_AT + 14];
        if (version >= 19) {
            m->video.armour_detail = data[VIDEO_MORE_AT + 15] & 1;
            m->video.far_props = version >= 40 ? (data[VIDEO_MORE_AT + 15] >> 1) & 1 : 1;   /* FAR PROPS (user 2026-10-29): an older save takes the default ON (v30-37 held AGE in bit 1, v39 had OFF presets: v40, once) */
            m->video.frame_rate = version >= 34 ? (data[VIDEO_MORE_AT + 15] >> 7) & 1 : VIDEO_FPS_CAP30;   /* before v34 the bit did not exist: 30 CAP */
            m->video.age = version >= 38 ? data[SETTINGS_SIZE_V35]   /* its own byte */
                         : version >= 35 ? (((data[VIDEO_MORE_AT + 15] >> 1) & 3) == 0 ? VIDEO_AGE_OFF : ((data[VIDEO_MORE_AT + 15] >> 1) & 3) == 1 ? VIDEO_AGE_DEFAULT : VIDEO_AGE_MAX)   /* v35 OFF -> 0 / NORMAL -> 30 / HIGH -> 99 */
                         : version >= 30 ? ((data[VIDEO_MORE_AT + 15] >> 1) & 1 ? VIDEO_AGE_DEFAULT : VIDEO_AGE_OFF)   /* v30-34 on / off */
                         : VIDEO_AGE_DEFAULT;   /* before v30 the bits did not exist */
        }
        if (version >= 18) {   /* older saves keep the defaults (menu_init) */
            for (int i = 0; i < VMU_SLOTS; i++) m->vmu_screen[i] = (data[VIDEO_MORE_AT + 9] >> (4 * i)) & 15;
            m->vmu_spare = data[VIDEO_MORE_AT + 10];
            vmu_screens_migrate(m->vmu_screen, &m->vmu_spare);   /* F-VMU-LOADOUT: an untouched save (the old four defaults) shows LOADOUT, CORTANA, once; nothing written here */
        }
        if (version < 9) {   /* an older save whose options were a preset takes that preset's newer options (a Performance save stays Performance) */
            static const int old_quality_of[3] = { 1, 2, 2 };
            static const int current_preset_of_old[3] = { VIDEO_PRESET_PERFORMANCE, VIDEO_PRESET_DEFAULT, VIDEO_PRESET_XTREME };
            for (int old_preset = 0; old_preset < 3 && old_preset_reflections; old_preset++) {
                int p = current_preset_of_old[old_preset];
                if (old_quality >= 0 && old_quality != old_quality_of[old_preset]) continue;
                video_t v = m->video;
                v.reflection_environment = video_presets[p].reflection_environment;
                v.reflection_vehicles = video_presets[p].reflection_vehicles;
                v.reflection_armour = video_presets[p].reflection_armour;
                if (version < 7) {
                    v.object_lighting = video_presets[p].object_lighting;
                    v.object_shadows = video_presets[p].object_shadows;
                }
                v.reflection_distance = video_presets[p].reflection_distance;
                v.anti_aliasing = video_presets[p].anti_aliasing;   /* byte 15 below decides it (the v11 step) */
                if (preset_of_v13(&v) == p) { m->video = v; break; }
            }
        }
    }
    if (version >= 2) {
        m->video.hud_margin = data[14];
        m->video.anti_aliasing = data[15];   /* zero padding before it existed: OFF */
        const uint8_t *p = data + 16;
        for (int s = 0; s < CONTROLS_SCHEMES_LEGACY; s++)
            for (int a = 0; a < ACT_SAVED; a++)
                for (int k = 0; k < CONTROLS_SLOTS; k++) {
                    m->controls.maps[s].slot[a][k].input = (uint16_t)(p[0] | p[1] << 8);
                    m->controls.maps[s].slot[a][k].modifier = 0;
                    p += 2;
                }
        for (int s = 0; s < CONTROLS_SCHEMES_LEGACY; s++)
            for (int i = 0; i < 2; i++) {
                m->controls.maps[s].slot[i ? ACT_SWITCH_GRENADE : ACT_GRENADE][0].modifier = (uint16_t)(p[0] | p[1] << 8);
                p += 2;
            }
        /* #276 FLASHLIGHT: the tail, else (a save from before it) the default: the scheme's own reload button held, KEYBOARD + MOUSE Q. Before the migrations below, which compare whole maps. */
        for (int s = 0; s < CONTROLS_SCHEMES_LEGACY; s++)
            for (int k = 0; k < CONTROLS_SLOTS; k++) {
                controls_binding_t *b = &m->controls.maps[s].slot[ACT_FLASHLIGHT][k];
                const uint8_t *q = data + SETTINGS_SIZE_FLASH_KEYS + (s * CONTROLS_SLOTS + k) * 2;
                b->modifier = 0;
                if (size >= SETTINGS_SIZE_GRADE) b->input = (uint16_t)(q[0] | q[1] << 8);   /* the keys end where BRIGHTNESS starts (was SETTINGS_SIZE, which grew past them) */
                else if (s == SCHEME_KEY_MOUSE) b->input = (uint16_t)(k ? 0 : IN_KEY + 0x14);
                else b->input = (uint16_t)(k ? 0 : m->controls.maps[s].slot[ACT_RELOAD][0].input);
            }
    }
    if (version >= 2) {   /* the CLASSIC swap of the D-pad and the face buttons (2026-10-23) reaches a save that never remapped it; by content, so no version step */
        controls_map_t legacy;
        controls_classic_defaults_v38(&legacy);
        if (!memcmp(&legacy, &m->controls.maps[SCHEME_CLASSIC], sizeof(legacy))) controls_scheme_defaults(&m->controls.maps[SCHEME_CLASSIC], SCHEME_CLASSIC);
    }
    if (version >= 2) {   /* jump on top and crouch / swap on the bottom of the diamond (2026-10-23): a CLASSIC or SOUTHPAW map still exactly the batch-16 default takes the new one; a remapped map is kept; by content, no version step */
        for (int sc = 0; sc < 2; sc++) {   /* SCHEME_CLASSIC, SCHEME_FACE_MOVE */
            controls_map_t old;
            controls_defaults_v39(&old, sc);
            if (!memcmp(&old, &m->controls.maps[sc], sizeof(old))) controls_scheme_defaults(&m->controls.maps[sc], sc);
        }
    }
    for (int sc = 0; sc < CONTROLS_SCHEMES_LEGACY; sc++) {   /* #292: a pad map whose flashlight is still #276's (its reload button, slot 2 empty) takes the scheme's new one; by content, no version step */
        controls_map_t *c = &m->controls.maps[sc];
        if (sc == SCHEME_KEY_MOUSE || !c->slot[ACT_RELOAD][0].input || c->slot[ACT_FLASHLIGHT][1].input || c->slot[ACT_FLASHLIGHT][0].input != c->slot[ACT_RELOAD][0].input) continue;
        controls_map_t d;
        controls_scheme_defaults(&d, sc);
        c->slot[ACT_FLASHLIGHT][0] = d.slot[ACT_FLASHLIGHT][0];
    }
    if (version == 9) {
        static const int current_preset_of_old[3] = { VIDEO_PRESET_PERFORMANCE, VIDEO_PRESET_DEFAULT, VIDEO_PRESET_XTREME };
        int old_preset = video_preset_of_v9(&m->video);
        if (old_preset >= 0) video_apply_preset(&m->video, current_preset_of_old[old_preset]);
    }
    if (version < 11 && m->video.anti_aliasing == VIDEO_AA_OFF) {   /* before v11 QUALITY left anti-aliasing OFF: a save that was a preset stays that preset */
        video_t v = m->video;
        for (int p = 0; p < VIDEO_PRESETS; p++) {
            v.anti_aliasing = video_presets[p].anti_aliasing;
            if (preset_of_v13(&v) == p) { m->video = v; break; }
        }
    }
    if (version < 12 && m->video.anti_aliasing == VIDEO_AA_OFF) {   /* v11 Performance stored OFF; that exact preset becomes 2X. A hand-picked OFF stays OFF. */
        video_t v = m->video;
        v.anti_aliasing = video_presets[VIDEO_PRESET_PERFORMANCE].anti_aliasing;
        if (preset_of_v13(&v) == VIDEO_PRESET_PERFORMANCE) m->video = v;
    }
    if (version < 13 && m->video.detail_distance == 4 && m->video.bump_distance == 0) {   /* old Balanced: 12 wu detail, bump off. A hand-picked pair saved at v13 stays. */
        video_t v = m->video;
        v.detail_distance = video_presets[VIDEO_PRESET_DEFAULT].detail_distance;
        v.bump_distance = video_presets[VIDEO_PRESET_DEFAULT].bump_distance;
        if (preset_of_v13(&v) == VIDEO_PRESET_DEFAULT) m->video = v;
    }
    if (version < 14) {   /* before OBJECT DISTANCE every prop and vehicle drew to the far clip: a save that was a preset takes that preset's distance, a hand-picked mix keeps FAR */
        int p = 0;
        for (; p < VIDEO_PRESETS; p++) {
            video_t v = m->video;
            v.object_distance = video_presets[p].object_distance;
            if (preset_of_v16(&v) == p) { m->video = v; break; }
        }
        if (p == VIDEO_PRESETS) m->video.object_distance = VIDEO_OBJECT_DISTANCE_FAR;
    }
    if (version < 15 && preset_of_v14(&m->video) == VIDEO_PRESET_XTREME)   /* an Xtreme save takes OBJECT DETAIL XTREME; a hand-picked FIDELITY stays */
        m->video.object_detail = video_presets[VIDEO_PRESET_XTREME].object_detail;
    if (version == 16 && m->video.reflection_environment == VIDEO_REFL_MEDIUM) {   /* a v16 Balanced save stored MEDIUM walls: Balanced again, BASIC */
        video_t v = m->video;
        v.reflection_environment = video_presets[VIDEO_PRESET_DEFAULT].reflection_environment;
        if (preset_of_v18(&v) == VIDEO_PRESET_DEFAULT) m->video = v;
    }
    if (version < 17 && preset_of_v16(&m->video) == VIDEO_PRESET_PERFORMANCE) {   /* a Performance save turns wall and vehicle reflections OFF; a hand-picked mix stays */
        m->video.reflection_environment = video_presets[VIDEO_PRESET_PERFORMANCE].reflection_environment;
        m->video.reflection_vehicles = video_presets[VIDEO_PRESET_PERFORMANCE].reflection_vehicles;
    }
    if (version < 19) {   /* ARMOUR DETAIL is new: a save that was a preset takes that preset's (Performance off), a hand-picked mix the default, ON */
        int p = preset_of_v18(&m->video);
        m->video.armour_detail = p != VIDEO_PRESET_CUSTOM ? video_presets[p].armour_detail : 1;
    }
    if (version < 20) {   /* a Fidelity or Xtreme save takes 16 CAST; a hand-picked 16 stays straight down */
        int p = preset_of_v19(&m->video);
        if (p != VIDEO_PRESET_CUSTOM) m->video.object_shadows = video_presets[p].object_shadows;
    }
    if (version < 21) {   /* an Xtreme save takes PARTICLES XTREME; a hand-picked 128 stays */
        int p = preset_of_saved(&m->video, version);
        if (p != VIDEO_PRESET_CUSTOM) m->video.particles = video_presets[p].particles;
    }
    if (version < 22) {   /* a Fidelity or Xtreme save takes LIGHTMAP + LIGHTS; a hand-picked LIGHTMAP stays */
        int p = preset_of_saved(&m->video, version);
        if (p != VIDEO_PRESET_CUSTOM) m->video.object_lighting = video_presets[p].object_lighting;
    }
    if (version < 23) {   /* an Xtreme save takes 16 VOLUME; a hand-picked 16 CAST stays */
        int p = preset_of_saved(&m->video, version);
        if (p != VIDEO_PRESET_CUSTOM) m->video.object_shadows = video_presets[p].object_shadows;
    }
    if (version < 24) {   /* a Balanced save takes 4 VOLUME, a Fidelity save 8 VOLUME; a hand-picked 8 or 16 CAST stays */
        int p = preset_of_saved(&m->video, version);
        if (p != VIDEO_PRESET_CUSTOM) m->video.object_shadows = video_presets[p].object_shadows;
    }
    if (version < 25) {   /* a preset save takes the v25 preset (cheapest -> most expensive); a hand-picked mix keeps its values */
        int p = preset_of_saved(&m->video, version);
        if (p != VIDEO_PRESET_CUSTOM) {
            video_t w = m->video;
            video_apply_preset(&w, p);
            w.res_index = m->video.res_index;   /* the resolution stays the player's (Xtreme's 320x240 is a recommendation) */
            m->video = w;
        }
    }
    if (version < 26) {   /* an Xtreme save takes ROOM + ALL LAMPS; a hand-picked ROOM + LAMPS stays */
        int p = preset_of_saved(&m->video, version);
        if (p != VIDEO_PRESET_CUSTOM) m->video.object_lighting = video_presets[p].object_lighting;
    }
    if (version < 27) {   /* a preset save takes the preset's new DRAW DISTANCE; a hand-picked percent stays */
        int p = preset_of_saved(&m->video, version);
        if (p != VIDEO_PRESET_CUSTOM) m->video.draw_distance = video_presets[p].draw_distance;
    }
    if (version < 28 && preset_of_saved(&m->video, version) == VIDEO_PRESET_DEFAULT) {   /* a Balanced save takes the v28 Balanced; a hand-picked mix stays */
        int res = m->video.res_index;
        video_apply_preset(&m->video, VIDEO_PRESET_DEFAULT);
        m->video.res_index = res;
    }
    if (version < 29) {   /* a preset save takes the preset's soft limb OBJECT SHADOWS; a hand-picked value stays */
        int p = preset_of_saved(&m->video, version);
        if (p != VIDEO_PRESET_CUSTOM) m->video.object_shadows = video_presets[p].object_shadows;
    }
    if (version < 31) {   /* a Performance save takes FOGGY HILL; a hand-picked deprecated value moves to its replacement in menu_sanitize (4 / 8 blobs ITALIAN, SOFT / FULL LIMBS FOGGY HILL) */
        int p = preset_of_saved(&m->video, version);
        if (p != VIDEO_PRESET_CUSTOM) m->video.object_shadows = video_presets[p].object_shadows;
    }
    if (version < 32) m->video.widescreen = m->video.widescreen ? VIDEO_SHAPE_169 : VIDEO_SHAPE_43;   /* the old on/off switch was 16:9 */
    menu_sanitize(m);
    m->video.campaign_fov = VIDEO_FOV_ANY; /* Preset migrations precede the new lens byte. */
    if (version < 37) {   /* v37: the old Balanced (object distance 24 wu, FOGGY HILL, reflection distance 24 wu, the rest as the preset) takes the new one; any other mix stays */
        video_t w = m->video;
        if (w.object_distance == 2 && w.object_shadows == VIDEO_SHADOW_FOGGY_HILL && w.reflection_distance == 4) {
            w.object_distance = video_presets[VIDEO_PRESET_DEFAULT].object_distance;
            w.object_shadows = video_presets[VIDEO_PRESET_DEFAULT].object_shadows;
            w.reflection_distance = video_presets[VIDEO_PRESET_DEFAULT].reflection_distance;
            if (saved_preset_of(&w) == VIDEO_PRESET_DEFAULT) m->video = w;
        }
    }
    {   /* 2026-10-23 (user: "Set Foggy Hills as default Balanced shadow"), by content, no version step: the Balanced of v37-38 (FAIRY) takes FOGGY HILL */
        video_t w = m->video;
        if (w.object_shadows == VIDEO_SHADOW_FAIRY) {
            w.object_shadows = VIDEO_SHADOW_FOGGY_HILL;
            if (saved_preset_of(&w) == VIDEO_PRESET_DEFAULT) m->video = w;
        }
    }
    if (version < 39) {   /* v39, once (user 2026-10-28): exactly the v38 Balanced takes DYNAMIC draw distance and DYNAMIC object detail, the v38 Fidelity keeps 90% and takes DYNAMIC object
                           * detail, the v38 Xtreme takes 100%; Performance is unchanged; a hand-picked mix keeps its values */
        for (int i = VIDEO_PRESET_DEFAULT; i < VIDEO_PRESETS; i++) {
            if ((m->video.draw_distance != VIDEO_DRAW_INDEX(90) && m->video.draw_distance != video_presets[i].draw_distance) || m->video.object_detail != v38_object[i]) continue;
            video_t w = m->video;
            w.draw_distance = video_presets[i].draw_distance;
            w.object_detail = video_presets[i].object_detail;
            if (match_v42(&w, 1) == i) { m->video.draw_distance = w.draw_distance; m->video.object_detail = w.object_detail; break; }
        }
    }
    if (!(m->unlocks & (int)MENU_FLAG_DRAW30)) {   /* 2026-10-25, once (byte 321, no version step): a save that was exactly Performance but for DRAW DISTANCE 50% takes the preset's 30%; any other mix keeps its percent */
        video_t w = m->video;
        if (w.draw_distance == VIDEO_DRAW_INDEX(50)) {
            w.draw_distance = video_presets[VIDEO_PRESET_PERFORMANCE].draw_distance;
            if (w.object_shadows == VIDEO_SHADOW_FOGGY_HILL) w.object_shadows = video_presets[VIDEO_PRESET_PERFORMANCE].object_shadows;   /* the shadow step below moves that one */
            if (saved_preset_match(&w, 1) == VIDEO_PRESET_PERFORMANCE) m->video.draw_distance = w.draw_distance;
        }
        m->unlocks |= (int)MENU_FLAG_DRAW30;
    }
    if (!(m->unlocks & (int)MENU_FLAG_SHADOW_PRESETS)) {   /* 2026-10-24, once (the flag is byte 321's, no version step): a save that was exactly Performance, Fidelity or Xtreme
                                                            * with the old FOGGY HILL takes that preset's new OBJECT SHADOWS (FAIRY, FOGGY HILL (HIGH)); any other mix stays */
        static const int moved[] = { VIDEO_PRESET_PERFORMANCE, VIDEO_PRESET_FIDELITY, VIDEO_PRESET_XTREME };
        for (unsigned i = 0; i < sizeof(moved) / sizeof(moved[0]); i++) {
            video_t w = m->video;
            if (w.object_shadows != VIDEO_SHADOW_FOGGY_HILL) break;
            w.object_shadows = video_presets[moved[i]].object_shadows;
            if (saved_preset_of(&w) == moved[i]) { m->video = w; break; }
        }
        m->unlocks |= (int)MENU_FLAG_SHADOW_PRESETS;
    }
    if (version >= 3) {   /* VEHICLE PARTICLES (2026-10-25, no version step): byte 319 bits 3-6 hold index + 1; 0 = a save from before it, which takes the preset it was (a Performance save gets 50 %), else 100 %: what a hand-picked mix had */
        const int stored = version >= 38 ? data[VIDEO_MORE_AT + 15] >> 3 & 15 : 0;   /* only a v38 blob carries it (an older build wrote zeros there) */
        if (stored >= 1 && stored <= VIDEO_VEHICLE_PARTICLE_COUNT) m->video.vehicle_particles = stored - 1;
        else {
            m->video.vehicle_particles = VIDEO_VEH_XTREME;
            for (int p = 0; p < VIDEO_PRESETS; p++) {
                video_t w = m->video;
                w.vehicle_particles = VIDEO_VEH_ANY;
                if (saved_preset_of(&w) == p) { m->video.vehicle_particles = video_presets[p].vehicle_particles; break; }
            }
        }
    }
    if (version >= 3) {   /* CUTSCENE DETAIL (2026-10-28, no version step): byte 323 bits 5-7 hold value + 1. 0 = a save from before it: the save that was a preset (the old
                           * Balanced: draw 40 %, Fidelity 75 %; their OBJECT DETAIL stays) takes the preset (the new draw distance and CUTSCENE DETAIL), any other mix keeps its OBJECT DETAIL for the cutscenes too (what it did) */
        const int stored = version >= 38 && size >= 324 ? data[SETTINGS_SIZE_V39 + 1] >> 5 : 0;
        if (stored >= 1 && stored <= VIDEO_DETAIL_LEVELS) m->video.cutscene_detail = stored - 1;
        else {
            m->video.cutscene_detail = video_object_tier(m->video.object_detail);   /* the tier (0..3), not the OBJECT DETAIL menu value */
            for (int pr = 0; pr < VIDEO_PRESETS; pr++) {
                video_t w = m->video;
                w.cutscene_detail = VIDEO_CUT_ANY;
                if (saved_preset_of(&w) != pr) continue;
                m->video.draw_distance = video_presets[pr].draw_distance;
                m->video.cutscene_detail = video_presets[pr].cutscene_detail;
                break;
            }
        }
    }
    int v43_preset = -1;
    if (version < 43) {   /* v43, once: exactly a v42 preset (any WATER RIPPLES) takes the v43 preset and its WATER RIPPLES; any other mix keeps every value */
        for (int p = 0; p < VIDEO_PRESETS; p++) {
            video_t w = m->video;
            v43_values(&w, p);
            if (video_preset_match(&w, 1) != p) continue;
            w.shader_water = video_presets[p].shader_water;
            m->video = w;
            v43_preset = p;
            break;
        }
    }
    if (version >= 38 && size >= SETTINGS_SIZE_V40 - 1 && data[324] >= VIDEO_FOV_MIN && data[324] <= VIDEO_FOV_MAX) {
        m->video.campaign_fov = data[324];
        if (v43_preset >= 0 && m->video.campaign_fov == v42_preset_fov(v43_preset)) m->video.campaign_fov = video_preset_fov(v43_preset);   /* v43: Fidelity's 70 -> 60 */
    } else {
        const int preset = video_preset_of(&m->video);
        m->video.campaign_fov = preset == VIDEO_PRESET_CUSTOM ? 70 : video_preset_fov(preset);
    }
    /* #218 EYE ADAPT: no row, always OFF (her order 2026-11-20): nothing to resolve */
#if PVR_FX_SUBSET
    if (m->video.fx_bloom_on == VIDEO_EYE_ANY || m->video.fx_rays_on == VIDEO_EYE_ANY) {   /* a save without them: the preset's (Performance OFF, the rest ON), any mix ON */
        const int on = video_preset_of(&m->video) != VIDEO_PRESET_PERFORMANCE;
        m->video.fx_bloom_on = m->video.fx_rays_on = (int8_t)on;
    }
    if (m->video.fx_normal == VIDEO_EYE_ANY || m->video.fx_diffraction == VIDEO_EYE_ANY) {   /* v44 NORMAL MAPS, DIFFRACTION: a save without the bits takes its preset's column (CUSTOM reads as Balanced's) */
        const int pr = video_preset_of(&m->video), p = pr == VIDEO_PRESET_CUSTOM ? VIDEO_PRESET_DEFAULT : pr;
        if (m->video.fx_normal == VIDEO_EYE_ANY) m->video.fx_normal = (int8_t)video_preset_rows[p].fx_normal;
        if (m->video.fx_diffraction == VIDEO_EYE_ANY) m->video.fx_diffraction = (int8_t)video_preset_rows[p].fx_diffraction;
    }
#endif
    video_preset_rows = rows_in_force;
    if (!lighting_marked) video_lighting_from_preset(&m->video);   /* #437: a save of this build keeps the player's value; an older one takes the preset's */
    video_shine_lock(&m->video);   /* her spec 2026-11-12: the three SHINE rows are gone, an old save's values read as the locked ones (so the preset below can match) */
    {   /* FIDELITY and XTREME were removed (her spec 2026-11-12): a save that holds one reads as BALANCED, the highest remaining preset; no version step */
        const int legacy = video_preset_legacy(&m->video);
        if (legacy >= video_presets_active && legacy < VIDEO_PRESETS) video_apply_preset(&m->video, VIDEO_PRESET_DEFAULT);
    }
    if (shadow_stored == VIDEO_SHADOW_MAP || shadow_stored == VIDEO_SHADOW_HIGH) {   /* SHADOW MAP removed (her order 2026-12-02, F-SHADOW-MAP-REMOVE): a save that is
                                                                                                          * a preset but for SHADOW MAP takes the preset's ROCKFORT; any other save reads ROCKFORT LOW (video_shadow_kept); no version step */
        video_t w = m->video;
        for (int p = 0; p < VIDEO_PRESETS; p++) {
            w.object_shadows = video_presets[p].object_shadows;
            if (video_preset_of(&w) == p) { m->video.object_shadows = w.object_shadows; break; }
        }
    }
    if (m->video.vehicle_particles == VIDEO_VEH_DEFAULT) {   /* SETTINGS DIET (her order 2026-11-15): a save that is the old Balanced (VEHICLE PARTICLES 70 %, the rest
                                                              * as Balanced; PARTICLES and REFLECTION DISTANCE keep their index, the step's value moved) takes 50 %; any mix keeps 70 % */
        video_t w = m->video;
        w.vehicle_particles = VIDEO_VEH_BALANCED;
        if (video_preset_of(&w) == VIDEO_PRESET_DEFAULT) m->video.vehicle_particles = VIDEO_VEH_BALANCED;
    }
    return 0;
}

_Static_assert(SETTINGS_MIN_GENERATION >= 1 && SETTINGS_MIN_GENERATION <= SETTINGS_GENERATION && SETTINGS_GENERATION < SETTINGS_GEN_MARK, "#283: the generation fits bits 0-6, the minimum is this build's or older");
int settings_generation(const uint8_t *data, size_t size) {
    return data && size > SETTINGS_GEN_BYTE && (data[SETTINGS_GEN_BYTE] & SETTINGS_GEN_MARK) ? data[SETTINGS_GEN_BYTE] & (SETTINGS_GEN_MARK - 1u) : 0;
}

/* her rule 2026-11-15: OBJECT DETAIL is LOW or DYNAMIC; DYNAMIC (STRONG), MEDIUM, HIGH and SUPER HIGH read DYNAMIC. Applied to a save of the current generation (settings_apply_saved), not inside
 * settings_unpack: its migrations of older saves still read the stored value. */
static void settings_retire_values(menu_t *m) { m->video.object_detail = video_object_sanitize(m->video.object_detail); }
int settings_apply_saved(menu_t *m, const uint8_t *data, size_t size) {
    if (settings_generation(data, size) >= SETTINGS_MIN_GENERATION) {
        const int r = settings_unpack(m, data, size);
        if (r == 0) settings_retire_values(m);
        return r;
    }
    menu_t *old = malloc(sizeof(*old));   /* menu_t is large: on the heap for the boot only, freed here (no resident byte) */
    if (!old) return -1;
    *old = *m;
    const int ok = settings_unpack(old, data, size) == 0;
    if (ok) {
        m->unlocks |= old->unlocks & (int)MENU_UNLOCK_H2_CHIEF;   /* found once, kept for good (menu.h); the FLAG bits are answers and switches: the defaults */
        m->played = old->played;                                   /* RECORDINGS: the scenes seen */
        memcpy(m->mp_name, old->mp_name, sizeof(m->mp_name));      /* the MULTIPLAYER name and armour: who the player is, not a setting */
        m->mp_armour = old->mp_armour;
        m->dirty = 1;
    }
    free(old);
    return ok ? 1 : -1;
}

#ifdef _arch_dreamcast
#include <kos.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include <stdlib.h>

#define FILE_NAME "HALOCFG"

/* First slot that has a memory card; the same card is used for load and save. */
static maple_device_t *card(void) {
    return maple_enum_type(0, MAPLE_FUNC_MEMCARD);
}

int settings_load(menu_t *m) {
    maple_device_t *dev = card();
    void *buf = NULL;
    int size = 0;
    if (!dev || vmufs_read(dev, FILE_NAME, &buf, &size) < 0)
        return -1;
    int result = -1;
    vmu_pkg_t pkg;
    if (vmu_pkg_parse(buf, (size_t)size, &pkg) == 0)
        result = settings_apply_saved(m, pkg.data, (size_t)pkg.data_len);   /* #283: an older generation keeps only its non-settings */
    free(buf);
    return result;
}

int settings_save(const menu_t *m) {
    maple_device_t *dev = card();
    if (!dev)
        return -1;
    uint8_t blob[SETTINGS_SIZE];
    settings_pack(m, blob);
    vmu_pkg_t pkg;
    memset(&pkg, 0, sizeof(pkg));
    strcpy(pkg.desc_short, "Halo DCE");
    strcpy(pkg.desc_long, "Halo settings");
    strcpy(pkg.app_id, "HaloDCE");
    pkg.data = blob;
    pkg.data_len = sizeof(blob);
    uint8_t *out = NULL;
    int out_size = 0;
    if (vmu_pkg_build(&pkg, &out, &out_size) < 0)
        return -1;
    int result = vmufs_write(dev, FILE_NAME, out, out_size, VMUFS_OVERWRITE) < 0 ? -1 : 0;
    free(out);
    return result;
}
#endif
