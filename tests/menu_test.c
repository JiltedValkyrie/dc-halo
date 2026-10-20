#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "campaign.h"
#include "map.h"

static uint64_t now;
static menu_sound_t tap(menu_t *m, unsigned key) {
    menu_update(m, 0, now += 20);
    return menu_update(m, key, now += 20);
}

int main(void) {
    menu_t m;
    menu_init(&m);
    assert(m.page == PAGE_TITLE && m.music_volume == 8);
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MAIN);
    menu_update(&m, INPUT_ACCEPT, now += 20);
    assert(m.page == PAGE_MAIN); /* Holding START must not activate Campaign. */
    tap(&m, INPUT_UP);
    assert(m.main_row == 4);
    tap(&m, INPUT_DOWN);
    assert(m.main_row == 0);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CAMPAIGN);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_SETTINGS && m.main_row == 1);
    tap(&m, INPUT_ACCEPT);
    assert(!m.music_enabled);
    tap(&m, INPUT_DOWN);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_LEFT);
    assert(m.music_volume == 0);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_RIGHT);
    assert(m.music_volume == 10);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(!m.effects_enabled);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.debug_info == 1 && m.dirty);   /* settings DEBUG INFO row: OFF -> SIMPLE */
    tap(&m, INPUT_RIGHT);
    assert(m.debug_info == 2);
    tap(&m, INPUT_RIGHT);
    assert(m.debug_info == 0);
    tap(&m, INPUT_LEFT);
    assert(m.debug_info == 2);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.god_mode && m.dirty);          /* session GOD MODE toggle */
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.effects_enabled && m.music_enabled && m.music_volume == 8 && m.debug_info == 0 && m.god_mode);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN && m.main_row == 1);
    tap(&m, INPUT_DOWN);
    uint64_t start = now;
    assert(m.main_row == 2);
    menu_update(&m, INPUT_DOWN, start + 399);
    assert(m.main_row == 2);
    menu_update(&m, INPUT_DOWN, start + 400);
    assert(m.main_row == 3);
    menu_update(&m, INPUT_DOWN, start + 539);
    assert(m.main_row == 3);
    menu_update(&m, INPUT_DOWN, start + 540);
    assert(m.main_row == 4);
    menu_update(&m, INPUT_DOWN, start + 680);
    assert(m.main_row == 0);
    now = start + 750;
    tap(&m, INPUT_UP | INPUT_DOWN);
    assert(m.main_row == 0);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_TITLE);
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CONTROLS);
    assert(m.controls.scheme == SCHEME_CLASSIC && !m.controls.invert_y && m.controls.look_sens == 5);
    tap(&m, INPUT_ACCEPT);
    assert(m.controls.scheme == SCHEME_FACE_MOVE);   /* A cycles the scheme */
    tap(&m, INPUT_LEFT);
    assert(m.controls.scheme == SCHEME_CLASSIC);
    tap(&m, INPUT_LEFT);
    assert(m.controls.scheme == SCHEME_KEY_MOUSE);   /* LEFT wraps */
    tap(&m, INPUT_RIGHT);
    tap(&m, INPUT_RIGHT);
    tap(&m, INPUT_RIGHT);
    assert(m.controls.scheme == SCHEME_DUAL_STICK);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.controls.invert_y);
    tap(&m, INPUT_DOWN);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_RIGHT);
    assert(m.controls.look_sens == 10);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_LEFT);
    assert(m.controls.look_sens == 1);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_REMAP && m.controls_row == 3);
    /* remap: pick a row and slot, accept starts a capture, the device reader gives the input back */
    assert(m.remap_row == 0 && m.remap_slot == 0 && !m.remap_capture);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_RIGHT);
    assert(m.remap_row == 1 && m.remap_slot == 1);
    tap(&m, INPUT_ACCEPT);
    assert(m.remap_capture);
    m.dirty = 0;
    menu_remap_apply(&m, IN_KEY + KEY_SPACE);
    assert(!m.remap_capture && m.dirty && m.controls.maps[SCHEME_DUAL_STICK].slot[ACT_BACK][1].input == IN_KEY + KEY_SPACE);
    tap(&m, INPUT_ACCEPT);
    menu_remap_apply(&m, 0);   /* cancelled: nothing changes */
    assert(m.controls.maps[SCHEME_DUAL_STICK].slot[ACT_BACK][1].input == IN_KEY + KEY_SPACE);
    tap(&m, INPUT_ACCEPT);
    menu_remap_apply(&m, CONTROLS_CAPTURE_CLEAR);   /* START clears the slot */
    assert(m.controls.maps[SCHEME_DUAL_STICK].slot[ACT_BACK][1].input == 0);
    for (int i = 0; i < REMAP_ROWS - 1; i++) tap(&m, INPUT_DOWN);
    assert(m.remap_row == 0);   /* wraps back to the top */
    tap(&m, INPUT_UP);
    assert(m.remap_row == ACT_COUNT);
    controls_bind(&m.controls.maps[SCHEME_DUAL_STICK], ACT_JUMP, 0, IN_PAD + PAD_DDOWN);
    tap(&m, INPUT_ACCEPT);   /* the last row restores this scheme */
    assert(m.controls.maps[SCHEME_DUAL_STICK].slot[ACT_JUMP][0].input == IN_PAD + PAD_A);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_CONTROLS && m.controls_row == 3);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_GUIDE);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_CONTROLS && m.controls_row == 4);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.controls.scheme == SCHEME_CLASSIC && !m.controls.invert_y && m.controls.look_sens == 5);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN && m.main_row == 3);
    tap(&m, INPUT_UP);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_VIDEO);
    assert(!m.video.widescreen && m.video.res_index == VIDEO_RES_DEFAULT && video_res_width[m.video.res_index] == 640);
    assert(video_res_width[0] == 320);   /* the 320x240 video mode */
    /* the tabs (menu.h video_tab_rows): at most 5 rows, QUALITY first on every tab, every option on exactly one tab */
    assert(m.video_tab == VIDEO_TAB_DISPLAY && video_tab_row_count[VIDEO_TAB_DISPLAY] == 5);
    int seen[VROW_FLASHLIGHT + 1] = { 0 };
    for (int t = 0; t < VIDEO_TABS; ++t) {
        assert(video_tab_row_count[t] >= 2 && video_tab_row_count[t] <= VIDEO_TAB_MAX_ROWS && video_tab_rows[t][0] == VROW_QUALITY);
        for (int r = 0; r < video_tab_row_count[t]; ++r) seen[video_tab_rows[t][r]]++;
    }
    assert(seen[VROW_QUALITY] == VIDEO_TABS);
    for (int id = VROW_QUALITY + 1; id <= VROW_FLASHLIGHT; ++id) assert(seen[id] == 1);
    assert(tap(&m, INPUT_TAB_PREV) == MENU_MOVE && m.video_tab == VIDEO_TABS - 1 && m.video_row == 0);   /* L wraps to the last tab */
    assert(tap(&m, INPUT_TAB_NEXT) == MENU_MOVE && m.video_tab == VIDEO_TAB_DISPLAY);                    /* R wraps back */
    tap(&m, INPUT_UP);
    assert(m.video_row == video_tab_row_count[VIDEO_TAB_DISPLAY] - 1);   /* UP wraps within the tab */
    tap(&m, INPUT_DOWN);
    assert(m.video_row == 0);
    tap(&m, INPUT_TAB_NEXT); tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN);
    assert(m.video_tab == VIDEO_TAB_WORLD && m.video_row == 2);
    tap(&m, INPUT_TAB_PREV);
    assert(m.video_tab == VIDEO_TAB_DISPLAY && m.video_row == 0);   /* a tab starts at its top row */
    /* QUALITY preset row: Balanced by default, LEFT/RIGHT step and stop at the ends, A wraps, any single change reads CUSTOM */
    assert(m.video_row == 0 && video_preset_of(&m.video) == 1);
    assert(tap(&m, INPUT_LEFT) == MENU_ACCEPT && video_preset_of(&m.video) == 0);
    assert(m.video.res_index == 0 && m.video.draw_distance == 0 && m.video.object_detail == 0 && m.video.particles == 0 &&
           !m.video.flash_objects && m.video.detail_distance == 0 && m.video.bump_distance == 0 &&
           m.video.reflection_environment == VIDEO_REFL_OFF && m.video.reflection_vehicles == VIDEO_REFL_OFF &&
           m.video.reflection_armour == VIDEO_REFL_BASIC &&   /* Performance: only the Chief's visor reflects */
           m.video.object_lighting == VIDEO_LIGHTING_SIMPLE && m.video.object_shadows == 0);   /* the fixed sun, no object shadows */
    assert(tap(&m, INPUT_LEFT) == MENU_SILENT);
    tap(&m, INPUT_RIGHT); tap(&m, INPUT_RIGHT);
    assert(video_preset_of(&m.video) == 2 && m.video.res_index == 1 && m.video.draw_distance == VIDEO_DRAW_COUNT - 1 &&
           m.video.object_detail == VIDEO_DETAIL_LEVELS - 1 && m.video.particles == VIDEO_PARTICLE_COUNT - 1 &&
           m.video.flash_objects && m.video.detail_distance == VIDEO_DETAIL_DISTANCE_COUNT - 1 &&
           m.video.bump_distance == VIDEO_BUMP_DISTANCE_COUNT - 1 && m.video.reflection_environment == VIDEO_REFL_FULL &&
           m.video.reflection_vehicles == VIDEO_REFL_FULL && m.video.reflection_armour == VIDEO_REFL_FULL &&
           video_reflection_distance[m.video.reflection_distance] == 16.0f &&
           m.video.object_lighting == VIDEO_LIGHTING_LIGHTMAP && m.video.object_shadows == VIDEO_SHADOW_COUNT - 1);   /* Fidelity: the max of everything */
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT);
    tap(&m, INPUT_ACCEPT);   /* A wraps */
    assert(video_preset_of(&m.video) == 0);
    tap(&m, INPUT_RIGHT);
    assert(video_preset_of(&m.video) == 1 && m.video.res_index == VIDEO_RES_DEFAULT && m.video.draw_distance == VIDEO_DRAW_DEFAULT);
    m.video.particles = 0;
    assert(video_preset_of(&m.video) == VIDEO_PRESET_CUSTOM);   /* one changed option: CUSTOM */
    tap(&m, INPUT_LEFT);   /* from CUSTOM either way gives Balanced */
    assert(video_preset_of(&m.video) == 1);
    m.video.detail_distance = 0;
    tap(&m, INPUT_RIGHT);
    assert(video_preset_of(&m.video) == 1);
    m.video.widescreen = 0;
    tap(&m, INPUT_DOWN);   /* WIDESCREEN; the display options are not part of a preset */
    m.dirty = 0;
    tap(&m, INPUT_ACCEPT);
    assert(m.video.widescreen && m.dirty);
    tap(&m, INPUT_DOWN);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_RIGHT);
    assert(m.video.res_index == 1 && video_res_width[1] == 640);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.res_index == 0 && video_res_width[0] == 320);
    tap(&m, INPUT_DOWN);
    assert(m.video.hud_margin == HUD_MARGIN_DEFAULT);
    tap(&m, INPUT_RIGHT);
    assert(m.video.hud_margin == HUD_MARGIN_MAX);
    tap(&m, INPUT_RIGHT);
    assert(m.video.hud_margin == HUD_MARGIN_MAX);
    for (int i = 0; i < 6; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.hud_margin == 0);
    /* WORLD: QUALITY, draw distance, detail distance, bump map. Draw distance defaults to 80% (Balanced), steps stop at the ends */
    assert(tap(&m, INPUT_TAB_NEXT) == MENU_MOVE && m.video_tab == VIDEO_TAB_WORLD && m.video_row == 0);
    assert(m.video.object_detail == VIDEO_DETAIL_DEFAULT && m.video.particles == VIDEO_PARTICLE_DEFAULT &&
           m.video.flash_objects && m.video.detail_distance == VIDEO_DETAIL_DISTANCE_DEFAULT &&
           m.video.bump_distance == VIDEO_BUMP_DISTANCE_DEFAULT && m.video.reflection_environment == VIDEO_REFL_MEDIUM &&
           m.video.reflection_vehicles == VIDEO_REFL_MEDIUM && m.video.reflection_armour == VIDEO_REFL_MEDIUM &&
           m.video.reflection_distance == VIDEO_REFLECTION_DISTANCE_DEFAULT && video_reflection_distance[VIDEO_REFLECTION_DISTANCE_DEFAULT] == 12.0f &&
           m.video.object_lighting == VIDEO_LIGHTING_DEFAULT && m.video.object_shadows == VIDEO_SHADOW_DEFAULT);
    assert(video_particle_cap[VIDEO_PARTICLE_DEFAULT] == 64 && video_detail_distance[VIDEO_DETAIL_DISTANCE_DEFAULT] == 9.0f);
    assert(video_shadow_cap[0] == 0 && video_shadow_cap[VIDEO_SHADOW_DEFAULT] == 8 && video_shadow_cap[VIDEO_SHADOW_COUNT - 1] == 16);
    tap(&m, INPUT_DOWN);
    assert(m.video_row == 1 && m.video.draw_distance == VIDEO_DRAW_DEFAULT && video_draw_scale[m.video.draw_distance] == 0.8f);
    assert(tap(&m, INPUT_RIGHT) == MENU_ACCEPT && m.video.draw_distance == VIDEO_DRAW_COUNT - 1);
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT && m.video.draw_distance == VIDEO_DRAW_COUNT - 1);
    for (int i = 0; i < 5; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.draw_distance == 0 && video_draw_scale[0] == 0.6f);
    tap(&m, INPUT_DOWN);   /* DETAIL DISTANCE */
    assert(m.video_row == 2);
    for (int i = 0; i < 9; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.detail_distance == 0 && video_detail_distance[0] == 0.0f);   /* off */
    tap(&m, INPUT_RIGHT);
    assert(m.video.detail_distance == 1);
    tap(&m, INPUT_DOWN);   /* BUMP MAP */
    assert(m.video_row == 3);
    for (int i = 0; i < 9; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.bump_distance == 0 && video_bump_distance[0] == 0.0f);
    tap(&m, INPUT_RIGHT);
    assert(m.video.bump_distance == 1);
    /* OBJECTS: QUALITY, object detail, object lighting, object shadows */
    tap(&m, INPUT_TAB_NEXT);
    assert(m.video_tab == VIDEO_TAB_OBJECTS && m.video_row == 0);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_LEFT);
    assert(m.video.object_detail == 0);
    tap(&m, INPUT_ACCEPT);   /* A cycles and wraps */
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_ACCEPT);
    assert(m.video.object_detail == 0);
    tap(&m, INPUT_DOWN);   /* OBJECT LIGHTING */
    assert(m.video_row == 2);
    tap(&m, INPUT_LEFT);
    assert(m.video.object_lighting == VIDEO_LIGHTING_SIMPLE && tap(&m, INPUT_LEFT) == MENU_SILENT);
    tap(&m, INPUT_ACCEPT);   /* A wraps */
    assert(m.video.object_lighting == VIDEO_LIGHTING_LIGHTMAP);
    tap(&m, INPUT_DOWN);   /* OBJECT SHADOWS */
    assert(m.video_row == 3);
    for (int i = 0; i < 5; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.object_shadows == 0 && video_shadow_cap[m.video.object_shadows] == 0);   /* off */
    tap(&m, INPUT_RIGHT);
    assert(m.video.object_shadows == 1);
    /* REFLECTIONS: QUALITY, wall, distance, vehicle, armour */
    tap(&m, INPUT_TAB_NEXT);
    assert(m.video_tab == VIDEO_TAB_REFLECTIONS && m.video_row == 0 && video_tab_row_count[VIDEO_TAB_REFLECTIONS] == 5);
    tap(&m, INPUT_DOWN);   /* WALL REFLECTIONS: off, basic, medium, full */
    assert(m.video_row == 1 && m.video.reflection_environment == VIDEO_REFL_MEDIUM);
    tap(&m, INPUT_RIGHT);
    assert(m.video.reflection_environment == VIDEO_REFL_FULL && tap(&m, INPUT_RIGHT) == MENU_SILENT);
    for (int i = 0; i < 3; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.reflection_environment == VIDEO_REFL_OFF);
    tap(&m, INPUT_DOWN);   /* REFLECTION DISTANCE */
    assert(m.video_row == 2);
    tap(&m, INPUT_RIGHT);
    assert(video_reflection_distance[m.video.reflection_distance] == 16.0f);
    tap(&m, INPUT_DOWN);   /* VEHICLE REFLECTIONS */
    assert(m.video_row == 3);
    tap(&m, INPUT_LEFT);
    assert(m.video.reflection_vehicles == VIDEO_REFL_BASIC);
    tap(&m, INPUT_DOWN);   /* ARMOUR REFLECTIONS */
    assert(m.video_row == 4);
    m.dirty = 0;
    tap(&m, INPUT_RIGHT);
    assert(m.video.reflection_armour == VIDEO_REFL_FULL && m.dirty);
    /* EFFECTS: QUALITY, particles, flashlight on objects */
    tap(&m, INPUT_TAB_NEXT);
    assert(m.video_tab == VIDEO_TAB_EFFECTS && m.video_row == 0);
    tap(&m, INPUT_DOWN);
    for (int i = 0; i < 5; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.particles == 0 && video_particle_cap[0] == 32);
    tap(&m, INPUT_DOWN);
    m.dirty = 0;
    tap(&m, INPUT_ACCEPT);
    assert(!m.video.flash_objects && m.dirty);
    /* QUALITY is the first row of every tab: from here it applies a preset to every option, whatever tab it was picked on */
    tap(&m, INPUT_DOWN);
    assert(m.video_row == 0 && video_preset_of(&m.video) == VIDEO_PRESET_CUSTOM);
    tap(&m, INPUT_RIGHT);   /* from CUSTOM: Balanced */
    assert(video_preset_of(&m.video) == 1 && m.video.particles == VIDEO_PARTICLE_DEFAULT && m.video.flash_objects &&
           m.video.reflection_armour == VIDEO_REFL_MEDIUM && m.video.object_shadows == VIDEO_SHADOW_DEFAULT);
    /* DISPLAY again; RESTORE DEFAULTS restores every tab's options (and the display ones), the last row of DISPLAY */
    m.video.particles = 0; m.video.reflection_vehicles = VIDEO_REFL_BASIC; m.video.draw_distance = 2;
    tap(&m, INPUT_TAB_NEXT);
    assert(m.video_tab == VIDEO_TAB_DISPLAY && m.video_row == 0);
    for (int i = 0; i < 4; ++i) tap(&m, INPUT_DOWN);
    assert(m.video_row == 4 && video_tab_rows[VIDEO_TAB_DISPLAY][m.video_row] == VROW_DEFAULTS);
    assert(tap(&m, INPUT_RIGHT) == MENU_SILENT);   /* an action row: only A */
    tap(&m, INPUT_ACCEPT);
    assert(!m.video.widescreen && m.video.res_index == VIDEO_RES_DEFAULT && m.video.hud_margin == HUD_MARGIN_DEFAULT);
    assert(m.video.draw_distance == VIDEO_DRAW_DEFAULT && m.video.object_detail == VIDEO_DETAIL_DEFAULT &&
           m.video.particles == VIDEO_PARTICLE_DEFAULT && m.video.flash_objects &&
           m.video.detail_distance == VIDEO_DETAIL_DISTANCE_DEFAULT && m.video.bump_distance == VIDEO_BUMP_DISTANCE_DEFAULT &&
           m.video.reflection_environment == VIDEO_REFL_MEDIUM && m.video.reflection_vehicles == VIDEO_REFL_MEDIUM &&
           m.video.reflection_armour == VIDEO_REFL_MEDIUM && m.video.reflection_distance == VIDEO_REFLECTION_DISTANCE_DEFAULT &&
           m.video.object_lighting == VIDEO_LIGHTING_DEFAULT && m.video.object_shadows == VIDEO_SHADOW_DEFAULT);
    m.video.res_index = 99;
    m.video.hud_margin = 99;
    m.video.draw_distance = -4; m.video.object_detail = 9; m.video.particles = 9; m.video.flash_objects = 5;
    m.video.detail_distance = 99; m.video.bump_distance = 99; m.video.reflection_distance = 99;
    m.video.reflection_environment = 7; m.video.reflection_vehicles = 7; m.video.reflection_armour = -2;
    m.video.object_lighting = 9; m.video.object_shadows = -3;
    menu_sanitize(&m);
    assert(m.video.object_lighting == VIDEO_LIGHTING_COUNT - 1 && m.video.object_shadows == 0);
    assert(m.video.res_index == VIDEO_RES_COUNT - 1 && m.video.hud_margin == HUD_MARGIN_MAX);
    assert(m.video.draw_distance == 0 && m.video.object_detail == VIDEO_DETAIL_LEVELS - 1 &&
           m.video.particles == VIDEO_PARTICLE_COUNT - 1 && m.video.flash_objects == 1 &&
           m.video.detail_distance == VIDEO_DETAIL_DISTANCE_COUNT - 1 && m.video.bump_distance == VIDEO_BUMP_DISTANCE_COUNT - 1 &&
           m.video.reflection_distance == VIDEO_REFLECTION_DISTANCE_COUNT - 1 && m.video.reflection_environment == VIDEO_REFL_FULL &&
           m.video.reflection_vehicles == VIDEO_REFL_FULL && m.video.reflection_armour == VIDEO_REFL_OFF);
    tap(&m, INPUT_TAB_NEXT);   /* a tab the page is left from: B goes to the main menu, the tab is remembered */
    assert(m.video_tab == VIDEO_TAB_WORLD);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN && m.main_row == 2);
    assert(tap(&m, INPUT_TAB_NEXT) == MENU_SILENT && tap(&m, INPUT_TAB_PREV) == MENU_SILENT && m.page == PAGE_MAIN);   /* the triggers mean nothing here */
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CREDITS);
    menu_init(&m);
    assert(m.difficulty == 1 && !m.campaign_active);
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CAMPAIGN && !m.launch_level);
    /* idle rows: START, LEVEL, DIFFICULTY, START POINT */
    tap(&m, INPUT_DOWN);
    assert(m.campaign_row == 1 && m.level == 0);             /* level select: OpenCE map order, a10 first */
    tap(&m, INPUT_RIGHT);
    assert(m.level == 1 && m.start_section == 0);            /* a30 */
    tap(&m, INPUT_LEFT); tap(&m, INPUT_LEFT);
    assert(m.level == MAP_COUNT - 1);                        /* wraps to d40 */
    tap(&m, INPUT_RIGHT);
    assert(m.level == 0);
    tap(&m, INPUT_ACCEPT);
    assert(!m.launch_level && m.page == PAGE_CAMPAIGN);      /* the level row never launches */
    tap(&m, INPUT_DOWN);
    for (int i = 0; i < 8; i++) tap(&m, INPUT_RIGHT);
    assert(m.difficulty == 3 && !m.dirty);
    tap(&m, INPUT_ACCEPT);
    assert(!m.launch_level && m.page == PAGE_CAMPAIGN); /* Difficulty row never launches. */
    for (int i = 0; i < 8; i++) tap(&m, INPUT_LEFT);
    assert(m.difficulty == 0);
    tap(&m, INPUT_DOWN);
    assert(m.campaign_row == 3 && m.start_section == 0);   /* start point row */
    tap(&m, INPUT_RIGHT);
    tap(&m, INPUT_RIGHT);
    assert(m.start_section == 2);
    tap(&m, INPUT_ACCEPT);
    assert(!m.launch_level && m.page == PAGE_CAMPAIGN);    /* like difficulty, never launches */
    for (int i = 0; i < 3; i++) tap(&m, INPUT_LEFT);
    assert(m.start_section == CAMPAIGN_SECTIONS - 1);      /* wraps over a10's sections */
    /* a30 is a compiled campaign (vehicles spec P-A4): it offers its beginning only; changing the level resets the start point */
    m.campaign_row = 1;
    tap(&m, INPUT_RIGHT);
    assert(m.level == 1 && m.start_section == 0);
    m.campaign_row = 3;
    tap(&m, INPUT_RIGHT);
    assert(m.start_section == 0);
    /* a50 is a compiled campaign too (work item J1): its beginning only */
    m.campaign_row = 1;
    tap(&m, INPUT_RIGHT);
    assert(m.level == 2 && m.start_section == 0);
    m.campaign_row = 3;
    tap(&m, INPUT_RIGHT);
    assert(m.start_section == 0);
    /* an Alpha map's start points are its BSPs: b30 has two */
    m.campaign_row = 1;
    tap(&m, INPUT_RIGHT);
    assert(m.level == 3 && m.start_section == 0);
    m.campaign_row = 3;
    tap(&m, INPUT_RIGHT);
    assert(m.start_section == 1);
    tap(&m, INPUT_RIGHT);
    assert(m.start_section == 0);                          /* wraps by map_start_count */
    m.level = 0;
    m.start_section = 0;
    tap(&m, INPUT_DOWN);
    assert(m.campaign_row == 0);
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 1 && m.page == PAGE_MAIN);
    m.launch_level = 0;
    m.campaign_active = 1;
    /* a game in progress: RESUME, RESTART CHECKPOINT, NEW CAMPAIGN, LEVEL, DIFFICULTY, START POINT, ABANDON */
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 2); /* Resume preserves active state. */
    m.launch_level = 0;
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 3); /* Explicit checkpoint restart. */
    m.launch_level = 0;
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 1); /* Explicit new campaign. */
    m.launch_level = 0;
    tap(&m, INPUT_ACCEPT);
    for (int i = 0; i < 4; i++) tap(&m, INPUT_DOWN);   /* past level, difficulty and start point */
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 4); /* Explicit abandon. */
    m.launch_level = 0;
    m.campaign_active = 0;
    tap(&m, INPUT_ACCEPT);
    menu_update(&m, 0, now += 20);
    assert(m.campaign_row == 0); /* A stale paused row cannot launch wrong command. */
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN && !m.launch_level);
    menu_init(&m);
    m.campaign_active=1;m.page=PAGE_PAUSE;
    assert(!m.debug_info);
    tap(&m,INPUT_UP);assert(m.pause_row==4);
    tap(&m,INPUT_UP);assert(m.pause_row==3);
    tap(&m,INPUT_ACCEPT);assert(m.debug_info && !m.launch_level && m.dirty);   /* persisted: saved once back on the main menu */
    menu_update(&m,INPUT_ACCEPT,now+=20);assert(m.debug_info); /* Held A cannot toggle twice. */
    tap(&m,INPUT_LEFT);assert(!m.debug_info && !m.launch_level);
    tap(&m,INPUT_RIGHT);assert(m.debug_info);
    tap(&m,INPUT_UP);tap(&m,INPUT_ACCEPT);assert(m.page==PAGE_MAIN);
    tap(&m,INPUT_BACK);assert(m.page==PAGE_PAUSE && m.debug_info);
    tap(&m,INPUT_BACK);assert(m.launch_level==2);
    m.launch_level=0;m.pause_row=1;
    tap(&m,INPUT_ACCEPT);assert(m.launch_level==3);
    m.launch_level=0;m.pause_row=4;
    tap(&m,INPUT_ACCEPT);assert(m.launch_level==4);
    m.launch_level=0;m.pause_row=0;
    tap(&m,INPUT_ACCEPT);assert(m.launch_level==2);
    /* a campaign save on the VMU: CONTINUE heads the idle CAMPAIGN page and the rows below it move down by one */
    menu_init(&m);
    m.save_present=1;m.save_map=0;m.save_difficulty=2;
    tap(&m,INPUT_ACCEPT);tap(&m,INPUT_ACCEPT);
    assert(m.page==PAGE_CAMPAIGN && m.campaign_row==0 && !m.launch_level);
    tap(&m,INPUT_DOWN);tap(&m,INPUT_DOWN);
    assert(m.campaign_row==2);                                /* LEVEL */
    tap(&m,INPUT_RIGHT);assert(m.level==1);
    tap(&m,INPUT_LEFT);
    tap(&m,INPUT_DOWN);tap(&m,INPUT_DOWN);
    assert(m.campaign_row==4);                                /* START POINT, the last of five */
    tap(&m,INPUT_DOWN);assert(m.campaign_row==0);
    tap(&m,INPUT_ACCEPT);assert(m.launch_level==5 && m.page==PAGE_MAIN);
    m.launch_level=0;
    m.page=PAGE_CAMPAIGN;m.campaign_row=1;
    tap(&m,INPUT_ACCEPT);assert(m.launch_level==1);           /* START still begins a new campaign */
    m.launch_level=0;
    menu_init(&m);
    tap(&m,INPUT_ACCEPT);tap(&m,INPUT_ACCEPT);
    tap(&m,INPUT_UP);assert(m.campaign_row==3);               /* no save: four rows as before */
    /* Long modal help remains reachable; scroll stops at both edges, A/B still resume. */
    menu_init(&m); m.page = PAGE_HELP;
    strcpy(m.help,"one\ntwo\nthree\nfour\nfive\nsix\nseven\neight\nnine\nten\neleven\ntwelve");
    assert(menu_help_lines(m.help) == 12);
    assert(tap(&m,INPUT_UP) == MENU_SILENT && !m.help_scroll);
    for (int i=0;i<20;i++) tap(&m,INPUT_DOWN);
    assert(m.help_scroll == 2 && !m.launch_level);
    tap(&m,INPUT_UP); assert(m.help_scroll == 1);
    tap(&m,INPUT_BACK); assert(m.launch_level == 2);
    char line[MENU_HELP_COLUMNS+1], unbroken[130];
    memset(unbroken,'W',129); unbroken[129]=0;
    const char *rest=menu_help_line(unbroken,line);
    assert(strlen(line)==MENU_HELP_COLUMNS && rest==unbroken+MENU_HELP_COLUMNS);
    assert(menu_help_lines(unbroken)==3);
    rest=menu_help_line("first\n\nlast",line); assert(!strcmp(line,"first"));
    rest=menu_help_line(rest,line); assert(!line[0] && !strcmp(rest,"last"));
    puts("Menu navigation, repeat, volume bounds, toggles and reset: PASS");
}
