#include "map.h"
#include "menu.h"
#if defined(MP_SPECTATE) && MP_SPECTATE
int menu_mp_spectate;
#endif
#include "lang.h"
#include "pvr_fx.h"   /* #303: the SH4DER rows' step counts (plain header) */
#include "firefight_players.h"   /* PLAYERS: ffa_players_from_flags */
#include "outpost_profile.h"    /* OUTPOST: the PROFILE page's picklists */
#include "outpost_roster_data.h"  /* OUTPOST: the ROSTER page */
#include "outpost_base.h"         /* ... BARRACKS caps the recruits */
#include "outpost_talk.h"         /* the TALK page's answers (weak: NULL where outpost_talk.c is not linked) */
#include "theatre.h"
#include "outpost_docs.h"         /* the ARCHIVE: which documents are open and read */
#include "outpost_chain.h"        /* STORY: the 27 contracts, their state and the unlock rules */
#include "campaign.h"
#include "profile.h"   /* #23 ACHIEVEMENTS / #33 SKULLS pages: the profile (profile_save.h) */
#include "dce_mem.h"
#include "mp_player_name.h"   /* reserved callsigns */
prf_state_t profile;   /* the one profile of the session (profile.h); profile_vmu.c loads and writes it, level.c earns into it. Defined here so every build that has the menu has it */
#include <stdio.h>
#include <string.h>
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include "map_mp.h"   /* MULTIPLAYER: the match maps (MP ELF only) */
#include "net/directory_browser.h"
#include "menu_mp_opt.h"   /* GAME OPTIONS (UI-12) */
#endif
#include "serial_out.h"   /* F-SERIAL-OFF: DEBUG SERIAL LOG steps */
#include "bbalog.h"   /* DEBUG NET LOG (a PARITYTEST image only) */

static void audio_defaults(menu_t *m) {
    m->music_enabled = 1;
    m->music_volume = 8;
    m->effects_enabled = 1;
}

static void defaults(menu_t *m) {
    audio_defaults(m);
    m->rumble_strength = RUMBLE_STRENGTH_DEFAULT;
    m->weapon_shake = 1;   /* #173 */
    m->heartbeat = 1;   /* F-RUMBLE-HEARTBEAT */
    m->debug_info = 0;
    m->unlocks &= ~(int)MENU_FLAG_ALT_CHIEF;   /* MASTER CHIEF back to the first model; what was found stays found */
    m->subtitles = MENU_SUBS_FOLLOW;   /* SUBTITLES follows the language again; LANGUAGE stays (who reads, not a setting) */
    vmu_screens_defaults(m->vmu_screen);
}

int menu_rumble_percent(int index) {
    static const int percent[RUMBLE_STRENGTH_STEPS] = { 0, 25, 50, 75, 100, 125, 150 };
    return percent[index >= 0 && index < RUMBLE_STRENGTH_STEPS ? index : RUMBLE_STRENGTH_DEFAULT];
}

static int main_mode(const menu_t *m);
static int settings_shown(const menu_t *m, int id) {
    if (id == SROW_LANGUAGE) return !m->campaign_active && !lang_locked() && (lang_offered & ~(1u << LANG_EN)) != 0;   /* F-LANG-TABLE: only past English (Lead 11-13: a row that does nothing does not ship);
                                                       only off a level (11-13: no switching in game; every in-level menu sets campaign_active) */
    if (id == SROW_SUBTITLES) return (lang_offered & ~(1u << LANG_EN)) != 0 || lang_subtitle_data;
    if (id == SROW_CHIEF) return (m->unlocks & (int)MENU_UNLOCK_H2_CHIEF) != 0;
    if (id == SROW_DEBUG) return menu_dev_image && main_mode(m) != 2;
    return id != SROW_VIDEO || main_mode(m) != 2;
}

/* #212: the first start's last question, TV FILTER, when that answer is missing (any older save: once, on TITLE + A), OFF highlighted. A PARITYTEST image (SERIAL_VERBOSE) or a dev image
 * goes straight on WITHOUT saving an answer: a probe boot is never stopped, and the save still asks on a tester image. */
#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0   /* serial_tier.h's default: the image's -D (a PARITYTEST image: 1) */
#endif
static void to_main(menu_t *m) {
    m->filter_row = VIDEO_CRT_OFF;
    m->page = m->filter_asked || SERIAL_VERBOSE || menu_dev_image ? PAGE_MAIN : PAGE_FILTER_ASK;
}

/* The first start goes on to EXPERIENCE when that answer is missing (a save older than v43 counts as answered), Balanced highlighted */
static void after_theme(menu_t *m) {
    m->experience_row = VIDEO_PRESET_DEFAULT;
    if (m->experience_asked) to_main(m);
    else m->page = PAGE_EXPERIENCE;
}

/* The first start goes on to THEME when that answer is missing (a save older than v42 counts as answered) */
static void after_scheme(menu_t *m) {
    m->theme_row = m->theme;
    if (m->theme_asked) after_theme(m);
    else m->page = PAGE_THEME_ASK;
}

int menu_subtitles_on(const menu_t *m) { return m->subtitles == MENU_SUBS_FOLLOW ? m->language != LANG_EN : m->subtitles == MENU_SUBS_ON; }

int menu_settings_rows(const menu_t *m) {
    int n = 0;
    for (int id = 0; id < SROW_IDS; id++) n += settings_shown(m, id);
    return n;
}

int menu_settings_row_id(const menu_t *m, int row) {
    for (int id = 0; id < SROW_IDS; id++) if (settings_shown(m, id) && row-- == 0) return id;
    return SROW_DEFAULTS;
}

#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
static const int vmu_defaults[VMU_SLOTS] = { VMU_SCREEN_LEADERBOARD, VMU_SCREEN_CORTANA };   /* F-VMU-LOADOUT (11-03); VMU 1 LEADERBOARD (user 11-05): LOADOUT shows outside a match (vmu.c) */
#else
static const int vmu_defaults[VMU_SLOTS] = { VMU_SCREEN_LOADOUT, VMU_SCREEN_CORTANA };   /* F-VMU-LOADOUT (11-03) */
#endif
void vmu_screens_defaults(int screens[VMU_SLOTS]) { dce_memcpy(screens, vmu_defaults, sizeof(vmu_defaults)); }

const char *vmu_screen_name(int screen) {
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
    static const char *const names[VMU_SCREEN_COUNT] = { "FPS COUNTER", "HALO LOGO", /* LANG DEV BEGIN */ "TRIS / VERTS", "POSITION", "FRAME TIME", /* LANG DEV END */ "CORTANA", "LOADOUT", "LEADERBOARD" };
#else
    static const char *const names[VMU_SCREEN_COUNT] = { "FPS COUNTER", "HALO LOGO", /* LANG DEV BEGIN */ "TRIS / VERTS", "POSITION", "FRAME TIME", /* LANG DEV END */ "CORTANA", "LOADOUT" };
#endif
    return screen >= 0 && screen < VMU_SCREEN_COUNT ? names[screen] : "?";
}

const char *vmu_screen_note(int screen) {   /* MENU_WORDING.md G3i and section 10 (Gouache + Scholar) */
    static const char *const notes[VMU_SCREEN_COUNT] = { "Frames a second, big digits.", "The Halo mark.", "For testers.", "For testers.", "For testers.",
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
                                                         "Cortana keeps you company.", "Your guns, ammo and grenades on the little screen.", "Match kills, deaths and ratios, one player at a time." };
#else
                                                         "Cortana keeps you company.", "Your guns, ammo and grenades on the little screen." };
#endif
    return screen >= 0 && screen < VMU_SCREEN_COUNT ? notes[screen] : "";
}

#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
/* The picker's order: the player's four, then the test screens on a debug image. HALO LOGO is in no list. */
static const int vmu_order[] = { VMU_SCREEN_LOADOUT, VMU_SCREEN_CORTANA, VMU_SCREEN_FPS, VMU_SCREEN_LEADERBOARD, VMU_SCREEN_GEOMETRY, VMU_SCREEN_POSITION, VMU_SCREEN_FRAME };
#define VMU_ORDER_PLAYER 4
#else
/* The picker's order: the player's three, then the test screens on a debug image. HALO LOGO is in no list. */
static const int vmu_order[] = { VMU_SCREEN_LOADOUT, VMU_SCREEN_CORTANA, VMU_SCREEN_FPS, VMU_SCREEN_GEOMETRY, VMU_SCREEN_POSITION, VMU_SCREEN_FRAME };
#define VMU_ORDER_PLAYER 3
#endif
static int vmu_order_count(void) { return menu_dev_image ? (int)(sizeof(vmu_order) / sizeof(vmu_order[0])) : VMU_ORDER_PLAYER; }

int vmu_screen_offered(int screen) {
    for (int i = 0; i < vmu_order_count(); i++) if (vmu_order[i] == screen) return 1;
    return 0;
}

int vmu_screen_effective(const int *screens, int slot) {
    if (slot < 0 || slot >= VMU_SLOTS) return -1;
    const int s = screens ? screens[slot] : vmu_defaults[slot];
    return vmu_screen_offered(s) ? s : vmu_defaults[slot];   /* the save keeps what it holds; a test screen comes back with the debug code */
}

void vmu_screen_step(int screens[VMU_SLOTS], int slot, int back) {
    const int n = vmu_order_count(), cur = vmu_screen_effective(screens, slot);
    int at = 0;
    while (at < n && vmu_order[at] != cur) at++;
    screens[slot] = vmu_order[(at + (back ? n - 1 : 1)) % n];
}

void vmu_screens_migrate(int screens[VMU_SLOTS], uint8_t *spare) {   /* Lead 11-03: only all four nibbles at the old defaults; any choice the player made is kept */
    if (screens[0] == VMU_SCREEN_CORTANA && screens[1] == VMU_SCREEN_FPS && *spare == VMU_SPARE_DEFAULT) { vmu_screens_defaults(screens); *spare = VMU_SPARE_CHOSEN; }
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
    else if (screens[0] == VMU_SCREEN_LOADOUT && screens[1] == VMU_SCREEN_CORTANA && *spare == VMU_SPARE_DEFAULT) { vmu_screens_defaults(screens); *spare = VMU_SPARE_CHOSEN; }   /* the 11-03 pair, never chosen: LEADERBOARD (user 11-05) */
#endif
}

static void controls_defaults(menu_t *m) {
    m->controls.scheme = SCHEME_FACE_MOVE;   /* 2026-10-23: SOUTHPAW (STICK LOOKS) is the default; a saved scheme byte is kept */
    m->controls.invert_y = 0;
    m->controls.look_sens = 5;
    m->controls.second_stick = STICK2_AUTO; controls_second_stick_mode = STICK2_AUTO;   /* #442 */
    for (int s = 0; s < CONTROLS_SCHEMES; s++) controls_scheme_defaults(&m->controls.maps[s], s);
    m->controls.rod_on = 0; controls_rod_mode = 0;   /* FISHING ROD (EXP): OFF, the automatic level */
    m->controls.rod_level = 0;
    dce_memset(m->controls.rod_rest, 0, sizeof(m->controls.rod_rest));
}

const int video_res_width[VIDEO_RES_COUNT] = { 320, 640, 768 };
const int video_res_height[VIDEO_RES_COUNT] = { 240, 480, 480 };

float video_xsq(int res_index, int shape) {
    static const int frame_w[VIDEO_RES_COUNT] = { 4, 4, 8 }, frame_h[VIDEO_RES_COUNT] = { 3, 3, 5 };   /* 320x240 and 640x480 are 4:3, 768x480 is 8:5 = 16:10 */
    static const int shape_w[VIDEO_SHAPE_COUNT] = { 4, 8, 16 }, shape_h[VIDEO_SHAPE_COUNT] = { 3, 5, 9 };
    if (res_index < 0 || res_index >= VIDEO_RES_COUNT) res_index = VIDEO_RES_DEFAULT;
    if (shape < 0 || shape >= VIDEO_SHAPE_COUNT) shape = VIDEO_SHAPE_43;
    return (float)(frame_w[res_index] * shape_h[shape]) / (float)(frame_h[res_index] * shape_w[shape]);
}

/* The 768x480 rules, applied wherever the video options are set: 2X anti-aliasing off (its tiles double the frame's), the shape 16:10 or 16:9. */
static void video_wide_fix(video_t *v) {
    if (v->res_index != VIDEO_RES_WIDE) return;
    v->anti_aliasing = VIDEO_AA_OFF;
    if (v->widescreen == VIDEO_SHAPE_43) v->widescreen = VIDEO_SHAPE_1610;
}
/* Dreamcast performance options; the last (draw, particles) or 12 wu (detail) step is the behaviour before the options existed. */
int menu_dyndist_live_pct;
int video_draw_percent(int index) { return index >= 0 && index < VIDEO_DRAW_COUNT ? (int)(video_draw_scale[index] * 100.0f + 0.5f) : 90; }
const float video_draw_scale[VIDEO_DRAW_COUNT] = { 0.3f, 0.35f, 0.4f, 0.45f, 0.5f, 0.55f, 0.6f, 0.65f, 0.7f, 0.75f, 0.8f, 0.85f, 0.9f, 0.95f, 1.0f };
const uint8_t video_vehicle_particle_pct[VIDEO_VEHICLE_PARTICLE_COUNT] = { 25, 40, 50, 60, 70, 80, 90, 100 };   /* VEHICLE PARTICLES (src/vehicle_fx_density.h); the presets pick 50 / 70 / 80 / 100 */
/* index 3: the whole pool (fx.h FX_MAX); index 2 Balanced 96 (128 before the settings diet,
 * 2026-11-15) */
const int video_particle_cap[VIDEO_PARTICLE_COUNT] = { 32, 64, 96, 256 };
const float video_detail_distance[VIDEO_DETAIL_DISTANCE_COUNT] = { 0.0f, 3.0f, 6.0f, 9.0f, 12.0f, 16.0f, 24.0f };
const int video_shadow_cap[VIDEO_SHADOW_COUNT] = { 0, 4, 8, 16, 32, 8, 16, 16, 16, 32, 32, 16, 16, 32, 16, 32, 32 };   /* FAIRY and both FOGGY HILL: every visible character up to 32 (2026-10-24) */
const uint8_t video_shadow_cast[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
const uint8_t video_shadow_fairy[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 1, 0, 0, 1, 0, 2, 2, 1, 1, 1, 1, 1, 1 };   /* FAIRY 1 (2026-10-22); FOGGY HILL (LOW) / (HIGH) 2: the cones for every visible character within 20 wu (2026-10-24; the nearest six before), the blob past it; CALIBUR and WORLD SERIES 1, plain FAIRY (2026-10-23: beyond the volume range a character takes FAIRY's behaviour; "I don't want Foggy Hill on anything except Foggy Hill": no blob for the rest) */
const uint8_t video_shadow_volume[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 0, 1, 1, 2, 0, 0, 0, 2, 2, 0, 2, 0, 0 };
const uint8_t video_shadow_mesh[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 0, 1, 0, 0 };   /* WORLD SERIES (LOW) / (HIGH) (2026-10-22); CALIBUR (3, 2026-10-23) was removed 2026-11-27 */
const uint8_t video_shadow_soft[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 3, 3, 0, 0, 0, 0, 0, 0 };   /* 13 and 15 (and 16): never read since 2026-12-02 (they load as ROCKFORT LOW, video_shadow_kept); 0 since 2026-11-30 (#486) */   /* only FOGGY HILL (10, and the deprecated 8 / 9 that load as it) has the soft limbs (2026-10-23: "I don't want Foggy Hill on anything except Foggy Hill"): ITALIAN, FAIRY, CALIBUR and WORLD SERIES none, not even in cutscenes */
const uint8_t video_shadow_vehicles[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0 };   /* WORLD SERIES (HIGH) and (COLOUR): the vehicles' volumes too (2026-10-23; CALIBUR (HIGH) too until 2026-11-27) */
const uint8_t video_shadow_heroes[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 0, 4, 8, 16, 0, 0, 0, 16, 16, 0, 16, 0, 0 };
/* FOGGY HILL (HIGH) (2026-10-24: stored value 9, the 16 + FULL LIMBS value retired 2026-10-23, so an older image reads it as FOGGY HILL): the soft limb shade
 * on the nearest 4 characters in gameplay too, enemies included (level.c shadow_soft_hero); cutscenes keep their 6 on both FOGGY HILL values. */
const uint8_t video_shadow_soft_actors[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0 };
/* The foot cones' tiers (2026-10-25, shadow.h SHADOW_FOOT_LIGHTS): 1 = up to 4 lights a foot within half the cone range: FAIRY (4), both FOGGY HILL (9, 10;
 * 2026-10-26: LOW gets the 8 cones as MAX, Balanced pays them by default), WORLD SERIES (12, 14, their characters past the volume range), and the
 * deprecated rows as the values they load as (8 -> 10); ITALIAN, the blob rows and OFF 0. No stored value changes meaning. */
const uint8_t video_shadow_layers[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
const uint8_t video_shadow_order[VIDEO_SHADOW_MENU] = { 0, VIDEO_SHADOW_ITALIAN, VIDEO_SHADOW_FAIRY, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL_HIGH,
                                                         VIDEO_SHADOW_WORLD_SERIES };   /* the ladder FAIRY < ROCKFORT (SHADOW MAP LOW / HIGH removed 2026-12-02); the stored values never moved */
const uint8_t video_shadow_kept[VIDEO_SHADOW_COUNT] = { 0, VIDEO_SHADOW_ITALIAN, VIDEO_SHADOW_ITALIAN, 3, 4, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL_HIGH, 10,
                                                         VIDEO_SHADOW_WORLD_SERIES, VIDEO_SHADOW_WORLD_SERIES, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_WORLD_SERIES, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL };   /* 2026-12-02 (F-SHADOW-MAP-REMOVE): SHADOW MAP LOW (13) and HIGH (16) removed, both and what loaded as 13 (5 / 6 / 7, YOKOSUKA 15) load as ROCKFORT LOW. 2026-11-27: YOKOSUKA (15) retired into SH4DOW MAP (13), the former CALIBUR */   /* 2026-10-25: CALIBUR (LOW) -> CALIBUR (the former HIGH); WORLD SERIES (LOW) / (HIGH) -> WORLD SERIES (the former COLOUR) */
const uint8_t video_wall_order[VIDEO_WALL_COUNT] = { VIDEO_REFL_OFF, VIDEO_WALL_GLASS, VIDEO_REFL_BASIC, VIDEO_REFL_MEDIUM, VIDEO_REFL_FULL };
const uint8_t video_wall_glass[VIDEO_WALL_COUNT] = { 0, 1, 1, 2, 1 };
const uint8_t video_wall_shine[VIDEO_WALL_COUNT] = { VIDEO_REFL_OFF, VIDEO_REFL_BASIC, VIDEO_REFL_MEDIUM, VIDEO_REFL_FULL, VIDEO_REFL_OFF };
const uint8_t video_shadow_seated[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0 };   /* 1: the Chief in a vehicle's seat keeps his volume beside the vehicle's (WORLD SERIES (HIGH) and (COLOUR): the values with vehicle volumes; design rule 6c 2026-10-23). The LOW values: he casts none while he rides, the vehicle keeps its box. Cutscenes only otherwise (2026-10-21) */
const float video_object_distance[VIDEO_OBJECT_DISTANCE_COUNT] = { 12.0f, 16.0f, 24.0f, 36.0f, 55.0f, 0.0f };
int menu_dev_image;
int menu_rod_seen, menu_rod_readout, menu_rod_raw[4];
menu_ctl_port_t menu_ctl_port[4];   /* #442 CONTROLLERS */
int menu_ctl_trusted, menu_ctl_seen, menu_ctl_second;
float menu_rod_g[3];
unsigned menu_rod_word;
int menu_debug_clusters, menu_debug_pick, menu_debug_teleport = -1;
int menu_theatre_pick = THEATRE_FIRST_PICK;
int menu_carve_start = MENU_CARVE_START_DEFAULT, menu_carve_end = MENU_CARVE_END_DEFAULT, menu_carve_lum_pct, menu_carve_share_pct;   /* #293 */
int menu_enemy_cap, menu_enemy_fade = MENU_ENEMY_FADE_DEFAULT;   /* #265 */
int menu_ai_move_hz = MENU_AI_HZ_DEFAULT_IDX;   /* #441 */
int menu_mip_debug;     /* #512 */
#if PVR_FX_LIVE
int menu_nm_range = MENU_NM_RANGE_DEFAULT, menu_nm_area = MENU_NM_AREA_DEFAULT, menu_nm_fade = MENU_NM_FADE_DEFAULT;
#if TORCH_C_DEBUG
int menu_nm_multi = MENU_NM_MULTI_DEFAULT;   /* F-TORCH-C-DEBUG: starts as the release row ON (BEST 2); OFF is the dot3 pass for a compare */
#endif
/* F-NM-DEBUG-ROWS: DEBUG > BUMP, the release values */
unsigned menu_nm_cells, menu_nm_cells_max, menu_nm_nodes, menu_nm_nodes_max, menu_nm_units, menu_nm_units_max;
#endif
const theatre_scene_t theatre_scenes[THEATRE_SCENES] = {
    { 0, 0, "A10 X10" }, { 0, 1, "A10 X20" }, { 0, 3, "A10 X20 HANDOVER" }, { 0, 2, "A10 X30" },
    { 1, 0, "A30 BRIDGE" },
    { 2, 2, "A50 ENERGY LIFT" }, { 2, 1, "A50 RESCUE" }, { 2, 0, "A50 EXTRACTION" },
    { 3, 2, "B30 MAP" }, { 3, 0, "B30 LEDGE" }, { 3, 1, "B30 EXTRACTION EXIT" },
    { 4, 1, "B40 INSERTION" }, { 4, 0, "B40 EXTRACTION" },
    { 5, 0, "C10 X50" }, { 5, 1, "C10 EXTRACTION" },
    { 6, 0, "C20 INSERTION" }, { 6, 1, "C20 EXTRACTION" },
    { 7, 0, "C40 INSERTION" }, { 7, 1, "C40 EXTRACTION" },
    { 8, 0, "D20 INSERTION" }, { 8, 2, "D20 LIFT" }, { 8, 3, "D20 FALL" }, { 8, 1, "D20 CAPTAIN" }, { 8, 4, "D20 OUTRO" },
    { 9, 2, "D40 INSERTION" }, { 9, 3, "D40 BRIDGE" }, { 9, 4, "D40 LOSE" }, { 9, 0, "D40 X70" }, { 9, 1, "D40 X70 LEGENDARY" },
};
const recording_t recordings[RECORDINGS] = {
    { 0, 0, "COVENANT ATTACK" }, { 0, 1, "ABANDON SHIP" }, { 0, 2, "ESCAPE POD" },
    { 1, 0, "LIGHT BRIDGE" },
    { 2, 2, "GRAVITY LIFT" }, { 2, 1, "KEYES RESCUED" }, { 2, 0, "SHIP ESCAPE" },
    { 3, 2, "MAP ROOM" }, { 3, 0, "THE LEDGE" }, { 3, 1, "CARTOGRAPHER FOUND" },
    { 4, 1, "SNOWFIELD DROP" }, { 4, 0, "THE CONTROL ROOM" },
    { 5, 0, "JENKINS' HELMET" }, { 5, 1, "THE LIBRARY CALLS" },
    { 6, 0, "INTO THE LIBRARY" }, { 6, 1, "THE INDEX" },
    { 7, 0, "CORTANA'S WARNING" }, { 7, 1, "THE PLAN" },
    { 8, 0, "RETURN TO THE SHIP" }, { 8, 2, "THE LIFT" }, { 8, 3, "THE FALL" }, { 8, 1, "CAPTAIN KEYES" }, { 8, 4, "BANSHEE OUT" },
    { 9, 2, "CRASH SITE" }, { 9, 3, "KEYES' IMPLANTS" }, { 9, 4, "ENGINE DOWN" }, { 9, 0, "THE LONG WALK HOME" }, { 9, 1, "THE LONG WALK HOME (LEGENDARY)" },
    { RECORDING_NO_MAP, 0, "CREDITS" }
};
_Static_assert(RECORDINGS - 1 < 32, "the save holds 32 rows");
uint32_t recording_mark(uint32_t played, unsigned map, unsigned scene) {
    for (uint32_t i = 0; i < RECORDINGS; i++)
        if (recordings[i].map == map && recordings[i].scene == scene) {
            played |= 1u << i;
            if (i == RECORDING_LEGENDARY || i == RECORDING_LEGENDARY - 1) played |= 1u << RECORDING_CREDITS;   /* the roll follows either ending */
        }
    return played;
}
int menu_recording_rows(const menu_t *m) { return RECORDINGS - !(m->played >> RECORDING_LEGENDARY & 1u); }
int menu_recording_id(const menu_t *m, int row) { return row >= RECORDING_LEGENDARY && !(m->played >> RECORDING_LEGENDARY & 1u) ? row + 1 : row; }
unsigned menu_debug_give;
int menu_match_fx_off;
int menu_pause_locked(const menu_t *m, int row) {   /* 2026-11-23: the rows that need a load (the PVR is set up, the level and its textures load) stay visible in the pause menu, locked (menu_draw.c MENU_MAIN_ONLY_NOTE) */
    if (!m->campaign_active) return 0;   /* every in-level menu sets it (the pause, its settings, the main menu a running game opens) */
    switch (row) {
        case VROW_RESOLUTION: case VROW_ANTI_ALIASING: case VROW_FILTER: return 1;   /* the PVR mode and its tile bins; FILTER's REC ROOM = 320x240 + AA off + its colour map (crt_filter_load), all at a load. OBJECT SHADOWS is NOT here: its type is live at a resume, only the volume bit needs a load (menu_shadow_blocked) */
        case VROW_FAR_PROPS: case VROW_NORMAL_MAPS:   /* the campaign's rows (xfar paks load, the bump overlay): a match and OUTPOST / FIREFIGHT never read them, so no lock there */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
            return 0;
#else
            return !menu_match_fx_off;
#endif
        default: return 0;
    }
}
static int shadow_volume_on(int value) { return video_shadow_volume[video_shadow_kept[value < 0 ? 0 : value >= VIDEO_SHADOW_COUNT ? VIDEO_SHADOW_COUNT - 1 : value]] != 0; }
int menu_shadow_blocked(const menu_t *m, int value) {   /* in a running game a value on the other side of the volume bit (the PVR modifier bin is set up at the load, level.c level_pvr_start) waits for the main menu; the type is live */
    return m->campaign_active && shadow_volume_on(value) != shadow_volume_on(m->video.object_shadows);
}
int menu_fx_row_forced(int row) {   /* #354 (2026-11-14): see menu.h; the same list level.c video_live forces */
#if !(defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER)
    if (!menu_match_fx_off) return 0;
#endif
    switch (row) {
        case VROW_PARTICLES: case VROW_VEHICLE_PARTICLES: case VROW_FILTER: case VROW_EYE_ADAPT: case VROW_OBJECT_SHADOWS:   /* OBJECT SHADOWS: the foot cones in a match (level.c video_live) */
#if PVR_FX_SUBSET
        /* BLOOM and GRAIN stay live in FIREFIGHT; the multiplayer image has neither. */
        case VROW_GODRAYS_ON: case VROW_DIFFRACTION: case VROW_NORMAL_MAPS:
#endif
            return 1;
        default: return 0;
    }
}
int menu_dbg_row_locked(int row) {   /* 2026-11-05: a match shows debug information only (menu.h MENU_DBG_INFO); the MP ELF has no campaign, so these rows never act in it */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    switch (row) {
        case VROW_DEBUG_SHIP_CARDS: case VROW_DEBUG_ALL_CARDS: case VROW_DEBUG_LADDER:
        case VROW_CMP_HIDE: case VROW_CMP_TREES: case VROW_CMP_ROCKS: case VROW_CMP_BALANCED: case VROW_CMP_SPHERE: case VROW_CMP_PERCEPTION:
        case VROW_CMP_BOULDER_HULLS: case VROW_CMP_REJECT_OFF: case VROW_CMP_KEEP_ON: case VROW_DEBUG_GRENADE_FLEE:
        case VROW_FLASH_BEAM: case VROW_FLASH_CORE: case VROW_FLASH_EDGE: case VROW_FLASH_REACH: case VROW_FLASH_AMBER: case VROW_FLASH_POWER:   /* F-FLASH-TUNE: never in a match */
        case VROW_LAMP_FILL: case VROW_LAMP_SWEEP: case VROW_FLASH_CARVE_START: case VROW_FLASH_CARVE_END: case VROW_DEBUG_ENEMY_CAP: case VROW_DEBUG_ENEMY_FADE:
        case VROW_DEBUG_AI_MOVE_HZ: case VROW_DEBUG_DETOUR_MEMO: case VROW_DEBUG_AI_UNREACHABLE: case VROW_DEBUG_AI_SWARM: case VROW_DEBUG_AI_DETOUR_BUDGET: case VROW_DEBUG_AI_SKIP_ASYNC: case VROW_DEBUG_BSP_CHUNKS: case VROW_DEBUG_AI_FAST_COLL: case VROW_DEBUG_AI_HENS_EYES:   /* #441 */
        case VROW_DEBUG_CTL_A: case VROW_DEBUG_CTL_B: case VROW_DEBUG_CTL_C: case VROW_DEBUG_CTL_D: case VROW_DEBUG_CTL_SECOND: case VROW_DEBUG_CTL_SUBS:   /* #442: read only, greyed in a match like every row that is not DEBUG INFORMATION */
        case VROW_TOOL_TELEPORT: case VROW_TOOL_NEXT: case VROW_TOOL_GOD: case VROW_TOOL_FREEZE: case VROW_TOOL_VIS: case VROW_TOOL_LIFT:
        case VROW_TOOL_GIVE_SHIELD: case VROW_TOOL_GIVE_CAMO: case VROW_TOOL_THEATRE: case VROW_SKULL_GRUNT: case VROW_SKULL_ALL: return 1;
        default: return 0;
    }
#else
    (void)row;
    return 0;
#endif
}
int (*menu_debug_cluster_valid)(int cluster);
#if PVR_FX_SUBSET
/* CAMERA: FIELD OF VIEW and FILM GRAIN. VIGNETTE stays removed. */
#define PVR_FX_CAMERA_ROWS , VROW_FX_GRAIN
#define PVR_FX_CAMERA_N 1
/* EFFECTS: BLOOM (its own row) and NORMAL MAPS. GODRAYS and its DIFFRACTION child are hidden:
 * their values stay in the save and nothing draws them. */
#define PVR_FX_EFFECTS_ROWS , VROW_BLOOM_ON, VROW_NORMAL_MAPS
#define PVR_FX_EFFECTS_N 2
#else
#define PVR_FX_CAMERA_ROWS
#define PVR_FX_CAMERA_N 0
#define PVR_FX_EFFECTS_ROWS
#define PVR_FX_EFFECTS_N 0
#endif
#if defined(NET_LOG) && NET_LOG
#define NET_INFO_ROWS , VROW_DEBUG_NET_LOG   /* DEBUG > INFO: NET LOG, a PARITYTEST image only */
#define NET_INFO_N 1
#else
#define NET_INFO_ROWS
#define NET_INFO_N 0
#endif
/* XF_INFO_ROWS / XF_INFO_N: the PARITYTEST-only rows at the end of DEBUG > INFO */
#if SERIAL_VERBOSE
/* DEBUG > INFO: FAST CACHE WRITES, a PARITYTEST image only (RENDER is full at 11) */
#define XF_INFO_ROWS , VROW_DEBUG_XF_MOVCA NET_INFO_ROWS
#define XF_INFO_N (1 + NET_INFO_N)
#else
#define XF_INFO_ROWS NET_INFO_ROWS
#define XF_INFO_N NET_INFO_N
#endif
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* The MULTIPLAYER ELF (F15.d, b3 item 1, Cortana's list 2026-11-03): no row that changes nothing in a match. Not listed: DRAW DISTANCE (fixed 100 %)
 * (level.c video_apply_options), CUTSCENE DETAIL and PLAY SCENE (no cutscenes), AGE (Cortana's chest: she is not in a match), GRASS and SNOW (a30 / b40 ground
 * shaders only: level.c ng_resolve), ENEMY HIDE/SLEEP (a match neither hides by range nor sleeps: level.c veil_on, gameplay_set_awake_range). Kept: WATER
 * RIPPLES (match maps have water). The saved values stay as they are. */
const video_row_id_t video_tab_rows[VIDEO_TABS_ALL][VIDEO_TAB_MAX_ROWS] = {
    { VROW_QUALITY, VROW_WIDESCREEN, VROW_RESOLUTION, VROW_FRAME_RATE, VROW_TEXTURE_FILTER, VROW_HUD_MARGIN, VROW_HUD_SIZE, VROW_DEFAULTS },   /* FILTER: EFFECTS since 2026-11-13 */
    { VROW_CAMPAIGN_FOV },   /* CAMERA (#307): FIELD OF VIEW moved here from DISPLAY; BRIGHTNESS / CONTRAST removed (#510, 2026-12-05: no grade pass at all) */
    { VROW_OBJECT_DISTANCE, VROW_FAR_PROPS, VROW_DETAIL_DISTANCE, VROW_REFLECTION_DISTANCE },
    { VROW_OBJECT_DETAIL, VROW_OBJECT_LIGHTING, VROW_OBJECT_SHADOWS },   /* OBJECT LIGHTING back (2026-11-18, #437); ARMOUR DETAIL gone (2026-12-07: the preset sets it) */
#if SHADERS_TEST
    { VROW_PARTICLES, VROW_VEHICLE_PARTICLES, VROW_SHADER_FORCE_DETAIL, VROW_SHADER_DETAIL_FADE, VROW_WEAPON_SHAKE, VROW_FILTER },
#else
    { VROW_PARTICLES, VROW_VEHICLE_PARTICLES, VROW_WEAPON_SHAKE, VROW_FILTER },   /* WEAPON SHAKE: #197, from CONTROLS; FILTER last (2026-11-13, from DISPLAY) */
#endif
    { VROW_DEBUG_INFO, VROW_DEBUG_LOGSCREEN, VROW_DEBUG_MEMLOG, VROW_DEBUG_SERIAL, VROW_DEBUG_UPFAILS, VROW_DEBUG_KEEPNAMES, VROW_DEBUG_LADDER XF_INFO_ROWS },   /* INFO (+ FAST CACHE WRITES on a PARITYTEST image) */
    { VROW_DEBUG_SHIP_CARDS, VROW_DEBUG_ALL_CARDS },   /* RENDER */
    { VROW_CMP_TREES, VROW_CMP_ROCKS, VROW_CMP_BALANCED, VROW_CMP_SPHERE, VROW_CMP_PERCEPTION, VROW_CMP_BOULDER_HULLS, VROW_CMP_REJECT_OFF, VROW_CMP_KEEP_ON },   /* COMPARE */
    { VROW_TOOL_TELEPORT, VROW_TOOL_NEXT, VROW_TOOL_GOD, VROW_TOOL_FREEZE, VROW_TOOL_VIS, VROW_TOOL_LIFT, VROW_TOOL_GIVE_SHIELD, VROW_TOOL_GIVE_CAMO },   /* TOOLS */
    { VROW_DEBUG_AI_MOVE_HZ, VROW_DEBUG_DETOUR_MEMO, VROW_DEBUG_AI_UNREACHABLE, VROW_DEBUG_AI_SWARM, VROW_DEBUG_AI_DETOUR_BUDGET, VROW_DEBUG_AI_SKIP_ASYNC, VROW_DEBUG_BSP_CHUNKS, VROW_DEBUG_AI_FAST_COLL, VROW_DEBUG_AI_HENS_EYES },   /* AI (#441; off in a match, greyed) */
    { VROW_DEBUG_CTL_A, VROW_DEBUG_CTL_B, VROW_DEBUG_CTL_C, VROW_DEBUG_CTL_D, VROW_DEBUG_CTL_SECOND, VROW_DEBUG_CTL_SUBS },   /* CONTROLLERS (#442; information only, read in a match too) */
    { VROW_SKULL_GRUNT, VROW_SKULL_ALL },   /* SKULLS (off in a match, greyed) */
};
#if SHADERS_TEST
const int video_tab_row_count[VIDEO_TABS_ALL] = { 8, 1, 4, 3, 6, 7 + XF_INFO_N, 2, 8, 8, 9, 6, 2 };
#else
const int video_tab_row_count[VIDEO_TABS_ALL] = { 8, 1, 4, 3, 4, 7 + XF_INFO_N, 2, 8, 8, 9, 6, 2 };
#endif
#else
#if PVR_FX_LIVE
#if TORCH_C_DEBUG   /* F-TORCH-C-DEBUG: the MULTI-PASS row only in a PARITYTEST image */
#define PVR_FX_BUMP_ROWS { VROW_NM_RANGE, VROW_NM_AREA, VROW_NM_FADE, VROW_NM_LOAD, VROW_NM_MULTI },
#define PVR_FX_BUMP_COUNTS 8, 4, 5,
#else
#define PVR_FX_BUMP_ROWS { VROW_NM_RANGE, VROW_NM_AREA, VROW_NM_FADE, VROW_NM_LOAD },
#define PVR_FX_BUMP_COUNTS 8, 4, 4,
#endif
#define PVR_FX_TAB_ROWS { VROW_FX_BLOOM, VROW_FX_RAYS, VROW_FX_CURVE, VROW_FX_SHAFTS, VROW_FX_BOX, VROW_FX_EDGE, VROW_FX_COPIES, VROW_FX_HALO },   /* SH4DER (#303): the library's frame effects, all OFF, this session only */ \
    { VROW_FX_READ, VROW_FX_FOG_COLOUR, VROW_FX_FOG_DIST, VROW_FX_MIP },   /* LENS (#303 step 5; FRAME READ: the glow tab is full; VIGNETTE and GRAIN are CAMERA rows since 2026-11-12; #312 the two FOG rows; #333 VIGNETTE MESH; #512 MIP TEST) */ \
    PVR_FX_BUMP_ROWS   /* BUMP (F-NM-DEBUG-ROWS): the torch's bump pass, this session only */
#define PVR_FX_TAB_COUNTS PVR_FX_BUMP_COUNTS
#else
#define PVR_FX_TAB_ROWS
#define PVR_FX_TAB_COUNTS
#endif
const video_row_id_t video_tab_rows[VIDEO_TABS_ALL][VIDEO_TAB_MAX_ROWS] = {
    { VROW_QUALITY, VROW_WIDESCREEN, VROW_RESOLUTION, VROW_FRAME_RATE, VROW_TEXTURE_FILTER, VROW_HUD_MARGIN, VROW_HUD_SIZE, VROW_DEFAULTS },   /* FILTER: EFFECTS since 2026-11-13 */
    { VROW_CAMPAIGN_FOV PVR_FX_CAMERA_ROWS },   /* CAMERA (#307): FIELD OF VIEW moved here from DISPLAY; BRIGHTNESS / CONTRAST removed (#510); 2026-11-12: VIGNETTE, GRAIN (with the SH4DER subset) (EYE ADAPT left the menu, 2026-11-20) */
    { VROW_DRAW_DISTANCE, VROW_OBJECT_DISTANCE, VROW_FAR_PROPS, VROW_DETAIL_DISTANCE, VROW_REFLECTION_DISTANCE },
    { VROW_OBJECT_DETAIL, VROW_CUTSCENE_DETAIL, VROW_OBJECT_LIGHTING, VROW_OBJECT_SHADOWS, VROW_AGE },   /* OBJECT LIGHTING back (2026-11-18, #437: she had removed the row 2026-11-12); ARMOUR DETAIL gone (2026-12-07: the preset sets it) */
#if SHADERS_TEST
    { VROW_PARTICLES, VROW_VEHICLE_PARTICLES, VROW_SHADER_FORCE_DETAIL, VROW_SHADER_DETAIL_FADE, VROW_WEAPON_SHAKE, VROW_FILTER },
#else
    { VROW_PARTICLES, VROW_VEHICLE_PARTICLES, VROW_WEAPON_SHAKE PVR_FX_EFFECTS_ROWS, VROW_FILTER },   /* WEAPON SHAKE: #197, from CONTROLS; BLOOM and GODRAYS (On / Off, the SH4DER subset); EYE ADAPT moved to CAMERA; FILTER last (2026-11-13, from DISPLAY) */
#endif
    { VROW_DEBUG_INFO, VROW_DEBUG_LOGSCREEN, VROW_DEBUG_MEMLOG, VROW_DEBUG_SERIAL, VROW_DEBUG_UPFAILS, VROW_DEBUG_KEEPNAMES, VROW_DEBUG_LADDER, VROW_DEBUG_ENEMY_CAP, VROW_DEBUG_ENEMY_FADE, VROW_DEBUG_TORCH_INT XF_INFO_ROWS },   /* INFO (#265 the two enemy test rows, TORCH INTENSITY; + FAST CACHE WRITES on a PARITYTEST image) */
    { VROW_DEBUG_SHIP_CARDS, VROW_DEBUG_ALL_CARDS, VROW_DEBUG_GRENADE_FLEE,   /* RENDER (FLASHLIGHT SENSITIVITY moved to OBJECTS, a release row since HALOCFG v43; GRENADE FLEE #122) */
      VROW_FLASH_BEAM, VROW_FLASH_CORE, VROW_FLASH_EDGE, VROW_FLASH_REACH, VROW_FLASH_AMBER, VROW_FLASH_POWER, VROW_LAMP_FILL, VROW_LAMP_SWEEP },   /* F-FLASH-TUNE: the flashlight's look, this session only */
    { VROW_CMP_HIDE, VROW_CMP_TREES, VROW_CMP_ROCKS, VROW_CMP_BALANCED, VROW_CMP_SPHERE, VROW_CMP_PERCEPTION, VROW_CMP_BOULDER_HULLS, VROW_CMP_REJECT_OFF, VROW_CMP_KEEP_ON,
      VROW_FLASH_CARVE_START, VROW_FLASH_CARVE_END },   /* COMPARE + the flashlight's CARVE rows (#293: RENDER is full at 11) */
    { VROW_TOOL_TELEPORT, VROW_TOOL_NEXT, VROW_TOOL_GOD, VROW_TOOL_FREEZE, VROW_TOOL_VIS, VROW_TOOL_LIFT, VROW_TOOL_GIVE_SHIELD, VROW_TOOL_GIVE_CAMO, VROW_TOOL_THEATRE, VROW_TOOL_LOOK_DIAG, VROW_TOOL_DETAIL_DEPTH },   /* TOOLS (LOOK DIAGONAL #266 b3, DETAIL DEPTH #460) */
    { VROW_DEBUG_AI_MOVE_HZ, VROW_DEBUG_DETOUR_MEMO, VROW_DEBUG_AI_UNREACHABLE, VROW_DEBUG_AI_SWARM, VROW_DEBUG_AI_DETOUR_BUDGET, VROW_DEBUG_AI_SKIP_ASYNC, VROW_DEBUG_BSP_CHUNKS, VROW_DEBUG_AI_FAST_COLL, VROW_DEBUG_AI_HENS_EYES },   /* AI (#441): MOVE HZ, DETOUR MEMO, UNREACHABLE, INFECTION SWARM, DETOUR BUDGET, SKIP ASYNC, BSP CHUNKS, FAST COLL, HENS EYES, session only */
    { VROW_DEBUG_CTL_A, VROW_DEBUG_CTL_B, VROW_DEBUG_CTL_C, VROW_DEBUG_CTL_D, VROW_DEBUG_CTL_SECOND, VROW_DEBUG_CTL_SUBS },   /* CONTROLLERS (#442): what Maple answers, live, read only */
    PVR_FX_TAB_ROWS
    { VROW_SKULL_GRUNT, VROW_SKULL_ALL },   /* SKULLS */
};
#if SHADERS_TEST
const int video_tab_row_count[VIDEO_TABS_ALL] = { 8, 1 + PVR_FX_CAMERA_N, 5, 5, 6, 10 + XF_INFO_N, 11, 11, 11, 9, 6, PVR_FX_TAB_COUNTS 2 };   /* SKULLS: GRUNT + ALL SKULLS (#473); the test image's EFFECTS has no BLOOM / GODRAYS rows (10 + 2 fits VIDEO_TAB_MAX_ROWS) */
#else
const int video_tab_row_count[VIDEO_TABS_ALL] = { 8, 1 + PVR_FX_CAMERA_N, 5, 5, 4 + PVR_FX_EFFECTS_N, 10 + XF_INFO_N, 11, 11, 11, 9, 6, PVR_FX_TAB_COUNTS 2 };   /* FILTER: DISPLAY 9 -> 8, EFFECTS +1 (2026-11-13) */
#endif
#endif
const int video_lighting_order[VIDEO_LIGHTING_MENU] = { VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_WEAPONS, VIDEO_LIGHTING_LIGHTS_FULL };   /* ROOM LIGHTS, ROOM + WEAPONS, FULL LIGHTING (#437) */
const uint8_t video_lighting_kept[VIDEO_LIGHTING_COUNT] = { VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_WEAPONS, VIDEO_LIGHTING_LIGHTS_FULL, VIDEO_LIGHTING_LIGHTS_FULL };   /* #282: FIXED SUN -> SIMPLE; LAMPS -> FULL. #437: 2 is ROOM + WEAPONS (the presets choose it on load: settings.c video_lighting_from_preset) */
int video_lighting_pos(const video_t *v) {
    for (int pos = 0; pos < VIDEO_LIGHTING_MENU; pos++)
        if (video_lighting_order[pos] == v->object_lighting) return pos;
    return 0;   /* a value the menu does not list (menu_sanitize leaves none): SIMPLE, never FULL */
}
const int video_object_order[VIDEO_OBJECT_MENU] = { VIDEO_OBJECT_DYNAMIC, VIDEO_OBJECT_PERFORMANCE };   /* DYNAMIC, LOW (2026-11-15: two values; the stored numbers 5 and 1 as before) */
const float video_bump_distance[VIDEO_BUMP_DISTANCE_COUNT] = { 0.0f, 3.0f, 6.0f, 9.0f, 12.0f, 16.0f, 24.0f };
const float video_reflection_distance[VIDEO_REFLECTION_DISTANCE_COUNT] = { 6.0f, 7.2f, 12.0f, 16.0f, 24.0f, 32.0f };   /* settings diet (2026-11-15): Balanced's 9 wu (27 m) -> 7.2 wu (22 m) */

/* Performance: 640x480 and the cheapest scene settings (24 scorches, fixed sun, 16 + SOFT LIMBS shadows (CPU only), no anti-aliasing). No wall or vehicle reflections (glass keeps its chrome, level.c draw_glass_chunk); the
 * Chief's base visor only. Balanced and up: 2X anti-aliasing (the PVR's horizontal supersample; the game is CPU bound, the PVR measured 6-14% busy).
 * Balanced (2026-10-21, HALOCFG v28: "the gameplay framerate was perfect"): 640x480, 40% draw, 16 wu objects (24 before v37), medium objects,
 * 64 particles, 16 wu detail maps, glass-only chrome to 12 wu, chrome on the ridden vehicle, the finest character shine, room light,
 * the FAIRY foot cone shadows (v37; 16 + LIGHT LIMBS, v29-36).
 * Fidelity: a 640x480 middle tier with high objects / effects, full reflections and 16 wu
 * detail/reflection range. Particles also sets the scorch pool (OpenCE 2048; Dreamcast cap)
 * and the attachment emitters (steam, fire, smoke: 4 / 8 / 16 nearest, the top particle step every
 * visible one at the tag's rate; HALOCFG v21).
 * ARMOUR DETAIL (the Chief's detail map): Performance off, Balanced and up on (2026-10-21); no menu row since 2026-12-07, the preset sets it,
 * and the first person hands never draw it in play (F-FP-ARMS-NO-DETAIL). It is baked into their maps everywhere (F-CHIEF-DETAIL-BAKE): the bit is saved but draws nothing.
 * OBJECT SHADOWS (2026-10-24): Performance FAIRY, Balanced FOGGY HILL (LOW), Fidelity FOGGY HILL
 * (HIGH). Before (HALOCFG v31, 2026-10-22): every preset FOGGY HILL (16 + LIGHT LIMBS; Performance
 * had 16 + SOFT LIMBS in v29-30), Balanced too since 2026-10-23 (FAIRY in v37-38)
 * since v37 (2026-10-22; the foot cones, 2 KB VRAM) (WORLD SERIES stays selectable by hand). Only the FOGGY HILL values have the soft self-shadow in cutscenes (video_shadow_soft).
 * OBJECT LIGHTING (#282, 2026-11-11): Performance SIMPLE (the lightmap), Balanced and Fidelity FULL
 * (+ the placed objects' dynamic lights on models and every wall
 * they reach). Before: Performance FIXED SUN, Balanced LIGHTMAP, Fidelity LIGHTMAP + LIGHTS
 * (HALOCFG v22); ROOM / ROOM + LAMPS (2026-11-10).
 * OBJECT DETAIL (HALOCFG v39, 2026-10-28): Balanced DYNAMIC (the medium tier + level.c FRAME FAR);
 * Performance LOW, Fidelity HIGH keep their
 * tiers and run without FRAME FAR (DYNAMIC's models are Balanced's, so the dearer presets keep their own detail).
 * HALOCFG v43 (2026-11-02): Performance lights objects with the flashlight; Balanced takes the new DYNAMIC draw distance (50-90 %) and OBJECT DETAIL DYNAMIC (the aim
 * target held at MEDIUM); Fidelity 75 % draw, 24 wu objects, OBJECT DETAIL MEDIUM, 24 wu detail, TINTED CHROME walls and glass, 12 wu reflections, FOV 60,
 * WATER RIPPLES 100 %. The v42 rows are settings.c v42_presets. Then WATER RIPPLES (a QUALITY knob
 * since v43) and MIP BIAS (0.75 in all four,
 * 2026-11-02, release 0.5.5).
 * #333 (b6 orders 2026-11-13): Performance DRAW DISTANCE and OBJECT DETAIL DYNAMIC (STRONG),
 * DETAIL DISTANCE OFF; Balanced BLOOM and GODRAYS OFF. VIGNETTE ON
 * by default (video_defaults, video_restore; Performance still holds it OFF, #311). Fidelity is
 * back (2026-11-20): BLOOM ON as before, GODRAYS, NORMAL MAPS and DIFFRACTION ON; NORMAL MAPS and
 * DIFFRACTION: Balanced OFF, Performance OFF. A save keeps its stored values (one with the
 * old Performance or Balanced values now reads CUSTOM).
 * SETTINGS DIET (2026-11-15 via Lead, Parity's audit): Balanced PARTICLES 96 (the index 2 step, 128 before) with its steam / fire / smoke emitters the 6 nearest
 * within 60 m (level.c att_cap_by_tier / att_reach_by_tier), REFLECTION DISTANCE 22 m (the index 1 step, 27 m before), VEHICLE PARTICLES 50 % (70 % before), the enemy
 * sheen on the nearest 8 enemies (level.c MATCAP_SHEEN_NEAREST) and the cutscene 512 px maps for the main characters only (hero512.h). DETAIL DISTANCE stays 49 m and
 * ANTI-ALIASING stays 2X (she is CPU bound). Performance unchanged. A save of the old Balanced takes the new one (settings.c settings_unpack). */
const video_preset_t video_presets[VIDEO_PRESETS] = {
    /* Performance. OBJECT DISTANCE 16 wu; enemies are hidden at ENEMY_FADE_WU at every
     * OBJECT DISTANCE (level.c ENEMY HIDE). */
    { VIDEO_RES_DEFAULT, VIDEO_DRAW_DYNAMIC_STRONG, VIDEO_OBJECT_DYNAMIC, 0, 1,
      VIDEO_DETAIL_DISTANCE_PERFORMANCE, 0, VIDEO_REFL_OFF, VIDEO_REFL_OFF, VIDEO_REFL_BASIC,
      VIDEO_LIGHTING_LIGHTMAP, VIDEO_SHADOW_FAIRY, 0, VIDEO_AA_OFF, 1, 0, VIDEO_VEH_PERFORMANCE,
      VIDEO_CUT_DEFAULT, 1, 1, 0 PVR_FX_PRESET_PERFORMANCE },
    /* Balanced: BLOOM ON, VEHICLE PARTICLES 50 %. */
    { VIDEO_RES_DEFAULT, VIDEO_DRAW_DEFAULT, VIDEO_OBJECT_DETAIL_DEFAULT,
      VIDEO_PARTICLE_BALANCED, 1, VIDEO_DETAIL_DISTANCE_DEFAULT, VIDEO_BUMP_DISTANCE_DEFAULT,
      VIDEO_SHINE_LOCK_WALL, VIDEO_SHINE_LOCK_VEHICLE, VIDEO_SHINE_LOCK_ARMOUR,
      VIDEO_LIGHTING_BALANCED, VIDEO_SHADOW_DEFAULT, VIDEO_REFLECTION_BALANCED, VIDEO_AA_2X,
      VIDEO_OBJECT_DISTANCE_DEFAULT, 1, VIDEO_VEH_BALANCED, VIDEO_CUT_DEFAULT, 1, 1,
      0 PVR_FX_PRESET_QUIET },
    /* Fidelity. No preset sets FULL LIGHTING. */
    { VIDEO_RES_DEFAULT, VIDEO_DRAW_FIDELITY, VIDEO_OBJECT_DYNAMIC, 2, 1, 6, 3,
      VIDEO_SHINE_LOCK_WALL, VIDEO_SHINE_LOCK_VEHICLE, VIDEO_SHINE_LOCK_ARMOUR,
      VIDEO_LIGHTING_WEAPONS, VIDEO_SHADOW_FOGGY_HILL_HIGH, 2, VIDEO_AA_2X, 2, 1,
      VIDEO_VEH_FIDELITY, 2, 1, 1, 0 PVR_FX_PRESET_FIDELITY },
};


/* #333: the rows as they were before b6 orders (HALOCFG v43, 2026-11-12): settings_unpack reads an
 * older save against them (video_presets_saved), so a save
 * keeps what it stored and its old steps see the preset it was; a stored old Performance / Balanced then reads CUSTOM. */
/* Balanced's OBJECT SHADOWS is the literal ROCKFORT LOW (VIDEO_SHADOW_FOGGY_HILL), never VIDEO_SHADOW_DEFAULT (2026-12-02, F-SHADOW-MAP-REMOVE): a history row must hold a value menu_sanitize keeps (settings_unpack runs it before the preset steps), or no old save can match it; it is also what that version stored */
static const video_preset_t video_presets_v43[VIDEO_PRESETS] = {
    { VIDEO_RES_DEFAULT, VIDEO_DRAW_PERFORMANCE, VIDEO_OBJECT_PERFORMANCE, 0, 1, 1, 0, VIDEO_REFL_OFF, VIDEO_REFL_OFF, VIDEO_REFL_BASIC, VIDEO_LIGHTING_LIGHTMAP, VIDEO_SHADOW_FAIRY, 0, VIDEO_AA_OFF, 1, 0, VIDEO_VEH_PERFORMANCE, VIDEO_CUT_DEFAULT, 1, 1, 0 PVR_FX_PRESET(0) },
    { VIDEO_RES_DEFAULT, VIDEO_DRAW_DEFAULT, VIDEO_OBJECT_DETAIL_DEFAULT, VIDEO_PARTICLE_BALANCED, 1, VIDEO_DETAIL_DISTANCE_DEFAULT, VIDEO_BUMP_DISTANCE_DEFAULT,
      VIDEO_SHINE_LOCK_WALL, VIDEO_SHINE_LOCK_VEHICLE, VIDEO_SHINE_LOCK_ARMOUR, VIDEO_LIGHTING_BALANCED, VIDEO_SHADOW_FOGGY_HILL, VIDEO_REFLECTION_BALANCED, VIDEO_AA_2X,
      VIDEO_OBJECT_DISTANCE_DEFAULT, 1, VIDEO_VEH_DEFAULT, VIDEO_CUT_DEFAULT, 1, 1, 1 PVR_FX_PRESET(1) },
    { VIDEO_RES_DEFAULT, VIDEO_DRAW_FIDELITY, VIDEO_OBJECT_BALANCED, 2, 1, 6, 3, VIDEO_SHINE_LOCK_WALL, VIDEO_SHINE_LOCK_VEHICLE, VIDEO_SHINE_LOCK_ARMOUR, VIDEO_LIGHTING_BALANCED, VIDEO_SHADOW_FOGGY_HILL_HIGH, 2, VIDEO_AA_2X, 2, 1, VIDEO_VEH_FIDELITY, 2, 1, 1, 1 PVR_FX_PRESET(1) },
};
const video_preset_t *video_preset_rows = video_presets;
void video_presets_saved(int old) { video_preset_rows = old ? video_presets_v43 : video_presets; }

int video_preset_of(const video_t *v) { return video_preset_match(v, 0); }

static int any_or_equal(int value, int wildcard, int preset_value)
{
    return value == wildcard || value == preset_value;
}

/* BLOOM / GODRAYS, NORMAL MAPS and DIFFRACTION are QUALITY knobs: a change reads CUSTOM. */
static int video_row_match_fx(const video_t *v, const video_preset_t *p, int ignore_res)
{
#if PVR_FX_SUBSET
    if (!any_or_equal(v->fx_bloom_on, VIDEO_EYE_ANY, p->fx_bloom_on))
        return 0;
    if (!any_or_equal(v->fx_rays_on, VIDEO_EYE_ANY, p->fx_rays_on))
        return 0;
    if (ignore_res != 2 && !any_or_equal(v->fx_normal, VIDEO_EYE_ANY, p->fx_normal))
        return 0;
    return any_or_equal(v->fx_diffraction, VIDEO_EYE_ANY, p->fx_diffraction);
#else
    (void)v;
    (void)p;
    (void)ignore_res;
    return 1;
#endif
}

/* The options that name a row's quality level. EYE ADAPT is no quality knob (2026-11-20): every
 * row matches whatever its value. */
static int video_row_match(const video_t *v, const video_preset_t *p, int fov, int ignore_res)
{
    /* 768x480 keeps the preset (its resolution and the 2X anti-aliasing it forbids are the only
     * differences) */
    const int wide = v->res_index == VIDEO_RES_WIDE;
    const int res_ok = ignore_res || wide || v->res_index == p->res_index;
    const int shadow_volume_differs =
        shadow_volume_on(v->object_shadows) != shadow_volume_on(p->object_shadows);
    const int shadow_ok = v->object_shadows == p->object_shadows ||
                          (ignore_res == 2 && shadow_volume_differs);
    const int far_props_ok = ignore_res == 2 || v->far_props == p->far_props;
    if (!any_or_equal(v->campaign_fov, VIDEO_FOV_ANY, fov) || !res_ok)
        return 0;
    if (v->draw_distance != p->draw_distance || v->object_detail != p->object_detail)
        return 0;
    if (v->particles != p->particles || v->flash_objects != p->flash_objects)
        return 0;
    if (v->detail_distance != p->detail_distance || v->object_distance != p->object_distance)
        return 0;
    if (!far_props_ok || !shadow_ok)
        return 0;
    if (v->reflection_environment != p->reflection_environment)
        return 0;
    if (v->reflection_vehicles != p->reflection_vehicles)
        return 0;
    if (v->reflection_armour != p->reflection_armour)
        return 0;
    if (v->object_lighting != p->object_lighting)
        return 0;
    if (v->reflection_distance != p->reflection_distance || v->armour_detail != p->armour_detail)
        return 0;
    /* ANY: an old save mid-migration (settings_unpack) */
    if (!any_or_equal(v->vehicle_particles, VIDEO_VEH_ANY, p->vehicle_particles))
        return 0;
    if (!any_or_equal(v->cutscene_detail, VIDEO_CUT_ANY, p->cutscene_detail))
        return 0;
    if (v->texture_filter != p->texture_filter)
        return 0;
    return video_row_match_fx(v, p, ignore_res);
}
int video_preset_match(const video_t *v, int ignore_res) {
    for (int i = 0; i < VIDEO_PRESETS; i++) {
        if (video_row_match(v, &video_preset_rows[i], video_preset_fov(i), ignore_res))
            return i;
    }
    return VIDEO_PRESET_CUSTOM;
}

void video_apply_preset(video_t *v, int preset) {
    if (preset < 0 || preset >= VIDEO_PRESETS) return;
    const video_preset_t *p = &video_preset_rows[preset];
    v->campaign_fov = video_preset_fov(preset);
    v->res_index = p->res_index;
    v->draw_distance = p->draw_distance;
    v->object_detail = p->object_detail;
    v->cutscene_detail = p->cutscene_detail;
    v->particles = p->particles;
    v->flash_objects = p->flash_objects;
    v->detail_distance = p->detail_distance;
    v->bump_distance = p->bump_distance;   /* the a10 monitors screen's distance (F-BUMP-REMOVE); no row, not in video_preset_match */
    v->object_distance = p->object_distance;
    v->far_props = p->far_props;
    v->reflection_environment = p->reflection_environment;
    v->reflection_vehicles = p->reflection_vehicles;
    v->reflection_armour = p->reflection_armour;
    v->object_lighting = p->object_lighting;
    v->object_shadows = p->object_shadows;
    v->reflection_distance = p->reflection_distance;
    v->anti_aliasing = VIDEO_AA_OFF;   /* ANTI-ALIASING 2X removed (2026-12-05): no preset turns it on */
    v->armour_detail = p->armour_detail;
    v->vehicle_particles = p->vehicle_particles;
    v->texture_filter = p->texture_filter;
    v->eye_adapt = 0;   /* #218: no row, always OFF (2026-11-20), whatever an old preset table holds */
#if PVR_FX_SUBSET
    v->fx_bloom_on = (int8_t)p->fx_bloom_on; v->fx_rays_on = (int8_t)p->fx_rays_on;
    v->fx_normal = (int8_t)p->fx_normal; v->fx_diffraction = (int8_t)p->fx_diffraction;   /* 2026-11-20 */
    v->fx_grain = 1;   /* GRAIN: ON in every preset */
#endif
}

/* 2026-11-12: the three SHINE rows are gone. Performance (its own OFF / OFF / base visor) keeps them; every other video_t takes the locked LOW / CHROME, YOURS / FINER. */
void video_shine_lock(video_t *v) {
    const video_preset_t *perf = &video_presets[VIDEO_PRESET_PERFORMANCE];
    if (v->reflection_environment == perf->reflection_environment && v->reflection_vehicles == perf->reflection_vehicles && v->reflection_armour == perf->reflection_armour) return;
    v->reflection_environment = VIDEO_SHINE_LOCK_WALL;
    v->reflection_vehicles = VIDEO_SHINE_LOCK_VEHICLE;
    v->reflection_armour = VIDEO_SHINE_LOCK_ARMOUR;
}

/* A match: Performance for every video setting except the player's screen shape, resolution and
 * field of view: the HUD at its default margin and size, a 30 fps cap, no TV filter. The saved
 * values are not touched. */
void video_match_profile(const video_t *saved, video_t *out) {
    *out = *saved;
    video_apply_preset(out, VIDEO_PRESET_PERFORMANCE);
    out->widescreen = saved->widescreen;
    out->res_index = saved->res_index;
    out->campaign_fov = saved->campaign_fov;
    out->hud_margin = HUD_MARGIN_DEFAULT;
    out->hud_size = 0;
    out->frame_rate = VIDEO_FPS_CAP30;
    out->crt_filter = VIDEO_CRT_OFF;
}

/* The MULTIPLAYER ELF: a VIDEO row the match profile sets (video_match_profile), greyed and inert.
 * Only SCREEN SHAPE, RESOLUTION and FIELD OF VIEW stay the player's. */
int menu_match_video_locked(int row) {
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    switch (row) {
        case VROW_QUALITY:
        case VROW_FRAME_RATE:
        case VROW_TEXTURE_FILTER:
        case VROW_HUD_MARGIN:
        case VROW_HUD_SIZE:
        case VROW_DEFAULTS:
        case VROW_OBJECT_DISTANCE:
        case VROW_FAR_PROPS:
        case VROW_DETAIL_DISTANCE:
        case VROW_REFLECTION_DISTANCE:
        case VROW_OBJECT_DETAIL:
        case VROW_OBJECT_LIGHTING:
        case VROW_OBJECT_SHADOWS:
        case VROW_PARTICLES:
        case VROW_VEHICLE_PARTICLES:
#if SHADERS_TEST
        case VROW_SHADER_FORCE_DETAIL:
        case VROW_SHADER_DETAIL_FADE:
#endif
        case VROW_FILTER:
            return 1;
        default:
            return 0;
    }
#else
    (void)row;
    return 0;
#endif
}

void video_firefight_profile(const video_t *saved, int rate60, video_t *out) {
    *out = *saved;
    if (!rate60) return;
    video_apply_preset(out, VIDEO_PRESET_PERFORMANCE);
    out->frame_rate = VIDEO_FPS_UNCAPPED;
#if PVR_FX_SUBSET
    /* BLOOM and GRAIN keep the player's value: ON by default, a saved OFF stays OFF. */
    out->fx_bloom_on = saved->fx_bloom_on;
    out->fx_grain = saved->fx_grain;
#endif
}

#if PVR_FX_SUBSET
/* The SH4DER values behind the player's rows (pvr_fx.h SH4DER_FX_*_DEFAULT: her defaults 2026-11-12). menu_init starts every one there; a dev image's DEBUG rows move them for the session. */
static void video_fx_values(video_t *v) {
    v->fx_bloom = SH4DER_FX_BLOOM_DEFAULT; v->fx_rays = SH4DER_FX_RAYS_DEFAULT; v->fx_shafts = SH4DER_FX_SHAFTS_DEFAULT;
    v->fx_curve = 0; v->fx_box = SH4DER_FX_BOX_DEFAULT; v->fx_edge = 0; v->fx_copies = SH4DER_FX_COPIES_DEFAULT; v->fx_halo = SH4DER_FX_HALO_DEFAULT; v->fx_read = SH4DER_FX_READ_DEFAULT;
}
static void video_fx_sanitize(video_t *v) {
    if (!menu_dev_image || v->fx_bloom >= SH4DER_FX_BLOOM_STEPS || v->fx_rays >= SH4DER_FX_RAYS_STEPS || v->fx_shafts >= SH4DER_FX_SHAFTS_STEPS ||
        v->fx_curve >= SH4DER_FX_CURVE_STEPS || v->fx_box >= SH4DER_FX_BOX_STEPS || v->fx_edge >= SH4DER_FX_EDGE_STEPS || v->fx_copies >= SH4DER_FX_COPIES_STEPS || v->fx_halo >= SH4DER_FX_HALO_STEPS ||
        v->fx_read > 1)
        video_fx_values(v);   /* a release image, or a value past its row: her defaults */
    if (v->fx_bloom_on != VIDEO_EYE_ANY) v->fx_bloom_on = v->fx_bloom_on != 0;   /* VIDEO_EYE_ANY: settings_unpack's wildcard for a save without them (the preset's) */
    if (v->fx_rays_on != VIDEO_EYE_ANY) v->fx_rays_on = v->fx_rays_on != 0;
    v->fx_vig = 0;   /* VIGNETTE stays removed: a saved ON never comes back */
    v->fx_grain = v->fx_grain != 0;
}
#endif

static void video_defaults(menu_t *m) {
    m->video.widescreen = 0;
    m->video.hud_margin = HUD_MARGIN_DEFAULT;
    m->video.hud_size = 0;
    m->video.crt_filter = VIDEO_CRT_OFF;
    m->video.grade_brightness = m->video.grade_contrast = 0;   /* #510: BRIGHTNESS / CONTRAST removed, always neutral (nothing draws a grade) */
    m->video.age = VIDEO_AGE_DEFAULT;
    video_apply_preset(&m->video, VIDEO_PRESET_DEFAULT);
#if PVR_FX_SUBSET
    video_fx_values(&m->video);
    m->video.fx_vig = 0;   /* VIGNETTE removed: nothing draws it */
    m->video.fx_grain = 1;   /* FILM GRAIN: ON by default */
#endif
}

void menu_init(menu_t *m) {
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if(menu_online_cancel)menu_online_cancel(); /* reset cannot resume an old action */
#endif
    dce_memset(m, 0, sizeof(*m));
    defaults(m);
    controls_defaults(m);
    video_defaults(m);
    m->vmu_spare = VMU_SPARE_DEFAULT;
    ops_default(&m->op);
    m->difficulty = 1;
    m->con_present = OPC_ALL;   /* main.c sets the contracts whose map is on the disc in the drive */
    m->unlocks = (int)(MENU_FLAG_SHADOW_PRESETS | MENU_FLAG_DRAW30);   /* a new profile already has the 2026-10-24 shadow presets (settings_unpack) */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    m->mp_late = 1; m->mp_map = MAP_MP_DEFAULT; m->mp_bots = 3; m->mp_score = menu_mp_score_default(0); m->mp_skill = 1;   /* MULTIPLAYER: SLAYER, BLOOD GULCH, 3 bots (4 players), 15 kills, NORMAL (MP_SKILL_NORMAL) */
    static const uint8_t join_default[MENU_MP_JOIN_DIGITS] = { 1, 9, 2, 1, 6, 8, 0, 0, 1, 0, 0, 0, 0, 5, 1, 5, 0 };   /* JOIN: 192.168.001.000 : 05150 (NET_PORT_DEFAULT), the home LAN's usual start */
    dce_memcpy(m->mp_join_digits, join_default, sizeof join_default);
#endif
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include "net/net_wait.h"
/* #483: a host START held for the last link's workers (mp_start_wait 3): since when (ms, menu_update's clock); its bound is the workers' own close bound */
#define MP_HOST_WAIT_MS NET_CLOSE_WAIT_MS
static uint64_t mp_host_wait_since;
/* JOIN: the typed digits as numbers. Octet k is digits 3k..3k+2, the port the last 5. */
static unsigned mp_join_field(const menu_t *m, int at, int n) {
    unsigned v = 0;
    for (int i = 0; i < n; i++) v = v * 10u + m->mp_join_digits[at + i];
    return v;
}
uint32_t menu_mp_join_ip(const menu_t *m) {
    uint32_t ip = 0;
    for (int k = 0; k < 4; k++) ip = ip << 8 | mp_join_field(m, 3 * k, 3);
    const unsigned a = ip >> 24, d = ip & 0xFFu;
    return a == 0 || d == 0 || d == 255u ? 0 : ip;   /* no host has a network's own number or a broadcast address */
}
uint16_t menu_mp_join_port(const menu_t *m) { return (uint16_t)mp_join_field(m, MENU_MP_JOIN_ADDR, MENU_MP_JOIN_PORT); }
/* the pop-up of each MP_FAIL_*: its title and words (Gouache + Scholar 11-05; the link's own causes named, Gouache asked: net.h NET_E_*, net_play.h NET_PLAY_*) */
static const struct { uint8_t kind; const char *text; } mp_fails[MP_FAIL_COUNT] = {
    [MP_FAIL_ROOM_VEHICLES] = { MENU_POP_HOST, "Dial-up allows 2 players with vehicles. Turn vehicles off." },   /* F-MP-ROOM-RULES */
    [MP_FAIL_ADDRESS] = { MENU_POP_JOIN, "The address is not valid. Check all four numbers." },
    [MP_FAIL_PORT] = { MENU_POP_JOIN, "The port must be between 1 and 65535." },
    [MP_FAIL_CLOSING_JOIN] = { MENU_POP_JOIN, "The last connection is still closing. Try again." },   /* net_play_open: the link CLOSING (or FAILED, not yet closed) */
    [MP_FAIL_CLOSING_HOST] = { MENU_POP_HOST, "The last connection is still closing. Try again." },
    [MP_FAIL_STILL_CONNECTING] = { MENU_POP_CONNECTING, "Still connecting. Try again in a moment." },   /* F-NET-STARTING-REFUSAL: the held link is dialling (menu_net.c menu_net_connecting), not closing */
    [MP_FAIL_NO_LINK] = { MENU_POP_NET, "No network link. Check the cable and the adapter." },   /* NET_E_NO_ADAPTER: no BBA, no modem */
    [MP_FAIL_DHCP] = { MENU_POP_NET, "The network gave no address. Check the router." },        /* NET_E_DHCP */
    [MP_FAIL_DIALTONE] = { MENU_POP_NET, "No dial tone. Check the phone cable." },              /* NET_E_NO_DIALTONE */
    [MP_FAIL_CARRIER] = { MENU_POP_NET, "The number did not answer." },                        /* NET_E_NO_CARRIER */
    [MP_FAIL_LOGIN] = { MENU_POP_NET, "The dial-up connection failed." },                        /* NET_E_PPP: ppp_init, no PPP device, the login (Parity 11-05) */
    [MP_FAIL_PORT_BUSY_HOST] = { MENU_POP_HOST, "The port is in use." },                       /* NET_E_BIND */
    [MP_FAIL_PORT_BUSY_JOIN] = { MENU_POP_JOIN, "The port is in use." },
    [MP_FAIL_NOMEM] = { MENU_POP_NET, "Not enough memory for the network." },                  /* NET_E_NOMEM */
    [MP_FAIL_NET_START] = { MENU_POP_NET, "The network could not start." },                    /* NET_E_SOCKET */
    [MP_FAIL_LINK_LOST] = { MENU_POP_NET, "The connection dropped." },                         /* NET_E_LINK_LOST */
    [MP_FAIL_NO_ANSWER] = { MENU_POP_JOIN, "No answer from the host." },                       /* NET_PLAY_NO_ANSWER: no WELCOME in 10 s */
    [MP_FAIL_REFUSED] = { MENU_POP_JOIN, "The host refused the join." },                       /* NET_PLAY_REFUSED: full, closed, map, game type */
    [MP_FAIL_VERSION] = { MENU_POP_JOIN, "Your disc does not match the host. Both need the same build." },   /* NET_PLAY_REFUSED: NET_R_OLD / NEW / BUILD */
    [MP_FAIL_DATA] = { MENU_POP_JOIN, "This disc's game data does not match the host." },    /* F-MP-DATA-POPUP: lobby data_error, NET_R_MAP */
    [MP_FAIL_PLAYER_DATA] = { MENU_POP_JOIN, "A player's disc did not match yours. They were not let in." },   /* F-MP-DATA-POPUP: this host refused a HELLO on version or build, once a room */
    [MP_FAIL_HOST_LOST] = { MENU_POP_LOST, "The host stopped answering." },                    /* NET_PLAY_LOST: silent 15 s */
};
/* LOCAL (LAN) CROSSPLAY one step: NONE or PC, bit 5 (upstream's XBOX bit stays as saved, read as NONE) */
static void mp_lan_xplay_step(menu_t *m, int r) {
    (void)r;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    if (menu_net_crossplay) (void)menu_net_crossplay(m, !m->mp_native);
#else /* POC-ONLY BASELINE */
    m->mp_crossplay ^= MENU_XPLAY_LAN;
#endif /* POC-ONLY END */
}
menu_sound_t menu_mp_fail(menu_t *m, int why) {
    if ((unsigned)why >= MP_FAIL_COUNT) return MENU_SILENT;
    menu_show_load_error(m, mp_fails[why].text);
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG   /* TEST IMAGE ONLY text: the dial's numbers (no serial port on a console) */
    extern const char *net_link_modem_diag(void);
    if (why == MP_FAIL_LOGIN) lang_snprintf(m->load_error, sizeof m->load_error, "Dial-up failed. %s", net_link_modem_diag());
    extern const char *net_link_modem_stall_row(void);
    if (why == MP_FAIL_HOST_LOST) lang_snprintf(m->load_error, sizeof m->load_error, "%s %s", mp_fails[why].text, net_link_modem_stall_row());
#endif
    m->load_error_back = mp_fails[why].kind;
    return MENU_MOVE;
}
/* The online match list, opened on its own and fetched at once (GO ONLINE, a match left,
 * B from a joined room). */
void menu_mp_open_list(menu_t *m) {
    m->mp_kind = MP_KIND_FIND;
    m->mp_kind_row = MP_KIND_JOIN;
    m->page = PAGE_MP_BROWSER;
    m->mp_row = 0;
    m->mp_start_wait = 0;
    if (menu_directory_refresh) menu_directory_refresh(m);
}
/* Back from a room or a list: the online list again (crossplay on), else the kind page,
 * else the hub (head-to-head). */
static void mp_return_to_list(menu_t *m) {
    if (m->mp_kind == MP_KIND_FIND && menu_mp_crossplay_on(m)) {
        menu_mp_open_list(m);
        return;
    }
    if (m->mp_kind == MP_KIND_H2H) {
        m->page = PAGE_MP_HUB;
        return;
    }
    m->page = PAGE_MP_KIND;
    m->mp_kind_row = MP_KIND_JOIN;
}
/* PLAY ONLINE > GO ONLINE (2026-11-30): what the hub's FIND MATCH (CROSSPLAY ON: the
 * Chupathingy list, native admission on) or CONSOLE LIST (OFF: the signed console list)
 * opened before. */
static menu_sound_t mp_go_online(menu_t *m) {
    if (menu_mp_online_xplay(m)) {
#if DCE_OPENCE
        if (!m->mp_native && (!menu_net_crossplay || menu_net_crossplay(m, 1)))   /* F-NET-STARTING-REFUSAL: refused while the held link dials: the pop-up says so; any other refusal stays silent */
            return menu_net_connecting && menu_net_connecting() ? menu_mp_fail(m, MP_FAIL_STILL_CONNECTING) : MENU_SILENT;
        menu_mp_open_list(m);
        return MENU_ACCEPT;
#else
        return MENU_SILENT;
#endif
    }
    if (menu_console_list_gated && menu_console_list_gated()) return MENU_SILENT;   /* the row is faint and says why */
#if DCE_OPENCE
    if (m->mp_native && (!menu_net_crossplay || menu_net_crossplay(m, 0))) return MENU_SILENT;   /* a native session is still open: B on the hub asks to leave it */
#endif
    /* CONSOLE LIST: its page keeps ONLINE SETUP, JOIN and HOST */
    m->mp_kind = MP_KIND_FIND;
    m->page = PAGE_MP_KIND;
    m->mp_kind_row = (uint8_t)menu_mp_kind_first(m);
    return MENU_ACCEPT;
}
/* The list's pick `row` (its slots are counted by the list): JOIN page on success. A room of more than MP_BIG_ROOM players asks first (PAGE_MP_BIG), unless `asked`. */
static menu_sound_t mp_browser_join(menu_t *m, unsigned row, int asked) {
    const directory_browser_view_t *v = menu_directory_view ? menu_directory_view() : NULL;
    if (!v || v->state != DB_READY || row >= (unsigned)v->count || !v->rows[row].joinable) return MENU_SILENT;
    if (!asked && v->rows[row].capacity > MP_BIG_ROOM) {
        m->mp_big_row = (uint8_t)row; m->mp_big_cap = v->rows[row].capacity; m->mp_big_cur = 1; m->page = PAGE_MP_BIG;   /* the cursor starts on BACK */
        return MENU_ACCEPT;
    }
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
    if (menu_disc_gate && !menu_disc_gate(m)) return MENU_SILENT;   /* DISC GATE: the match maps' disc (main.c disc_gate_join); B leaves, nothing joined */
#endif
    if (menu_directory_join && !menu_directory_join(m, row)) {
        m->page = PAGE_MP_JOIN; m->mp_join_row = MP_JOIN_GO; m->mp_join_edit = 0; m->mp_join_listed = 1;
        return MENU_ACCEPT;
    }
    return MENU_SILENT;
}
/* UP / DOWN on a digit: 0..9 wrapping; an octet over 255 reads 255, a port over 65535 reads 65535 (the digits change to say so) */
static void mp_join_digit(menu_t *m, int step) {
    const int pos = m->mp_join_pos, port = pos >= MENU_MP_JOIN_ADDR, at = port ? MENU_MP_JOIN_ADDR : pos / 3 * 3, n = port ? MENU_MP_JOIN_PORT : 3;
    m->mp_join_digits[pos] = (uint8_t)((m->mp_join_digits[pos] + step + 10) % 10);
    unsigned v = mp_join_field(m, at, n);
    const unsigned max = port ? 65535u : 255u;
    if (v <= max) return;
    v = max;
    for (int i = n - 1; i >= 0; i--, v /= 10u) m->mp_join_digits[at + i] = (uint8_t)(v % 10u);
}
/* values and notes: the tree file (Scholar yes on the shortened words) */
const mpo_def_t mpo_defs[] = {
    { MP_SET_LIVES, 1, "LIVES", "INFINITE|1|3|5", "How many times you come back." },
    { MP_SET_HEALTH, 1, "HEALTH", "50%|100%|150%|200%|300%|400%", "Health and shields you start with." },
    { MP_SET_SHIELDS, 0, "SHIELDS", "ON|OFF", "Off: everyone dies a lot faster." },
    { MP_SET_RESPAWN, 1, "RESPAWN TIME", "INSTANT|5 S|10 S|15 S", "The wait after you die." },
    { MP_SET_RESPAWN_GROWTH, 1, "RESPAWN GROWTH", "NONE|5 S|10 S|15 S", "Each death adds this to the wait. A kill takes it off." },
    { MP_SET_ODD_MAN_OUT, 1, "ODD MAN OUT", "ON|OFF", "Last one dead waits for the next death." },
    { MP_SET_INVISIBLE, 0, "INVISIBLE PLAYERS", "ON|OFF", "Everyone invisible, all the time." },
    { MP_SET_SUICIDE, 1, "SUICIDE PENALTY", "NONE|5 S|10 S|15 S", "Extra wait after you kill yourself." },
    { MP_SET_INFINITE_GRENADES, 0, "INFINITE GRENADES", "ON|OFF", "Grenades never run out. Four players or fewer." },
    { MP_SET_WEAPON_SET, 0, "WEAPON SET", "NORMAL|PISTOLS|RIFLES|PLASMA|SNIPER|NO SNIPING|ROCKETS|SHOTGUNS|SHORT RANGE|HUMAN|NORMAL", "What replaces the weapons on the map." },
    { MP_SET_VEHICLE_SET, 0, "VEHICLE SET", "ALL|NONE|WARTHOG|GHOST|SCORPION", "Which vehicles the map gets." },
    { MP_SET_START_EQ, 0, "STARTING EQUIPMENT", "CUSTOM|GENERIC", "The map's own starting weapons, or the same everywhere." },
    { MP_SET_RADAR, 0, "OBJECTIVES", "TRACKER|MARKERS|NONE", "Flags, hills and balls on the tracker, on screen, or not at all." },
    { MP_SET_RADAR_OTHERS, 0, "PLAYERS ON TRACKER", "ON|OFF", "Moving players show on your tracker." },
    { MP_SET_FRIENDS_ON_SCREEN, 0, "FRIEND MARKERS", "ON|OFF", "Triangles over your teammates." },
    /* SLAYER */
    { MP_SET_DEATH_BONUS, 1, "DEATH BONUS", "ON|OFF", "Run a little faster each time you die." },
    { MP_SET_KILL_PENALTY, 1, "KILL PENALTY", "ON|OFF", "Run a little slower each kill you make." },
    { MP_SET_KILL_IN_ORDER, 0, "KILL IN ORDER", "ON|OFF", "Only your marked target counts." },
    /* CTF */
    { MP_SET_ASSAULT, 0, "ASSAULT", "ON|OFF", "Carry your own flag into their base to score." },
    { MP_SET_SINGLE_FLAG, 0, "SINGLE FLAG", "OFF|1 MIN|2 MIN|3 MIN|5 MIN|10 MIN", "One flag; sides swap attack and defence on the clock." },
    { MP_SET_FLAG_MUST_RESET, 1, "FLAG MUST RESET", "ON|OFF", "The flag goes home by itself, not by touch." },
    { MP_SET_FLAG_AT_HOME, 1, "FLAG AT HOME TO SCORE", "ON|OFF", "No score while your own flag is out." },
    /* KING */
    { MP_SET_MOVING_HILL, 1, "MOVING HILL", "ON|OFF", "The hill jumps to a new spot every minute." },
    /* ODDBALL */
    { MP_SET_BALL_TRAIT_WITH, 1, "WITH BALL", "NONE|INVISIBLE|EXTRA DAMAGE|DAMAGE RESISTANT", "Your edge while you hold the ball." },
    { MP_SET_BALL_TRAIT_WITHOUT, 1, "WITHOUT BALL", "NONE|INVISIBLE|EXTRA DAMAGE|DAMAGE RESISTANT", "Everyone else's edge while you hold it." },
    { MP_SET_BALL_SPEED, 1, "SPEED WITH BALL", "NORMAL|SLOW|FAST", "How fast the carrier runs." },
    { MP_SET_BALL_TYPE, 1, "BALL TYPE", "NORMAL|REVERSE TAG|JUGGERNAUT", "Hold the ball, be It, or be the Juggernaut." },
    { MP_SET_BALL_RANDOM_START, 0, "RANDOM START", "ON|OFF", "The ball appears somewhere new." },
    { MP_SET_BALL_COUNT, 1, "BALLS", "1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16", "How many balls are in play." },
    /* RACE */
    { MP_SET_TEAM_SCORING, 1, "TEAM SCORING", "LOWEST|HIGHEST|SUM", "How a team's score is counted." },
    { MP_SET_RACE_TYPE, 1, "RACE TYPE", "NORMAL|ANY ORDER|RALLY", "Flags in order, any order, or one flag at a time." },
    /* the mirrors: one stored value, two places */
    { MPO_SCORE_MIRROR, 1, "SCORE TO WIN", "", "What it takes to win this match." },
    { MPO_TEAM_MIRROR, 1, "TEAM PLAY", "OFF|ON", "Two sides, Red and Blue." },
};
_Static_assert(sizeof(mpo_defs) / sizeof(mpo_defs[0]) == MPO_DEF_COUNT, "menu_mp_opt.h MPO_DEF_COUNT");

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
static uint8_t menu_mp_opt_keep[MP_SET_COUNT];   /* F-MP-ROOM-RULES: the options to put back on B in CHANGE GAME */
#endif
uint8_t menu_mp_opt_store[MP_SET_COUNT];   /* GAME OPTIONS: 0 = the type's own, else 1 + the index; session only (menu_mp_opt.h) */

/* GAME OPTIONS (UI-12). The hub: MPO_HUB_* rows; a page: its rows (mpo_page_rows, DREAMCAST: mpo_dc_rows) then RESTORE DEFAULTS. A row the engine does not read is faint and the
 * cursor skips it. mp_opt_sub counts rows from 0; the row after the last is RESTORE DEFAULTS. */
static int mpo_sub_rows(const menu_t *m, uint8_t *ids) {
    if (m->mp_opt_page == MPO_PAGE_DREAMCAST) { for (int i = 0; i < MPO_DC_ROWS; i++) ids[i] = (uint8_t)(MPO_DC_BASE + i); return MPO_DC_ROWS; }
    return mpo_page_rows(mpo_mode(m->mp_type), m->mp_opt_page, ids);   /* the game type's mode page */
}
static int mpo_row_live(const menu_t *m, uint8_t id) {
    if (MPO_IS_DC(id)) return 1;
    if (id == MPO_TEAM_MIRROR) return mpo_mode(m->mp_type) == MP_MODE_SLAYER;   /* SLAYER <-> TEAM SLAYER; the other types have no team twin */
    const mpo_def_t *d = mpo_def(id);
    return d && d->live;
}
/* DREAMCAST: forward LEFT / RIGHT / A to the VIDEO handler on the same row (one stored value) */
static menu_sound_t update(menu_t *m, unsigned input, uint64_t now);
static menu_sound_t mpo_dc_step(menu_t *m, unsigned input, unsigned pressed, unsigned movement, uint64_t now, int n) {
    const video_row_id_t want = (video_row_id_t)mpo_dc_rows[n];
    for (int tab = 0; tab < VIDEO_TABS; tab++)
        for (int r = 0; r < video_tab_row_count[tab]; r++) {
            if (video_tab_rows[tab][r] != want) continue;
            const menu_page_t page = m->page; const int vtab = m->video_tab, vrow = m->video_row;
            m->page = PAGE_VIDEO; m->video_tab = tab; m->video_row = r;
            m->previous = input & ~pressed; if (movement) m->direction = 0;   /* the handler sees this press and this step again (update derives both from these two) */
            const menu_sound_t sound = update(m, input, now);
            m->page = page; m->video_tab = vtab; m->video_row = vrow;
            return sound;
        }
    return MENU_SILENT;
}
static menu_sound_t mp_opt_update(menu_t *m, unsigned input, unsigned movement, unsigned pressed, uint64_t now) {
    const int hub = m->page == PAGE_MP_OPT;
    uint8_t ids[MPO_MAX_ROWS];
    const int n = hub ? 0 : mpo_sub_rows(m, ids);
    const int rows = hub ? MPO_HUB_ROWS : n + (m->mp_opt_page == MPO_PAGE_DREAMCAST ? 0 : 1);   /* DREAMCAST has no RESTORE: VIDEO owns those values */
    uint8_t *cursor = hub ? &m->mp_opt_row : &m->mp_opt_sub;
    if (*cursor >= rows) *cursor = 0;
    if (movement & (INPUT_UP | INPUT_DOWN)) {
        const int step = (movement & INPUT_DOWN) ? 1 : rows - 1;
        for (int k = 0; k < rows; k++) {
            *cursor = (uint8_t)((*cursor + step) % rows);
            if (hub || *cursor >= n || mpo_row_live(m, ids[*cursor])) break;   /* RESTORE always stops it */
        }
        return MENU_MOVE;
    }
    if (hub) {
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->mp_opt_row == MPO_HUB_RESTORE) { mpo_restore_all(); return MENU_ACCEPT; }
        m->mp_opt_page = m->mp_opt_row; m->mp_opt_sub = 0; m->page = PAGE_MP_OPTP;
        uint8_t sub[MPO_MAX_ROWS];
        const int c = mpo_sub_rows(m, sub);
        for (int k = 0; k < c && !mpo_row_live(m, sub[m->mp_opt_sub]); k++) m->mp_opt_sub++;   /* the first row the engine reads */
        return MENU_ACCEPT;
    }
    const int dir = (movement & INPUT_RIGHT) ? 1 : -1;
    const int horizontal = (movement & (INPUT_LEFT | INPUT_RIGHT)) != 0, accept = (pressed & INPUT_ACCEPT) != 0;
    if (m->mp_opt_sub >= n) {   /* RESTORE DEFAULTS */
        if (!accept) return MENU_SILENT;
        mpo_restore_page(mpo_mode(m->mp_type), m->mp_opt_page);
        if (m->mp_opt_page == MPO_PAGE_MODE) m->mp_score = menu_mp_score_default(m->mp_type);   /* the mirror of the first page */
        return MENU_ACCEPT;
    }
    if (!horizontal && !accept) return MENU_SILENT;
    const uint8_t id = ids[m->mp_opt_sub];
    if (!mpo_row_live(m, id)) return MENU_SILENT;
    if (MPO_IS_DC(id)) return mpo_dc_step(m, input, pressed, movement, now, id - MPO_DC_BASE);
    if (id == MPO_SCORE_MIRROR) { const int sc = menu_mp_score_count(m->mp_type); m->mp_score = (m->mp_score + (horizontal ? dir : 1) + sc) % sc; return MENU_MOVE; }
    if (id == MPO_TEAM_MIRROR) { m->mp_type = m->mp_type == MP_TYPE_SLAYER ? MP_TYPE_TEAM_SLAYER : MP_TYPE_SLAYER; m->mp_score = menu_mp_score_default(m->mp_type); mpo_restore_all(); return MENU_MOVE; }
    return mpo_step(m->mp_type, id, horizontal ? dir : 1) ? MENU_MOVE : MENU_SILENT;
}

/* CUSTOMISE (UI-09) back to MULTIPLAYER */
/* b26 LOBBY: L / R turn the room's pages (REC ROOM and more than 8 slots: 2 pages, else 1: no turn, no sound); true when the page changed */
static int menu_mp_lobby_page_turn(menu_t *m, unsigned pressed) {
    unsigned cap = m->mp_net.capacity;
#if DCE_OPENCE
    const menu_xp_roster_t *xr = m->mp_native && menu_xp_roster ? menu_xp_roster() : NULL;
    if (xr && xr->players > 2u) cap = xr->capacity > xr->players ? xr->capacity : xr->players;
#endif
    const unsigned pages = m->video.crt_filter == VIDEO_CRT_GRAMPA && cap > 8u ? 2u : 1u, was = m->mp_lobby_page;
    if (was >= pages) m->mp_lobby_page = (uint8_t)(pages - 1u);
    if ((pressed & INPUT_TAB_PREV) && m->mp_lobby_page) m->mp_lobby_page--;
    else if ((pressed & INPUT_TAB_NEXT) && m->mp_lobby_page + 1u < pages) m->mp_lobby_page++;
    return m->mp_lobby_page != was;
}
/* The name as it was when the editor opened, and whether the last edit was refused. */
static char mp_name_before[MENU_MP_NAME_LEN + 1];
static uint8_t mp_name_refused;

int menu_mp_name_rejected(void) {
    return mp_name_refused;
}

static void mp_name_edit_begin(const menu_t *m) {
    dce_memcpy(mp_name_before, m->mp_name, sizeof(mp_name_before));
    mp_name_refused = 0;
}

/* Leaving the name editor: a reserved name is put back to the one the editor opened with. */
static void mp_name_edit_end(menu_t *m) {
    m->profile_edit = 0;
    if (!mp_name_reserved(m->mp_name))
        return;
    dce_memcpy(m->mp_name, mp_name_before, sizeof(m->mp_name));
    mp_name_refused = 1;
}

static int mp_custom_leave(menu_t *m) {
    if (m->profile_edit)
        mp_name_edit_end(m);
    m->profile_edit = 0;
    m->page = PAGE_MP_HUB; m->mp_hub_row = MP_HUB_CUSTOM;
    return MENU_BACK;
}

int menu_mp_map_shared(int map) {
    if (map_mp_is_pc(map)) return 0;   /* Xbox/OpenCE crossplay servers do not carry the optional Halo PC exclusive rows */
    const map_mp_t *mm = map_mp((unsigned)(MAP_MP_FIRST + map));
    return mm && !strcmp(mm->folder, mm->info.id);
}

/* MAP LEFT / RIGHT: the next map, wrapping; with PC CROSSPLAY on, the next one a PC has too (UI-13; a CE map is always there); a Map Pack map only when this disc has it (#589) */
static void mp_map_step(menu_t *m, int r) {
    for (int i = 0; i < MAP_MP_COUNT; i++) {
        m->mp_map = (m->mp_map + r + MAP_MP_COUNT) % MAP_MP_COUNT;
        if (map_mp_installed(m->mp_map) && (!menu_mp_crossplay(m) || menu_mp_map_shared(m->mp_map)) && mp_type_on_map(m->mp_type, m->mp_map)) return;
    }
}

/* ALLOW MODEM (F-DC-HOST-BBA-LIST): a network host on the BBA that is not a crossplay or round-edit room; a phone line cannot (it hosts one-on-one) */
static int mp_modem_row_live(const menu_t *m) {
    return m->mp_kind != MP_KIND_OFFLINE && !m->mp_round_edit && menu_mp_net_rules(m) && !menu_mp_crossplay_on(m) && !menu_mp_modem_host(m);
}
/* PLAYERS: a network host that is not a crossplay or round-edit room */
static int mp_cap_row_live(const menu_t *m) {
    return m->mp_kind != MP_KIND_OFFLINE && !m->mp_round_edit && menu_mp_net_rules(m) && !menu_mp_crossplay_on(m);
}
/* A phone line hosts Slayer to 10, no bots (2026-11-23; DEPARTURE F-DC-HOST-BBA-LIST-D1: OpenCE's Quick Slay 3 s respawn and 5 min clock are not game options, so the match keeps the retail rules) */
static void mp_modem_host_rules(menu_t *m) {
    if (!menu_mp_modem_host(m)) return;
    m->mp_type = MP_TYPE_SLAYER;
    for (int i = 0; i < menu_mp_score_count(m->mp_type); i++) if (mp_type_score_value(m->mp_type, i) == MP_MODEM_HOST_SCORE) { m->mp_score = i; break; }
}

/* SET UP MATCH's rows: TEAM only in a team type, PC CROSSPLAY only from LOCAL (LAN); the others always (a faint one takes the cursor) */
static int mp_row_shown(const menu_t *m, int row) {
    if (row == MP_ROW_XPLAY && m->mp_round_edit) return 0;   /* a room's guests stay on this protocol */
    return row == MP_ROW_TEAM ? mp_type_teams(m->mp_type) : row == MP_ROW_XPLAY ? m->mp_kind == MP_KIND_LAN : row == MP_ROW_CAP ? mp_cap_row_live(m) : row == MP_ROW_LATE ? menu_mp_net_rules(m) && !menu_mp_crossplay_on(m) : row == MP_ROW_MODEM ? mp_modem_row_live(m) : row == MP_ROW_VEHICLES ? map_mp_has_vehicles(map_mp((unsigned)(MAP_MP_FIRST + m->mp_map))) && !menu_mp_dialup_room(m) : 1;   /* a dial-up room has no vehicles: the row is faint and OFF */
}
#endif

void menu_sanitize(menu_t *m) {
    m->music_enabled = m->music_enabled != 0;
    m->effects_enabled = m->effects_enabled != 0;
    if (m->rumble_strength < 0 || m->rumble_strength >= RUMBLE_STRENGTH_STEPS) m->rumble_strength = RUMBLE_STRENGTH_DEFAULT;   /* out of range: the default 75 %, never OFF */
    m->weapon_shake = m->weapon_shake != 0;   /* #173 */
    m->heartbeat = m->heartbeat != 0;   /* F-RUMBLE-HEARTBEAT */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    m->mp_crossplay &= MENU_XPLAY_LAN;   /* FIND MATCH has no such row now: an old save's bit would lock bots and Halo 2 maps with no way to clear it */
#endif
    m->debug_info = menu_dev_image ? clamp(m->debug_info, 0, DEBUG_INFO_TIERS - 1) : 0;   /* OFF, SIMPLE, VERBOSE, ASSETS, FOGGY, KOS; a release image has no row to turn a saved panel off */
    if (!(m->unlocks & (int)MENU_UNLOCK_H2_CHIEF)) m->unlocks &= ~(int)MENU_FLAG_ALT_CHIEF;   /* the choice needs what it names */
    m->settings_row = clamp(m->settings_row, 0, menu_settings_rows(m) - 1);
    for (int i = 0; i < VMU_SLOTS; i++)   /* any screen on any VMU, repeats allowed; an id past the last (a damaged save, a newer build) is that VMU's default */
        if (m->vmu_screen[i] < 0 || m->vmu_screen[i] >= VMU_SCREEN_COUNT) m->vmu_screen[i] = vmu_defaults[i];
    m->music_volume = clamp(m->music_volume, 0, 10);
    m->controls.scheme = clamp(m->controls.scheme, 0, CONTROLS_SCHEMES - 1);
    for (int s = 0; s < CONTROLS_SCHEMES; s++) controls_map_sanitize(&m->controls.maps[s]);
    m->controls.invert_y = m->controls.invert_y != 0;
    m->controls.look_sens = clamp(m->controls.look_sens, 1, 10);
    m->video.widescreen = clamp(m->video.widescreen, 0, VIDEO_SHAPE_COUNT - 1);
    m->video.res_index = clamp(m->video.res_index, 0, VIDEO_RES_COUNT - 1);
    m->video.hud_margin = clamp(m->video.hud_margin, 0, HUD_MARGIN_MAX);
    m->video.hud_size = clamp(m->video.hud_size, 0, HUD_SIZE_MAX);
    m->video.crt_filter = clamp(m->video.crt_filter, 0, VIDEO_CRT_COUNT - 1);   /* FILTER (#155): a byte past the last value reads OFF in settings_unpack */
    m->video.draw_distance = clamp(m->video.draw_distance, 0, VIDEO_DRAW_VALUES - 1);
    m->video.object_detail = clamp(m->video.object_detail, 0, VIDEO_OBJECT_DETAIL_LEVELS - 1);   /* the stored range; settings_unpack reads a retired value as DYNAMIC at its end (video_object_sanitize), after the preset migrations that still read the stored value */
    if (m->video.cutscene_detail != VIDEO_CUT_ANY) m->video.cutscene_detail = clamp(m->video.cutscene_detail, 0, VIDEO_DETAIL_LEVELS - 1);
    m->video.particles = clamp(m->video.particles, 0, VIDEO_PARTICLE_COUNT - 1);
    m->video.flash_objects = m->video.flash_objects != 0;
    m->video.detail_distance = clamp(m->video.detail_distance, 0, VIDEO_DETAIL_DISTANCE_COUNT - 1);
    m->video.bump_distance = clamp(m->video.bump_distance, 0, VIDEO_BUMP_DISTANCE_COUNT - 1);
    m->video.object_distance = clamp(m->video.object_distance, 0, VIDEO_OBJECT_DISTANCE_COUNT - 1);
    m->video.reflection_environment = clamp(m->video.reflection_environment, 0, VIDEO_WALL_COUNT - 1);
    m->video.reflection_vehicles = clamp(m->video.reflection_vehicles, 0, VIDEO_REFL_LEVELS - 1);
    m->video.reflection_armour = clamp(m->video.reflection_armour, 0, VIDEO_REFL_LEVELS - 1);
    video_shine_lock(&m->video);   /* the three SHINE rows are gone: LOW / CHROME, YOURS / FINER, Performance's own OFF / OFF / base visor (menu.h) */
    m->video.object_lighting = video_lighting_kept[clamp(m->video.object_lighting, 0, VIDEO_LIGHTING_COUNT - 1)];   /* #282: a retired value reads its nearest, SIMPLE or FULL */
    m->video.object_shadows = video_shadow_kept[clamp(m->video.object_shadows, 0, VIDEO_SHADOW_COUNT - 1)];   /* a deprecated value: its replacement */
    m->video.reflection_distance = clamp(m->video.reflection_distance, 0, VIDEO_REFLECTION_DISTANCE_COUNT - 1);
    m->video.anti_aliasing = VIDEO_AA_OFF;   /* ANTI-ALIASING 2X removed (2026-12-05): a saved 2X reads OFF */
    m->video.armour_detail = m->video.armour_detail != 0;
    m->video.far_props = m->video.far_props != 0;
    if (m->video.vehicle_particles != VIDEO_VEH_ANY) m->video.vehicle_particles = clamp(m->video.vehicle_particles, 0, VIDEO_VEHICLE_PARTICLE_COUNT - 1);
    m->video.age = clamp(m->video.age, 0, VIDEO_AGE_MAX);
    if (m->video.eye_adapt != VIDEO_EYE_ANY) m->video.eye_adapt = m->video.eye_adapt != 0;   /* #218 */
#if SHADERS_TEST
    m->video.shader_force_detail = clamp(m->video.shader_force_detail, 0, VIDEO_FORCE_DETAIL_VALUES - 1);
    m->video.shader_detail_fade = m->video.shader_detail_fade != 0;
#endif
    m->video.texture_filter = clamp(m->video.texture_filter, 0, VIDEO_TF_COUNT - 1);   /* TEXTURE FILTER; VIDEO_TF_PLAIN is the gallery's and never reaches a menu */
    /* FLASHLIGHT ON OBJECTS: ON for every preset, no row, no setting (2026-11-12: zero frame
     * time measured); the saved bytes keep being written and are ignored */
    m->video.flash_objects = 1;
    m->video.debug_ship_cards = menu_dev_image && m->video.debug_ship_cards != 0;   /* DEBUG rows: OFF in a release image, whatever the save holds */
    if (!menu_dev_image) dce_memset(m->video.flash_tune, 0, sizeof(m->video.flash_tune));   /* F-FLASH-TUNE: a release image draws the release beam */
    if (!menu_dev_image) { menu_carve_start = MENU_CARVE_START_DEFAULT; menu_carve_end = MENU_CARVE_END_DEFAULT; menu_mip_debug = 0; }   /* #293, #333, #512: likewise */
    if (!menu_dev_image) { menu_enemy_cap = 0; menu_enemy_fade = MENU_ENEMY_FADE_DEFAULT; menu_ai_move_hz = MENU_AI_HZ_DEFAULT_IDX; }   /* #265, #441: a release image keeps the release rule */
#if PVR_FX_LIVE
    if (!menu_dev_image) { menu_nm_range = MENU_NM_RANGE_DEFAULT; menu_nm_area = MENU_NM_AREA_DEFAULT; menu_nm_fade = MENU_NM_FADE_DEFAULT; }   /* F-NM-DEBUG-ROWS: likewise */
#if TORCH_C_DEBUG
    if (!menu_dev_image) menu_nm_multi = MENU_NM_MULTI_DEFAULT;   /* F-TORCH-C-DEBUG: likewise */
#endif
#endif
    m->video.look_diag = menu_dev_image && m->video.look_diag >= -2 && m->video.look_diag <= 2 ? m->video.look_diag : 0;   /* #266 b3: a release image looks at AIM_LOOK_DIAG_K */
    m->video.detail_depth = menu_dev_image && m->video.detail_depth <= 4 ? m->video.detail_depth : 0;   /* #460: a release image keeps NORMAL */
#if PVR_FX_SUBSET
    video_fx_sanitize(&m->video);   /* 2026-11-12: the strengths are her fixed values unless a dev image's DEBUG rows moved them; the player rows keep what they hold */
#endif
#if PVR_FX_LIVE
    m->video.fx_fog_colour = menu_dev_image && m->video.fx_fog_colour < MENU_FOG_COLOUR_STEPS ? m->video.fx_fog_colour : 0;   /* #312: a release image keeps the map's fog */
    m->video.fx_fog_dist = menu_dev_image && m->video.fx_fog_dist < MENU_FOG_DIST_STEPS ? m->video.fx_fog_dist : 0;
#endif
    m->video.debug_all_cards = menu_dev_image && m->video.debug_all_cards != 0;
    m->video.debug_upfails = menu_dev_image && m->video.debug_upfails != 0;
    m->video.debug_serial = menu_dev_image && m->video.debug_serial > 0 && m->video.debug_serial <= SERIAL_TIERS ? m->video.debug_serial : 0;   /* F-SERIAL-OFF: 0 = the image's SERIAL_BOOT */
    m->video.skull_all = menu_dev_image && m->video.skull_all != 0;   /* #473 ALL SKULLS: dev images only, session only */
    m->video.skull_party = m->video.skull_party != 0;   /* SKULLS tab (DEBUG page): a session-only dev override, not saved; level.c skull_party_on() also needs menu_dev_image */
    m->video.debug_bits = menu_dev_image ? m->video.debug_bits & MENU_DBG_ALL : 0u;
    m->video.debug_ladder = menu_dev_image ? clamp(m->video.debug_ladder, 0, MENU_DBG_LADDER_STEPS - 1) : 0;
    m->video.campaign_fov = clamp(m->video.campaign_fov, VIDEO_FOV_MIN, VIDEO_FOV_MAX);
    m->video.grade_brightness = m->video.grade_contrast = 0;   /* #510: a saved BRIGHTNESS / CONTRAST never comes back */
    m->video.frame_rate = clamp(m->video.frame_rate, 0, VIDEO_FPS_COUNT - 1);
    video_wide_fix(&m->video);
}

/* #399: the team seats still empty, and whether anyone could take one (a recruited person in no seat, a friend kept, or an unlocked one the BARRACKS cap still lets in). */
static int menu_op_open_seats(const menu_t *m) {
    int n = 0;
    for (unsigned k = 0; k < OPS_SLOTS; k++) if (m->op.slot[k] == OPS_SLOT_NONE) n++;
    return n;
}
static int menu_op_can_seat(const menu_t *m) {
    for (unsigned id = 0; id < OPS_ROSTER + OPS_IMPORTS; id++) {
        if (ops_id_recruited(&m->op, id)) { if (ops_slot_of(&m->op, id) < 0) return 1; }
        else if (id < OPS_ROSTER && m->op.bot[id].state == OPS_BOT_UNLOCKED && obase_can_recruit(m->op.base, ops_recruited(&m->op))) return 1;
    }
    return 0;
}

/* STORY: open the briefing of contract n (1..27); B goes back to `from` */
static void menu_brief_open(menu_t *m, unsigned n, menu_page_t from) {
    m->page = PAGE_OP_BRIEFING;
    m->brief_n = (int)n;
    m->brief_row = BRIEF_ROW_START;
    m->brief_from = (int)from;
}

/* A stepped option row: LEFT/RIGHT step and stop at the ends (silent), A cycles and wraps. 0: nothing changed. */
static int step_option(int *value, int count, unsigned movement, int accept) {
    int v = *value + ((movement & INPUT_LEFT) ? -1 : 1);
    if (v < 0 || v >= count) {
        if (!accept || (movement & (INPUT_LEFT|INPUT_RIGHT))) return 0;
        v = 0;
    }
    *value = v;
    return 1;
}

/* The menu positions of the rows whose stored value is not their position (the handler below steps these) */
static int video_shape_first(const video_t *v) { return v->res_index == VIDEO_RES_WIDE ? VIDEO_SHAPE_1610 : VIDEO_SHAPE_43; }
static int video_object_pos(const video_t *v) {
    int pos = 0;
    while (pos < VIDEO_OBJECT_MENU - 1 && video_object_order[pos] != v->object_detail) pos++;
    return pos;
}
static int video_shadow_pos(const video_t *v) {
    int pos = 0;
    const int now = video_shadow_kept[clamp(v->object_shadows, 0, VIDEO_SHADOW_COUNT - 1)];
    while (pos < VIDEO_SHADOW_MENU - 1 && video_shadow_order[pos] != now) pos++;
    return pos;
}
static int video_wall_pos(const video_t *v) {
    int pos = 0;
    while (pos < VIDEO_WALL_COUNT - 1 && video_wall_order[pos] != v->reflection_environment) pos++;
    return pos;
}

/* #159 (Gouache, rule a): the ends a stepped row's value sits at, so the menu hides the chevron that would do nothing; the same positions and counts as the
 * LEFT / RIGHT handlers (update), 0 for a row that wraps or flips. */
static unsigned ends_at(int pos, int count) { return (pos <= 0 ? MENU_END_FIRST : 0u) | (pos >= count - 1 ? MENU_END_LAST : 0u); }
unsigned menu_video_row_ends(const menu_t *m, int id) {
    const video_t *v = &m->video;
    switch (id) {
        case VROW_QUALITY: {
            const int q = video_preset_match(v, VIDEO_MATCH_RUNNING(m));
            /* CUSTOM: either way gives Balanced */
            return q == VIDEO_PRESET_CUSTOM ? 0u : ends_at(q, VIDEO_PRESETS);
        }
        case VROW_WIDESCREEN: { const int first = video_shape_first(v); return ends_at((v->widescreen < first ? first : v->widescreen) - first, VIDEO_SHAPE_COUNT - first); }
        case VROW_RESOLUTION: return ends_at(v->res_index, VIDEO_RES_COUNT);
        case VROW_CAMPAIGN_FOV: return ends_at(v->campaign_fov - VIDEO_FOV_MIN, VIDEO_FOV_MAX - VIDEO_FOV_MIN + 1);
        case VROW_FRAME_RATE: return ends_at(v->frame_rate, VIDEO_FPS_COUNT);
        case VROW_DEBUG_CTL_A: case VROW_DEBUG_CTL_B: case VROW_DEBUG_CTL_C: case VROW_DEBUG_CTL_D: case VROW_DEBUG_CTL_SECOND: case VROW_DEBUG_CTL_SUBS: return MENU_END_FIRST | MENU_END_LAST;   /* #442: read only, LEFT and RIGHT change nothing */
        case VROW_HUD_MARGIN: return ends_at(v->hud_margin, HUD_MARGIN_MAX + 1);   /* A wraps it; LEFT / RIGHT stop */
        case VROW_HUD_SIZE: return ends_at(v->hud_size, HUD_SIZE_MAX + 1);
        case VROW_FILTER: return ends_at(v->crt_filter, VIDEO_CRT_COUNT);   /* #155: as HUD MARGIN, A wraps it; LEFT / RIGHT stop */
        case VROW_DRAW_DISTANCE: return ends_at(video_draw_pos(v->draw_distance), VIDEO_DRAW_VALUES);
        case VROW_DETAIL_DISTANCE: return ends_at(v->detail_distance, VIDEO_DETAIL_DISTANCE_COUNT);
        case VROW_OBJECT_DISTANCE: return ends_at(v->object_distance, VIDEO_OBJECT_DISTANCE_COUNT);
        case VROW_OBJECT_DETAIL: return ends_at(video_object_pos(v), VIDEO_OBJECT_MENU);
        case VROW_CUTSCENE_DETAIL: return ends_at(v->cutscene_detail, VIDEO_DETAIL_LEVELS);
        case VROW_OBJECT_LIGHTING: return ends_at(video_lighting_pos(v), VIDEO_LIGHTING_MENU);
        case VROW_OBJECT_SHADOWS: return ends_at(video_shadow_pos(v), VIDEO_SHADOW_MENU);
        case VROW_AGE: return ends_at(v->age, VIDEO_AGE_MAX + 1);
#if SHADERS_TEST
        case VROW_SHADER_FORCE_DETAIL: return ends_at(v->shader_force_detail, VIDEO_FORCE_DETAIL_VALUES);
        case VROW_SHADER_DETAIL_FADE: return ends_at(v->shader_detail_fade, 2);
#endif
        case VROW_WALL_REFLECTIONS: return ends_at(video_wall_pos(v), VIDEO_WALL_COUNT);
        case VROW_REFLECTION_DISTANCE: return ends_at(v->reflection_distance, VIDEO_REFLECTION_DISTANCE_COUNT);
        case VROW_VEHICLE_REFLECTIONS: return ends_at(v->reflection_vehicles, VIDEO_REFL_LEVELS);
        case VROW_ARMOUR_REFLECTIONS: return ends_at(v->reflection_armour, VIDEO_REFL_LEVELS);
        case VROW_PARTICLES: return ends_at(v->particles, VIDEO_PARTICLE_COUNT);
        case VROW_VEHICLE_PARTICLES: return ends_at(v->vehicle_particles, VIDEO_VEHICLE_PARTICLE_COUNT);
        case VROW_DEBUG_LADDER: return ends_at(v->debug_ladder, MENU_DBG_LADDER_STEPS);
        case VROW_FLASH_CORE: case VROW_FLASH_EDGE: case VROW_FLASH_REACH: case VROW_FLASH_AMBER: case VROW_FLASH_POWER: case VROW_LAMP_FILL: case VROW_LAMP_SWEEP: {   /* F-FLASH-TUNE, F-LIGHT-MODES */
            const int r = (int)id - VROW_FLASH_CORE;
            return ends_at(flt_index(r, v->flash_tune[r]), flt_rows[r].count);
        }
        case VROW_FLASH_BEAM: { const int b = flt_beam_of(v->flash_tune); return b < 0 ? 0u : ends_at(b, FLT_BEAMS); }   /* CUSTOM: both ways lead to SPOT A */
        case VROW_TOOL_THEATRE: return ends_at(menu_theatre_pick, THEATRE_SCENES);
        case VROW_TOOL_LOOK_DIAG: return ends_at(v->look_diag + 2, 5);
        case VROW_TOOL_DETAIL_DEPTH: return ends_at(v->detail_depth, 5);
#if PVR_FX_LIVE
        case VROW_FX_BLOOM: return ends_at(v->fx_bloom, SH4DER_FX_BLOOM_STEPS);   /* #303 */
        case VROW_FX_RAYS: return ends_at(v->fx_rays, SH4DER_FX_RAYS_STEPS);
        case VROW_FX_SHAFTS: return ends_at(v->fx_shafts, SH4DER_FX_SHAFTS_STEPS);
        case VROW_FX_BOX: return ends_at(v->fx_box, SH4DER_FX_BOX_STEPS);   /* #132 */
        case VROW_FX_EDGE: return ends_at(v->fx_edge, SH4DER_FX_EDGE_STEPS);
        case VROW_FX_COPIES: return ends_at(SH4DER_FX_COPIES_STEPS - 1 - v->fx_copies, SH4DER_FX_COPIES_STEPS);   /* stored inverted: RIGHT = more copies */
        case VROW_FX_HALO: return ends_at(SH4DER_FX_HALO_STEPS - 1 - v->fx_halo, SH4DER_FX_HALO_STEPS);
        case VROW_FX_CURVE: return 0u;   /* a toggle: STRAIGHT / SQUARED */
        case VROW_FX_READ: return 0u;    /* a toggle: 2 READS / 1 READ */
        case VROW_FX_FOG_COLOUR: return ends_at(v->fx_fog_colour, MENU_FOG_COLOUR_STEPS);   /* #312 */
        case VROW_FX_FOG_DIST: return ends_at(v->fx_fog_dist, MENU_FOG_DIST_STEPS);
        case VROW_FX_MIP: return ends_at(menu_mip_debug, MENU_MIP_DEBUG_STEPS);   /* #512 */
        case VROW_NM_RANGE: return ends_at(menu_nm_range, MENU_NM_RANGE_STEPS);   /* F-NM-DEBUG-ROWS */
        case VROW_NM_AREA: return ends_at(menu_nm_area, MENU_NM_AREA_STEPS);
        case VROW_NM_FADE: return ends_at(menu_nm_fade, MENU_NM_FADE_STEPS);
        case VROW_NM_LOAD: return MENU_END_FIRST | MENU_END_LAST;   /* read only */
#if TORCH_C_DEBUG
        case VROW_NM_MULTI: return ends_at(menu_nm_multi, MENU_NM_MULTI_STEPS);
#endif
#endif
        case VROW_FLASH_CARVE_START: return ends_at(menu_carve_start, MENU_CARVE_START_STEPS);   /* #293 */
        case VROW_DEBUG_ENEMY_CAP: return ends_at(menu_enemy_cap, MENU_ENEMY_CAP_STEPS);   /* #265 */
        case VROW_DEBUG_ENEMY_FADE: return ends_at(menu_enemy_fade, MENU_ENEMY_FADE_STEPS);
        case VROW_DEBUG_AI_MOVE_HZ: return ends_at(menu_ai_move_hz, MENU_AI_HZ_STEPS);   /* #441 */
        case VROW_FLASH_CARVE_END: return ends_at(menu_carve_end, MENU_CARVE_END_STEPS);
        case VROW_TOOL_TELEPORT: return ends_at(menu_debug_pick, menu_debug_clusters);
        case VROW_TEXTURE_FILTER: return ends_at(v->texture_filter, VIDEO_TF_COUNT);
        default: return 0;   /* wraps (DEBUG INFO, NEXT CLUSTER) or flips (ON / OFF) */
    }
}
unsigned menu_row_ends(const menu_t *m, menu_page_t page, int row) {
    if (page == PAGE_CONTROLS && row == CROW_LOOK_SPEED) return ends_at(m->controls.look_sens - 1, 10);
    if (page == PAGE_CONTROLS && row == CROW_RUMBLE) return ends_at(m->rumble_strength, RUMBLE_STRENGTH_STEPS);
    /* CROW_HEARTBEAT flips (ON / OFF): no end chevrons */
    if (page == PAGE_AUDIO && row == AROW_VOLUME) return ends_at(m->music_enabled ? m->music_volume : 0, 11);
    if (page == PAGE_CAMPAIGN) return ends_at(m->difficulty, 4);   /* the DIFFICULTY row (clamped 0..3 below); the caller asks for that row only */
    return 0;
}

/* Resolution changes rebuild the PVR, so a running game (campaign_active; the pause menu and its
 * main menu) never changes
 * resolution (2026-10-22): every preset and RESTORE DEFAULTS keeps res_index, and so does every row
 * that needs a load
 * (menu_pause_locked). Dreamcast-only: OpenCE has no video-mode change (the Xbox ran one mode; its
 * video settings,
 * interface/user_interface_controller.c, apply live). */
static void video_request(menu_t *m, const video_t *next) {
    video_t pending = *next;
    if (!m->campaign_active) {
        m->video = pending;
        return;
    }
    pending.res_index = m->video.res_index;
    pending.anti_aliasing = m->video.anti_aliasing;
    pending.crt_filter = m->video.crt_filter;
    if (menu_pause_locked(m, VROW_FAR_PROPS))
        pending.far_props = m->video.far_props;
    /* the type follows the preset, the volume bit stays */
    if (menu_shadow_blocked(m, pending.object_shadows))
        pending.object_shadows = m->video.object_shadows;
#if PVR_FX_SUBSET
    if (menu_pause_locked(m, VROW_NORMAL_MAPS))
        pending.fx_normal = m->video.fx_normal;
#endif
    m->video = pending;
}

/* Every video option, on every tab: VIDEO's RESTORE DEFAULTS and the hub's RESTORE ALL DEFAULTS. */
static void video_restore(menu_t *m) {
    video_t pending = m->video;
    pending.widescreen = 0;
    pending.hud_margin = HUD_MARGIN_DEFAULT;
    pending.hud_size = 0;
    pending.age = VIDEO_AGE_DEFAULT;
    pending.frame_rate = VIDEO_FPS_CAP30;
    pending.crt_filter = VIDEO_CRT_OFF;
    pending.grade_brightness = 0;
    pending.grade_contrast = 0;
#if SHADERS_TEST
    pending.shader_force_detail = 0;
    pending.shader_detail_fade = 0;
#endif
    video_apply_preset(&pending, VIDEO_PRESET_DEFAULT);
    video_request(m, &pending);
    m->weapon_shake = 1;   /* #197: WEAPON SHAKE sits on EFFECTS now; no preset sets it */
#if PVR_FX_SUBSET
    m->video.fx_vig = 0;   /* VIGNETTE removed */
    m->video.fx_grain = 1;   /* FILM GRAIN: ON by default */
#endif
}

static menu_sound_t update(menu_t *m, unsigned input, uint64_t now);

const char *menu_help_line(const char *p, char line[MENU_HELP_COLUMNS + 1]) {
    int n = 0, space = -1;
    while (p[n] && p[n] != '\n' && n < MENU_HELP_COLUMNS) {
        if (p[n] == ' ') space = n;
        n++;
    }
    if (n == MENU_HELP_COLUMNS && p[n] && p[n] != '\n' && space > 0) n = space;
    dce_memcpy(line, p, (size_t)n); line[n] = 0;
    p += n;
    if (*p == '\n') p++;
    else while (*p == ' ') p++;
    return p;
}

int menu_map_unlocked(unsigned map) { (void)map; return 1; }

void menu_wide_result(menu_t *m, int accepted) {
    m->wide_test = 0;
    m->previous = ~0u;   /* the press that ended the test is not a menu press */
    m->direction = 0;
    if (!accepted) return;
    m->video.res_index = VIDEO_RES_WIDE;
    video_wide_fix(&m->video);
    m->dirty = 1;
}

void menu_wide_test_begin(menu_t *m, uint64_t now) {
    m->page = PAGE_WIDE_TEST;
    m->wide_choice = 1;
    m->wide_deadline = now + WIDE_TEST_MS;
    m->previous = ~0u;   /* a button held from the menu is not a press here */
    m->direction = 0;
}

int menu_wide_test_step(menu_t *m, unsigned input, uint64_t now) {
    const unsigned pressed = input & ~m->previous;
    m->previous = input;
    if (now >= m->wide_deadline || (pressed & INPUT_BACK)) return 0;
    if (pressed & (INPUT_UP | INPUT_LEFT)) m->wide_choice = 0;      /* ACCEPT CHANGES is the top button, CANCEL the bottom one (LEFT / RIGHT still work) */
    if (pressed & (INPUT_DOWN | INPUT_RIGHT)) m->wide_choice = 1;
    if (pressed & INPUT_ACCEPT) return m->wide_choice == 0;
    return -1;
}

int menu_help_lines(const char *p) {
    int count = 0;
    char line[MENU_HELP_COLUMNS + 1];
    while (*p) { p = menu_help_line(p, line); count++; }
    return count;
}

/* Persistent options use the existing dirty/save boundary. */
#define MENU_KEY_BACKSPACE 0x2au   /* HID usage */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* The Customise name is being edited: Backspace deletes a letter, it does not go back.
 * Set in menu_update, so it lags menu_key_input by one frame. */
static int name_typing;
#else
#define name_typing 0
#endif
menu_sound_t menu_update(menu_t *m, unsigned input, uint64_t now) {
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    name_typing = m->page == PAGE_MP_CUSTOM && m->profile_edit;
#endif
    struct { int a, b, c, d, e, f, g, h; controls_t controls; video_t video; int vmu[VMU_SLOTS]; } before = {
        m->music_enabled, m->music_volume, m->effects_enabled, m->debug_info, m->unlocks, m->rumble_strength, m->weapon_shake, m->heartbeat, m->controls, m->video,
        { m->vmu_screen[0], m->vmu_screen[1] }
    };
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    if(menu_online_capture&&menu_online_capture())input&=INPUT_BACK;
#endif
    /* Navigation/back wins over a worker completing on this same frame. */
    if((input&(INPUT_BACK|INPUT_UP|INPUT_DOWN|INPUT_LEFT|INPUT_RIGHT))&&menu_online_cancel)menu_online_cancel();
    if (menu_net_tick) menu_net_tick(m);   /* the link and the session (src/net/menu_net.c), every frame: none of it waits */
    if (m->mp_start_wait == 3 && menu_net_host_ready) {   /* #483: the held host START waits for the last link's workers, not for the link to go DOWN (F-NET-CONNECT-FIRST keeps it UP: it never went) */
        if (m->page != PAGE_MP || !menu_net_host) m->mp_start_wait = 0;
        else if (menu_net_host_ready()) {
            m->mp_start_wait = 0;
            const int r = menu_net_host(m);
            if (!r) m->page = PAGE_MP_HOST; else if (r < 0) (void)menu_mp_fail(m, MP_FAIL_CLOSING_HOST);
        } else if (now - mp_host_wait_since > MP_HOST_WAIT_MS) {   /* bounded: the workers' own close bound (net_wait.h NET_CLOSE_WAIT_MS), then the reason */
            m->mp_start_wait = 0;
            if (menu_net_host_refused) menu_net_host_refused(m, "workers_timeout");
            (void)menu_mp_fail(m, MP_FAIL_CLOSING_HOST);
        }
    }
    if (m->mp_start_wait && m->mp_start_wait != 3 && !m->mp_net.busy) {   /* START with bots asked while a link was up: the match once it is down */
        const int wait = m->mp_start_wait;
        m->mp_start_wait = 0;
        if (wait == 1 && (m->page == PAGE_MP_HOST || m->page == PAGE_MP)) { m->launch_level = 17; m->page = PAGE_MAIN; }
#if DCE_OPENCE
        else if (wait == 2) m->page = PAGE_MAIN; /* icon loan restored before other pages */
#endif
    }
#endif
    menu_sound_t sound = update(m, input, now);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    /* F-NET-CONNECT-FIRST (Parity gate): a launch that leaves the MULTIPLAYER half (the campaign hop, 19, and anything else but the MP match, 17, and its guest load, 20) waits for the link to be DOWN:
     * B on the hub defers the close while a list / setup worker drains (menu_net_leave, menu_net_tick), and a campaign loaded with the 167 KB BBA heap still held would sit inside the 2 MB end-of-load gate.
     * The press is dropped and the leave pushed again; it takes effect once mp_net.busy clears (the drain is bounded by NET_CLOSE_WAIT_MS, then leave_forced closes anyway). */
    if (m->launch_level && m->launch_level != 17 && m->launch_level != 20 && m->mp_net.busy) {
        m->launch_level = 0;
        if (menu_net_leave) menu_net_leave();
    }
    /* Back/cancel is processed first. A guest follows only the current host's
     * LOAD; main consumes the ticket once, without using local match settings. */
    if ((m->page == PAGE_MP_HOST || m->page == PAGE_MP_JOIN) && !m->launch_level &&
            menu_net_load_ready && menu_net_load_ready()) {
        m->launch_level = 20; m->page = PAGE_MAIN;
    }
#endif
    if (before.a != m->music_enabled || before.b != m->music_volume || before.c != m->effects_enabled || before.d != m->debug_info || before.e != m->unlocks || before.f != m->rumble_strength || before.g != m->weapon_shake || before.h != m->heartbeat ||   /* e: SETTINGS > MASTER CHIEF (byte 321) */
       
        memcmp(&before.controls, &m->controls, sizeof(controls_t)) || memcmp(&before.video, &m->video, sizeof(video_t)) ||
        memcmp(before.vmu, m->vmu_screen, sizeof(before.vmu)))
        m->dirty = 1;
    return sound;
}

/* IMPORT (OUTPOST Friend ID, a Halo: DCE DEPARTURE, docs/archive/outpost/OUTPOST_SHARE_CODE.md): a friend's code typed on a pad grid of the 64 case-sensitive symbols. D-pad moves the cursor (wrapping), A types the symbol, the eighth one decodes at once,
 * B deletes the last symbol (and leaves when none is typed), R clears the entry. A decoded friend is shown on a card: A keeps it, B goes back to the grid with the code kept. With all 8 slots used A on the card asks which friend goes
 * home (UP / DOWN, A), then asks again naming both, and only that second A changes anything. A refusal is one line under the code and goes at the next key. The page handles all of its own input (before the general B). */
static void import_open(menu_t *m, int stage, int slot, int pending) {
    m->page = PAGE_OP_IMPORT;
    m->imp_stage = stage;
    m->imp_slot = slot;
    m->imp_pending = pending;
    m->imp_err = 0;
    if (stage == IMP_GRID) {
        m->imp_n = 0;
        dce_memset(m->imp_code, 0, sizeof(m->imp_code));
        m->imp_cell = 0;
    }
    m->imp_row = 0;
}

static menu_sound_t import_page(menu_t *m, unsigned pressed, unsigned movement) {
    m->imp_cell = clamp(m->imp_cell, 0, IMP_CELLS - 1);
    m->imp_n = clamp(m->imp_n, 0, OPSH_SYMBOLS);
    if (m->imp_stage == IMP_GRID) {
        if (pressed & INPUT_BACK) {
            m->imp_err = 0;
            if (m->imp_n > 0) {
                m->imp_code[--m->imp_n] = 0;
                return MENU_BACK;
            }
            m->page = PAGE_OP_ROSTER;
            return MENU_BACK;
        }
        if (pressed & INPUT_TAB_NEXT) {
            const int had_entry = m->imp_n > 0 || m->imp_err;
            m->imp_n = 0;
            m->imp_err = 0;
            dce_memset(m->imp_code, 0, sizeof(m->imp_code));
            return had_entry ? MENU_BACK : MENU_SILENT;
        }
        if (movement & (INPUT_UP | INPUT_DOWN | INPUT_LEFT | INPUT_RIGHT)) {
            int col = m->imp_cell % IMP_COLS, row = m->imp_cell / IMP_COLS;
            if (movement & INPUT_LEFT) col = (col + IMP_COLS - 1) % IMP_COLS;
            else if (movement & INPUT_RIGHT) col = (col + 1) % IMP_COLS;
            else if (movement & INPUT_UP) row = (row + IMP_ROWS - 1) % IMP_ROWS;
            else row = (row + 1) % IMP_ROWS;
            m->imp_cell = row * IMP_COLS + col;
            m->imp_err = 0;
            return MENU_MOVE;
        }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->imp_n >= OPSH_SYMBOLS) return MENU_SILENT;   /* a refused full entry: B deletes, R clears */
        m->imp_err = 0;
        m->imp_code[m->imp_n++] = opsh_alphabet[m->imp_cell];
        m->imp_code[m->imp_n] = 0;
        if (m->imp_n < OPSH_SYMBOLS) return MENU_MOVE;
        {   /* Decode on the final symbol; previewing never mutates the roster. */
            ops_share_t decoded;
            const int result = opsh_decode(m->imp_code, &decoded);
            if (result != OPSH_OK) {
                m->imp_err = result;
                return MENU_SILENT;
            }
            const int same = ops_import_find(&m->op, decoded.tag, decoded.gender,
                decoded.swatch, decoded.tier, decoded.interests);
            if (same >= 0) {
                m->imp_err = OPSH_E_DUPLICATE;
                m->imp_slot = same;
                return MENU_SILENT;
            }
            m->imp_decoded = decoded;
            m->imp_stage = IMP_CONFIRM;
            return MENU_ACCEPT;
        }
    }
    if (m->imp_stage == IMP_CONFIRM) {
        if (pressed & INPUT_BACK) {
            m->imp_stage = IMP_GRID;
            return MENU_BACK;
        }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        unsigned slot = 0;
        const int result = opsh_import(&m->op, &m->imp_decoded, &slot);
        if (result == OPSH_OK) {
            m->op_dirty = 1;
            m->page = PAGE_OP_ROSTER;
            m->rost_row = menu_op_roster_row_of(m, slot);
            return MENU_ACCEPT;
        }
        if (result == OPSH_E_FULL) {
            m->imp_stage = IMP_FULL;
            m->imp_pending = 1;
            m->imp_row = 0;
            return MENU_ACCEPT;
        }
        m->imp_stage = IMP_GRID;
        m->imp_err = result == OPSH_E_DUPLICATE ? OPSH_E_DUPLICATE : OPSH_E_BAD;
        m->imp_slot = (int)slot;   /* nothing was kept */
        return MENU_SILENT;
    }
    if (m->imp_stage == IMP_FULL) {   /* all 8 held: which one goes home */
        m->imp_row = clamp(m->imp_row, 0, OPS_IMPORTS - 1);
        if (pressed & INPUT_BACK) {
            m->imp_stage = IMP_CONFIRM;
            return MENU_BACK;
        }
        if (movement & (INPUT_UP | INPUT_DOWN)) {
            m->imp_row = (m->imp_row + ((movement & INPUT_DOWN) ? 1 : OPS_IMPORTS - 1)) % OPS_IMPORTS;
            return MENU_MOVE;
        }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        m->imp_slot = m->imp_row;
        m->imp_stage = IMP_SENDHOME;
        return MENU_ACCEPT;
    }
    /* IMP_SENDHOME: the last question; the only step that removes a friend */
    if (pressed & INPUT_BACK) {
        if (m->imp_pending) m->imp_stage = IMP_FULL; else m->page = PAGE_OP_ROSTER;
        return MENU_BACK;
    }
    if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
    if (m->imp_slot < 0 || m->imp_slot >= OPS_IMPORTS || !(m->op.import[m->imp_slot].flags & 1u)) {
        m->page = PAGE_OP_ROSTER;
        return MENU_SILENT;
    }
    ops_import_remove(&m->op, (unsigned)m->imp_slot);
    m->op_dirty = 1;
    m->page = PAGE_OP_ROSTER;
    if (m->imp_pending) {
        unsigned slot = 0;
        if (opsh_import(&m->op, &m->imp_decoded, &slot) == OPSH_OK) m->rost_row = menu_op_roster_row_of(m, slot);
    }
    m->imp_pending = 0;
    m->rost_row = clamp(m->rost_row, 0, (int)menu_op_roster_rows(m) - 1);
    return MENU_ACCEPT;
}

/* DISCOGRAPHY (DEPARTURE, not OpenCE): PLAY ALL + the albums, an album's tracks, the player. The player's state is m->dg_player (discog_player.h); main.c applies it to the
 * audio stream. B steps out one view; leaving the list stops the player (the title music comes back). */
static menu_sound_t discog_page(menu_t *m, unsigned pressed, unsigned movement) {
    discog_player_t *p = &m->dg_player;
    int rows[DISCOG_ALBUMS + 1], flats[DISCOG_MAX_TRACKS];
    if (pressed & INPUT_BACK) {
        if (m->dg_view == DG_VIEW_PLAYER) { m->dg_view = p->scope < 0 ? DG_VIEW_LIST : DG_VIEW_ALBUM; return MENU_BACK; }
        if (m->dg_view == DG_VIEW_ALBUM) { m->dg_view = DG_VIEW_LIST; return MENU_BACK; }
        discog_stop(p);
        m->page = PAGE_EXTRAS;
        return MENU_BACK;
    }
    const int accept = (pressed & INPUT_ACCEPT) != 0;
    if (m->dg_view == DG_VIEW_PLAYER) {
        m->dg_button = clamp(m->dg_button, 0, DG_BUTTONS - 1);
        if (movement & (INPUT_LEFT | INPUT_RIGHT)) {
            m->dg_button = (m->dg_button + ((movement & INPUT_RIGHT) ? 1 : DG_BUTTONS - 1)) % DG_BUTTONS;
            return MENU_MOVE;
        }
        if (!accept) return MENU_SILENT;
        switch (m->dg_button) {
            case DG_BUTTON_BACK: discog_back(p, m->dg_present); break;
            case DG_BUTTON_PAUSE: discog_toggle_pause(p); break;
            case DG_BUTTON_NEXT: discog_next(p, m->dg_present); break;
            case DG_BUTTON_LOOP_ONE: discog_loop_one(p); break;
            default: discog_loop_all(p); break;
        }
        return MENU_ACCEPT;
    }
    const int n = m->dg_view == DG_VIEW_LIST ? dp_list_rows(m->dg_present, rows) : dp_album_rows(m->dg_present, m->dg_album, flats);
    if (n <= 0) return MENU_SILENT;
    m->dg_row = clamp(m->dg_row, 0, n - 1);
    if (movement & (INPUT_UP | INPUT_DOWN)) {
        m->dg_row = (m->dg_row + ((movement & INPUT_DOWN) ? 1 : n - 1)) % n;
        return MENU_MOVE;
    }
    if (!accept) return MENU_SILENT;
    if (m->dg_view == DG_VIEW_LIST) {
        if (rows[m->dg_row] < 0) {   /* PLAY ALL */
            if (discog_play_all(p, m->dg_present)) return MENU_SILENT;
            m->dg_view = DG_VIEW_PLAYER;
            m->dg_button = DG_BUTTON_PAUSE;
            return MENU_ACCEPT;
        }
        m->dg_album = rows[m->dg_row];
        m->dg_view = DG_VIEW_ALBUM;
        m->dg_row = 0;
        return MENU_ACCEPT;
    }
    if (discog_play(p, m->dg_present, m->dg_album, flats[m->dg_row])) return MENU_SILENT;
    m->dg_view = DG_VIEW_PLAYER;
    m->dg_button = DG_BUTTON_PAUSE;
    return MENU_ACCEPT;
}

/* PAGE_FF_CODEX: how far the profile can scroll (lines past the window); menu_draw.c page_ff_codex measures the wrapped text and sets it every frame. 0 until it has drawn. */
int menu_codex_max_scroll;

/* the display order of the MAIN MENU (menu.h main_id_t): CAMPAIGN, FIREFIGHT (play modes), DREAMCAST MAGIC, DISCOGRAPHY (extras), SETTINGS (CONTROLS, VIDEO, AUDIO, CONSOLE), CREDITS */
const uint8_t menu_main_order[MAIN_TABLE_ROWS] = {
    MAIN_CAMPAIGN, MAIN_MULTIPLAYER,
#if FIREFIGHT_MODE
    MAIN_FIREFIGHT,
#endif
    MAIN_EXTRAS,
    MAIN_SETTINGS, MAIN_CREDITS
};
#define MENU_STICK_DEAD 48   /* the menu's stick threshold, of 127 */
unsigned menu_pad_dpad(const controls_input_t *in) {
    return ((in->pad & (1u << PAD_DUP)) ? INPUT_UP : 0u) | ((in->pad & (1u << PAD_DDOWN)) ? INPUT_DOWN : 0u) |
           ((in->pad & (1u << PAD_DLEFT)) ? INPUT_LEFT : 0u) | ((in->pad & (1u << PAD_DRIGHT)) ? INPUT_RIGHT : 0u);
}
unsigned menu_pad_input(const controls_input_t *in) {
    unsigned input = menu_pad_dpad(in);
    if (!in->have_pad) return 0;
    if (in->ly < -MENU_STICK_DEAD) input |= INPUT_UP;
    if (in->ly > MENU_STICK_DEAD) input |= INPUT_DOWN;
    if (in->lx < -MENU_STICK_DEAD) input |= INPUT_LEFT;
    if (in->lx > MENU_STICK_DEAD) input |= INPUT_RIGHT;
    if (in->second_stick) {   /* the right stick scrolls: up / down only, measured from where it rests; a one-stick pad never gets here */
        const int dy = in->ry - in->ry_rest;
        if (dy < -MENU_STICK_DEAD) input |= INPUT_UP;
        if (dy > MENU_STICK_DEAD) input |= INPUT_DOWN;
    }
    if (in->pad & (1u << PAD_A)) input |= INPUT_ACCEPT;
    if (in->pad & (1u << PAD_B)) input |= INPUT_BACK;
    if (in->pad & (1u << PAD_Y)) input |= INPUT_DEFAULT;
    if (in->pad & (1u << PAD_L)) input |= INPUT_TAB_PREV;   /* the VIDEO page's tabs */
    if (in->pad & (1u << PAD_R)) input |= INPUT_TAB_NEXT;
    return input;
}
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#define MENU_TYPE_BACKSPACE 8
#define MENU_NAME_HYPHEN_FIRST 1   /* a hyphen may sit in the 2nd or 3rd place only */
#define MENU_NAME_HYPHEN_LAST 2

/* 1 when c may stand in place pos of the Customise name: A-Z and 0-9 anywhere,
 * a hyphen in place 2 or 3. */
static int name_char_ok(char c, int pos) {
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
        return 1;
    return c == '-' && pos >= MENU_NAME_HYPHEN_FIRST && pos <= MENU_NAME_HYPHEN_LAST;
}

/* One typed character in the Customise name editor (a keyboard; the pad's UP / DOWN
 * still works). A letter fills the lit place and moves on. Backspace blanks from the
 * lit place to the end (the last letter when the lit place is empty). The name stays
 * a prefix: a place after a blank takes nothing. Any other page or state: ignored. */
void menu_type(menu_t *m, char c) {
    if (m->page != PAGE_MP_CUSTOM || !m->profile_edit)
        return;
    int pos = clamp(m->profile_pos, 0, MENU_MP_NAME_LEN - 1);
    if (c == MENU_TYPE_BACKSPACE) {
        if (!m->mp_name[pos] && pos > 0)
            pos--;
        for (int i = pos; i < MENU_MP_NAME_LEN; i++)
            m->mp_name[i] = 0;
    } else if (name_char_ok(c, pos) && (pos == 0 || m->mp_name[pos - 1])) {
        m->mp_name[pos] = c;
        if (pos < MENU_MP_NAME_LEN - 1)
            pos++;
    } else {
        return;
    }
    m->profile_pos = pos;
    m->dirty = 1;
}
#endif

unsigned menu_key_input(const controls_input_t *in) {
    static const struct { unsigned key, bit; } keys[] = {
        { 0x52, INPUT_UP }, { 0x51, INPUT_DOWN }, { 0x50, INPUT_LEFT }, { 0x4f, INPUT_RIGHT },
        { 0x28, INPUT_ACCEPT }, { 0x2c, INPUT_ACCEPT }, { 0x29, INPUT_BACK }, { 0x2a, INPUT_BACK },
        { 0x14, INPUT_TAB_PREV }, { 0x4b, INPUT_TAB_PREV }, { 0x08, INPUT_TAB_NEXT }, { 0x4e, INPUT_TAB_NEXT },   /* Q / PgUp, E / PgDn */
        { 0x07, INPUT_DEFAULT },   /* D */
    };
    unsigned input = 0;
    for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        if (name_typing && keys[i].key == MENU_KEY_BACKSPACE)
            continue;
        if ((in->keys[keys[i].key >> 3] >> (keys[i].key & 7)) & 1u) input |= keys[i].bit;
    }
    return input;
}

int menu_main_row_of(int id) {
    int k = 0;
    for (int i = 0; i < MAIN_TABLE_ROWS; i++) {
        if (menu_main_order[i] == id) return k;
        k++;
    }
    return -1;
}

/* Which ids a running campaign hides (menu.h menu_main_rows). */
/* campaign: 0 title, 1 a campaign running, 2 an OUTPOST / FIREFIGHT run running (its pause menu has no VIDEO row either: the arena's props, world and objects are fixed, VIDEO stays on the title's main menu). */
static int main_mode(const menu_t *m) { return m->campaign_active ? (m->run_active ? 2 : 1) : 0; }
static int main_hidden(int id, int campaign) { return (campaign & 3) && (id == MAIN_MULTIPLAYER || id == MAIN_FIREFIGHT || id == MAIN_EXTRAS || id == MAIN_CREDITS); }
static int main_rows_for(int campaign) {
    int n = 0;
    for (int i = 0; i < MAIN_TABLE_ROWS; i++) n += !main_hidden(menu_main_order[i], campaign);
    return n;
}
static int main_id_for(int campaign, int row) {
    int k = 0;
    for (int i = 0; i < MAIN_TABLE_ROWS; i++) {
        if (main_hidden(menu_main_order[i], campaign)) continue;
        if (k++ == row) return menu_main_order[i];
    }
    return MAIN_CAMPAIGN;
}
static int main_row_for(int campaign, int id) {
    int k = 0;
    for (int i = 0; i < MAIN_TABLE_ROWS; i++) {
        if (main_hidden(menu_main_order[i], campaign)) continue;
        if (menu_main_order[i] == id) return k;
        k++;
    }
    return -1;
}
int menu_main_rows(const menu_t *m) { return main_rows_for(main_mode(m)); }
int menu_main_id(const menu_t *m, int row) { return main_id_for(main_mode(m), row); }
int menu_main_shown_row_of(const menu_t *m, int id) { return main_row_for(main_mode(m), id); }

#define MENU_REPEAT_DELAY_MS 400
#define MENU_REPEAT_INTERVAL_MS 140
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
int (*menu_disc_gate)(menu_t *m);
void menu_disc_popup(menu_t *m, unsigned disc) {
    menu_show_load_error(m, NULL);
    lang_snprintf(m->load_error, sizeof(m->load_error), "The selected content is on Disc %u. Please insert it now.", disc);   /* , never "wrong disc" */
    m->load_error_back = MENU_POP_DISC;
}
#endif
void menu_show_load_error(menu_t *m, const char *text) {
    lang_snprintf(m->load_error, sizeof(m->load_error), "%s", text ? text : "");
    m->load_error_back = 0;
    m->previous = ~0u;   /* the press that ended the level is not a press on OK: it must be let go first */
    m->direction = 0;
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* FIND MATCH's rules complaint: one serial row with the mode, score and map. It is printed on
 * each START press that the rules fail and again on its release (mp_find_rules_held). */
static uint8_t mp_find_rules_held;
static void mp_find_rules_row(const menu_t *m, const char *when) {
    const int score = mp_type_score_value(m->mp_type, m->mp_score);
    printf("MPFIND rules off mode=%d score=%d map=%d when=%s\n",
           m->mp_type, score, m->mp_map, when);
}
#endif

static menu_sound_t update(menu_t *m, unsigned input, uint64_t now) {
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (m->page != PAGE_MP) mp_find_rules_held = 0;   /* the page changed: no release row for it */
#endif
    unsigned pressed = input & ~m->previous;
    unsigned direction = input & (INPUT_UP|INPUT_DOWN|INPUT_LEFT|INPUT_RIGHT);
    m->previous = input;
    if (m->load_error[0]) {   /* the pop-up has the pad: A / ENTER / START (all INPUT_ACCEPT) or B / ESC dismiss it, nothing else gets through to the page behind */
        m->direction = 0;
        if (pressed & (INPUT_ACCEPT | INPUT_BACK)) {
            m->load_error[0] = 0;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
            if (m->load_error_back >= MENU_POP_JOIN && m->load_error_back != MENU_POP_DISC) return MENU_MOVE;   /* an MP failure: the tick only (Gouache); the DISC pop-up backs as the campaign's */
#else
            if (m->load_error_back >= MENU_POP_JOIN) return MENU_MOVE;   /* an MP failure: the tick only (Gouache) */
#endif
#endif
            return (pressed & INPUT_ACCEPT) ? MENU_ACCEPT : MENU_BACK;
        }
        return MENU_SILENT;
    }
    if (m->page != PAGE_TITLE) m->code_pos = 0;
    else if (SERIAL_VERBOSE && !menu_dev_image && pressed) {   /* DEBUG MODE unlock (DEPARTURE, not OpenCE): the code on the PRESS START screen only. One new press a step; a wrong press starts over (and counts as the first step when it is one). The last UP plays the accept sound and stays on the title (no START in the code: the player presses it once, to go on). Session only: the next boot is a release again.
         * F-DEBUG-CODE-RELEASE: only a PARITYTEST image (SERIAL_VERBOSE) takes the code. On a release or tester image the block compiles out, menu_dev_image stays 0, every debug gate
         * stays shut, and menu_sanitize / vmu_screen_effective read a save's debug values as off. */
        static const unsigned code[] = { INPUT_UP, INPUT_UP, INPUT_DOWN, INPUT_DOWN, INPUT_UP, INPUT_UP, INPUT_UP, INPUT_UP };
        const unsigned steps = (unsigned)(sizeof(code) / sizeof(code[0]));
        if (pressed == code[m->code_pos]) {
            if (++m->code_pos == steps) {
                m->code_pos = 0;
                menu_dev_image = 1;   /* main.c then puts "Debug Mode" next to the build (halo_version_set_dev) */
                return MENU_ACCEPT;
            }
            return MENU_SILENT;
        }
        m->code_pos = pressed == code[0] ? 1 : 0;
    }
    if (m->main_seen != (uint8_t)main_mode(m)) {   /* the campaign started or ended since the MAIN MENU was laid out: the cursor stays on its row (CAMPAIGN if that row is gone) */
        const int id = main_id_for(m->main_seen, m->main_row);
        m->main_seen = (uint8_t)main_mode(m);
        const int row = main_row_for(m->main_seen, id);
        m->main_row = row < 0 ? 0 : row;
    }
    /* Opposing directions cancel. Repeat follows time, not frame rate. */
    if ((direction & (INPUT_UP|INPUT_DOWN)) == (INPUT_UP|INPUT_DOWN))
        direction &= ~(INPUT_UP|INPUT_DOWN);
    if ((direction & (INPUT_LEFT|INPUT_RIGHT)) == (INPUT_LEFT|INPUT_RIGHT))
        direction &= ~(INPUT_LEFT|INPUT_RIGHT);
    unsigned movement = 0;
    if (direction != m->direction) {
        movement = direction;
        m->repeat_at = now + MENU_REPEAT_DELAY_MS;
        m->hold_since = now;
    } else if (direction && now >= m->repeat_at) {
        movement = direction;
        m->repeat_at = now + MENU_REPEAT_INTERVAL_MS;
    }
    m->direction = direction;
    m->held_ms = direction ? (uint32_t)(now - m->hold_since) : 0;
    if (m->filter_pop && (m->page != PAGE_VIDEO || now - m->filter_pop_at >= MENU_FILTER_POP_MS)) m->filter_pop = 0;   /* #199 the FILTER note card: 4 s, this page only */
    if (m->filter_pop && (pressed & (INPUT_ACCEPT | INPUT_BACK))) { m->filter_pop = 0; return MENU_SILENT; }   /* A or B: the card goes, nothing else */
    if (m->filter_pop && movement) m->filter_pop = 0;   /* an arrow: the card goes, the arrow works (a new value opens its own) */
    if (m->page == PAGE_REMAP && m->remap_pick && (pressed & INPUT_BACK)) { m->remap_pick = 0; return MENU_BACK; }   /* #516: B leaves the picker, not the page */
    if (m->page != PAGE_REMAP) m->remap_pick = 0;
    if (m->page == PAGE_HELP) {   /* a modal screen: A or B closes it (the player_help widget's single button) */
        int last = menu_help_lines(m->help) - MENU_HELP_VISIBLE;
        if (last < 0) last = 0;
        m->help_scroll = clamp(m->help_scroll, 0, last);
        if (movement & (INPUT_UP|INPUT_DOWN)) {
            int next = clamp(m->help_scroll + ((movement & INPUT_DOWN) ? 1 : -1), 0, last);
            if (next != m->help_scroll) { m->help_scroll = next; return MENU_MOVE; }
        }
        if (!(pressed & (INPUT_ACCEPT|INPUT_BACK))) return MENU_SILENT;
        m->launch_level = 2;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_DEFAULTS_CONFIRM) {   /* the hub's RESTORE ALL DEFAULTS: two stacked rows, KEEP first */
        if (movement & (INPUT_UP|INPUT_DOWN|INPUT_LEFT|INPUT_RIGHT)) {
            m->defaults_choice ^= 1;
            return MENU_MOVE;
        }
        if (pressed & INPUT_BACK) {
            m->page = PAGE_SETTINGS;
            return MENU_BACK;
        }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->defaults_choice) {
            defaults(m);
            controls_defaults(m);
            m->theme = 0;   /* FEET FIRST; the asked bit stays */
            if (main_mode(m) != 2) video_restore(m);   /* a run has no VIDEO: its arena's video stays fixed */
        }
        m->page = PAGE_SETTINGS;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_THEME_ASK) {   /* the first start, after the controls: which look (the page draws in the highlighted row; B keeps the theme in use) */
        if (movement & (INPUT_UP | INPUT_DOWN)) { m->theme_row ^= 1; return MENU_MOVE; }
        if (pressed & INPUT_BACK) { m->scheme_row = clamp(m->controls.scheme, 0, CONTROLS_SCHEMES - 1); m->page = PAGE_SCHEME_ASK; return MENU_BACK; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        m->theme = m->theme_row;
        m->theme_asked = 1;
        m->dirty = 1;
        after_theme(m);
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_EXPERIENCE) {   /* the first start, after THEME: which QUALITY preset (rows = VIDEO_PRESET_*; the page draws in the chosen theme; B goes back to THEME) */
        m->experience_row = clamp(m->experience_row, 0, VIDEO_PRESETS - 1);
        if (movement & (INPUT_UP | INPUT_DOWN)) {
            const int step = (movement & INPUT_DOWN) ? 1 : VIDEO_PRESETS - 1;
            m->experience_row = (m->experience_row + step) % VIDEO_PRESETS;
            return MENU_MOVE;
        }
        if (pressed & INPUT_BACK) { m->theme_row = m->theme; m->page = PAGE_THEME_ASK; return MENU_BACK; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        m->experience_asked = 1;
        m->dirty = 1;
        to_main(m);
        video_t pending = m->video;
        video_apply_preset(&pending, m->experience_row);
        if (m->video.res_index == VIDEO_RES_WIDE) { pending.res_index = VIDEO_RES_WIDE; video_wide_fix(&pending); }   /* as QUALITY: 768x480 stays */
        video_request(m, &pending);
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_FILTER_ASK) {   /* #212 (Gouache's card): UP / DOWN the rows, A takes the row, B = OFF; both save the answer, no timeout; START is the menus' accept */
        m->filter_row = (uint8_t)(m->filter_row < VIDEO_CRT_COUNT ? m->filter_row : VIDEO_CRT_OFF);
        if (movement & (INPUT_UP | INPUT_DOWN)) { m->filter_row = (uint8_t)((m->filter_row + ((movement & INPUT_DOWN) ? 1 : VIDEO_CRT_COUNT - 1)) % VIDEO_CRT_COUNT); return MENU_MOVE; }
        if (!(pressed & (INPUT_ACCEPT | INPUT_BACK))) return MENU_SILENT;
        m->video.crt_filter = (pressed & INPUT_ACCEPT) ? m->filter_row : VIDEO_CRT_OFF;   /* the side effects (AERIALS: AA off, REC ROOM: 320x240) apply at the next load, as the VIDEO row */
        m->filter_asked = 1;
        m->dirty = 1;
        m->page = PAGE_MAIN;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_SCHEME_ASK) {   /* the first start: which controls do you have (a modal list; B goes back to the title, which asks again) */
        m->scheme_row = clamp(m->scheme_row, 0, CONTROLS_SCHEMES - 1);
        if (movement & (INPUT_UP | INPUT_DOWN)) {
            m->scheme_row = (m->scheme_row + ((movement & INPUT_DOWN) ? 1 : CONTROLS_SCHEMES - 1)) % CONTROLS_SCHEMES;
            return MENU_MOVE;
        }
        if (pressed & INPUT_BACK) { m->page = PAGE_TITLE; return MENU_BACK; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->scheme_row == SCHEME_DUAL_STICK) {   /* two sticks: a PantherDC or a USB4Maple adapter, said before it is kept */
            m->scheme_warn_choice = 1;
            m->page = PAGE_SCHEME_WARN;
            return MENU_ACCEPT;
        }
        m->controls.scheme = m->scheme_row;
        m->unlocks |= (int)MENU_FLAG_SCHEME_ASKED;
        m->dirty = 1;
        after_scheme(m);
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_SCHEME_WARN) {
        if (movement & (INPUT_LEFT | INPUT_RIGHT | INPUT_UP | INPUT_DOWN)) { m->scheme_warn_choice ^= 1; return MENU_MOVE; }
        if (pressed & INPUT_BACK) { m->page = PAGE_SCHEME_ASK; return MENU_BACK; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->scheme_warn_choice) { m->page = PAGE_SCHEME_ASK; return MENU_ACCEPT; }
        m->controls.scheme = SCHEME_DUAL_STICK;   /* kept: the player has the adapter */
        m->unlocks |= (int)MENU_FLAG_SCHEME_ASKED;
        m->dirty = 1;
        after_scheme(m);
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_DISCOG) return discog_page(m, pressed, movement);
    if (m->page == PAGE_EXTRAS) {   /* 11-04 night: ONI DATABASE (DREAMCAST MAGIC: main.c runs level_gallery, back here), DISCOGRAPHY (DEPARTURE, not OpenCE: the music player), THEATRE (F-THEATRE: a scene seen plays again; unseen rows show ?????) */
        if (pressed & INPUT_BACK) { m->page = PAGE_MAIN; return MENU_BACK; }
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->extras_row = (uint8_t)((m->extras_row + ((movement & INPUT_DOWN) ? 1 : EXTRAS_ROWS - 1)) % EXTRAS_ROWS); return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->extras_row == EXTRAS_ONI) { if (!GALLERY_MODE) return MENU_SILENT; m->launch_level = 6; return MENU_ACCEPT; }
        if (m->extras_row == EXTRAS_DISCOG) { if (!DISCOGRAPHY_MODE) return MENU_SILENT; m->page = PAGE_DISCOG; m->dg_view = DG_VIEW_LIST; m->dg_row = 0; return MENU_ACCEPT; }
        if (m->extras_row == EXTRAS_ACHIEVE) { m->page = PAGE_ACHIEVEMENTS; m->ach_row = 0; return MENU_ACCEPT; }
        if (m->extras_row == EXTRAS_SKULLS) {
            m->page = PAGE_SKULLS; m->skull_row = 0;
            for (unsigned r = 0; r < profile_skull_rows(); r++) if (profile.p.skulls_found >> profile_skull_at(r) & 1u) { m->skull_row = (uint8_t)r; break; }   /* the cursor rests on the first found skull */
            return MENU_ACCEPT;
        }
        if (!m->played) return MENU_SILENT;   /* THEATRE: no scene seen yet */
        m->page = PAGE_RECORDINGS; m->rec_row = 0;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_ACHIEVEMENTS) {   /* #23: the list of the shown achievements, read only (Gouache's final look) */
        const unsigned rows = profile_page_rows();   /* #51: the campaign rows, then the OUTPOST and MULTIPLAYER blocks, each behind a header the cursor skips */
        if (pressed & INPUT_BACK) { m->page = PAGE_EXTRAS; return MENU_BACK; }
        if (movement & (INPUT_UP|INPUT_DOWN)) {
            unsigned row = m->ach_row, idx;
            do row = (row + ((movement & INPUT_DOWN) ? 1u : rows - 1u)) % rows;
            while (profile_page_row(row, &idx) >= PRF_ROW_HEAD_OUTPOST);
            m->ach_row = (uint8_t)row;
            return MENU_MOVE;
        }
        return MENU_SILENT;
    }
    if (m->page == PAGE_SKULLS) {   /* #33: the shipped skulls; a found one is selectable (A or LEFT / RIGHT flips ON / OFF), an unfound one shows ? and the cursor skips it. A changed selection is written when the page is left. */
        const unsigned skull_rows = profile_skull_rows(), rows = skull_rows + 1u;   /* #473: the last row is HEAD START (a Headhunter reward, session only) */
        if (pressed & INPUT_BACK) {
            if (profile.select_dirty && !profile.write_pending) { profile.write_pending = 1; profile.saving_drawn = 0; }   /* prf_leave_page: the SAVING corner shows over EXTRAS, the next frame writes, input is shut until then (main.c) */
            m->page = PAGE_EXTRAS;
            return MENU_BACK;
        }
        if (movement & (INPUT_UP|INPUT_DOWN)) {
            unsigned row = m->skull_row;
            for (unsigned n = 0; n < rows; n++) {   /* the next found skull in that direction; none found: the cursor stays */
                row = (row + ((movement & INPUT_DOWN) ? 1u : rows - 1u)) % rows;
                if (row == skull_rows ? profile_head_start_unlocked() != 0 : (profile.p.skulls_found >> profile_skull_at(row) & 1u) != 0u) { m->skull_row = (uint8_t)row; return MENU_MOVE; }   /* a locked HEAD START is skipped like an unfound skull */
            }
            return MENU_SILENT;
        }
        if (m->skull_row == skull_rows) {   /* HEAD START: A or LEFT / RIGHT flips it, once Headhunter is earned; not written to the card (profile_save.h head_start) */
            if (!profile_head_start_unlocked() || !((pressed & INPUT_ACCEPT) || (movement & (INPUT_LEFT|INPUT_RIGHT)))) return MENU_SILENT;
            profile.head_start ^= 1u;
            return MENU_ACCEPT;
        }
        const int skull = profile_skull_at(m->skull_row);
        if (skull < 0 || !(profile.p.skulls_found >> skull & 1u)) return MENU_SILENT;
        if (!((pressed & INPUT_ACCEPT) || (movement & (INPUT_LEFT|INPUT_RIGHT)))) return MENU_SILENT;
        prf_select(&profile, 1, profile.p.skulls_selected ^ (1u << skull));
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_RECORDINGS) {   /* F-THEATRE: A plays a row that was seen; main.c action 16 comes back here */
        const int rows = menu_recording_rows(m);
        if (pressed & INPUT_BACK) { m->page = PAGE_EXTRAS; return MENU_BACK; }
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->rec_row = (m->rec_row + ((movement & INPUT_DOWN) ? 1 : rows - 1)) % rows; return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT) || !(m->played >> menu_recording_id(m, m->rec_row) & 1u)) return MENU_SILENT;
        m->launch_level = 16;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_IMPORT) return import_page(m, pressed, movement);   /* all of its own input, B included (before the general B, which would leave to the hub) */
    if (m->page == PAGE_PAUSE && m->pause_confirm) {   /* #215 (Gouache's card): NO lit on open, LEFT / RIGHT move, A takes the lit chip, B is NO; the pad's START is the menus' accept (controls_dc.c) */
        if (movement & (INPUT_LEFT | INPUT_RIGHT)) { m->pause_confirm_yes ^= 1; return MENU_MOVE; }
        if (!(pressed & (INPUT_ACCEPT | INPUT_BACK))) return MENU_SILENT;
        const int row = m->pause_confirm - 1;
        m->pause_confirm = 0;
        if ((pressed & INPUT_BACK) || !m->pause_confirm_yes) return MENU_BACK;   /* nothing restarted, nothing left */
        m->launch_level = row == 1 ? 3 : row == PAUSE_ROW_RESTART_LEVEL ? 14 : 4;   /* as the rows did before the card; 14: level.c resident_pause, OpenCE main_reset_map */
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_PROFILE && m->profile_edit) {   /* TAG: UP / DOWN change the letter, LEFT / RIGHT move to the next, A or B is done (before the general B, which would leave the page) */
        m->profile_pos = clamp(m->profile_pos, 0, OPS_TAG_LEN - 1);
        if (pressed & (INPUT_ACCEPT | INPUT_BACK)) { m->profile_edit = 0; return MENU_ACCEPT; }
        if (movement & (INPUT_UP | INPUT_DOWN)) { opp_tag_edit(m->op.tag, OPS_TAG_LEN, (unsigned)m->profile_pos, (movement & INPUT_UP) ? 1 : -1); if (opp_callsign_ok(&m->op)) dce_memcpy(m->profile_tag_ok, m->op.tag, OPS_TAG_LEN + 1); m->op_dirty = 1; return MENU_MOVE; }
        if (movement & (INPUT_LEFT | INPUT_RIGHT)) { m->profile_pos = (m->profile_pos + ((movement & INPUT_RIGHT) ? 1 : OPS_TAG_LEN - 1)) % OPS_TAG_LEN; return MENU_MOVE; }
        return MENU_SILENT;
    }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (m->page == PAGE_MP_CUSTOM && m->profile_edit) {   /* UI-09 NAME: the TAG editor widened to 8 (UP / DOWN the letter, LEFT / RIGHT the next, A or B done; FRIENDS_BRIEF) */
        m->profile_pos = clamp(m->profile_pos, 0, MENU_MP_NAME_LEN - 1);
        if (pressed & (INPUT_ACCEPT | INPUT_BACK)) { mp_name_edit_end(m); return MENU_ACCEPT; }
        if (movement & (INPUT_UP | INPUT_DOWN)) { opp_tag_edit(m->mp_name, MENU_MP_NAME_LEN, (unsigned)m->profile_pos, (movement & INPUT_UP) ? 1 : -1); m->dirty = 1; return MENU_MOVE; }
        if (movement & (INPUT_LEFT | INPUT_RIGHT)) { m->profile_pos = (m->profile_pos + ((movement & INPUT_RIGHT) ? 1 : MENU_MP_NAME_LEN - 1)) % MENU_MP_NAME_LEN; return MENU_MOVE; }
        return MENU_SILENT;
    }
    if (m->page == PAGE_MP_JOIN && m->mp_join_edit) {   /* ADDRESS / PORT: UP / DOWN the digit, LEFT / RIGHT the next one (wrapping in the field), A or B is done */
        const int port = m->mp_join_row == MP_JOIN_PORT, lo = port ? MENU_MP_JOIN_ADDR : 0, n = port ? MENU_MP_JOIN_PORT : MENU_MP_JOIN_ADDR;
        m->mp_join_pos = (uint8_t)clamp(m->mp_join_pos, lo, lo + n - 1);
        if (pressed & (INPUT_ACCEPT | INPUT_BACK)) { m->mp_join_edit = 0; return MENU_ACCEPT; }
        if (movement & (INPUT_UP | INPUT_DOWN)) { mp_join_digit(m, (movement & INPUT_UP) ? 1 : -1); return MENU_MOVE; }
        if (movement & (INPUT_LEFT | INPUT_RIGHT)) { m->mp_join_pos = (uint8_t)(lo + (m->mp_join_pos - lo + ((movement & INPUT_RIGHT) ? 1 : n - 1)) % n); return MENU_MOVE; }
        return MENU_SILENT;
    }
#endif
    if (pressed & INPUT_BACK) {
        if (m->page == PAGE_TITLE) return MENU_SILENT;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (m->page == PAGE_MP_BROWSER) {
            if (menu_directory_cancel) menu_directory_cancel();
            if (m->mp_kind == MP_KIND_FIND && menu_mp_crossplay_on(m)) {
                /* FIND MATCH's list: back to PLAY ONLINE, where CROSSPLAY picks the other list */
#if DCE_OPENCE
                if (m->mp_native && menu_net_crossplay)
                    menu_net_crossplay(m, 0);   /* the native admission ends with the list */
#endif
                m->page = PAGE_MP_ONLINE;
                m->mp_online_row = MP_ONLINE_GO;
                return MENU_BACK;
            }
            m->page = PAGE_MP_KIND; m->mp_kind_row = MP_KIND_JOIN;
            return MENU_BACK;
        }
        if (m->page == PAGE_MP_HOST) { if (menu_net_end) menu_net_end(); m->mp_start_wait = 0; m->mp_host_row = 0; m->mp_lobby_page = 0; m->page = PAGE_MP; return MENU_BACK; }   /* the session ends, the link stays (no redial); a START waiting for the close is off */
        if (m->page == PAGE_MP_JOIN) {   /* JOIN back to FIND MATCH / LOCAL (LAN) on JOIN; HEAD-TO-HEAD (IP) back to the hub. #484: a join under way is B CANCEL (menu_net_end logs it, its close is bounded) */
            if (menu_net_end) menu_net_end();
            mp_return_to_list(m);   /* the online list fetched again, the kind page or the hub */
            return MENU_BACK;
        }
        if (m->page == PAGE_MP) {   /* SET UP MATCH back to the HOST row it came from; a START waiting for the link to close is cancelled */
            m->mp_start_wait = 0;
            if (m->mp_round_edit) {   /* F-MP-ROOM-RULES: back in the room, nothing changed */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
                dce_memcpy(menu_mp_opt_store, menu_mp_opt_keep, sizeof menu_mp_opt_store);   /* VEHICLES and GAME OPTIONS too */
#endif
                m->mp_type = m->mp_round_keep[0]; m->mp_map = m->mp_round_keep[1]; m->mp_bots = m->mp_round_keep[2]; m->mp_score = m->mp_round_keep[3]; m->mp_late = m->mp_round_keep[4];
                m->mp_round_edit = 0; m->page = PAGE_MP_HOST;
                return MENU_BACK;
            }
            if (m->mp_kind == MP_KIND_OFFLINE) { m->page = PAGE_MP_HUB; return MENU_BACK; }   /* OFFLINE (BOTS): the hub, on its own row */
            if (m->mp_kind == MP_KIND_H2H) { m->page = PAGE_MP_JOIN; m->mp_join_row = MP_JOIN_HOST; m->mp_join_edit = 0; } else { m->page = PAGE_MP_KIND; m->mp_kind_row = (uint8_t)menu_mp_kind_last(m); }
            return MENU_BACK;
        }
        if (m->page == PAGE_MP_ONLINE) { m->page = PAGE_MP_HUB; m->mp_hub_row = MP_HUB_ONLINE; return MENU_BACK; }
        if (m->page == PAGE_MP_BIG) { m->page = PAGE_MP_BROWSER; return MENU_BACK; }
        if (m->page == PAGE_MP_KIND) {   /* the hub's row is the one it left */
#if DCE_OPENCE
            if (m->mp_kind == MP_KIND_FIND && m->mp_native && menu_net_crossplay) menu_net_crossplay(m, 0);   /* FIND MATCH's native admission ends with the page (a refusal, a native session still open, leaves it: the hub's B asks); LOCAL (LAN) never inherits it */
#endif
            if (m->mp_kind == MP_KIND_FIND) { m->page = PAGE_MP_ONLINE; m->mp_online_row = MP_ONLINE_GO; return MENU_BACK; }   /* PLAY ONLINE, on GO ONLINE */
            m->page = PAGE_MP_HUB; return MENU_BACK;
        }
        if (m->page == PAGE_MP_LEAVE) { m->page = PAGE_MP_HUB; return MENU_BACK; }   /* as STAY CONNECTED */
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
        if (m->page == PAGE_MP_SETUP) {   /* a setup running is cancelled (menu_update did it above); a link that setup opened and has not handed on closes with it */
            if (menu_directory_cancel) menu_directory_cancel();
            m->page = PAGE_MP_KIND; m->mp_kind_row = MP_KIND_SETUP; return MENU_BACK;   /* CONSOLE LIST, on its ONLINE SETUP row */
        }
#endif
        if (m->page == PAGE_MP_OPTP) { m->page = PAGE_MP_OPT; m->mp_opt_row = m->mp_opt_page; return MENU_BACK; }   /* B returns to the row you left */
        if (m->page == PAGE_MP_OPT) { if (m->mp_opt_back) { m->page = PAGE_MP; m->mp_row = MP_ROW_OPTIONS; } else { m->page = PAGE_MP_HUB; m->mp_hub_row = MP_HUB_OPTIONS; } return MENU_BACK; }
        if (m->page == PAGE_MP_CUSTOM) return mp_custom_leave(m);   /* as DONE */
#if DCE_OPENCE
        if (m->page == PAGE_MP_HUB && m->mp_native && m->mp_net.busy && !m->mp_net.held) {   /* (a held idle link with no native session disconnects below) */
            m->page = PAGE_MP_LEAVE; m->mp_leave_row = MP_LEAVE_DISCONNECT; return MENU_BACK;
        } /* never return to icon-consuming pages while native still owns them */
#endif
        if (m->page == PAGE_MP_HUB && m->mp_net.held && menu_net_leave) menu_net_leave();   /* F-NET-CONNECT-FIRST: the link was opened for the pages, no session on it: B disconnects, no question */
        if (m->page == PAGE_MP_HUB && m->mp_net.busy && !m->mp_net.held && m->mp_net.ind.state != NET_IND_LEAVING && !m->mp_start_wait) { m->page = PAGE_MP_LEAVE; m->mp_leave_row = MP_LEAVE_STAY; return MENU_BACK; }   /* leaving would close the link: ask */
#endif
        if (m->page == PAGE_PAUSE) { m->launch_level=2; return MENU_ACCEPT; }
        if (m->page == PAGE_MAIN && m->campaign_active) { m->page=PAGE_PAUSE; return MENU_BACK; }
        if (m->page == PAGE_OP_PROFILE && !(m->op.flags & OPS_F_PROFILE)) { m->op.flags |= OPS_F_PROFILE; m->op_dirty = 1; }   /* seen once: the first visit does not ask again */
        if (m->page == PAGE_OP_TALK) {   /* a choice list goes back to the topics, the topics back to the CODEX (the lines image is freed) */
            if (m->talk_stage) { m->talk_stage = 0; m->talk_sel = 0; return MENU_BACK; }
            if (outpost_talk_close) outpost_talk_close();
            m->page = PAGE_OP_CODEX;
            return MENU_BACK;
        }
        if (m->page == PAGE_OP_REWARD) { m->page = m->reward_next ? (menu_page_t)m->reward_next : PAGE_FIREFIGHT; return MENU_BACK; }
        if (m->page == PAGE_OP_FIELDOPS) { m->page = PAGE_OUTPOST; m->train_new = 0; return MENU_BACK; }
        if (m->page == PAGE_OP_STORY) { m->page = PAGE_OUTPOST; return MENU_BACK; }
        if (m->page == PAGE_OP_CONTRACTS) { m->page = PAGE_OP_STORY; return MENU_BACK; }
        if (m->page == PAGE_OP_BRIEFING) { m->page = m->brief_from ? (menu_page_t)m->brief_from : PAGE_OP_CONTRACTS; return MENU_BACK; }
        if (m->page == PAGE_OP_CODEX) { m->page = PAGE_OUTPOST; return MENU_BACK; }
        if (m->page == PAGE_OP_BASE) { m->page = PAGE_OUTPOST; return MENU_BACK; }
        if (m->page == PAGE_OP_ARMOUR_UP) { m->page = m->au_next ? (menu_page_t)m->au_next : PAGE_FIREFIGHT; m->au_next = 0; return MENU_BACK; }   /* B or A: on to the FIREFIGHT page, as after any custom run (or back where the reading was) */
        if (m->page == PAGE_OP_ROSTER) { m->page = m->rost_back ? (menu_page_t)m->rost_back : PAGE_OUTPOST; m->rost_back = 0; return MENU_BACK; }   /* #399: back to the briefing or the contracts when the prompt sent her here */
        if (m->page == PAGE_OP_ROSTER_NOTE) { m->page = m->note_next ? (menu_page_t)m->note_next : PAGE_OP_CONTRACTS; m->note_next = 0; return MENU_BACK; }   /* B is CONTINUE */
        if (m->page == PAGE_OP_SQUAD_ASK) { m->page = PAGE_OP_BRIEFING; return MENU_BACK; }
        if (m->page == PAGE_OP_PROFILE && !opp_callsign_ok(&m->op) && m->profile_tag_ok[0]) { dce_memcpy(m->op.tag, m->profile_tag_ok, OPS_TAG_LEN + 1); m->op_dirty = 1; }   /* left with a callsign that is not allowed: the last one that was */
        if (m->page == PAGE_OP_PROFILE) dce_memset(m->profile_tag_ok, 0, sizeof(m->profile_tag_ok));   /* a fresh visit seeds it again: never a stale tag for another profile */
        if (m->page == PAGE_OP_PROFILE && OUTPOST_RELEASE && !(m->op.flags & OPS_F_INTRO_SEEN)) m->launch_level = 12;   /* the first time out of PROFILE: the OUTPOST opening (main.c) */
        if (m->page == PAGE_OP_PROFILE || m->page == PAGE_OP_INTERESTS) { m->page = m->page == PAGE_OP_PROFILE ? PAGE_OUTPOST : PAGE_OP_PROFILE; return MENU_BACK; }
        if (m->page == PAGE_CAMPAIGN && !m->campaign_active && m->save_present) { m->page = PAGE_CAMPAIGN_START; m->campaign_row = 0; return MENU_BACK; }   /* LEVEL SELECT back to CONTINUE/LEVEL SELECT; no save, or a game paused (PAUSED, not LEVEL SELECT): PAGE_MAIN below, as before */
        if (m->page == PAGE_SETTINGS && m->campaign_active) { m->page = PAGE_PAUSE; return MENU_BACK; }
        m->page = m->page == PAGE_MAIN ? PAGE_TITLE : (m->page == PAGE_GUIDE || m->page == PAGE_REMAP) ? PAGE_CONTROLS :
                  m->page == PAGE_VMU ? PAGE_CONSOLE : (m->page == PAGE_CONTROLS || m->page == PAGE_VIDEO || m->page == PAGE_AUDIO || m->page == PAGE_CONSOLE || m->page == PAGE_DEBUG) ? PAGE_SETTINGS :
                  (m->page == PAGE_FF_SCORES || m->page == PAGE_FF_CODEX) ? (m->page == PAGE_FF_CODEX && m->op_codex_hub ? PAGE_OUTPOST : PAGE_FIREFIGHT) :
#if defined(DCE_MP_FF) && DCE_MP_FF
                  PAGE_MAIN;   /* FF-NET S0: FIREFIGHT goes back to the MAIN menu (no OUTPOST hub in the MP ELF) */
#else
                  m->page == PAGE_FIREFIGHT && OUTPOST_RELEASE ? PAGE_OUTPOST : PAGE_MAIN;   /* OUTPOST: FIREFIGHT and CODEX go back to the hub */
#endif
        return MENU_BACK;
    }
    if (m->page == PAGE_VIDEO || m->page == PAGE_DEBUG) {   /* L / R: the next tab of this page, wrapping; the cursor starts at that tab's first setting. */
        const int first = m->page == PAGE_DEBUG ? VIDEO_TABS : 0, tabs = m->page == PAGE_DEBUG ? VIDEO_TABS_ALL - VIDEO_TABS : VIDEO_TABS;
        m->video_tab = clamp(m->video_tab, first, first + tabs - 1);
        m->video_row = clamp(m->video_row, 0, video_tab_row_count[m->video_tab] - 1);
        if (pressed & (INPUT_TAB_PREV | INPUT_TAB_NEXT)) {
            int step = (pressed & INPUT_TAB_NEXT) ? 1 : tabs - 1;
            m->video_tab = first + (m->video_tab - first + step) % tabs;
            m->video_row = 0;
            return MENU_MOVE;
        }
    }
    if (m->page == PAGE_TITLE) {
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (!(m->unlocks & (int)MENU_FLAG_SCHEME_ASKED)) { m->scheme_row = clamp(m->controls.scheme, 0, CONTROLS_SCHEMES - 1); m->page = PAGE_SCHEME_ASK; return MENU_ACCEPT; }   /* the first start */
        after_scheme(m);
        return MENU_ACCEPT;
    }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (m->page == PAGE_PAUSE && m->mp_pause) {   /* a match's pause (menu.h MP_PAUSE_*) */
        if (movement & (INPUT_UP|INPUT_DOWN)) {
            m->pause_row=(m->pause_row+((movement&INPUT_DOWN)?1:MP_PAUSE_ROWS-1))%MP_PAUSE_ROWS;
            return MENU_MOVE;
        }
        if (!(pressed&INPUT_ACCEPT)) return MENU_SILENT;
        if (m->pause_row==MP_PAUSE_SETTINGS) m->page=PAGE_SETTINGS;
        else m->launch_level=m->pause_row==MP_PAUSE_CARNAGE?MP_PAUSE_LAUNCH_CARNAGE:m->pause_row==MP_PAUSE_QUIT?4:2;   /* CARNAGE REPORT: level.c draws it over the pause */
        return MENU_ACCEPT;
    }
#endif
    if (m->page == PAGE_PAUSE) {
        if (movement & (INPUT_UP|INPUT_DOWN)) {
            m->pause_row=(m->pause_row+((movement&INPUT_DOWN)?1:PAUSE_ROWS-1))%PAUSE_ROWS;
            return MENU_MOVE;
        }
        if (!(pressed&INPUT_ACCEPT)) return MENU_SILENT;
        if (m->pause_row==PAUSE_ROW_SETTINGS) m->page=PAGE_SETTINGS;
        else if (m->pause_row==PAUSE_ROW_SAVE) { if (m->pause_save) return MENU_SILENT; m->pause_save=1; m->pause_save_result[0]=0; return MENU_ACCEPT; }   /* #79: level.c resident_pause draws SAVING, then writes */
        else if (m->pause_row) { m->pause_confirm=(uint8_t)(m->pause_row+1); m->pause_confirm_yes=0; }   /* #215: RESTART CHECKPOINT, RESTART LEVEL, SAVE AND QUIT ask first (the card's YES: 3, 14, 4) */
        else m->launch_level=2;   /* RESUME GAME */
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_CAMPAIGN_START) {   /* 2026-10-29 ruling: CONTINUE or LEVEL SELECT first, only shown when a save exists (menu.c MAIN_CAMPAIGN routing) */
        if (m->campaign_row < 0 || m->campaign_row > 1) m->campaign_row = 0;
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->campaign_row ^= 1; return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->campaign_row == 0) { m->launch_level = 5; m->page = PAGE_MAIN; }   /* CONTINUE: load the VMU save, as the old idle page's row 0 */
        else { m->page = PAGE_CAMPAIGN; m->campaign_row = 0; }   /* LEVEL SELECT: today's level/difficulty/start point list */
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_CAMPAIGN) {
        /* idle: START, LEVEL, DIFFICULTY; a game in progress: RESUME, RESTART CHECKPOINT, NEW CAMPAIGN, LEVEL, DIFFICULTY, ABANDON. LEVEL picks the map a
         * new campaign loads (map.h, every level unlocked: docs/archive/campaign/MAPS.md). CONTINUE lives on PAGE_CAMPAIGN_START (2026-10-29 ruling).
         * START POINT is gone for players (2026-11-03 order: it did not work right): start_section stays 0, the map's first section (main.c level_set_start_section).
         * F-DEBUG-START-POINTS (Lead 11-07, DEPARTURE: developer tool, OpenCE has none): a dev image (menu_dev_image) gets it back under DIFFICULTY, the map's BSP starts
         * (map_start_count), so the testers reach every BSP; a release image's rows are the same as without it. */
        const int dev=menu_dev_image!=0;
        int rows=(m->campaign_active?6:3)+dev;
        int level_row=m->campaign_active?3:1,difficulty_row=m->campaign_active?4:2,section_row=dev?difficulty_row+1:-1;
        if(m->campaign_row>=rows) m->campaign_row=0;
        if(m->level<0 || m->level>=MAP_COUNT) m->level=0;
        const int sections=(int)map_start_count((unsigned)m->level);
        if(!dev || m->start_section<0 || m->start_section>=sections) m->start_section=0;
        if(movement&(INPUT_UP|INPUT_DOWN)) {
            m->campaign_row=(m->campaign_row+((movement&INPUT_DOWN)?1:rows-1))%rows;
            return MENU_MOVE;
        }
        if(m->campaign_row==level_row) {
            if(movement&(INPUT_LEFT|INPUT_RIGHT)) {
                for(int tries=0;tries<MAP_COUNT;tries++) {   /* the next unlocked map (all of them, menu_map_unlocked) */
                    m->level=(m->level+((movement&INPUT_RIGHT)?1:MAP_COUNT-1))%MAP_COUNT;
                    if(menu_map_unlocked((unsigned)m->level)) break;
                }
                m->start_section=0;   /* the start points are the new map's */
                if(m->save_present && m->level==m->save_map && m->save_difficulty>=0 && m->save_difficulty<4) m->difficulty=m->save_difficulty;   /* ui_widget_event_handler_functions.c:3219 difficulty_menu_initialize: the saved game's difficulty is preselected for its own map */
                return MENU_MOVE;
            }
            return MENU_SILENT;
        }
        if(m->campaign_row==difficulty_row) {
            if(movement&(INPUT_LEFT|INPUT_RIGHT)) {
                m->difficulty=clamp(m->difficulty+((movement&INPUT_RIGHT)?1:-1),0,3);
                return MENU_MOVE;
            }
            return MENU_SILENT;
        }
        if(m->campaign_row==section_row) {   /* dev image only: wraps */
            if(movement&(INPUT_LEFT|INPUT_RIGHT)) {
                m->start_section=(m->start_section+((movement&INPUT_RIGHT)?1:sections-1))%sections;
                return MENU_MOVE;
            }
            return MENU_SILENT;
        }
        if(pressed&INPUT_ACCEPT) {
            /* only the action rows get here (LEVEL / DIFFICULTY / START POINT returned above): resume 2, checkpoint 3, new 1, abandon 4 (row 5, or 6 under START POINT) */
            m->launch_level=m->campaign_active?(m->campaign_row==0?2:m->campaign_row==1?3:m->campaign_row==2?1:4):1;
            m->page=PAGE_MAIN;
            return MENU_ACCEPT;
        }
        return MENU_SILENT;
    }
    if (m->page == PAGE_REMAP) {
        if (m->remap_row < 0 || m->remap_row >= REMAP_ROWS) m->remap_row = 0;
        const int by_button = menu_remap_by_button(m->controls.scheme);
        controls_map_t *map = &m->controls.maps[m->controls.scheme];
        if (by_button && m->remap_pick) {   /* #516: LEFT / RIGHT step through what the slot can do, A keeps it, B (above) cancels */
            int choices[ACT_COUNT + 1];
            const int n = menu_remap_choices(m->remap_slot & 1, choices);
            if (movement & (INPUT_LEFT|INPUT_RIGHT)) { m->remap_choice = (m->remap_choice + ((movement & INPUT_RIGHT) ? 1 : n - 1)) % n; return MENU_MOVE; }
            if (pressed & INPUT_ACCEPT) {
                controls_button_set(map, menu_remap_button_input(m->remap_row), m->remap_slot & 1, choices[m->remap_choice % n]);
                m->remap_pick = 0;
                m->dirty = 1;
                return MENU_ACCEPT;
            }
            return MENU_SILENT;
        }
        if (movement & (INPUT_UP|INPUT_DOWN)) {
            m->remap_row = (m->remap_row + ((movement & INPUT_DOWN) ? 1 : REMAP_ROWS - 1)) % REMAP_ROWS;
            if (by_button && (m->remap_row >= PAD_DIGITALS && m->remap_row != REMAP_BUTTONS)) m->remap_slot = 0;   /* a stick direction has no hold */
            return MENU_MOVE;
        }
        if (movement & (INPUT_LEFT|INPUT_RIGHT)) {
            if (by_button && m->remap_row >= PAD_DIGITALS) return MENU_SILENT;   /* a stick direction has only a TAP */
            m->remap_slot ^= 1;
            return MENU_MOVE;
        }
        if (by_button && (pressed & INPUT_DEFAULT) && m->remap_row < REMAP_BUTTONS) {   /* Y: this slot back to the scheme's default, the other slot stays */
            const unsigned input = menu_remap_button_input(m->remap_row);
            controls_button_set(map, input, m->remap_slot & 1, controls_button_default(m->controls.scheme, input, m->remap_slot & 1));
            m->dirty = 1;
            return MENU_ACCEPT;
        }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->remap_row == ACT_COUNT) {   /* restore this scheme only */
            controls_scheme_defaults(&m->controls.maps[m->controls.scheme], m->controls.scheme);
            return MENU_ACCEPT;
        }
        if (by_button) {   /* open the picker on what the slot does now */
            int choices[ACT_COUNT + 1];
            const int n = menu_remap_choices(m->remap_slot & 1, choices), now = controls_button_action(map, menu_remap_button_input(m->remap_row), m->remap_slot & 1);
            m->remap_choice = 0;
            for (int i = 0; i < n; i++) if (choices[i] == now) m->remap_choice = i;
            m->remap_pick = 1;
            return MENU_ACCEPT;
        }
        m->remap_capture = 1;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_FF_CODEX) {   /* CODEX: UP / DOWN pick a bot, LEFT / RIGHT scroll its profile a line (L / R a page), B goes back (above) */
        m->ff_codex_row = clamp(m->ff_codex_row, 0, FFB_BOTS - 1);
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->ff_codex_row = (m->ff_codex_row + ((movement & INPUT_DOWN) ? 1 : FFB_BOTS - 1)) % FFB_BOTS; m->ff_codex_scroll = 0; return MENU_MOVE; }
        int step = (movement & INPUT_LEFT) ? -1 : (movement & INPUT_RIGHT) ? 1 : (pressed & INPUT_TAB_PREV) ? -6 : (pressed & INPUT_TAB_NEXT) ? 6 : 0;
        if (!step) return MENU_SILENT;
        const int was = m->ff_codex_scroll;
        m->ff_codex_scroll = clamp(m->ff_codex_scroll + step, 0, menu_codex_max_scroll);   /* menu_draw.c measures the profile and sets the limit each frame */
        return m->ff_codex_scroll != was ? MENU_MOVE : MENU_SILENT;
    }
    if (m->page == PAGE_OUTPOST) {   /* the OUTPOST hub (docs/archive/outpost/OUTPOST.md O1): UP / DOWN pick a screen, A opens it, B goes back to the main menu (above) */
        m->op_row = clamp(m->op_row, 0, OP_ROWS - 1);
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->op_row = (m->op_row + ((movement & INPUT_DOWN) ? 1 : OP_ROWS - 1)) % OP_ROWS; return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->op_row == OP_ROW_FIREFIGHT) { m->page = PAGE_FIREFIGHT; m->ff_row = 0; return MENU_ACCEPT; }
        if (m->op_row == OP_ROW_ROSTER) { m->page = PAGE_OP_ROSTER; m->rost_row = 0; return MENU_ACCEPT; }
        if (m->op_row == OP_ROW_BASE) { m->page = PAGE_OP_BASE; m->base_row = 0; m->base_msg = BASE_MSG_NONE; return MENU_ACCEPT; }
        if (m->op_row == OP_ROW_PROFILE) { m->page = PAGE_OP_PROFILE; m->profile_row = 0; m->profile_edit = 0; return MENU_ACCEPT; }
        if (m->op_row == OP_ROW_STORY) { m->page = PAGE_OP_STORY; m->story_menu_row = opc_next(m->op.chain) ? 0 : 1; return MENU_ACCEPT; }   /* a finished chain opens on CONTRACTS */
        if (m->op_row == OP_ROW_CODEX) { m->page = PAGE_OP_CODEX; m->cdx_tab = 0; m->cdx_row = 0; m->cdx_scroll = 0; return MENU_ACCEPT; }
        if (m->op_row == OP_ROW_FIELDOPS) { m->page = PAGE_OP_FIELDOPS; return MENU_ACCEPT; }
        return MENU_SILENT;
    }
    /* STORY (OUTPOST, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST_CHAIN_API.md): the 27 contracts in one linear chain. CONTINUE opens the briefing of the next contract that is not cleared
     * (nothing starts by itself); CONTRACTS lists all 27 (A opens the briefing of one that can start); the briefing has DIFFICULTY and START, and START is launch 13 (main.c). */
    if (m->page == PAGE_OP_STORY) {
        m->story_menu_row = clamp(m->story_menu_row, 0, 1);
        if (movement & (INPUT_UP | INPUT_DOWN)) { m->story_menu_row ^= 1; return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->story_menu_row == 0) {
            const unsigned n = opc_next(m->op.chain);
            if (n) { menu_brief_open(m, n, PAGE_OP_STORY); return MENU_ACCEPT; }   /* (the next contract is always open; on the other disc START asks for it) */
            m->con_row = 0;   /* every contract cleared: the list, nothing starts by itself */
        } else {
            const unsigned n = opc_next(m->op.chain);
            m->con_row = n ? (int)n - 1 : 0;
        }
        m->page = PAGE_OP_CONTRACTS;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_CONTRACTS) {
        m->con_row = clamp(m->con_row, 0, OPC_CONTRACTS - 1);
        if (movement & (INPUT_UP | INPUT_DOWN)) { m->con_row = (m->con_row + ((movement & INPUT_DOWN) ? 1 : OPC_CONTRACTS - 1)) % OPC_CONTRACTS; return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (!opc_open(m->op.chain, (unsigned)m->con_row + 1u)) return MENU_SILENT;   /* locked: the card says why */
        menu_brief_open(m, (unsigned)m->con_row + 1u, PAGE_OP_CONTRACTS);
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_BRIEFING) {   /* DIFFICULTY is the only choice (2026-10-26): LEFT / RIGHT, kept in HALOPOST; START launches the contract */
        m->brief_row = clamp(m->brief_row, 0, BRIEF_ROWS - 1);
        if (movement & (INPUT_UP | INPUT_DOWN)) { m->brief_row ^= 1; return MENU_MOVE; }
        if (m->brief_row == BRIEF_ROW_DIFFICULTY) {
            if (!(movement & (INPUT_LEFT | INPUT_RIGHT))) return MENU_SILENT;
            const unsigned d = ops_mission_difficulty(&m->op);
            ops_set_mission_difficulty(&m->op, (d + ((movement & INPUT_LEFT) ? FF_DIFFS - 1u : 1u)) % FF_DIFFS);
            m->op_dirty = 1;
            return MENU_MOVE;
        }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (!opc_open(m->op.chain, (unsigned)m->brief_n)) return MENU_SILENT;
        if (OUTPOST_RELEASE && menu_op_open_seats(m) && menu_op_can_seat(m)) { m->page = PAGE_OP_SQUAD_ASK; m->squad_open = menu_op_open_seats(m); m->squad_row = SQUAD_ROW_ADD; return MENU_ACCEPT; }   /* #399: a free seat and someone for it: ask first */
        m->launch_contract = m->brief_n;
        m->launch_level = 13;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_SQUAD_ASK) {   /* #399: ADD SQUAD opens the ROSTER (B there comes back to the briefing), CONTINUE launches the contract as the START did; B goes back */
        m->squad_row = clamp(m->squad_row, 0, SQUAD_ROWS - 1);
        if (movement & (INPUT_UP | INPUT_DOWN)) { m->squad_row ^= 1; return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->squad_row == SQUAD_ROW_ADD) { m->rost_back = (int)PAGE_OP_BRIEFING; m->rost_row = 0; m->page = PAGE_OP_ROSTER; return MENU_ACCEPT; }
        m->launch_contract = m->brief_n;
        m->launch_level = 13;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_ROSTER_NOTE) {   /* #399: after Contract 1's first clear: OPEN ROSTER goes to the ROSTER (B there continues to the page that was next), CONTINUE goes on */
        m->squad_row = clamp(m->squad_row, 0, SQUAD_ROWS - 1);
        if (movement & (INPUT_UP | INPUT_DOWN)) { m->squad_row ^= 1; return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->squad_row == SQUAD_ROW_ADD) { m->rost_back = m->note_next ? m->note_next : (int)PAGE_OP_CONTRACTS; m->rost_row = 0; m->page = PAGE_OP_ROSTER; m->note_next = 0; return MENU_ACCEPT; }
        m->page = m->note_next ? (menu_page_t)m->note_next : PAGE_OP_CONTRACTS; m->note_next = 0;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_REWARD) {   /* the reward: A goes on (B too, above) */
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        m->page = m->reward_next ? (menu_page_t)m->reward_next : PAGE_FIREFIGHT;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_FIELDOPS) {   /* the FIELD OPS report: A goes back to the hub (B too, above) */
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        m->page = PAGE_OUTPOST;
        m->train_new = 0;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_CODEX) {   /* CODEX (OUTPOST), two sections: L / R switch between PEOPLE (the people: UP / DOWN pick one, LEFT / RIGHT scroll the card, A talks to someone unlocked) and ARCHIVE (the 26 documents: UP / DOWN pick, A reads an open one, main.c launch 11), B goes back (above) */
        if (pressed & (INPUT_TAB_PREV | INPUT_TAB_NEXT)) { m->cdx_tab ^= 1; m->cdx_scroll = 0; return MENU_MOVE; }
        if (m->cdx_tab) {
            m->story_row = clamp(m->story_row, 0, OD_DOCS - 1);
            if (movement & (INPUT_UP|INPUT_DOWN)) { m->story_row = (m->story_row + ((movement & INPUT_DOWN) ? 1 : OD_DOCS - 1)) % OD_DOCS; return MENU_MOVE; }
            if (!(pressed & INPUT_ACCEPT) || !od_open(&m->op, (unsigned)m->story_row)) return MENU_SILENT;   /* a locked entry reads ??? */
            m->story_doc = m->story_row;
            m->launch_level = 11;
            return MENU_ACCEPT;
        }
        m->cdx_row = clamp(m->cdx_row, 0, OPS_ROSTER - 1);
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->cdx_row = (m->cdx_row + ((movement & INPUT_DOWN) ? 1 : OPS_ROSTER - 1)) % OPS_ROSTER; m->cdx_scroll = 0; return MENU_MOVE; }
        if (movement & (INPUT_LEFT|INPUT_RIGHT)) {
            const int step = (movement & INPUT_RIGHT) ? 1 : -1;
            const int was = m->cdx_scroll;
            m->cdx_scroll = clamp(m->cdx_scroll + step, 0, menu_codex_max_scroll);   /* menu_draw.c measures the card and sets the limit each frame */
            return m->cdx_scroll != was ? MENU_MOVE : MENU_SILENT;
        }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->op.bot[m->cdx_row].state == OPS_BOT_LOCKED || m->cdx_row == OPS_ROSTER_REWARD || !outpost_talk_open) return MENU_SILENT;
        outpost_talk_open(m, m->cdx_row);
        m->page = PAGE_OP_TALK;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_TALK) {   /* TALK: UP / DOWN pick a topic (or a choice), A asks, B goes back (above) */
        const int rows = m->talk_stage ? m->talk_choice_n : m->talk_topic_n;
        if (rows > 0) m->talk_sel = clamp(m->talk_sel, 0, rows - 1); else m->talk_sel = 0;
        if (rows > 0 && (movement & (INPUT_UP|INPUT_DOWN))) { m->talk_sel = (m->talk_sel + ((movement & INPUT_DOWN) ? 1 : rows - 1)) % rows; return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT) || rows <= 0 || !outpost_talk_pick) return MENU_SILENT;
        return outpost_talk_pick(m) ? MENU_ACCEPT : MENU_SILENT;
    }
    if (m->page == PAGE_OP_BASE) {   /* BASE (docs/archive/outpost/OUTPOST_BASE.md O9): UP / DOWN pick a facility; A buys its next level with SUPPLY; LEFT / RIGHT pick the ARMOURY's second weapon; PRACTICE starts the SHOOTING RANGE; B goes back (above) */
        m->base_row = clamp(m->base_row, 0, BASE_ROWS - 1);
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->base_row = (m->base_row + ((movement & INPUT_DOWN) ? 1 : BASE_ROWS - 1)) % BASE_ROWS; m->base_msg = BASE_MSG_NONE; return MENU_MOVE; }
        const int accept = (pressed & INPUT_ACCEPT) != 0, horizontal = (movement & (INPUT_LEFT|INPUT_RIGHT)) != 0;
        if (!accept && !horizontal) return MENU_SILENT;
        if (!ops_base_open(&m->op)) { m->base_msg = BASE_MSG_CLOSED; return MENU_SILENT; }   /* the first clear of KESTREL YARD opens it */
        if (horizontal && !accept) {   /* the ARMOURY's second weapon, among the picks its level offers */
            if (m->base_row != OBA_ARMOURY) return MENU_SILENT;
            const unsigned n = obase_armoury_picks(obase_level(m->op.base, OBA_ARMOURY), NULL);
            if (n < 2) return MENU_SILENT;
            m->op.armoury_pick = (uint8_t)((m->op.armoury_pick + ((movement & INPUT_RIGHT) ? 1u : n - 1u)) % n);
            m->op_dirty = 1;
            return MENU_MOVE;
        }
        if (m->base_row == BASE_ROW_PRACTICE) {
            if (!obase_range(m->op.base).open) { m->base_msg = BASE_MSG_NOT_YET; return MENU_SILENT; }
            m->launch_level = 10;   /* main.c level_outpost_range */
            return MENU_ACCEPT;
        }
        int engineer = 0;   /* an ENGINEER in the team's roster takes 10 % off the MOTOR POOL (plan 3.1) */
        for (unsigned i = 0; i < OPS_ROSTER && i < OPR_COUNT; i++) if (m->op.bot[i].state == OPS_BOT_RECRUITED && opr_rows[i].skill == OPR_SKILL_ENGINEER) engineer = 1;
        const int result = obase_buy(m->op.base, &m->op.supply, (unsigned)m->base_row, engineer);
        m->base_msg = result == OBA_BUY_OK ? BASE_MSG_BOUGHT : result == OBA_BUY_SHORT ? BASE_MSG_SHORT : BASE_MSG_MAX;
        if (result != OBA_BUY_OK) return MENU_SILENT;
        if (m->base_row == OBA_ARMOURY && m->op.armoury_pick >= obase_armoury_picks(obase_level(m->op.base, OBA_ARMOURY), NULL)) m->op.armoury_pick = 0;
        m->op_dirty = 1;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_ARMOUR_UP) {   /* ARMOUR UP: A continues (B too, above) */
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        m->page = m->au_next ? (menu_page_t)m->au_next : PAGE_FIREFIGHT;
        m->au_next = 0;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_ROSTER) {   /* ROSTER (docs/archive/outpost/OUTPOST.md O2): UP / DOWN pick a person; A recruits an unlocked one, then walks a recruited one through team slot 1, 2, 3 and out; B goes back (above) */
        const int rost_rows = (int)menu_op_roster_rows(m);   /* the 21 people, the imported friends, IMPORT (Halo: DCE DEPARTURE, outpost_share.h) */
        m->rost_row = clamp(m->rost_row, 0, rost_rows - 1);
        const int imp = menu_op_roster_import(m, m->rost_row);
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->rost_row = (m->rost_row + ((movement & INPUT_DOWN) ? 1 : rost_rows - 1)) % rost_rows; return MENU_MOVE; }
        if (imp >= 0 && (pressed & INPUT_TAB_PREV)) { import_open(m, IMP_SENDHOME, imp, 0); return MENU_ACCEPT; }   /* L: send this friend home (asks first) */
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->rost_row == rost_rows - 1) { import_open(m, IMP_GRID, -1, 0); return MENU_ACCEPT; }   /* the IMPORT row */
        const unsigned id = imp >= 0 ? (unsigned)OPS_ID_IMPORT0 + (unsigned)imp : (unsigned)m->rost_row;   /* a friend is a bot with an id of its own (21..28, outpost_save.h): it takes the seats like a recruited one */
        if (imp < 0 && m->op.bot[id].state == OPS_BOT_UNLOCKED) {   /* recruiting is free; BARRACKS caps how many are kept at once */
            if (!obase_can_recruit(m->op.base, ops_recruited(&m->op)) || !ops_bot_recruit(&m->op, id)) return MENU_SILENT;
            for (unsigned s = 0; s < OPS_SLOTS; s++) if (m->op.slot[s] == OPS_SLOT_NONE) { ops_slot_assign(&m->op, s, id); break; }   /* into the first empty seat */
            m->op_dirty = 1;
            return MENU_ACCEPT;
        }
        if (!ops_id_recruited(&m->op, id)) return MENU_SILENT;   /* a roster bot recruited, or a friend kept */
        const int at = ops_slot_of(&m->op, id);
        if (at < 0) {   /* in no seat: the first empty one, else seat 1 (the one there goes out) */
            unsigned s = 0;
            while (s < OPS_SLOTS - 1u && m->op.slot[s] != OPS_SLOT_NONE) s++;
            if (m->op.slot[s] != OPS_SLOT_NONE) s = 0;
            ops_slot_assign(&m->op, s, id);
        } else if (at + 1 < OPS_SLOTS) ops_slot_assign(&m->op, (unsigned)at + 1u, id);   /* the next seat (a bot there swaps out) */
        else ops_slot_clear(&m->op, (unsigned)at);   /* after the last seat: out of the team, still recruited */
        m->op_dirty = 1;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_OP_PROFILE) {   /* your Spartan (docs/archive/outpost/OUTPOST.md O4): UP / DOWN pick a row, LEFT / RIGHT change it, A edits the TAG / opens INTERESTS / finishes, B goes back (above) */
        m->profile_row = clamp(m->profile_row, 0, PROFILE_ROWS - 1);
        if (!menu_profile_row_shown(m, m->profile_row)) m->profile_row = PROFILE_TAG;   /* FRIEND ID does not exist until the profile is made */
        if (!m->profile_tag_ok[0] && opp_callsign_ok(&m->op)) dce_memcpy(m->profile_tag_ok, m->op.tag, OPS_TAG_LEN + 1);   /* the callsign the page opened with: the one to go back to */
        m->profile_rnd = m->profile_rnd * 1664525u + 1013904223u + (uint32_t)pressed + ((uint32_t)movement << 8);   /* the RANDOMISE generator: the player's presses are the entropy */
        if (movement & (INPUT_UP|INPUT_DOWN)) {   /* a hidden row (FRIEND ID before the profile is made) is stepped over */
            int next = m->profile_row;
            do next = (next + ((movement & INPUT_DOWN) ? 1 : PROFILE_ROWS - 1)) % PROFILE_ROWS; while (!menu_profile_row_shown(m, next));
            m->profile_row = next;
            return MENU_MOVE;
        }
        const int accept = (pressed & INPUT_ACCEPT) != 0, horizontal = (movement & (INPUT_LEFT|INPUT_RIGHT)) != 0, step = (movement & INPUT_LEFT) ? -1 : 1;
        if (!accept && !horizontal) return MENU_SILENT;
        const int made = (m->op.flags & OPS_F_CREATED) != 0;   /* made: only the callsign (TAG) and DONE change */
        if (m->profile_row == PROFILE_TAG) { if (!accept) return MENU_SILENT; m->profile_edit = 1; m->profile_pos = 0; return MENU_ACCEPT; }
        if (m->profile_row == PROFILE_DONE) {   /* DONE is off while the callsign is not allowed (the page says so) */
            if (!accept || !opp_callsign_ok(&m->op)) return MENU_SILENT;
            if (!made) { m->op.flags |= OPS_F_CREATED; if (!m->op.char_id) m->op.char_id = opp_char_id_from(opp_rand(&m->profile_rnd)); }
            m->op.flags |= OPS_F_PROFILE;
            m->op_dirty = 1;
            m->page = PAGE_OUTPOST;
            if (OUTPOST_RELEASE && !(m->op.flags & OPS_F_INTRO_SEEN)) m->launch_level = 12;   /* the OUTPOST opening, once (main.c sets OPS_F_INTRO_SEEN) */
            return MENU_ACCEPT;
        }
        if (m->profile_row == PROFILE_FRIEND) return MENU_SILENT;   /* read only: the code is made from the profile, in any state */
        if (made || m->profile_row == PROFILE_ID) return MENU_SILENT;   /* the CHARACTER ID is shown, never changed */
        if (m->profile_row == PROFILE_RANDOM) {   /* RANDOMISE: every field, the callsign too (a clean one) */
            if (!accept) return MENU_SILENT;
            opp_randomise(&m->op, &m->profile_rnd);
            if (opp_callsign_ok(&m->op)) dce_memcpy(m->profile_tag_ok, m->op.tag, OPS_TAG_LEN + 1);
            m->op_dirty = 1;
            return MENU_MOVE;
        }
        if (m->profile_row == PROFILE_COLOUR) { if (!horizontal) return MENU_SILENT; m->op.colour = (uint8_t)(m->op.colour + step * 4); m->op_dirty = 1; return MENU_MOVE; }
        if (m->profile_row == PROFILE_GENDER) { m->op.gender ^= 1u; m->op_dirty = 1; return MENU_MOVE; }
        if (m->profile_row == PROFILE_INTERESTS) { if (!accept) return MENU_SILENT; m->page = PAGE_OP_INTERESTS; m->int_row = 0; return MENU_ACCEPT; }
        if (m->profile_row >= PROFILE_FIELD0 && m->profile_row < PROFILE_FIELD0 + OPS_BACKSTORY) {
            uint8_t *b = &m->op.backstory[m->profile_row - PROFILE_FIELD0];
            *b = (uint8_t)((*b + (horizontal ? step : 1) + OPS_BACKSTORY_CHOICES) % OPS_BACKSTORY_CHOICES);
            m->op_dirty = 1;
            return MENU_MOVE;
        }
        if (m->profile_row == PROFILE_ROMANCE) { m->op.flags ^= OPS_F_ROMANCE; m->op_dirty = 1; return MENU_MOVE; }
        return MENU_SILENT;
    }
    if (m->page == PAGE_OP_INTERESTS) {   /* INTERESTS: A toggles the highlighted one, three at most; B goes back (above) */
        m->int_row = clamp(m->int_row, 0, OPS_INTEREST_BITS - 1);
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->int_row = (m->int_row + ((movement & INPUT_DOWN) ? 1 : OPS_INTEREST_BITS - 1)) % OPS_INTEREST_BITS; return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (!ops_interest_toggle(&m->op, (unsigned)m->int_row)) return MENU_SILENT;   /* a fourth pick is refused */
        m->op_dirty = 1;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_FF_SCORES) {   /* HIGH SCORES: UP / DOWN walk the runs, B goes back (above) */
        const int rows = m->ff_table.count ? m->ff_table.count : 1;
        m->ff_score_row = clamp(m->ff_score_row, 0, rows - 1);
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->ff_score_row = (m->ff_score_row + ((movement & INPUT_DOWN) ? 1 : rows - 1)) % rows; return MENU_MOVE; }
        return MENU_SILENT;
    }
    if (m->page == PAGE_FIREFIGHT) {   /* FIGHT: LEFT / RIGHT pick the side among those the disc can host; START (A) begins (B goes back, above) */
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->ff_row = (m->ff_row + ((movement & INPUT_DOWN) ? 1 : MENU_FF_ROWS - 1)) % MENU_FF_ROWS; return MENU_MOVE; }
        if (m->ff_row == 0) {
            if (movement & (INPUT_LEFT|INPUT_RIGHT)) {
                const int step = (movement & INPUT_RIGHT) ? 1 : MENU_FF_SIDES - 1;
                for (int k = 1; k < MENU_FF_SIDES; k++) {
                    const int side = (m->ff_side + step * k) % MENU_FF_SIDES;
                    if (menu_ff_side_pickable(m, side)) { m->ff_side = side; menu_ff_arena_fit(m); return MENU_MOVE; }   /* F-FF-DISC-PROMPT: a side on the other disc too */
                }
            }
            return MENU_SILENT;
        }
        if (m->ff_row == 1) {   /* ARENA: the flat PURGATORY and TERMINUS on every host, and the side's host's real-level arenas (menu_ff_arena_mask) */
            if (movement & (INPUT_LEFT|INPUT_RIGHT)) {
                const unsigned mask = menu_ff_arena_mask(m);
                const int step = (movement & INPUT_RIGHT) ? 1 : MENU_FF_ARENAS - 1;
                for (int k = 1; k <= MENU_FF_ARENAS; k++) {
                    const int a = (m->ff_arena + step * k) % MENU_FF_ARENAS;
                    if (mask >> a & 1u) { m->ff_arena = a; return MENU_MOVE; }
                }
            }
            return MENU_SILENT;
        }
        if (m->ff_row == MENU_FF_ROW_DIFF) {   /* DIFFICULTY: EASY .. LEGENDARY, wrapping; NORMAL until a choice is made (HALOFIRE flags bits 4-6, written with the table like FRAME RATE) */
            if (movement & (INPUT_LEFT|INPUT_RIGHT)) {
                const unsigned cur = ffd_level_from_flags(m->ff_table.flags);
                const unsigned next = (movement & INPUT_RIGHT) ? (cur + 1u) % FF_DIFFS : (cur + FF_DIFFS - 1u) % FF_DIFFS;
                m->ff_table.flags = (uint8_t)ffd_flags_with_level(m->ff_table.flags, next);
                return MENU_MOVE;
            }
            return MENU_SILENT;
        }
        if (m->ff_row == MENU_FF_ROW_FPS) {   /* FRAME RATE: 60 / 30, remembered in HALOFIRE (main.c writes it with the table) */
            if (movement & (INPUT_LEFT|INPUT_RIGHT)) { m->ff_table.flags ^= FFR_FLAG_FPS30; return MENU_MOVE; }
            return MENU_SILENT;
        }
        if (m->ff_row == MENU_FF_ROW_PLAYERS) {   /* PLAYERS: 1 to 4, wrapping; the default 2 until a choice is made (HALOFIRE flags bits 1-3) */
            if ((movement & (INPUT_LEFT|INPUT_RIGHT)) && menu_ff_players_max(m) > 1u) {   /* OUTPOST: never more players than the recruited bots in the seats (menu_ff_players_max); alone only with none */
                const unsigned top = menu_ff_players_max(m);
                const unsigned now = menu_ff_players_of(m, ffa_players_from_flags(m->ff_table.flags));
                const unsigned next = (movement & INPUT_RIGHT) ? (now % top) + 1u : (now == 1u ? top : now - 1u);
                m->ff_table.flags = (uint8_t)ffa_flags_with_players(m->ff_table.flags, next);
                return MENU_MOVE;
            }
            return MENU_SILENT;
        }
        if (!OUTPOST_RELEASE && m->ff_row == MENU_FF_ROW_CODEX) {   /* CODEX: the three bots, their profiles (docs/archive/firefight/FIREFIGHT_BOTS.md) */
            if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
            m->page = PAGE_FF_CODEX;
            m->op_codex_hub = 0;
            m->ff_codex_row = 0;
            m->ff_codex_scroll = 0;
            return MENU_ACCEPT;
        }
        if (m->ff_row == MENU_FF_ROW_SCORES) {   /* HIGH SCORES */
            if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
            m->page = PAGE_FF_SCORES;
            m->ff_score_row = 0;
            return MENU_ACCEPT;
        }
        if (!(pressed & INPUT_ACCEPT) || !menu_ff_side_pickable(m, m->ff_side)) return MENU_SILENT;   /* F-FF-DISC-PROMPT: a side on the other disc starts too; main.c asks for the disc first */
        m->launch_level = 9;
        m->page = PAGE_MAIN;
        return MENU_ACCEPT;
    }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (m->page == PAGE_MP_BROWSER) {
        const directory_browser_view_t *v = menu_directory_view ? menu_directory_view() : NULL;
        const int count = v ? v->count : 0, rows = count + 1;   /* REFRESH, then the matches (DIRECT CONNECT left 2026-11-30: HEAD-TO-HEAD (IP) types an address) */
        m->mp_row = clamp(m->mp_row, 0, rows - 1);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
        if ((movement & (INPUT_LEFT|INPUT_RIGHT)) && menu_directory_page)
            return menu_directory_page(m, (movement & INPUT_LEFT) ? -1 : 1) ? MENU_MOVE : MENU_SILENT;
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
        if (movement & (INPUT_UP|INPUT_DOWN)) {
            m->mp_row = (m->mp_row + ((movement & INPUT_DOWN) ? 1 : rows - 1)) % rows;
            return MENU_MOVE;
        }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->mp_row == 0) {
            if (v && v->state == DB_LOADING) return MENU_SILENT;   /* #467: REFRESH is greyed while the list is fetched (menu_draw.c page_mp_browser): nothing to press */
            if (menu_net_join_busy && menu_net_join_busy()) return MENU_SILENT;   /* #484: greyed while a join is under way or closing */
            if (menu_directory_refresh) menu_directory_refresh(m);
            return MENU_ACCEPT;
        }
        return mp_browser_join(m, (unsigned)m->mp_row - 1, 0);
    }
    if (menu_mp_opt_page(m->page)) return mp_opt_update(m, input, movement, pressed, now);
    if (m->page == PAGE_MP_ONLINE) {   /* PLAY ONLINE (2026-11-30): CROSSPLAY ON / OFF (LEFT / RIGHT or A, remembered) and GO ONLINE */
        const int first = menu_mp_online_has_xplay() ? MP_ONLINE_XPLAY : MP_ONLINE_GO, rows = MP_ONLINE_GO + 1 - first;
        if (m->mp_online_row < first || m->mp_online_row > MP_ONLINE_GO) m->mp_online_row = (uint8_t)first;
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->mp_online_row = (uint8_t)(first + (m->mp_online_row - first + ((movement & INPUT_DOWN) ? 1 : rows - 1)) % rows); return MENU_MOVE; }
        if (m->mp_online_row == MP_ONLINE_XPLAY) {
            if (!(movement & (INPUT_LEFT|INPUT_RIGHT)) && !(pressed & INPUT_ACCEPT)) return MENU_SILENT;
            m->mp_crossplay ^= MENU_XPLAY_FIND; m->dirty = 1;
            return MENU_MOVE;
        }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        return mp_go_online(m);
    }
    if (m->page == PAGE_MP_BIG) {   /* a room past MP_BIG_ROOM players: PROCEED or BACK (B is BACK), the cursor starts on BACK */
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->mp_big_cur ^= 1u; return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        m->page = PAGE_MP_BROWSER;
        if (m->mp_big_cur == 0) return mp_browser_join(m, m->mp_big_row, 1);
        return MENU_BACK;
    }
    if (m->page == PAGE_MP_HUB) {   /* MULTIPLAYER (UI-13): OFFLINE (BOTS), FIND MATCH, LOCAL (LAN), HEAD-TO-HEAD (IP), CUSTOMISE, GAME OPTIONS; UP / DOWN wrapping, A opens (B: MAIN, above) */
        m->mp_hub_row = (uint8_t)menu_mp_hub_row_of(m->mp_hub_row);   /* FIND MATCH is hidden without Chupathingy: a stored row that is not shown reads as the first */
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->mp_hub_row = (uint8_t)menu_mp_hub_step(m->mp_hub_row, (movement & INPUT_DOWN) ? 1 : -1); return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        switch (m->mp_hub_row) {
        case MP_HUB_CUSTOM: m->page = PAGE_MP_CUSTOM; m->mp_custom_row = MP_CUSTOM_NAME; m->profile_edit = 0; break;   /* UI-09 */
        case MP_HUB_ONLINE: m->page = PAGE_MP_ONLINE; m->mp_online_row = menu_mp_online_has_xplay() ? MP_ONLINE_XPLAY : MP_ONLINE_GO; break;   /* PLAY ONLINE (2026-11-30): CROSSPLAY, GO ONLINE */
        case MP_HUB_OPTIONS: m->page = PAGE_MP_OPT; m->mp_opt_row = MPO_HUB_MODE; m->mp_opt_back = 0; break;   /* UI-12 */
        case MP_HUB_OFFLINE: m->mp_kind = MP_KIND_OFFLINE; if (m->mp_bots < 1) m->mp_bots = 3; m->page = PAGE_MP; m->mp_row = MP_ROW_TYPE; break;   /* bots 1..7: a saved 0 (LAN with nobody) comes back as the default 3 */
        case MP_HUB_H2H: m->mp_kind = MP_KIND_H2H; m->page = PAGE_MP_JOIN; m->mp_join_row = MP_JOIN_ADDRESS; m->mp_join_edit = 0; m->mp_join_listed = 0; break;
        default: m->mp_kind = MP_KIND_LAN; m->page = PAGE_MP_KIND; m->mp_kind_row = (uint8_t)menu_mp_kind_first(m); break;   /* LOCAL (LAN) */
        }
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_MP_KIND) {   /* FIND MATCH / LOCAL (LAN): CROSSPLAY (LEFT / RIGHT or A), JOIN, HOST; FIND MATCH's JOIN is the signed list, its HOST a listed match */
        const int kind_first = menu_mp_kind_first(m), kind_last = menu_mp_kind_last(m), kind_rows = kind_last + 1 - kind_first;
        if (m->mp_kind_row < kind_first) m->mp_kind_row = (uint8_t)kind_first;
        if (m->mp_kind_row > kind_last) m->mp_kind_row = (uint8_t)kind_last;   /* #483: CROSSPLAY PC took the HOST row away */
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->mp_kind_row = (uint8_t)(kind_first + (m->mp_kind_row - kind_first + ((movement & INPUT_DOWN) ? 1 : kind_rows - 1)) % kind_rows); return MENU_MOVE; }
        if (m->mp_kind_row == MP_KIND_XPLAY) {
            if (!(movement & (INPUT_LEFT|INPUT_RIGHT)) && !(pressed & INPUT_ACCEPT)) return MENU_SILENT;
            if (m->mp_kind == MP_KIND_FIND) {   /* CONSOLE LIST's ONLINE SETUP row (menu_mp_kind_first gives it in a console setup build only); FIND MATCH has no CROSSPLAY row any more */
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
                if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
                m->page = PAGE_MP_SETUP; if (menu_online_open) menu_online_open(m);
                return MENU_ACCEPT;
#else
                return MENU_SILENT;
#endif
            }
            mp_lan_xplay_step(m, (movement & INPUT_LEFT) ? -1 : 1);
            m->dirty = 1;
            return MENU_MOVE;
        }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if ((m->mp_kind == MP_KIND_FIND || (m->mp_kind == MP_KIND_LAN && !menu_mp_crossplay_on(m))) && m->mp_kind_row == MP_KIND_JOIN) {   /* the signed match list, or LOCAL (LAN)'s beacon list (F-DC-HOST-BBA-LIST); its first row refreshes, its second is DIRECT CONNECT */
            m->page = PAGE_MP_BROWSER; m->mp_row = 0; m->mp_start_wait = 0;
            if (menu_directory_refresh) menu_directory_refresh(m);
            return MENU_ACCEPT;
        }
        if (m->mp_kind_row == MP_KIND_JOIN) { m->page = PAGE_MP_JOIN; m->mp_join_row = MP_JOIN_ADDRESS; m->mp_join_edit = 0; m->mp_join_listed = 0; }   /* JOIN BY ADDRESS */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
        else if (menu_mp_crossplay_on(m)) { if (menu_net_host_refused) menu_net_host_refused(m, "pc_hosting"); return MENU_SILENT; }   /* PC hosting: not in this build (no HOST row; a stale press still logs why) */
#else /* POC-ONLY BASELINE */
        else if (m->mp_kind == MP_KIND_FIND && menu_mp_crossplay_on(m)) return MENU_SILENT;   /* PC hosting: not in this build */
#endif /* POC-ONLY END */
        else { m->page = PAGE_MP; m->mp_row = MP_ROW_TYPE; }
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_MP) {   /* SET UP MATCH: UP / DOWN the rows shown, LEFT / RIGHT the value, wrapping; A on START opens the lobby (B goes back, above) */
        mp_modem_host_rules(m);   /* every frame: the link may come up (or the line change) after the page opened */
        if (movement & (INPUT_UP|INPUT_DOWN)) {
            const int step = (movement & INPUT_DOWN) ? 1 : MP_ROWS - 1;
            do m->mp_row = (m->mp_row + step) % MP_ROWS; while (!mp_row_shown(m, m->mp_row));
            return MENU_MOVE;
        }
        const int locked = menu_mp_bots_locked(m);
        if (movement & (INPUT_LEFT|INPUT_RIGHT)) {
            const int r = (movement & INPUT_RIGHT) ? 1 : -1;
            switch (m->mp_row) {
            case MP_ROW_TYPE: if (menu_mp_modem_host(m)) return MENU_SILENT; do m->mp_type = mp_type_step(m->mp_type, r); while (!mp_type_on_map(m->mp_type, m->mp_map)); m->mp_score = menu_mp_score_default(m->mp_type); mpo_restore_all(); return MENU_MOVE;   /* a new type loads its own settings: the GAME OPTIONS choices go (CE) */   /* a new type: its own score */
            case MP_ROW_MAP: mp_map_step(m, r); return MENU_MOVE;
            case MP_ROW_XPLAY: mp_lan_xplay_step(m, r); m->dirty = 1; return MENU_MOVE;   /* the LOCAL (LAN) row's own value */
            case MP_ROW_BOTS:
                if (locked) return MENU_SILENT;
                if (menu_mp_offline(m)) m->mp_bots = 1 + (m->mp_bots - 1 + r + MENU_MP_BOTS_MAX) % MENU_MP_BOTS_MAX;   /* OFFLINE (BOTS): 1..7, never alone */
                else m->mp_bots = (menu_mp_net_bots(m) + r + MENU_MP_NET_BOTS_MAX + 1) % (MENU_MP_NET_BOTS_MAX + 1);   /* a network match: 0..6 (#532); a 7 kept from OFFLINE steps from 6 */
                return MENU_MOVE;
            case MP_ROW_TEAM: m->mp_team ^= 1; return MENU_MOVE;
            case MP_ROW_SCORE: if (menu_mp_modem_host(m)) return MENU_SILENT; { const int n = menu_mp_score_count(m->mp_type); m->mp_score = (m->mp_score + r + n) % n; return MENU_MOVE; }
            case MP_ROW_SKILL: if (locked) return MENU_SILENT; m->mp_skill = (m->mp_skill + r + MENU_MP_SKILLS) % MENU_MP_SKILLS; return MENU_MOVE;
            case MP_ROW_CAP: if (!mp_cap_row_live(m)) return MENU_SILENT; m->mp_cap = menu_mp_cap_step(m, r); return MENU_MOVE;
            case MP_ROW_LATE: if (menu_mp_late_locked(m)) return MENU_SILENT; m->mp_late = !m->mp_late; return MENU_MOVE;   /* on while bots play (#532) */
            case MP_ROW_MODEM: if (!mp_modem_row_live(m)) return MENU_SILENT; m->mp_allow_modem = !m->mp_allow_modem; return MENU_MOVE;
            case MP_ROW_VEHICLES: if (menu_mp_dialup_room(m)) return MENU_SILENT; mpo_vehicles_flip(m->mp_type); return MENU_MOVE;
            default: return MENU_SILENT;
            }
        }
#if defined(MP_SPECTATE) && MP_SPECTATE
        if ((pressed & (INPUT_ACCEPT | INPUT_DEFAULT)) && m->mp_row == MP_ROW_START)
            menu_mp_spectate = (pressed & INPUT_DEFAULT) && menu_mp_offline(m);
        if ((pressed & INPUT_DEFAULT) && menu_mp_spectate)
            pressed |= INPUT_ACCEPT;   /* Y starts the offline match as a spectator */
#endif
        if (mp_find_rules_held && !(input & INPUT_ACCEPT)) {   /* the press is let go */
            mp_find_rules_held = 0;
            mp_find_rules_row(m, "release");
        }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->mp_row == MP_ROW_XPLAY) { mp_lan_xplay_step(m, 1); m->dirty = 1; return MENU_MOVE; }
        if (m->mp_row == MP_ROW_OPTIONS) { m->page = PAGE_MP_OPT; m->mp_opt_row = MPO_HUB_MODE; m->mp_opt_back = 1; return MENU_ACCEPT; }   /* UI-12 */
        if (m->mp_row != MP_ROW_START || (menu_mp_crossplay(m) && !menu_mp_map_shared(m->mp_map))) return MENU_SILENT;   /* a map the other side lacks: nothing */
        if (menu_mp_offline(m)) {   /* OFFLINE (BOTS): the match with bots at once, no lobby and no link; a link kept from LOCAL (LAN) / HEAD-TO-HEAD closes first (menu_update starts it once down) */
            if (m->mp_net.busy) { if (menu_net_leave) menu_net_leave(); m->mp_start_wait = 1; return MENU_ACCEPT; }
            m->launch_level = 17; m->page = PAGE_MAIN;
            return MENU_ACCEPT;
        }
        const int net_ok = menu_mp_net_rules(m);
        if (m->mp_round_edit) {   /* F-MP-ROOM-RULES: DONE: the room's next round; guests follow */
            if (!net_ok || !menu_net_round_rules) return MENU_SILENT;
            if (menu_net_round_rules(m) == -2) return menu_mp_fail(m, MP_FAIL_ROOM_VEHICLES);   /* SET UP MATCH stays open */
            m->mp_round_edit = 0; m->mp_host_row = 0; m->mp_lobby_page = 0; m->page = PAGE_MP_HOST;
            return MENU_ACCEPT;
        }
        /* FIND MATCH with rules the listing cannot carry: the press is not refused. The serial row
         * says what was set, and the host goes on as if the rules were fine (the lobby refuses them
         * with its own reason on the HOST page). */
        const int find_rules_off = m->mp_kind == MP_KIND_FIND && !net_ok;
        if (find_rules_off) {
            mp_find_rules_row(m, "press");
            mp_find_rules_held = 1;
        }
        /* A listed match is refused with PC crossplay on or without the menu link. */
        if (m->mp_kind == MP_KIND_FIND && (menu_mp_crossplay_on(m) || !menu_net_host)) {
            if (menu_net_host_refused) menu_net_host_refused(m, menu_mp_crossplay_on(m) ? "pc_hosting" : "rules");
            return MENU_SILENT;
        }
        /* LOCAL (LAN) / HEAD-TO-HEAD (IP) with a setup the network match cannot carry (or a build
         * without the link): the match with bots at once. */
        if (!menu_net_host || (!net_ok && !find_rules_off)) {
            if (m->mp_net.busy) { if (menu_net_leave) menu_net_leave(); m->mp_start_wait = 1; return MENU_ACCEPT; }   /* the link closes first (its heap back before the load), then menu_update starts it */
            m->launch_level = 17; m->page = PAGE_MAIN;
            return MENU_ACCEPT;
        }
        const int result = menu_net_host(m);   /* FIND MATCH: 1 while the online setup is checked (the card on this row), then menu_net_tick opens the lobby */
        if (result < 0) {   /* #425: the last link still closes (a failed join): START waits for it (menu_update, wait 3) instead of a popup the player answers by pressing START again */
            if (m->mp_net.busy && !m->mp_start_wait) { m->mp_start_wait = 3; mp_host_wait_since = now; return MENU_ACCEPT; }
            return menu_mp_fail(m, MP_FAIL_CLOSING_HOST);
        }
        if (!result) { m->page = PAGE_MP_HOST; m->mp_start_wait = 0; }   /* the lobby: a dial takes about 30 s */
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_MP_CUSTOM) {   /* UI-09 CUSTOMISE: UP / DOWN the rows; A on NAME edits it, LEFT / RIGHT the COLOUR shade and SEX; A on DONE goes back */
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->mp_custom_row = (uint8_t)((m->mp_custom_row + ((movement & INPUT_DOWN) ? 1 : MP_CUSTOM_ROWS - 1)) % MP_CUSTOM_ROWS); return MENU_MOVE; }
        if (movement & (INPUT_LEFT|INPUT_RIGHT)) {
            const int r = (movement & INPUT_RIGHT) ? 1 : -1;
            if (m->mp_custom_row == MP_CUSTOM_COLOUR) { m->mp_armour = (uint8_t)((m->mp_armour & ~MENU_MP_ARMOUR_BITS) | (1 + (menu_mp_armour(m) + r + MENU_MP_ARMOURS) % MENU_MP_ARMOURS)); m->dirty = 1; return MENU_MOVE; }
            if (m->mp_custom_row == MP_CUSTOM_SEX) { m->mp_armour = (uint8_t)((m->mp_armour & MENU_MP_ARMOUR_BITS) | (menu_mp_female(m) ? MENU_MP_SEX_MALE : MENU_MP_SEX_FEMALE) << 6); m->dirty = 1; return MENU_MOVE; }   /* 11-05: any time, its own; the OUTPOST profile untouched */
            return MENU_SILENT;
        }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->mp_custom_row == MP_CUSTOM_NAME) { mp_name_edit_begin(m); m->profile_edit = 1; m->profile_pos = 0; return MENU_ACCEPT; }
        if (m->mp_custom_row != MP_CUSTOM_DONE) return MENU_SILENT;
        return mp_custom_leave(m);
    }
    if (m->page == PAGE_MP_HOST) {   /* the lobby's START: both READY, the network match; nobody joined on LOCAL (LAN) / HEAD-TO-HEAD (IP), the match with bots (the link closes first, then menu_update starts it) */
        const int rows = m->mp_net.round_room ? 3 : 2;   /* #487 LOBBY: START, CHANGE GAME (a room back from a match), LEAVE */
        if (m->mp_host_row >= rows) m->mp_host_row = (uint8_t)(rows - 1);
        if (menu_mp_lobby_page_turn(m, pressed)) return MENU_MOVE;
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->mp_host_row = (uint8_t)((m->mp_host_row + ((movement & INPUT_DOWN) ? 1 : rows - 1)) % rows); return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->mp_host_row == rows - 1) { if (menu_net_end) menu_net_end(); m->mp_start_wait = 0; m->mp_host_row = 0; m->mp_lobby_page = 0; m->page = PAGE_MP; return MENU_BACK; }   /* LEAVE: B's way out */
        if (m->mp_start_wait) return MENU_SILENT;
        if (m->mp_host_row) {   /* F-MP-ROOM-RULES: CHANGE GAME: SET UP MATCH, whose START reads DONE */
            m->mp_round_keep[0] = m->mp_type; m->mp_round_keep[1] = m->mp_map; m->mp_round_keep[2] = m->mp_bots; m->mp_round_keep[3] = m->mp_score; m->mp_round_keep[4] = m->mp_late;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
            dce_memcpy(menu_mp_opt_keep, menu_mp_opt_store, sizeof menu_mp_opt_keep);
#endif
            m->mp_round_edit = 1; m->page = PAGE_MP; m->mp_row = MP_ROW_TYPE;
            return MENU_ACCEPT;
        }
        if (menu_net_start && menu_net_start()) return MENU_ACCEPT;
        if (m->mp_kind == MP_KIND_FIND || m->mp_net.status == NET_PLAY_JOINED || m->mp_net.status == NET_PLAY_PEER_QUIET || menu_mp_crossplay(m) || !menu_mp_net_bots(m)) return MENU_SILENT;   /* the link cannot carry the match: alone with bots, never alone with none (#531), not with PC CROSSPLAY */
        if (menu_net_leave) menu_net_leave();
        m->mp_start_wait = 1;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_MP_JOIN && (m->mp_net.status == NET_PLAY_JOINED || m->mp_net.status == NET_PLAY_PEER_QUIET)) {   /* the LOBBY (#487, F-LOBBY16): a DC-hosted room has READY <-> NOT READY and LEAVE, a PC host's (native, no ready on its wire) LEAVE only; B is LEAVE too */
        const int rows = menu_mp_lobby_guest_rows(m);
        if (m->mp_host_row >= rows) m->mp_host_row = (uint8_t)(rows - 1);
        if (menu_mp_lobby_page_turn(m, pressed)) return MENU_MOVE;
        if (rows > 1 && (movement & (INPUT_UP|INPUT_DOWN))) { m->mp_host_row = (uint8_t)((m->mp_host_row + ((movement & INPUT_DOWN) ? 1 : rows - 1)) % rows); return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (rows > 1 && m->mp_host_row == 0) {   /* the toggle: faint (refused) until this console's own file check is done */
            if (menu_mp_crossplay_on(m)) {   /* C10/L7: a PC player host's START SOONER, faint until pressable; each press asks once */
                if (!(m->mp_net.can_start & 2) || !menu_net_start_sooner || !menu_net_start_sooner()) return MENU_SILENT;
                return MENU_ACCEPT;
            }
            if (!menu_net_ready_toggle || !menu_net_ready_toggle(m)) return MENU_SILENT;
            m->dirty = 1;
            return MENU_ACCEPT;
        }
        m->mp_host_row = 0; m->mp_lobby_page = 0;
        if (menu_net_end) menu_net_end();
        mp_return_to_list(m);   /* a room left: the list it came from */
        return MENU_BACK;
    }
    if (m->page == PAGE_MP_JOIN && m->mp_join_listed) return MENU_SILENT;   /* the row already asked; BACK to the list to try again */
    if (m->page == PAGE_MP_JOIN) {   /* ADDRESS, PORT, JOIN: UP / DOWN, wrapping; A on a field edits it, A on JOIN asks the host */
        const int rows = menu_mp_join_rows(m);
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->mp_join_row = (uint8_t)((m->mp_join_row + ((movement & INPUT_DOWN) ? 1 : rows - 1)) % rows); return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->mp_join_row == MP_JOIN_HOST) { if (menu_net_end) menu_net_end(); m->page = PAGE_MP; m->mp_row = MP_ROW_TYPE; return MENU_ACCEPT; }   /* HEAD-TO-HEAD (IP): SET UP MATCH */
        if (m->mp_join_row != MP_JOIN_GO) { m->mp_join_edit = 1; m->mp_join_pos = m->mp_join_row == MP_JOIN_PORT ? MENU_MP_JOIN_ADDR : 0; return MENU_ACCEPT; }
        if (!menu_net_join) return MENU_SILENT;
        if (!menu_mp_join_ip(m)) return menu_mp_fail(m, MP_FAIL_ADDRESS);   /* the card also says to set the address */
        if (!menu_mp_join_port(m)) return menu_mp_fail(m, MP_FAIL_PORT);
        if (menu_net_join(m) == 0) return MENU_ACCEPT;
        /* -1: F-NET-STARTING-REFUSAL: a held link still dialling says so; the closing words are for a link really closing */
        return menu_mp_fail(m, menu_net_connecting && menu_net_connecting() ? MP_FAIL_STILL_CONNECTING : MP_FAIL_CLOSING_JOIN);
    }
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    if (m->page == PAGE_MP_SETUP) {   /* ONLINE SETUP: the one row is the card's action */
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (menu_online_act) menu_online_act(m);
        return MENU_ACCEPT;
    }
#endif
    if (m->page == PAGE_MP_LEAVE) {   /* STAY CONNECTED / DISCONNECT */
        if (movement & (INPUT_UP|INPUT_DOWN)) { m->mp_leave_row ^= 1u; return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->mp_leave_row == MP_LEAVE_DISCONNECT) {
            if (menu_net_joining && menu_net_joining()) return MENU_SILENT;   /* #484: greyed while a join is under way (B on the JOIN page cancels it) */
            if (menu_net_leave) menu_net_leave();
#if DCE_OPENCE
            if (m->mp_native && m->mp_net.busy) m->mp_start_wait = 2;
            else
#endif
            m->page = PAGE_MAIN;
        }
        else m->page = PAGE_MP_HUB;
        return MENU_ACCEPT;
    }
#endif
    if (m->page == PAGE_VMU) {
        m->vmu_row = clamp(m->vmu_row, 0, VMU_ROWS - 1);
        if (movement & (INPUT_UP|INPUT_DOWN)) {
            m->vmu_row = (m->vmu_row + ((movement & INPUT_DOWN) ? 1 : VMU_ROWS - 1)) % VMU_ROWS;
            return MENU_MOVE;
        }
        if (m->vmu_row == VMU_SLOTS) {
            if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
            vmu_screens_defaults(m->vmu_screen);
            m->vmu_spare = VMU_SPARE_CHOSEN;
            return MENU_ACCEPT;
        }
        if (!(pressed & INPUT_ACCEPT) && !(movement & (INPUT_LEFT|INPUT_RIGHT))) return MENU_SILENT;
        /* the next offered screen, wrapping (LEFT steps back); the other VMU keeps its own; a pick is never migrated */
        vmu_screen_step(m->vmu_screen, m->vmu_row, (movement & INPUT_LEFT) != 0);
        m->vmu_spare = VMU_SPARE_CHOSEN;
        return MENU_ACCEPT;
    }
    if (m->page != PAGE_MAIN && m->page != PAGE_SETTINGS && m->page != PAGE_CONTROLS && m->page != PAGE_VIDEO && m->page != PAGE_DEBUG && m->page != PAGE_AUDIO && m->page != PAGE_CONSOLE) {   /* campaign, credits, guide: A leaves */
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->page == PAGE_CAMPAIGN) m->launch_level = 1;
        m->page = m->page == PAGE_GUIDE ? PAGE_CONTROLS : PAGE_MAIN;
        return MENU_BACK;
    }
    if (m->page == PAGE_SETTINGS) m->settings_row = clamp(m->settings_row, 0, menu_settings_rows(m) - 1);   /* a run lists fewer rows */
    int *row = m->page == PAGE_MAIN ? &m->main_row : m->page == PAGE_SETTINGS ? &m->settings_row :
               m->page == PAGE_VIDEO || m->page == PAGE_DEBUG ? &m->video_row : m->page == PAGE_AUDIO ? &m->audio_row : m->page == PAGE_CONSOLE ? &m->console_row : &m->controls_row;
    if (movement & (INPUT_UP|INPUT_DOWN)) {
        int rows = m->page == PAGE_CONTROLS ? CONTROLS_ROWS : m->page == PAGE_VIDEO || m->page == PAGE_DEBUG ? video_tab_row_count[m->video_tab] :
                   m->page == PAGE_MAIN ? menu_main_rows(m) : m->page == PAGE_AUDIO ? AUDIO_ROWS : m->page == PAGE_CONSOLE ? CONSOLE_ROWS : menu_settings_rows(m);
        const int wrapped_up = !(movement & INPUT_DOWN) && *row == 0;
        *row = (*row + ((movement & INPUT_DOWN) ? 1 : rows - 1)) % rows;
        if (wrapped_up && m->page == PAGE_SETTINGS && menu_settings_row_id(m, *row) == SROW_DEFAULTS) (*row)--;   /* a wrap never lands on RESTORE ALL DEFAULTS */
        return MENU_MOVE;
    }
    if (m->page == PAGE_MAIN) {
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        const int id = menu_main_id(m, *row);   /* a row of the list shown now (a running campaign hides the modes) */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (id == MAIN_MULTIPLAYER) {   /* MULTIPLAYER (F15, DEPARTURE: offline, bots): its setup page, then main.c runs level_multiplayer; not over a campaign in progress (hidden there, main_hidden) */
            if (m->campaign_active) return MENU_SILENT;
            map_mp_scan();   /* #589: which Map Pack maps this disc carries (9 stats, here only) */
            if (!map_mp_installed(m->mp_map)) m->mp_map = MAP_MP_DEFAULT;
            m->page = PAGE_MP_HUB;   /* UI-13: the row left last time (FIND MATCH the first) */
            return MENU_ACCEPT;
        }
#if defined(DCE_MP_FF) && DCE_MP_FF   /* FF-NET S0 (PARITYTEST MP images only, mk/mp.mk MP_FF): FIREFIGHT runs in this ELF, solo; CAMPAIGN still hops */
        if (id == MAIN_CAMPAIGN && !m->campaign_active) {
            m->launch_level = 19;
            return MENU_ACCEPT;
        }
#else
        if ((id == MAIN_CAMPAIGN || id == MAIN_FIREFIGHT) && !m->campaign_active) {   /* F15.exec R1: the campaign half runs in the campaign ELF; main.c hops to HALO.BIN (exec_hop.h) */
            m->launch_level = 19;
            return MENU_ACCEPT;
        }
#endif
#else
        if (id == MAIN_MULTIPLAYER) {   /* F15.exec: main.c hops to the MP ELF (exec_hop.h: INSERT DISC 3 on a release disc, at once on the single image of both); hidden over a campaign in progress */
            if (m->campaign_active) return MENU_SILENT;
            m->launch_level = 19;
            return MENU_ACCEPT;
        }
#endif
        if (id == MAIN_EXTRAS) {   /* ONI DATABASE, DISCOGRAPHY, THEATRE: menu level only, as the three were (not over a campaign in progress: main_hidden) */
            if (m->campaign_active) return MENU_SILENT;
            m->page = PAGE_EXTRAS;
            m->extras_row = EXTRAS_ONI;
            return MENU_ACCEPT;
        }
        if (FIREFIGHT_MODE && id == MAIN_FIREFIGHT) {   /* FIREFIGHT (DEPARTURE, not OpenCE): its start page (FIGHT, START), then main.c runs level_firefight; not over a campaign in progress (it would drop that map's tables) */
            if (m->campaign_active) return MENU_SILENT;
#if defined(DCE_MP_FF) && DCE_MP_FF
            m->page = PAGE_FIREFIGHT;   /* FF-NET S0: the free-play page straight away, no OUTPOST hub in the MP ELF */
#else
            m->page = !OUTPOST_RELEASE ? PAGE_FIREFIGHT : (m->op.flags & OPS_F_PROFILE) ? (m->train_new ? PAGE_OP_FIELDOPS : PAGE_OUTPOST) : PAGE_OP_PROFILE;   /* OUTPOST: the hub (STORY is separate from FIREFIGHT), your Spartan first on the first visit; without it FIREFIGHT as before; a VMU merge at start shows its FIELD OPS report first */
#endif
            m->op_row = 0;
            m->profile_row = 0;
            m->profile_edit = 0;
            m->ff_row = 0;
            for (int k = 0; k < MENU_FF_SIDES && !menu_ff_side_ok(m, m->ff_side); k++) m->ff_side = (m->ff_side + 1) % MENU_FF_SIDES;   /* the first side this disc can host */
            menu_ff_arena_fit(m);   /* an arena this side's host offers */
            return MENU_ACCEPT;
        }
        if (id == MAIN_CREDITS && !m->campaign_active) {   /* CREDITS: the full roll (main.c level_credits); with a campaign in memory the short page, as DREAMCAST MAGIC cannot drop its tables */
            m->launch_level = 7;
            return MENU_ACCEPT;
        }
        /* CAMPAIGN (2026-10-29 ruling, players got confused by the flat idle list): a save and no game running offers CONTINUE or LEVEL SELECT first;
         * with no save, straight to LEVEL SELECT as before (one less click, nothing to continue); a game running still goes straight to the pause-style page. */
        m->page = id == MAIN_CAMPAIGN ? (!m->campaign_active && m->save_present ? PAGE_CAMPAIGN_START : PAGE_CAMPAIGN) :
                  id == MAIN_SETTINGS ? PAGE_SETTINGS : PAGE_MAIN;   /* (CREDITS never gets here: it is hidden over a campaign and launches the real roll from the title) */
        if (m->page == PAGE_CAMPAIGN_START) m->campaign_row = 0;   /* CONTINUE is the default selection (a save exists) */
        return MENU_ACCEPT;
    }
    int accept = (pressed & INPUT_ACCEPT) != 0;
    int horizontal = (movement & (INPUT_LEFT|INPUT_RIGHT)) != 0;
    if (!accept && !horizontal) return MENU_SILENT;
    if (m->page == PAGE_VIDEO || m->page == PAGE_DEBUG) {
        if (menu_match_video_locked(video_tab_rows[m->video_tab][*row]))
            return MENU_SILENT;
        if (menu_dbg_row_locked(video_tab_rows[m->video_tab][*row])) return MENU_SILENT;   /* a match: debug information only */
        if (menu_fx_row_forced(video_tab_rows[m->video_tab][*row])) return MENU_SILENT;   /* #354: the rows a match / FIREFIGHT ignores */
        if (menu_pause_locked(m, video_tab_rows[m->video_tab][*row])) return MENU_SILENT;   /* 2026-11-23: the rows that need a load wait for the main menu */
        switch (video_tab_rows[m->video_tab][*row]) {   /* the row's id (menu.h video_row_id_t), whichever tab it is on */
            case VROW_QUALITY: {   /* preset: LEFT/RIGHT step and stop at the ends, A cycles and wraps; from CUSTOM either way gives Balanced */
                int current = video_preset_match(&m->video, VIDEO_MATCH_RUNNING(m)), next;
                if (current == VIDEO_PRESET_CUSTOM) next = VIDEO_PRESET_DEFAULT;
                else {
                    next = current + ((movement & INPUT_LEFT) ? -1 : 1);
                    if (next < 0 || next >= VIDEO_PRESETS) {
                        if (!accept || horizontal) return MENU_SILENT;
                        next = 0;
                    }
                }
                video_t pending = m->video;
                video_apply_preset(&pending, next);
                if (m->video.res_index == VIDEO_RES_WIDE) {   /* 768x480 stays */
                    pending.res_index = VIDEO_RES_WIDE;
                    video_wide_fix(&pending);
                }
                video_request(m, &pending);
                break;
            }
            case VROW_WIDESCREEN: {   /* SCREEN SHAPE: 4:3, 16:10, 16:9 (768x480 offers the last two); LEFT/RIGHT stop at the ends, A cycles */
                const int first = video_shape_first(&m->video);
                int shape = m->video.widescreen;
                if (shape < first) shape = first;
                int pos = shape - first, count = VIDEO_SHAPE_COUNT - first;
                if (!step_option(&pos, count, movement, accept)) return MENU_SILENT;
                m->video.widescreen = first + pos;
                break;
            }
            case VROW_RESOLUTION: {
                if (!horizontal || m->campaign_active || video_res_locked(&m->video)) return MENU_SILENT;   /* locked in a running game, greyed with REC ROOM (#199): no key does anything */
                int index = m->video.res_index + ((movement & INPUT_RIGHT) ? 1 : -1);
                if (index < 0 || index >= VIDEO_RES_COUNT) return MENU_SILENT;
                if (index == VIDEO_RES_WIDE) { m->wide_test = 1; return MENU_ACCEPT; }   /* main.c runs the live test; the value waits for its ACCEPT */
                video_t pending = m->video;
                pending.res_index = index;
                video_request(m, &pending);
                break;
            }
            case VROW_CAMPAIGN_FOV: {
                int index = m->video.campaign_fov - VIDEO_FOV_MIN;
                if (!step_option(&index, VIDEO_FOV_MAX - VIDEO_FOV_MIN + 1, movement, accept)) return MENU_SILENT;
                m->video.campaign_fov = VIDEO_FOV_MIN + index;
                break;
            }
            case VROW_FRAME_RATE:   /* 30 CAP / UNCAPPED: applies at once, also from the pause menu (level.c video_apply_options) */
                if (!step_option(&m->video.frame_rate, VIDEO_FPS_COUNT, movement, accept)) return MENU_SILENT;
                break;
            case VROW_EYE_ADAPT: break;   /* #218: no row any more (2026-11-20); the id stays, nothing to step */
            case VROW_BRIGHTNESS: case VROW_CONTRAST: break;   /* #510: no rows any more (2026-12-05); the ids stay, nothing to step */
            case VROW_HUD_MARGIN: {
                if (!horizontal && !accept) return MENU_SILENT;
                int margin = m->video.hud_margin + ((movement & INPUT_LEFT) ? -1 : 1);
                if (margin < 0 || margin > HUD_MARGIN_MAX) { if (!accept) return MENU_SILENT; margin = margin < 0 ? HUD_MARGIN_MAX : 0; }
                m->video.hud_margin = margin;
                break;
            }
            case VROW_HUD_SIZE: {   /* HUD SIZE: as HUD MARGIN (LEFT / RIGHT stop, A wraps); applies at once, also from the pause menu (level.c video_apply_options) */
                if (!horizontal && !accept) return MENU_SILENT;
                int size = m->video.hud_size + ((movement & INPUT_LEFT) ? -1 : 1);
                if (size < 0 || size > HUD_SIZE_MAX) { if (!accept) return MENU_SILENT; size = size < 0 ? HUD_SIZE_MAX : 0; }
                m->video.hud_size = size;
                break;
            }
            case VROW_FILTER: {   /* #155: OFF, CRT (FLATSCREEN), AERIALS, REC ROOM (#199); LEFT / RIGHT stop at the ends, A wraps (as HUD MARGIN); no preset sets it */
                if (!horizontal && !accept) return MENU_SILENT;
                int filter = m->video.crt_filter + ((movement & INPUT_LEFT) ? -1 : 1);
                if (filter < 0 || filter >= VIDEO_CRT_COUNT) { if (!accept) return MENU_SILENT; filter = filter < 0 ? VIDEO_CRT_COUNT - 1 : 0; }
                m->video.crt_filter = filter;
                if (filter == VIDEO_CRT_TV || filter == VIDEO_CRT_GRAMPA) { m->filter_pop = (uint8_t)filter; m->filter_pop_at = now; }   /* #199: what changes, once per landing */
                break;
            }
            case VROW_DEFAULTS:   /* every video option, on every tab */
                if (!accept) return MENU_SILENT;
                video_restore(m);
                break;
            case VROW_DRAW_DISTANCE: {   /* 30..100 %, DYNAMIC, DYNAMIC (STRONG): step the menu position, store the value */
                int pos = video_draw_pos(m->video.draw_distance);
                if (!step_option(&pos, VIDEO_DRAW_VALUES, movement, accept)) return MENU_SILENT;
                m->video.draw_distance = video_draw_at(pos);
                break;
            }
            case VROW_DETAIL_DISTANCE:
                if (!step_option(&m->video.detail_distance, VIDEO_DETAIL_DISTANCE_COUNT, movement, accept)) return MENU_SILENT;
                break;
            case VROW_OBJECT_DISTANCE:
                if (!step_option(&m->video.object_distance, VIDEO_OBJECT_DISTANCE_COUNT, movement, accept)) return MENU_SILENT;
                break;
            case VROW_OBJECT_DETAIL: {   /* in video_object_order: step the position, store the value */
                int pos = video_object_pos(&m->video);
                if (!step_option(&pos, VIDEO_OBJECT_MENU, movement, accept)) return MENU_SILENT;
                m->video.object_detail = video_object_order[pos];
                break;
            }
            case VROW_CUTSCENE_DETAIL:
                if (!step_option(&m->video.cutscene_detail, VIDEO_DETAIL_LEVELS, movement, accept)) return MENU_SILENT;
                break;
            case VROW_OBJECT_LIGHTING: {   /* in video_lighting_order: step the position, store the value */
                int pos = video_lighting_pos(&m->video);
                if (!step_option(&pos, VIDEO_LIGHTING_MENU, movement, accept)) return MENU_SILENT;
                m->video.object_lighting = video_lighting_order[pos];
                break;
            }
            case VROW_OBJECT_SHADOWS:
                {   /* the offered values in cost order (video_shadow_order): step the position, store the value; a deprecated one steps from its replacement */
                    int pos = video_shadow_pos(&m->video), tries = 0;
                    do { if (!step_option(&pos, VIDEO_SHADOW_MENU, movement, accept)) return MENU_SILENT; } while (menu_shadow_blocked(m, video_shadow_order[pos]) && ++tries < VIDEO_SHADOW_MENU);   /* a running game steps past the values that need a load */
                    if (menu_shadow_blocked(m, video_shadow_order[pos])) return MENU_SILENT;
                    m->video.object_shadows = video_shadow_order[pos];
                }
                break;
            case VROW_FAR_PROPS: m->video.far_props ^= 1; break;

            case VROW_WEAPON_SHAKE: m->weapon_shake ^= 1; break;   /* #173 / #197: ON / OFF, LEFT / RIGHT or A; the same saved byte as on CONTROLS before */
            case VROW_AGE: {   /* LEFT / RIGHT repeat one step; A toggles OFF / the default. */
                if (horizontal) {
                    const int step = 1;
                    const int next = clamp(m->video.age + ((movement & INPUT_LEFT) ? -step : step), 0, VIDEO_AGE_MAX);
                    if (next == m->video.age) return MENU_SILENT;
                    m->video.age = next;
                } else m->video.age = m->video.age ? VIDEO_AGE_OFF : VIDEO_AGE_DEFAULT;
                break;
            }
#if SHADERS_TEST
            case VROW_SHADER_FORCE_DETAIL:
                if (!step_option(&m->video.shader_force_detail, VIDEO_FORCE_DETAIL_VALUES, movement, accept)) return MENU_SILENT;
                break;
            case VROW_SHADER_DETAIL_FADE:
                if (!step_option(&m->video.shader_detail_fade, 2, movement, accept)) return MENU_SILENT;
                break;
#endif
            case VROW_WALL_REFLECTIONS:
                {   /* the five values in cost order (video_wall_order): step the position, store the value */
                    int pos = video_wall_pos(&m->video);
                    if (!step_option(&pos, VIDEO_WALL_COUNT, movement, accept)) return MENU_SILENT;
                    m->video.reflection_environment = video_wall_order[pos];
                }
                break;
            case VROW_REFLECTION_DISTANCE:
                if (!step_option(&m->video.reflection_distance, VIDEO_REFLECTION_DISTANCE_COUNT, movement, accept)) return MENU_SILENT;
                break;
            case VROW_VEHICLE_REFLECTIONS:
                if (!step_option(&m->video.reflection_vehicles, VIDEO_REFL_LEVELS, movement, accept)) return MENU_SILENT;
                break;
            case VROW_ARMOUR_REFLECTIONS:
                if (!step_option(&m->video.reflection_armour, VIDEO_REFL_LEVELS, movement, accept)) return MENU_SILENT;
                break;
            case VROW_PARTICLES:
                if (!step_option(&m->video.particles, VIDEO_PARTICLE_COUNT, movement, accept)) return MENU_SILENT;
                break;
            case VROW_VEHICLE_PARTICLES:
                if (!step_option(&m->video.vehicle_particles, VIDEO_VEHICLE_PARTICLE_COUNT, movement, accept)) return MENU_SILENT;
                break;
            case VROW_FLASHLIGHT: m->video.flash_objects ^= 1; break;
            case VROW_FLASH_CORE: case VROW_FLASH_EDGE: case VROW_FLASH_REACH: case VROW_FLASH_AMBER: case VROW_FLASH_POWER: case VROW_LAMP_FILL: case VROW_LAMP_SWEEP: {   /* F-FLASH-TUNE (and the two lamp rows): LEFT / RIGHT step, A does nothing; applies at once (level.c video_apply_options) */
                const int r = (int)video_tab_rows[m->video_tab][*row] - VROW_FLASH_CORE;
                if (!menu_dev_image || accept || !flt_move(&m->video.flash_tune[r], r, (movement & INPUT_LEFT) ? -1 : 1)) return MENU_SILENT;
                break;
            }
            case VROW_DEBUG_ENEMY_CAP:   /* #265: LEFT / RIGHT step, A does nothing; applies at once (level.c actor_veil_frame reads it each frame), never saved */
                if (!menu_dev_image || accept || !step_option(&menu_enemy_cap, MENU_ENEMY_CAP_STEPS, movement, 0)) return MENU_SILENT;
                break;
            case VROW_DEBUG_ENEMY_FADE:
                if (!menu_dev_image || accept || !step_option(&menu_enemy_fade, MENU_ENEMY_FADE_STEPS, movement, 0)) return MENU_SILENT;
                break;
            case VROW_DEBUG_AI_MOVE_HZ:   /* #441: LEFT / RIGHT step 1 Hz, A does nothing; applies at once (level.c actor_veil_frame), never saved */
                if (!menu_dev_image || accept || !step_option(&menu_ai_move_hz, MENU_AI_HZ_STEPS, movement, 0)) return MENU_SILENT;
                break;
            case VROW_FLASH_CARVE_START:   /* #293: LEFT / RIGHT step, A does nothing; applies at once (level.c video_apply_options), never saved */
                if (!menu_dev_image || accept || !step_option(&menu_carve_start, MENU_CARVE_START_STEPS, movement, 0)) return MENU_SILENT;
                break;
            case VROW_FLASH_CARVE_END:
                if (!menu_dev_image || accept || !step_option(&menu_carve_end, MENU_CARVE_END_STEPS, movement, 0)) return MENU_SILENT;
                break;
            case VROW_TOOL_LOOK_DIAG: {   /* #266 b3: LEFT / RIGHT step 0 .. 100 %, A does nothing; applies at once (level.c video_apply_options), never saved */
                const int to = m->video.look_diag + ((movement & INPUT_LEFT) ? -1 : 1);
                if (!menu_dev_image || accept || to < -2 || to > 2) return MENU_SILENT;
                m->video.look_diag = (int8_t)to;
                break;
            }
            case VROW_TOOL_DETAIL_DEPTH: {   /* #460: LEFT / RIGHT step NORMAL .. ALWAYS, A does nothing; applies at once (level.c video_apply_options), never saved */
                const int to = m->video.detail_depth + ((movement & INPUT_LEFT) ? -1 : 1);
                if (!menu_dev_image || accept || to < 0 || to > 4) return MENU_SILENT;
                m->video.detail_depth = (uint8_t)to;
                break;
            }
#if PVR_FX_SUBSET
            case VROW_BLOOM_ON: case VROW_GODRAYS_ON: case VROW_DIFFRACTION: case VROW_NORMAL_MAPS: {   /* 2026-11-12: the player's On / Off rows (CAMERA VIGNETTE and GRAIN, EFFECTS BLOOM and GODRAYS); 2026-11-20: DIFFRACTION and NORMAL MAPS; LEFT / RIGHT / A flip, applies at once (level.c video_apply_options), NORMAL MAPS at the next load up */
                const video_row_id_t tid = video_tab_rows[m->video_tab][*row];
                if (tid == VROW_BLOOM_ON) m->video.fx_bloom_on = m->video.fx_bloom_on != 1;
                else if (tid == VROW_GODRAYS_ON) { m->video.fx_rays_on = m->video.fx_rays_on != 1; m->video.fx_diffraction = m->video.fx_rays_on; }   /* 2026-11-20: GODRAYS ON turns DIFFRACTION on (the player may turn it off); GODRAYS OFF greys it and sets it OFF */
                else if (tid == VROW_DIFFRACTION) { if (m->video.fx_rays_on == 1) m->video.fx_diffraction = m->video.fx_diffraction != 1; }   /* greyed with GODRAYS off (menu_draw locked): no change */
                else m->video.fx_normal = m->video.fx_normal != 1;
                break;
            }
            case VROW_FX_GRAIN:   /* FILM GRAIN: LEFT / RIGHT / A flip, applies at once */
                m->video.fx_grain = m->video.fx_grain != 1;
                break;
#endif
#if PVR_FX_LIVE
            case VROW_FX_BLOOM: case VROW_FX_RAYS: case VROW_FX_SHAFTS: {   /* #303: LEFT / RIGHT step, A steps up and wraps; applies at once (level.c video_apply_options), never saved */
                const video_row_id_t fid = video_tab_rows[m->video_tab][*row];
                uint8_t *f = fid == VROW_FX_BLOOM ? &m->video.fx_bloom : fid == VROW_FX_RAYS ? &m->video.fx_rays : &m->video.fx_shafts;
                const int n = fid == VROW_FX_BLOOM ? SH4DER_FX_BLOOM_STEPS : fid == VROW_FX_RAYS ? SH4DER_FX_RAYS_STEPS : SH4DER_FX_SHAFTS_STEPS;
                if (!menu_dev_image) return MENU_SILENT;
                const int to = accept ? (*f + 1) % n : *f + ((movement & INPUT_LEFT) ? -1 : 1);
                if (to < 0 || to >= n) return MENU_SILENT;
                *f = (uint8_t)to;
                break;
            }
            case VROW_FX_BOX:   /* #132: OFF, then the size 0.30 .. 1.00 of the screen, the first RIGHT / A lands on her box (0.65), LEFT / RIGHT step, A wraps; applies at once, never saved */
                if (!menu_dev_image) return MENU_SILENT;
                {
                    const int from = m->video.fx_box;
                    const int to = accept ? (from + 1) % SH4DER_FX_BOX_STEPS : from + ((movement & INPUT_LEFT) ? -1 : 1);
                    if (to < 0 || to >= SH4DER_FX_BOX_STEPS) return MENU_SILENT;
                    m->video.fx_box = (uint8_t)(from == 0 && to == 1 ? SH4DER_FX_BOX_DEFAULT_ON : to);
                }
                break;
            case VROW_FX_EDGE:   /* #132: HARD (the tile edge), then a soft edge 0.05 .. 0.30 of the box; the first RIGHT / A lands on 0.10; applies at once, never saved */
                if (!menu_dev_image) return MENU_SILENT;
                {
                    const int from = m->video.fx_edge;
                    const int to = accept ? (from + 1) % SH4DER_FX_EDGE_STEPS : from + ((movement & INPUT_LEFT) ? -1 : 1);
                    if (to < 0 || to >= SH4DER_FX_EDGE_STEPS) return MENU_SILENT;
                    m->video.fx_edge = (uint8_t)(from == 0 && to == 1 ? SH4DER_FX_EDGE_DEFAULT_ON : to);
                }
                break;
            case VROW_FX_COPIES: case VROW_FX_HALO: {   /* #132: a count, RIGHT = more, A steps up and wraps; stored inverted (0 = the old 6 copies / 3 passes) */
                const int copies = video_tab_rows[m->video_tab][*row] == VROW_FX_COPIES;
                uint8_t *f = copies ? &m->video.fx_copies : &m->video.fx_halo;
                const int n = copies ? SH4DER_FX_COPIES_STEPS : SH4DER_FX_HALO_STEPS;
                if (!menu_dev_image) return MENU_SILENT;
                const int at = n - 1 - *f;
                const int to = accept ? (at + 1) % n : at + ((movement & INPUT_LEFT) ? -1 : 1);
                if (to < 0 || to >= n) return MENU_SILENT;
                *f = (uint8_t)(n - 1 - to);
                break;
            }
            case VROW_FX_CURVE:   /* #303: STRAIGHT / SQUARED */
                if (!menu_dev_image) return MENU_SILENT;
                m->video.fx_curve = !m->video.fx_curve;
                break;
            case VROW_FX_READ:   /* #303: 2 READS / 1 READ a glow cell */
                if (!menu_dev_image) return MENU_SILENT;
                m->video.fx_read = !m->video.fx_read;
                break;
            case VROW_NM_RANGE: case VROW_NM_AREA: case VROW_NM_FADE: {   /* F-NM-DEBUG-ROWS: LEFT / RIGHT step, A steps and wraps; level.c nm_frame reads it every frame, never saved */
                const video_row_id_t nid = video_tab_rows[m->video_tab][*row];
                int *const nv = nid == VROW_NM_RANGE ? &menu_nm_range : nid == VROW_NM_AREA ? &menu_nm_area : &menu_nm_fade;
                const int nn = nid == VROW_NM_RANGE ? MENU_NM_RANGE_STEPS : nid == VROW_NM_AREA ? MENU_NM_AREA_STEPS : MENU_NM_FADE_STEPS;
                if (!menu_dev_image) return MENU_SILENT;
                const int nto = accept ? (*nv + 1) % nn : *nv + ((movement & INPUT_LEFT) ? -1 : 1);
                if (nto < 0 || nto >= nn) return MENU_SILENT;
                *nv = nto;
                break;
            }
            case VROW_NM_LOAD:   /* read only */
                return MENU_SILENT;
#if TORCH_C_DEBUG
            case VROW_NM_MULTI:   /* F-TORCH-C-DEBUG: LEFT / RIGHT / A flip; level.c reads it at the next load, never saved */
                if (!menu_dev_image) return MENU_SILENT;
                {   /* OFF, BEST 2 (the default); A steps and wraps */
                    int to = accept ? (menu_nm_multi + 1) % MENU_NM_MULTI_STEPS : menu_nm_multi + ((movement & INPUT_LEFT) ? -1 : 1);
                    if (to < 0 || to >= MENU_NM_MULTI_STEPS) return MENU_SILENT;
                    menu_nm_multi = to;
                }
                break;
#endif
            case VROW_FX_VIG_MESH: break;   /* #511: no row any more (2026-12-05); the id stays, nothing to step */
            case VROW_FX_MIP: {   /* #512: LEFT / RIGHT step, A steps and wraps; applies at once (level.c video_apply_options), never saved */
                if (!menu_dev_image) return MENU_SILENT;
                const int to = accept ? (menu_mip_debug + 1) % MENU_MIP_DEBUG_STEPS : menu_mip_debug + ((movement & INPUT_LEFT) ? -1 : 1);
                if (to < 0 || to >= MENU_MIP_DEBUG_STEPS) return MENU_SILENT;
                menu_mip_debug = to;
                break;
            }
            case VROW_FX_FOG_COLOUR: case VROW_FX_FOG_DIST: {   /* #312: LEFT / RIGHT step, A steps and wraps; applies at once (level.c video_apply_options), never saved */
                const int colour = video_tab_rows[m->video_tab][*row] == VROW_FX_FOG_COLOUR;
                uint8_t *f = colour ? &m->video.fx_fog_colour : &m->video.fx_fog_dist;
                const int n = colour ? MENU_FOG_COLOUR_STEPS : MENU_FOG_DIST_STEPS;
                if (!menu_dev_image) return MENU_SILENT;
                const int to = accept ? (*f + 1) % n : *f + ((movement & INPUT_LEFT) ? -1 : 1);
                if (to < 0 || to >= n) return MENU_SILENT;
                *f = (uint8_t)to;
                break;
            }
#endif
#if !PVR_FX_SUBSET
            case VROW_BLOOM_ON: case VROW_GODRAYS_ON: case VROW_FX_VIG: case VROW_FX_GRAIN: case VROW_DIFFRACTION: case VROW_NORMAL_MAPS: break;   /* never listed without the SH4DER subset */
#else
            case VROW_FX_VIG: break;   /* VIGNETTE row removed; the id stays, nothing to step */
#endif
            case VROW_FLASH_BEAM:   /* the four ready shapes: sets CORE, EDGE and REACH (SPOT C also AMBER and POWER) */
                if (!menu_dev_image || accept || !flt_beam_move(m->video.flash_tune, (movement & INPUT_LEFT) ? -1 : 1)) return MENU_SILENT;
                break;
            case VROW_DEBUG_INFO:   /* OFF -> SIMPLE -> VERBOSE -> ASSETS -> FOGGY -> KOS; LEFT steps back */
                if (!menu_dev_image) return MENU_SILENT;
                m->debug_info = (m->debug_info + ((movement & INPUT_LEFT) ? DEBUG_INFO_TIERS - 1 : 1)) % DEBUG_INFO_TIERS;
                break;
            case VROW_DEBUG_SHIP_CARDS: if (!menu_dev_image) return MENU_SILENT; m->video.debug_ship_cards ^= 1; break;
            case VROW_DEBUG_ALL_CARDS: if (!menu_dev_image) return MENU_SILENT; m->video.debug_all_cards ^= 1; break;
#if SERIAL_VERBOSE
            case VROW_DEBUG_XF_MOVCA: if (!menu_dev_image) return MENU_SILENT; xf_movca ^= 1; break;   /* #438 / #436: this session only, the next frame; level.c prints the row */
#endif
#if defined(NET_LOG) && NET_LOG
            case VROW_DEBUG_NET_LOG:   /* this session only, at once; bbalog.c prints the row */
                if (!menu_dev_image) return MENU_SILENT;
                bbalog_set(bbalog_state() != BBALOG_ON);
                break;
#endif
            case VROW_DEBUG_UPFAILS: if (!menu_dev_image) return MENU_SILENT; m->video.debug_upfails ^= 1; break;
            case VROW_DEBUG_SERIAL: if (!menu_dev_image) return MENU_SILENT; m->video.debug_serial = serial_menu_next(m->video.debug_serial); break;   /* OFF, ERRORS, FULL (, FLOOD) */
            case VROW_SKULL_ALL: if (!menu_dev_image) return MENU_SILENT; m->video.skull_all ^= 1; break;   /* #473: session only; the campaign reads it at once (level.c video_apply_options) */
            case VROW_SKULL_GRUNT: m->video.skull_party ^= 1; break;   /* LEFT / RIGHT / A all flip it; the campaign reads it at once (level.c video_apply_options) */
            case VROW_DEBUG_MEMLOG: case VROW_DEBUG_LOGSCREEN: case VROW_DEBUG_KEEPNAMES: case VROW_CMP_HIDE: case VROW_CMP_TREES: case VROW_CMP_ROCKS:
            case VROW_CMP_BALANCED: case VROW_CMP_SPHERE: case VROW_TOOL_GOD: case VROW_TOOL_FREEZE: case VROW_TOOL_VIS: case VROW_TOOL_LIFT: case VROW_CMP_PERCEPTION: case VROW_CMP_BOULDER_HULLS: case VROW_CMP_REJECT_OFF: case VROW_CMP_KEEP_ON: case VROW_DEBUG_GRENADE_FLEE: case VROW_DEBUG_DETOUR_MEMO: case VROW_DEBUG_AI_UNREACHABLE: case VROW_DEBUG_AI_SWARM: case VROW_DEBUG_AI_DETOUR_BUDGET: case VROW_DEBUG_AI_SKIP_ASYNC: case VROW_DEBUG_BSP_CHUNKS: case VROW_DEBUG_AI_FAST_COLL: case VROW_DEBUG_AI_HENS_EYES: case VROW_DEBUG_TORCH_INT: {
                static const struct { video_row_id_t row; unsigned bit; } bits[] = {
                    { VROW_DEBUG_MEMLOG, MENU_DBG_MEMLOG }, { VROW_DEBUG_LOGSCREEN, MENU_DBG_LOGSCREEN }, { VROW_DEBUG_KEEPNAMES, MENU_DBG_KEEPNAMES },
                    { VROW_CMP_HIDE, MENU_DBG_HIDE_OFF }, { VROW_CMP_TREES, MENU_DBG_QUADS_OFF }, { VROW_CMP_ROCKS, MENU_DBG_ROCKS_OFF },
                    { VROW_CMP_BALANCED, MENU_DBG_BALANCED_OFF }, { VROW_CMP_SPHERE, MENU_DBG_SPHERE_OFF }, { VROW_TOOL_GOD, MENU_DBG_GOD }, { VROW_TOOL_FREEZE, MENU_DBG_FREEZE },
                    { VROW_TOOL_VIS, MENU_DBG_VIS_OFF }, { VROW_TOOL_LIFT, MENU_DBG_LIFT_OFF }, { VROW_CMP_PERCEPTION, MENU_DBG_PERCEPTION }, { VROW_CMP_BOULDER_HULLS, MENU_DBG_BOULDER_HULLS }, { VROW_CMP_REJECT_OFF, MENU_DBG_REJECT_OFF }, { VROW_CMP_KEEP_ON, MENU_DBG_KEEP_ON }, { VROW_DEBUG_GRENADE_FLEE, MENU_DBG_GRENADE_FLEE }, { VROW_DEBUG_DETOUR_MEMO, MENU_DBG_DETOUR_MEMO }, { VROW_DEBUG_AI_UNREACHABLE, MENU_DBG_AI_UNREACHABLE }, { VROW_DEBUG_AI_SWARM, MENU_DBG_AI_SWARM }, { VROW_DEBUG_AI_DETOUR_BUDGET, MENU_DBG_AI_DETOUR_BUDGET }, { VROW_DEBUG_AI_SKIP_ASYNC, MENU_DBG_AI_SKIP_ASYNC }, { VROW_DEBUG_BSP_CHUNKS, MENU_DBG_BSP_CHUNKS }, { VROW_DEBUG_AI_FAST_COLL, MENU_DBG_AI_FAST_COLL }, { VROW_DEBUG_AI_HENS_EYES, MENU_DBG_AI_HENS_EYES }, { VROW_DEBUG_TORCH_INT, MENU_DBG_TORCH_INT_OFF } };
                if (!menu_dev_image) return MENU_SILENT;
                for (size_t i = 0; i < sizeof(bits) / sizeof(bits[0]); i++) {
                    if (bits[i].row != (video_row_id_t)video_tab_rows[m->video_tab][*row]) continue;
                    if (m->run_active && bits[i].bit == MENU_DBG_GOD) return MENU_SILENT;   /* GODMODE: never over an OUTPOST / FIREFIGHT run */
                    m->video.debug_bits ^= bits[i].bit;
                }
                break;
            }
            case VROW_TOOL_GIVE_SHIELD:   /* one shot: A asks, level.c gives it on the next gameplay frame (menu_debug_give) */
                if (!menu_dev_image || !accept) return MENU_SILENT;
                menu_debug_give |= MENU_GIVE_SHIELD;
                break;
            case VROW_TOOL_GIVE_CAMO:
                if (!menu_dev_image || !accept) return MENU_SILENT;
                menu_debug_give |= MENU_GIVE_CAMO;
                break;
            case VROW_DEBUG_CTL_A: case VROW_DEBUG_CTL_B: case VROW_DEBUG_CTL_C: case VROW_DEBUG_CTL_D: case VROW_DEBUG_CTL_SECOND: case VROW_DEBUG_CTL_SUBS:   /* #442: read only */
                return MENU_SILENT;
            case VROW_DEBUG_LADDER:
                if (!menu_dev_image || !step_option(&m->video.debug_ladder, MENU_DBG_LADDER_STEPS, movement, accept)) return MENU_SILENT;
                break;
            case VROW_TOOL_THEATRE:   /* F-THEATRE: LEFT / RIGHT pick a scene, A plays it; a game in memory stays: playing would drop it */
                if (!menu_dev_image || m->campaign_active) return MENU_SILENT;
                if (accept) { m->launch_level = 15; return MENU_ACCEPT; }
                if (!step_option(&menu_theatre_pick, THEATRE_SCENES, movement, 0)) return MENU_SILENT;
                return MENU_MOVE;
            case VROW_TOOL_TELEPORT:   /* LEFT / RIGHT pick a cluster, A asks for the jump (level.c debug_teleport_frame) */
                if (!menu_dev_image || menu_debug_clusters <= 0) return MENU_SILENT;
                if (accept) { menu_debug_teleport = menu_debug_pick; break; }
                if (!step_option(&menu_debug_pick, menu_debug_clusters, movement, 0)) return MENU_SILENT;
                return MENU_MOVE;
            case VROW_TOOL_NEXT:   /* 2026-10-27: the next cluster of the BSP in order, wrapping, teleported to at once on resume */
                if (!menu_dev_image || menu_debug_clusters <= 0) return MENU_SILENT;
                for (int k = 0; k < menu_debug_clusters; k++) {   /* the next cluster with chunks (EMPTY ones skipped) */
                    menu_debug_pick = (menu_debug_pick + 1) % menu_debug_clusters;
                    if (!menu_debug_cluster_valid || menu_debug_cluster_valid(menu_debug_pick)) break;
                }
                menu_debug_teleport = menu_debug_pick;
                break;
            case VROW_TEXTURE_FILTER:   /* live: no reload, level.c video_apply_options reads it when the pause menu closes */
                if (!step_option(&m->video.texture_filter, VIDEO_TF_COUNT, movement, accept)) return MENU_SILENT;
                break;
            case VROW_ANTI_ALIASING: return MENU_SILENT;   /* no row any more (2026-12-05) */
        }
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_CONTROLS) {
        switch (*row) {
            case CROW_SCHEME: {   /* scheme: LEFT/RIGHT step, A cycles */
                int step = (movement & INPUT_LEFT) ? CONTROLS_SCHEMES - 1 : 1;
                m->controls.scheme = (m->controls.scheme + step) % CONTROLS_SCHEMES;
                break;
            }
            case CROW_SECOND_STICK: {   /* #442: LEFT / RIGHT / A step AUTO, ON, OFF (wraps); applies at once */
                int step = (movement & INPUT_LEFT) ? STICK2_MODES - 1 : 1;
                m->controls.second_stick = (m->controls.second_stick + step) % STICK2_MODES;
                controls_second_stick_mode = m->controls.second_stick;
                break;
            }
            case CROW_LOOK_SPEED: {
                if (!horizontal) return MENU_SILENT;
                int sens = m->controls.look_sens + ((movement & INPUT_RIGHT) ? 1 : -1);
                if (sens < 1 || sens > 10) return MENU_SILENT;
                m->controls.look_sens = sens;
                break;
            }
            case CROW_INVERT: m->controls.invert_y ^= 1; break;
            case CROW_RUMBLE: {   /* OFF .. 150 %, LEFT / RIGHT step, no wrap */
                if (!horizontal) return MENU_SILENT;
                int strength = m->rumble_strength + ((movement & INPUT_RIGHT) ? 1 : -1);
                if (strength < 0 || strength >= RUMBLE_STRENGTH_STEPS) return MENU_SILENT;
                m->rumble_strength = strength;
                break;
            }
            case CROW_HEARTBEAT: m->heartbeat ^= 1; break;   /* F-RUMBLE-HEARTBEAT: ON / OFF, LEFT / RIGHT or A; applies at once */
            case CROW_REMAP:
                if (!accept || m->controls.scheme == SCHEME_CLASSIC_MOUSE) return MENU_SILENT;   /* CLASSIC + MOUSE is a fixed layout (settings.c: the save has no room for its map) */
                m->page = PAGE_REMAP;
                m->remap_row = 0;
                m->remap_slot = 0;
                m->remap_pick = 0;
                break;
            case CROW_GUIDE:
                if (!accept) return MENU_SILENT;
                m->page = PAGE_GUIDE;
                break;
            case CROW_DEFAULTS:
                if (!accept) return MENU_SILENT;
                controls_defaults(m);
                m->rumble_strength = RUMBLE_STRENGTH_DEFAULT;
                m->heartbeat = 1;
                break;
            case CROW_ROD:   /* FISHING ROD (EXP): LEFT / RIGHT OFF / ON, with or without a rod (Gouache 2026-11-14: the row always shows); A with a rod levels it (the vector held now is level) */
                if (accept && menu_rod_seen) {
                    for (int i = 0; i < 3; i++) m->controls.rod_rest[i] = (int8_t)clamp((int)(menu_rod_g[i] + (menu_rod_g[i] < 0.0f ? -0.5f : 0.5f)), -128, 127);
                    m->controls.rod_level = 1;
                    break;
                }
                if (!horizontal) return MENU_SILENT;
                m->controls.rod_on ^= 1;
                controls_rod_mode = m->controls.rod_on;   /* #506 */
                break;
        }
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_AUDIO) {
        switch (*row) {
            case AROW_VOLUME: {   /* OFF, 10 .. 100 %: 0 is the stored music off; the two HALOCFG bytes stay */
                if (!horizontal) return MENU_SILENT;
                int volume = (m->music_enabled ? m->music_volume : 0) + ((movement & INPUT_RIGHT) ? 1 : -1);
                if (volume < 0 || volume > 10) return MENU_SILENT;
                m->music_volume = volume;
                m->music_enabled = volume > 0;
                break;
            }
            case AROW_SOUNDS: m->effects_enabled ^= 1; break;
            case AROW_DEFAULTS:
                if (!accept) return MENU_SILENT;
                audio_defaults(m);
                break;
        }
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_CONSOLE) {
        if (!accept) return MENU_SILENT;
        if (*row == COROW_VMU) { m->page = PAGE_VMU; m->vmu_row = 0; }
        else { vmu_screens_defaults(m->vmu_screen); m->vmu_spare = VMU_SPARE_CHOSEN; }
        return MENU_ACCEPT;
    }
    switch (menu_settings_row_id(m, *row)) {
        case SROW_CONTROLS: case SROW_AUDIO: case SROW_CONSOLE:
            if (!accept) return MENU_SILENT;
            m->page = menu_settings_row_id(m, *row) == SROW_CONTROLS ? PAGE_CONTROLS : menu_settings_row_id(m, *row) == SROW_AUDIO ? PAGE_AUDIO : PAGE_CONSOLE;
            break;
        case SROW_VIDEO:
            if (!accept) return MENU_SILENT;
            m->page = PAGE_VIDEO;
            if (m->video_tab >= VIDEO_TABS) { m->video_tab = 0; m->video_row = 0; }   /* the last page was DEBUG */
            break;
        case SROW_DEBUG:
            if (!accept) return MENU_SILENT;
            m->page = PAGE_DEBUG;
            if (m->video_tab < VIDEO_TABS) { m->video_tab = VIDEO_TABS; m->video_row = 0; }
            break;
        case SROW_LANGUAGE:   /* the offered languages, LEFT / RIGHT / A step and wrap; at once */
            if (m->campaign_active || lang_locked()) return MENU_SILENT;   /* no change in a mission (the row is hidden there too: settings_shown) */
            m->language = (uint8_t)lang_step(m->language, (movement & INPUT_LEFT) ? -1 : 1);
            lang_set(m->language);
            m->dirty = 1;
            break;
        case SROW_SUBTITLES:   /* two values: LEFT / RIGHT / A all flip it; the pick is stored, it no longer follows the language */
            m->subtitles = menu_subtitles_on(m) ? MENU_SUBS_OFF : MENU_SUBS_ON;
            break;
        case SROW_THEME:   /* two values: LEFT / RIGHT / A all flip it, live */
            m->theme ^= 1;
            m->dirty = 1;
            break;
        case SROW_CHIEF:   /* two values: LEFT / RIGHT / A all flip it */
            m->unlocks ^= (int)MENU_FLAG_ALT_CHIEF;
            break;
        case SROW_DEFAULTS:
            if (!accept) return MENU_SILENT;
            m->page = PAGE_DEFAULTS_CONFIRM;
            m->defaults_choice = 0;
            break;
    }
    return MENU_ACCEPT;
}

unsigned menu_remap_button_input(int row) {
    static const uint8_t order[REMAP_BUTTONS] = { PAD_DUP, PAD_DLEFT, PAD_DRIGHT, PAD_DDOWN, PAD_L, PAD_R, PAD_A, PAD_B, PAD_X, PAD_Y,
                                                  PAD_LS_UP, PAD_LS_DOWN, PAD_LS_LEFT, PAD_LS_RIGHT, PAD_RS_UP, PAD_RS_DOWN, PAD_RS_LEFT, PAD_RS_RIGHT };
    return IN_PAD + order[row >= 0 && row < REMAP_BUTTONS ? row : 0];
}

int menu_remap_choices(int hold, int *out) {
    int n = 0;
    out[n++] = -1;
    for (int a = 0; a < ACT_COUNT; a++) if (!hold || controls_action_holdable(a)) out[n++] = a;
    return n;
}

unsigned menu_remap_settle(menu_t *m, unsigned input) {
    if (m->remap_settle) {
        if (input) return 0;
        m->remap_settle = 0;
    }
    return input;
}

void menu_remap_apply(menu_t *m, unsigned input) {
    m->remap_capture = 0;
    m->remap_settle = 1;   /* the press that gave the input is not a menu press: held, it is hidden until let go (menu_remap_settle) */
    m->previous = ~0u;
    m->direction = 0;
    if (!input || m->remap_row < 0 || m->remap_row >= ACT_COUNT) return;
    controls_bind(&m->controls.maps[m->controls.scheme], m->remap_row, m->remap_slot & 1, input == CONTROLS_CAPTURE_CLEAR ? 0 : input);
    m->dirty = 1;
}
