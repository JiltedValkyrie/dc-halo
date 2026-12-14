"""Run actual level.c handoff/checkpoint/event helpers against real campaign data.

GPU and sound output are stubbed; watched scenes advance the real cinematic
runtime, skipped scenes stop it immediately. Requires converted owned assets.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class CampaignIntegrationTests(unittest.TestCase):
    def test_handoff_checkpoints_and_event_ack(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        package = ROOT / "assets_build/a10/campaign/a10.dccp"
        scene_data = ROOT / "assets_build/a10/campaign/cinematics.bin"
        if not gcc or not package.exists() or not scene_data.exists():
            self.skipTest("host gcc and converted campaign/cinematic data required")
        source = (ROOT / "src/level.c").read_text()
        functions = []
        for name in ("faction_hostile_to_player", "script_allegiance", "map_file", "give_starting_profile", "save_checkpoint", "restore_checkpoint", "autosave_frame", "campaign_step", "scripted_actor_health", "apply_actor_op", "script_sound_source", "campaign_events", "spawn_tables_reserve",
                     "campaign_begin_state", "campaign_bsp_placeholder_reserve", "campaign_bsp_placeholder_free", "campaign_bsp_level_end", "campaign_body_placeholder_free", "campaign_body_placeholder_reserve", "level_campaign"):
            match = re.search(r"^(?:static )?[^\n]*\b" + name + r"\([^\n]*\) \{.*?^\}", source, re.M | re.S)
            self.assertIsNotNone(match, name)
            functions.append(match.group())
        checkpoint = re.search(r"^    campaign_snapshot_t script;.*?(?=^#if DCE_MULTIPLAYER\n} checkpoint_t;|^} checkpoint;)", source, re.M | re.S)
        self.assertIsNotNone(checkpoint)
        prefix = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define memalign(align, size) malloc(size)   /* host harness: level.c's memalign is a KOS/newlib extension, not declared on this compiler */
#include "ai.h"
#include "autosave.h"
#include "savegame.h"
#include "campaign.h"
#include "cinematic.h"
#include "gameplay.h"
#include "devices.h"
#include "weapon.h"
#include "collision.h"
#include "menu.h"
#include "map.h"
#include "vehicle.h"
#define map_data_load() 0   /* the a10 package needs no map.bin here: the harness passes its own paths */
#define mp_mode 0   /* level.c: the campaign ELF's value (F15: only the MP ELF hosts a match) */
static inline void mp_hook_attach(void) {}   /* level.c: the campaign ELF's stub */
/* 2026-11-15: level_campaign and the event VM now reference the skull rush (58540463), the TRAVEL LOD counter (#373, da59fa87), the probe memo
   counters (#382, 4b3f24ec), the scripted sfx loop (#363, eda91cdc) and the chair seat event (#365, 461a1658): declared here, inert. */
static uint32_t skull_rush_end, skull_rush_last;
static uint32_t travel_lod_skips;
static uint32_t swarm_steps, swarm_fallbacks;
static uint32_t probe_sync_walks,probe_sync_hits,probe_sync_us,probe_sync_worst_us,probe_async_jobs,probe_async_us,probe_flyer_rays;
static void script_loop_begin(uint32_t start_clip, float gain) { (void)start_clip; (void)gain; }
static void chair_seat_event(const void *e) { (void)e; }
/* 2026-11-15: the d40 arena shrink and its RESTART LEVEL regrow (#393, 6e07784c), the checkpoint give-up counters (#391, b5dd4457) and the d40 escape's checkpoint request: declared here, inert. */
static size_t campaign_arena_cap;
static void campaign_arena_shrink_d40(void) {}
static void campaign_arena_regrow(void) {}
static uint8_t autosave_why, autosave_giveups;
static void d40_run_switch_save(void) {}
#include "camp_unhandled.h"   /* campaign_events names an unhandled event type once (36cb4591): the header and its two counters */
static uint32_t camp_unhandled_seen;
static void crash_crumb(const char *what, uint32_t ram_kb, uint32_t vram_kb) { (void)what; (void)ram_kb; (void)vram_kb; }   /* #439: campaign_events leaves a crumb at each spawn (crash_screen.h; not linked here) */
static uint8_t camp_unhandled_rows;
static const char *banner_text;   /* the last notice level_campaign put on the loading screen */
static void loading_set_banner(const char *text) { if (text) banner_text = text; }
static campaign_t campaign;
static gameplay_t gameplay;
static gameplay_world_t combat_world;   /* level.c: CAMP_KILL kills through the real combat world (M4); the harness has no collision callbacks */
static devices_t devices;
static weapon_t weapon;
static int campaign_mode, campaign_armed, loading_bsp, campaign_valid, checkpoint_valid;
static int zoom_level=-1;   /* level.c: the player's zoom (campaign_step publishes the readied weapon and night vision from it) */
static int loading_error, voice_started;
enum { HUD_PIECE_CROSSHAIR = 1, HUD_PIECE_HEALTH = 2, HUD_PIECE_SHIELD = 4, HUD_PIECE_MOTION = 8, HUD_PIECE_ALL = 16 };
static unsigned char hud_hide, hud_blink;
static int start_section;
typedef struct { int on, have; float cur[7], from[7], to[7]; float timer, total; } script_camera_t;
static int player_input_off, cinematic_on, look_invert_script=-1, look_inverted_now, joystick_normal_now, player_suspended;
#define NEAR_Z_WORLD 0.0625f
#define NEAR_Z_CINEMATIC_MIN 0.01f
static float near_z = NEAR_Z_WORLD, world_near_z = NEAR_Z_WORLD;   /* level.c's near plane (CAMP_CAMERA_NEAR_CLIP) */
static float player_max_body=100.0f, player_max_shield=75.0f;
static script_camera_t scam;
static float shake_translation[3], shake_rotation[3];
static void apply_player_event(const campaign_event_t *e) { (void)e; }
static void script_camera_set(uint32_t index,float ticks) { (void)index;(void)ticks; }
static int sdead_active,sdead_on;   /* camera_set_dead (level.c script_camera_set_dead) */
static void script_camera_set_dead(uint32_t ref) { (void)ref; }
static void conv_gate_begin(unsigned c) { (void)c; }   /* F26 conversation gates (level.c) */
static void conv_gate_end(unsigned c) { (void)c; }
static void conv_gate_line(unsigned c,float v) { (void)c;(void)v; }
static void conv_gate_frame(void) { }
static void camera_points_load(const char *path) { (void)path; }
static void controls_load(const char *path) { (void)path; }   /* level.c: campaign/controls.bin (device controls, doors spec F1) */
static void devfx_load(const char *path) { (void)path; }   /* level.c: campaign/devfx.bin (the sounds of the devices) */
static void placed_bodies_load(const char *path) { (void)path; }   /* level.c: campaign/bodies.bin (scenario bipeds placed dead) */
static void hud_game_screen_reset(void) {}
static unsigned voice_read, voice_write;
static struct { uint32_t tag; int volume; uint16_t conversation, participant; uint32_t source, distance; } voice_queue[32];
#define VOICE_OBJECT 0x80000000u   /* level.c #191 */
static uint32_t campaign_music;
static int campaign_music_volume;
static float cam[3], yaw, pitch, air_time;
static int player_death_resets;
static int level_ping_clip(void *user,int actor,unsigned kind,unsigned side,unsigned part) { (void)user;(void)actor;(void)kind;(void)side;(void)part;return 1; }   /* level.c: gameplay_set_ping_clip_query's callback (tests/test_actor_death.py runs the real one) */
static const gameplay_dive_ops_t level_dive_ops = { NULL, NULL, NULL };   /* level.c: gameplay_set_dive_ops's table (fc9152ea; tests/test_actor_death.py runs the real one) */
static void amove_reset_all(void) {}   /* level.c: the OpenCE mover keeps per actor state (src/actor_mover.c, tests/test_actor_mover.py) */
static void carrier_burst_reset(void) {}   /* level.c: the forms a carrier burst queued (tests/test_carrier_burst.py runs the real one) */
static int ug_latched;   /* level.c: F1 UNDERGROUND cave latch (tests/test_cull_leaks.py runs the real one) */
static uint8_t opening_quiet;   /* level.c: F-START-POINT-OPENING (ef84bbe): the quiet opening's flag, declared before campaign_events */
int menu_dev_image;   /* menu.h declares it extern: 0 on the host */
#define START_POINT_TOOLS 0   /* level.c #54: SERIAL_VERBOSE; the release path */
#define LIFTPAIR_WHY(w) ((void)0)   /* level.c #86 #87: SERIAL_VERBOSE only; the release value */
static uint8_t start_hold, start_hold_rows, start_floor_pending;   /* level.c #54: the dev START POINT hold and floor check (tests/test_start_floor.py) */
static float start_floor_at[3];   /* level.c #54: the point the floor check compares to */
#define START_FLOOR_OK 0   /* src/start_floor.h: the hold's teleport test (never reached: START_POINT_TOOLS 0) */
static int start_floor_check(const float feet[3], float *floor_z) { (void)feet; (void)floor_z; return START_FLOOR_OK; }
static void heap_leak_row(const char *where) { (void)where; }   /* level.c HEAPLEAK diagnostic */
static void heap_census_row(const char *where) { (void)where; }   /* level.c HEAPCENSUS diagnostic (F128) */
static void heap_census_load(const char *where) { (void)where; }   /* level.c F-CENSUS-STALL: the load's summary, its list after 3 s of play */
static void heap_class_row(const char *where) { (void)where; }   /* level.c #8 heap by size class (PARITYTEST row) */
static void pickup_census_row(const char *where) { (void)where; }   /* level.c pickup census (PARITYTEST row) */
static void profile_map_won(unsigned map, int difficulty) { (void)map; (void)difficulty; }   /* level.c #23: the achievement for a won mission (profile.h) */
static void heap_walk_row(void) {}   /* level.c HEAPWALK diagnostic (F-C40-LOAD: also at a swap exit) */
static void heap_new_row(const char *where) { (void)where; }   /* level.c F-D40C-LOAD HEAPNEW (PARITYTEST row) */
static void pickups_physics_reset(void) {}   /* level.c F-PICKUP-STALE-PHYS: the drop physics slots (tests/item_phys_test.c runs the rule) */
static uint8_t skull_held;   /* level.c: the skull in hand + 1 (F-SKULL-CARRY keeps it across a checkpoint, tests/test_skull_places.py) */
static int8_t skull_carry_map = -1;
static uint8_t skull_two;   /* #473: level.c's second-pickup flag (campaign_begin_state clears it) */
enum { SKULL_BOOM = 4 };   /* level.c's skull enum: the HEAD START hold names Boom */
static int skull_head_start(void) { return 0; }   /* #473: level.c's HEAD START test; off here, so no skull starts in hand */
int asset_tag_names_dropped(void) { return 0; }   /* level.c F-C40-LOAD: the tag index is not the host harness's */
void asset_tagindex_close(void) {}
static void diag_diffctl_row(const char *when) { (void)when; }   /* level.c F-SPAWN-DIAG rows */
static void diag_difficulty_row(void) {}
typedef struct { int16_t slot; uint16_t id; int32_t tick; float at[3]; uint8_t shown; } unload_watch_t;   /* level.c AIPOST: the units that left a vehicle (watch rows) */
static unload_watch_t unload_watch[4];
static uint8_t unload_watch_rows;
static uint32_t seat_pose_stale_logged;   /* level.c RIDERPOSE */
static void campaign_bsp_hold_early(unsigned map) { (void)map; }   /* level.c: the early BSP hold (tests/test_bsp_hold.py); the host heap has no holes to hold */
static void campaign_bsp_hold_named(const char *bsp_name) { (void)bsp_name; }
static int bsp_chunk_cur, bsp_chunk_next, bsp_chunk_flip_run;   /* level.c F-BSP-CHUNKS: the half switch is off in this harness (DEBUG AI > BSP CHUNKS), so the whole BSP (0) */
static void bsp_chunk_select(const char *name, int bsp) { (void)name; (void)bsp; bsp_chunk_cur = 0; }   /* level.c bsp_chunk_select: the dev switch is off here, the whole BSP loads */
static const char *bsp_half(const char *name) { return name; }   /* level.c bsp_half: the BSP's own stem while no half is armed */
static int disc_fs_heal(const char *why) { (void)why; return 0; }   /* src/disc_prompt.c disc_fs_heal: the disc layer's re-read, no disc here */
static void *campaign_bsp_placeholder;   /* level.c: F the BSP heap-fragmentation placeholder (campaign_bsp_placeholder_reserve/_free are copied below) */
static size_t campaign_bsp_placeholder_size;   /* level.c: its bytes (BSP ARENA) */
static char arena_bsp_path[96];   /* level.c: what the arena holds */
#define BSP_ARENA_MAP(m) 0   /* level.c: the arena maps; none in the host harness */
static void *campaign_body_placeholder;   /* level.c: the Chief's body hole (campaign_body_placeholder_reserve/_free are copied below) */
#define PLAYER_BODY_HOLE (1024u * 1024u)
static int player_body = -1;   /* level.c: the Chief's body model (no body in the harness: the hole is held and freed) */
static void heap_frag_row(const char *where) { (void)where; }   /* level.c: the HEAPFRAG diagnostic row (serial log only); not under test here */
static long file_size(FILE *f) { long at = ftell(f); fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, at, SEEK_SET); return n; }   /* level.c: the real one (tests/test_level_regressions.py pins its callers) */
static unsigned custom_name_count;   /* level.c 2026-10-30: the scripted custom animations / permutations / sound classes / damage targets / starting location teleports (tests/test_custom_anim.py, test_script_permutation.py, test_sndclass.py, test_dmgtarget.py, test_teleport_start.py run them) */
static char custom_names[16][32];
static void custom_anim_event(const campaign_event_t *e) { (void)e; }
static void custom_perm_event(const campaign_event_t *e) { (void)e; }
static void custom_anim_reset(void) {}
static void custom_anim_load(const char *path) { (void)path; }
static int dmgt_load(const char *path) { (void)path; return -1; }
static void dmgt_set_damageable(uint32_t name, int on) { (void)name; (void)on; }
static void sndclass_set_gain(const char *name, float gain, int ticks) { (void)name; (void)gain; (void)ticks; }
static void sndclass_reset(void) {}
static int corpse_pool; static uint32_t corpse_frame;   /* level.c: the corpse pool garbage_collect_now sweeps (tests/test_corpse*.py run the real one) */
static int corpse_collect(void *p, uint32_t frame) { (void)p; (void)frame; return 0; }
static void ai_teleport_start_event(uint32_t ref, uint32_t only_unsupported) { (void)ref; (void)only_unsupported; }
static void ai_no_melee_event(uint32_t ref, uint32_t extra) { (void)ref; (void)extra; }
#include "elevator.h"
static elevator_rider_t player_lift = { -1, 0 };   /* level.c: the lift the player rides (tests/test_elevator.py covers it) */   /* level.c: object_set_melee_attack_inhibited of one unit */
static void blips_load(const char *path) { (void)path; }   /* level.c: the scripted motion sensor blips (another lane) */
static uint32_t spawn_variant_tag(const campaign_spawn_t *s) { (void)s; return 0xFFFFFFFFu; }   /* level.c: the squad's variant tag (another lane) */
static unsigned doorset_rows;   /* level.c: the DOORSET diag cap of a level (620d6a5b) */
static void aifire_map_reset(void) { doorset_rows = 0; }   /* level.c: clears the AIFIRE statics after gameplay_init (e426189b; tests/ai_fire_floor_test.c runs the real one) */
static void energy_history_reset(void) {}   /* level.c: the needle contrail / last-flight-dir per-slot history (tests/energy_glow_test.c runs the real one) */
static void forget_actor(uint32_t id) { gameplay_forget_actor(&gameplay, id); }   /* level.c also forgets frame-far culling state (tests/frame_far_test.c runs the real combined one); the
                                                                                     gameplay half is the one this harness's CAMP_ERASE/CAMP_SPAWN handoff needs: it frees the actor slot so a
                                                                                     later re-place in the same tick starts fresh, not stubbed to a no-op */
static void release_menu_buffers(void) {}   /* level.c: F1-F4 menu buffers (src/menu_buffers.h, tests/test_menu_buffers.py) */
static void player_death_reset(void) { player_death_resets++; }   /* level.c M4: the revert clock, the dead camera and the player body */
static float player_head=COLL_HEAD, player_fall;
static int player_grounded;
static float walk_vel[2];   /* level.c: F47-RIDER-AIR, object_reset zeroes the walk's carried speed */
static char campaign_error[128];
static const char *package_path, *scene_path;
static int scene_skip, scene_runs, audio_live, stop_calls, fail_scene_load;
static int win_stub, thanks_calls;
static int retry_before_checkpoint, level_view_calls, skip_stub, reverted_seen;   /* skip_stub: the next level_view returns 5 as a cinematic skip (1) or a death revert (2) */
static void dialogue_poll(void) {}
static uint64_t timer_ms_gettime64(void) { return 0; }
static void hud_game_clear(void) {}
static float (*campaign_spawn_pos)[3];   /* level.c: the per-spawn scratch on the heap (spawn_tables_reserve, copied below) */
static uint32_t campaign_spawn_pos_rows;
typedef struct { float d; uint16_t i; } chunk_key_t;
static chunk_key_t *populate_candidates;
static uint8_t *populate_riding;
static uint32_t populate_rows;
static float aim_fwd[3];   /* level.c: the unshaken camera forward (F-VIEW-SHAKE) */
#define OBJECTIVE_BANNER_TICKS 120
static int objective_banner_index = -1, objective_banner_until;
static int scenario_help_pending = -1;
static autosave_t autosave;
static void hud_game_saving(int begin, int now) { (void)begin; (void)now; }
#define prf_save_point(state, in_menu) 0   /* level.c #9: the profile save point at the level load; the harness has no profile */
static uint8_t skip_window, skip_saved;   /* level.c: the cinematic skip (work item F; skip_accept_prev is the frame loop's) */
static uint8_t opening_headless;   /* level.c F61: set by campaign_begin_state; the pump is not under test here (tests/test_opening_load_chain.py mirrors it) */
static void campaign_headless_opening(void) {}
static int quit_saved;   /* level.c: level_save_for_quit wrote the save (the harness copy of level_view uses it) */
static float autosave_acc;
static ai_data_t ai_data;
static ai_state_t ai_state;
static void apply_scripted_objects(void) {}
static unsigned start_profile_count;   /* level.c: campaign/profiles.bin (MAP_STARTS P2b); the fixture has none, so CAMP_EQUIPMENT takes the old fixed gift */
static struct { int unused; } start_profiles[1];
static void give_start_profile(const void *profile, int reset, int armed) { (void)profile; (void)reset; (void)armed; }
static void start_profiles_load(const char *path) { (void)path; }
static void placed_bodies_reset(void) {}
static void placed_bodies_sync(int now) { (void)now; }
static void placed_bodies_tick(void) {}   /* level.c: the placed-dead bodies get their one try again after the corpse pool was emptied */
static int save_wins;
static void save_write(int won) { save_wins += won != 0; }
static uint8_t vmu_blob[SAVE_MAX_BYTES];
static size_t vmu_size;   /* the harness VMU: 0 = no file */
static uint8_t *save_vmu_read(size_t *size) { uint8_t *copy = vmu_size ? malloc(vmu_size) : NULL; if (copy) { memcpy(copy, vmu_blob, vmu_size); *size = vmu_size; } return copy; }
static int save_apply(const save_t *save) { (void)save; return -1; }
static int set_map_calls; static unsigned set_map_last;
static void level_set_map(unsigned map) { ++set_map_calls; set_map_last = map; map_select(map); }   /* level.c does more (unloads the old map's data); the chain only needs the map table to move */
static void actor_death_reset(int drops) { (void)drops; }   /* level.c M4: the corpse pool, the deferred weapon drops and the animator clock */
static void scripted_objects_load(const char *path) { (void)path; }
static vehicles_t vehicles;   /* level.c P-B3: the gameplay vehicles; the lifecycle helpers only reset them and ask for vehicles.bin */
static vehicle_defs_t vehicle_defs;   /* #286: campaign_events' script destroy veto reads the player's placement (player_vehicle -1 here: never taken) */
static float vehicle_accum;
static uint32_t vehicle_retry_tick;
static uint64_t vehicle_row_warned, vehicle_drawn_rows;   /* level.c R2 / R6 serial rows: cleared with the vehicles */
static void vehicle_defs_load(const char *path, const char *preview, const char *paths) { (void)path; (void)preview; (void)paths; }
#define VEHICLES_FILE() map_file("vehicles.bin")   /* level.c #52: the campaign ELF macro */
static void vehicle_coll_load(const char *pak, const char *feat) { (void)pak; (void)feat; }   /* VEHICLES B: tests/test_vehcoll.py */
static void vehicle_defs_free(void) {}
static void vehicle_player_clear(void) {}   /* P-B4: the player's seat; the harness has none */
static int player_vehicle=-1,firefight_mode;   /* campaign_events ejects a seated player at a teleport; give_starting_profile's log skips a FIREFIGHT run */
static void vehicle_player_leave(void) {}
static void vehicle_movie_keep_save(void) {}   /* the Warthog table kept across a baked scene */
static void vehicle_movie_keep_drop(void) {}
static void vehicle_switch_save(void) {}   /* the Warthog kept across a gameplay BSP switch (level.c vehicle_switch_*): tests/test_level_regressions.py pins it */
static void vehicle_switch_clear(void) {}
static int disc_single_image(void) { return 0; }   /* level.c's single-image rule (11fa581) */
static int vehicle_moving_near_player(void) { return 0; }   /* P-B5: game_safe_to_save's vehicle rule; no vehicles here */
static int vehicle_campaign_query(void *user, uint32_t kind, uint32_t name, uint32_t code, float point[3]) { (void)user; (void)kind; (void)name; (void)code; (void)point; return 0; }
static void vehicle_script_event(const campaign_event_t *e) { (void)e; }
static void script_spawn_actor(uint32_t ref) { (void)ref; }   /* ai_spawn_actor (c40 / d20): a10 compiles none */
#include "ce_camera.h"
static cec_state_t ce_cam;   /* the camera impulse and shake */
static void shield_gens_reset(void) {}   /* #142: no shield scenery here (level.c's own empty pair without shields) */
static void shield_rows_load(const char *path) { (void)path; }
#include "aivox.h"
static aivox_t aivox;   /* level.c: the unit vocals of the loaded BSP; empty here */
void aivox_vocals_row(const aivox_t *a) { (void)a; }   /* #111: the level exit's vocals row (src/aivox.c); no serial row here */
#include "death_timer.h"
static death_timer_t death_clock;   /* level.c: the death / game_lost revert clock */
static int populate_waiting;   /* level.c SPAWN CAP: no body waits in the harness (tests/test_spawn_cap.py) */
static void populate_actors(void) {}
static int map_lost;               /* game_lost (CAMP_LOST, d40): a10 compiles none */
static unsigned char cryo_hatch_open[CAMPAIGN_MAX_OBJECTS], cryo_exit_active[CAMPAIGN_MAX_OBJECTS], cryo_seated[CAMPAIGN_MAX_OBJECTS];   /* the a10 cryotube choreography (level.c): not under test here */
static void cryo_choreo_stop_exits(void) {}
static const campaign_volume_t *section_volume;   /* level.c: the level select start volume, settled once the collision is loaded; not under test here */
static void cryo_choreo_event(uint32_t object, uint32_t action) { (void)object; (void)action; }
static void vehicle_checkpoint_eye(float eye[3]) { memcpy(eye, cam, 12); }
static void vehicle_checkpoint_save(void) {}
static void vehicle_checkpoint_restore(void) {}
static void hud_game_screen(int kind,int arg,uint32_t rgb,int now) { (void)kind;(void)arg;(void)rgb;(void)now; }
static void hud_game_autosave(int begin,int now) { (void)begin;(void)now; }
static void scripted_effect(const float pos[3],uint32_t sound,float radius) { (void)pos;(void)sound;(void)radius; }
static void hud_game_item(int string_index,int quantity,int ticks) { (void)string_index;(void)quantity;(void)ticks; }
static void loading_set_tick(void (*tick)(void)) { (void)tick; }
static void loading_show(const char *stage,const char *asset) { (void)stage;(void)asset; }
static void loading_title_level(void) {}   /* G7: level_campaign names the level on the loading screen (draw only) */
static int disc_prompt_ensure(unsigned map) { (void)map; return 1; }   /* src/disc_prompt.c (6409e51): the map is on the inserted disc */
static const char *loading_last_stage(void) { return ""; }   /* level_campaign's done: summary (c09c177) */
static const char *loading_last_asset(void) { return ""; }
static int theatre_scene=-1;   /* level.c: the theatre's single scene (F-THEATRE); this harness never plays one */
static struct { uint32_t played; int dirty; } *pause_menu;   /* level.c: the pause menu (RECORDINGS mark); NULL here, so the mark is skipped */
static uint32_t recording_mark(uint32_t played, unsigned map, unsigned scene) { (void)map;(void)scene; return played; }
static void campaign_fail(const char *text) { if(!campaign_error[0]) snprintf(campaign_error,sizeof(campaign_error),"%s",text); }   /* level.c: a failing step names itself (c09c177) */
void rumble_scripted_values(float low,float high) { (void)low;(void)high; }   /* rumble.h declares them extern */
void rumble_scripted_start(float maximum,float attack) { (void)maximum;(void)attack; }
void rumble_scripted_stop(float duration) { (void)duration; }
static void chief_light_keep_over(int status) { (void)status; }   /* level.c: the Chief's light over a scripted status; not in these tests */
float coll_eye_offset(float head) { return head+.12f; }
float coll_eye_over_body_centre(float head) { (void)head; return .226f; }   /* F109: stands in for collision.c (standing value), campaign_step's body centre */
int coll_trace(const float a[3],const float b[3],float radius,coll_trace_t *trace) {
    (void)a;(void)b;(void)radius;trace->fraction=1;return 0; /* no firing in these lifecycle tests */
}
int coll_model_trace(const coll_model_t *m,const float a[3],const float b[3],float radius,coll_trace_t *trace) { (void)m;return coll_trace(a,b,radius,trace); }
static int dialogue_init(const char *path) { (void)path; ++audio_live; return 0; }
static void dialogue_shutdown(void) { if(audio_live>0) --audio_live; }   /* a map without a dialogue index shuts down what is not up */
static void dialogue_stop(void) { ++stop_calls; }
static uint32_t dialogue_duration_ms(uint32_t tag) { return tag==42 ? 100 : 0; }
static void dialogue_music_stop(void) {}
static void dialogue_music_stop_tag(uint32_t tag) { (void)tag; }
static void dialogue_music_set_alternate(uint32_t tag,int on) { (void)tag;(void)on; }
static int campaign_music_alt;
static void dialogue_music_kill(void) {}
static int dialogue_music_start(uint32_t tag,int volume) { (void)tag;(void)volume;return 0; }
static void dialogue_set_volumes(int voice,int music) { (void)voice;(void)music; }
static int load_package(campaign_t *c,const char *path) { (void)path;return campaign_load(c,package_path); }
static int load_scenes(const char *path) { (void)path;return fail_scene_load?-1:cinematic_load(scene_path); }
static int scene_skipped;   /* level.c: the last baked scene ended on START (this stub never skips) */
static int scene_merged_done=-1;   /* level.c: the scene the last one carried to its end (cinematic_scene_merged) */
static int play_campaign_scene(unsigned scene,const video_t *video) {
    (void)video;
    if(!map_has_cinematics(map_current())) return 0;   /* the chain tests run the a10 script as a30 / a50: no cinematics are loaded there */
    ++scene_runs;
    assert(cinematic_start(scene)==0);
    if(!scene_skip) {
        int active=1;
        for(unsigned frame=0;active==1 && frame<40000;frame++) {
            cinematic_event_t event;while(cinematic_pop_event(&event)) {}
            active=cinematic_update(1.0f/30);
        }
        assert(active==0);
    }
    cinematic_stop();return 0;
}
static int level_view(const char *name,const controls_t *controls,const video_t *video,int resume) {
    (void)controls;(void)video;(void)resume; assert(name && audio_live==(map_has_dialogue(map_current()) ? 1 : 0));
    ++level_view_calls;
    if(win_stub) { --win_stub;return 4; }   /* the map is won */
    if(skip_stub) {   /* work item F: accept in the skip window (level_view returns 5 with the window open) or a retry without one */
        if(skip_stub==1) { skip_window=1;skip_saved=1; }
        skip_stub=0;
        return 5;
    }
    reverted_seen=campaign.reverted;
    if(retry_before_checkpoint && level_view_calls<=retry_before_checkpoint) {
        /* Death before a usable save: OpenCE resets the mission. */
        checkpoint_valid=0;gameplay.player.dead=1;gameplay.player.health=0;
        return 5;
    }
    return 1; /* pause at first gameplay handoff */
}
static void campaign_credits(int music_volume) { (void)music_volume; ++thanks_calls; }
#define campaign_load load_package
static size_t resource_peak_ram, resource_peak_vram;static uint32_t resource_peak_audio;
static int door_collision_load(const char *path) { (void)path;return 0; }
static int objcoll_load(const char *path) { (void)path;return 0; }
static int objcoll_load_features(const char *path) { (void)path;return 0; }
static int door_features_load(const char *path) { (void)path;return 0; }
static uint32_t door_feat_count;
static int objcoll_features_loaded(void) { return 0; }
typedef int (*objects_stub_fn)(void);
static int level_objects_gather(void) { return 0; }
static void bipmove_set_objects(objects_stub_fn fn, void *user) { (void)fn;(void)user; }
#define cinematic_load load_scenes
'''
        main = r'''
int main(int argc,char **argv) {
    assert(argc==3);package_path=argv[1];scene_path=argv[2];
    {   /* level_campaign loads the map's weapons.bin before the start state; level_set_map is a stub here, so the table is loaded once, from next to the package */
        char wpath[512];snprintf(wpath,sizeof wpath,"%s",argv[1]);
        for(int cut=0;cut<2;cut++){char *a=strrchr(wpath,'/'),*b=strrchr(wpath,'\\');if(b>a)a=b;assert(a);*a=0;}   /* <map>/campaign/<map>.dccp -> <map> */
        strcat(wpath,"/weapons.bin");
        if(weapon_defs_load_file(wpath)!=0) { printf("harness: no weapons.bin at %s\n",wpath);return 4; }   /* not an assert: it must survive NDEBUG */
    }
    campaign_snapshot_t watched;
    static gameplay_t watched_combat;
    weapon_t watched_weapon;
    devices_t watched_devices;
    assert(level_campaign(1,1,NULL,NULL,180)==1 && scene_runs==1 && !audio_live);
    watched=campaign.state;assert(gameplay_copy(&watched_combat,&gameplay)==0);watched_weapon=weapon;watched_devices=devices;
    float watched_eye[3];memcpy(watched_eye,cam,12);
    scene_skip=1;
    assert(level_campaign(1,1,NULL,NULL,180)==1 && scene_runs==2 && !audio_live);
    assert(!memcmp(&watched,&campaign.state,sizeof(watched)));
    assert(gameplay_same(&watched_combat,&gameplay));
    assert(!memcmp(&watched_weapon,&weapon,sizeof(weapon)));
    assert(!memcmp(&watched_devices,&devices,sizeof(devices)));
    assert(!memcmp(watched_eye,cam,12));
    /* OpenCE game_state_revert resets the map when no save exists. A death
       before the first checkpoint must reach a fresh playable handoff. */
    retry_before_checkpoint=2;level_view_calls=0;
    int earlier_scenes=scene_runs;
    assert(level_campaign(1,3,NULL,NULL,180)==1);
    assert(level_view_calls==3 && scene_runs==earlier_scenes+3);
    assert(campaign_valid && !gameplay.player.dead && gameplay.player.health==100);
    assert(campaign.state.difficulty==3 && !audio_live);
    retry_before_checkpoint=0;
    autosave_request(&autosave,AUTOSAVE_SAFE);campaign.saving=1;
    assert(campaign_begin_state(1)==0 && !autosave.saving && !campaign.saving);   /* main_reset_map: a new map starts with no request */
    /* Checkpoint owns values, not live pointers: inventory, reload, actor/pickup
       history, RNG, doors and script state all survive corruption of live state. */
    campaign.pending_valid=0;campaign.state.status=CAMP_PLAYING;
    gameplay.rng=0x12345678;gameplay.player.health=37;gameplay.player.grenades=3;
    weapon.mag=7;weapon.reserve=19;weapon.reload_t=.75f;
    devices.dev[3].valid=1;devices.dev[3].position=.4f;devices.dev[3].position_velocity=.01f;devices.dev[3].power=1;
    devices.groups[0].value=.8f;devices.group_count=1;devices.dev[3].position_group=0;devices.tick=77;
    campaign_armed=1;cam[0]=12;cam[1]=34;cam[2]=56;yaw=.4f;pitch=-.2f;
    player_head=COLL_CROUCH_HEAD;player_fall=-.7f;player_grounded=1;gameplay.player.crouched=1;
    save_checkpoint();assert(checkpoint_valid);
    gameplay.rng=1;gameplay.player.health=0;gameplay.player.dead=1;
    player_head=COLL_HEAD;player_fall=3;player_grounded=0;gameplay.player.crouched=0;
    weapon.mag=0;weapon.reserve=0;weapon.reload_t=0;
    devices.dev[3].position=0;devices.dev[3].position_velocity=0;devices.groups[0].value=0;devices.tick=0;campaign_armed=0;
    cam[0]=0;yaw=0;pitch=0;player_death_resets=0;air_time=2;weapon.melee_ticks=9;voice_read=5;voice_write=7;voice_started=1;
    assert(restore_checkpoint()==0);
    assert(gameplay_same(&gameplay,&checkpoint.combat) && gameplay.persistent!=checkpoint.combat.persistent);   /* restored by the deep copy, never aliased */
    assert(!memcmp(&weapon,&checkpoint.weapon,sizeof(weapon)));
    assert(!memcmp(&devices,&checkpoint.doors,sizeof(devices)));
    assert(devices.dev[3].position==.4f && devices.dev[3].position_velocity==.01f && devices.groups[0].value==.8f && devices.tick==77);
    assert(!memcmp(&campaign.state,&checkpoint.script,sizeof(campaign.state)));
    assert(cam[0]==12 && cam[1]==34 && cam[2]==56 && yaw==.4f && pitch==-.2f && campaign_armed);
    assert(player_head==COLL_CROUCH_HEAD && player_fall==-.7f && player_grounded==1 && gameplay.player.crouched==1);
    assert(player_death_resets==1 && !air_time && !weapon.melee_ticks && !voice_read && !voice_write && !voice_started && stop_calls>0);
    /* work item F: the cinematic skip window, its checkpoint and the revert */
    skip_window=skip_saved=0;
    campaign.pending_valid=1;campaign.pending=(campaign_event_t){960,CAMP_CAMERA,1,CAMP_CAMERA_SKIP,0};campaign.reverted=1;
    assert(campaign_events(0)==0 && skip_window==1 && !skip_saved && campaign.reverted==0);      /* cinematic_skip_start_internal: the window opens, game_reverted is over */
    gameplay.player.dead=0;campaign.pending_valid=0;
    save_checkpoint();
    assert(skip_saved);                                                                            /* the save the script asked for arms the revert */
    campaign.pending_valid=1;campaign.pending=(campaign_event_t){961,CAMP_CAMERA,0,CAMP_CAMERA_SKIP,0};campaign.reverted=1;
    assert(campaign_events(0)==0 && !skip_window && !skip_saved && campaign.reverted==0);        /* cinematic_skip_stop */
    campaign.pending_valid=0;
    save_checkpoint();
    assert(!skip_saved);                                                                           /* a checkpoint outside the window arms nothing */
    checkpoint_valid=1;campaign_valid=1;
    skip_stub=1;reverted_seen=-1;level_view_calls=0;
    assert(level_campaign(3,1,NULL,NULL,180)==1);
    assert(level_view_calls==2 && reverted_seen==1 && !skip_window && !skip_saved);   /* the skip: restore_checkpoint, then the script that resumes sees game_reverted */
    /* H (checkpoint audit): main_revert_map / main_reset_map / main_skip_cinematic clear saving_map. A request left over from the lost timeline (a no-time-out save the
       script asked for before the player died) must not fire after the revert: the restored script sits AFTER that game_save, nobody would ask again. */
    autosave_request(&autosave,AUTOSAVE_NO_TIMEOUT);campaign.saving=1;autosave.completed=1;
    assert(autosave.saving && autosave.completed);
    skip_stub=2;reverted_seen=-1;level_view_calls=0;   /* a retry from the pause menu or a death: no window */
    assert(level_campaign(3,1,NULL,NULL,180)==1);
    assert(!autosave.saving && !autosave.completed && !campaign.saving);
    assert(level_view_calls==2 && reverted_seen==1 && !skip_window && !skip_saved);                 /* so is any other revert (OpenCE game_state_reverted is true on the tick of every game_state_revert) */
    gameplay.rng=9;campaign.pending_valid=1;save_checkpoint();assert(checkpoint.combat.rng==0x12345678);
    campaign.pending_valid=0;gameplay.player.dead=1;save_checkpoint();assert(checkpoint.combat.rng==0x12345678);
    gameplay.player.dead=0;checkpoint.script.generation++;
    assert(restore_checkpoint()==-1 && gameplay.rng==9);checkpoint.script.generation--;
    /* Failed handlers preserve the exact pending event. Successful equipment
       and checkpoint effects acknowledge once, before snapshotting. */
    campaign.track_count=0;campaign.state.stage=0;campaign.state.status=CAMP_PLAYING;
    campaign.pending_valid=1;campaign.pending_track=CAMPAIGN_NONE;
    campaign.pending=(campaign_event_t){900,CAMP_TELEPORT,campaign.point_count,0,0};
    assert(campaign_events(0)==-1 && campaign.pending_valid && campaign.pending.id==900);
    campaign.pending=(campaign_event_t){901,CAMP_MOVIE,1,0,0};
    assert(campaign_events(0)==3 && campaign.pending_valid && campaign.pending.id==901);
    assert(campaign_ack(&campaign,999)==-1 && campaign.pending_valid);
    campaign.pending=(campaign_event_t){902,CAMP_EQUIPMENT,0,0,0};
    assert(campaign_events(0)==0 && !campaign.pending_valid && campaign_armed && gameplay.player.grenades==2);
    campaign.pending_valid=1;campaign.pending=(campaign_event_t){903,CAMP_CHECKPOINT,0,0,0};
    /* a checkpoint is a request (main.c:1616): the state is written once the world is safe, four checks 11 ticks apart (34 ticks) */
    gameplay.rng=77;assert(campaign_events(0)==0 && !campaign.pending_valid && autosave.saving && checkpoint.combat.rng!=77);
    player_grounded=1;campaign.busy=0;
    for(int tick=0;tick<33;tick++) autosave_frame(1.0f/30.0f);
    assert(autosave.saving && checkpoint.combat.rng!=77);
    autosave_frame(1.0f/30.0f);   /* the request is met */
    assert(!autosave.saving && autosave.completed && campaign.saving && checkpoint.combat.rng!=77);   /* work item F: game_saving stays true until the write (the thread that waits for it is then saved AT the wait) */
    autosave_frame(1.0f/30.0f);   /* the write */
    assert(!autosave.saving && checkpoint.combat.rng==77 && !campaign.saving);
    assert(campaign_ack(&campaign,903)==-1);
    /* every script door event reaches the OpenCE group model: group change, power, snap, automatic flag */
    devices_load_scenario(&devices,campaign.doors,campaign.door_count,campaign.groups,campaign.group_count);
    assert(campaign.door_count && campaign.group_count);
    {
        unsigned id=campaign.doors[0].object_name;
        campaign.pending_valid=1;campaign.pending=(campaign_event_t){950,CAMP_DOOR,id,CAMP_DOOR_POSITION_IMMEDIATE,.5f};
        assert(campaign_events(0)==0 && devices.dev[id].position==.5f && devices.dev[id].position_velocity==0);
        campaign.pending_valid=1;campaign.pending=(campaign_event_t){951,CAMP_DOOR,id,CAMP_DOOR_POWER,0};
        assert(campaign_events(0)==0 && devices.dev[id].power==0);
        campaign.pending_valid=1;campaign.pending=(campaign_event_t){952,CAMP_DOOR,id,CAMP_DOOR_AUTOMATIC,0};
        assert(campaign_events(0)==0 && (devices.dev[id].mflags&1));
        campaign.pending_valid=1;campaign.pending=(campaign_event_t){953,CAMP_DOOR,0,CAMP_DOOR_GROUP_IMMEDIATE,.25f};
        assert(campaign_events(0)==0 && devices.groups[0].value==.25f);
        campaign.pending_valid=1;campaign.pending=(campaign_event_t){954,CAMP_DOOR,0,CAMP_DOOR_GROUP,.75f};
        assert(campaign_events(0)==0 && devices.groups[0].value==.75f);
        campaign.pending_valid=1;campaign.pending=(campaign_event_t){955,CAMP_DOOR,id,CAMP_DOOR_POSITION,1};
        assert(campaign_events(0)==0 && devices.groups[devices.dev[id].position_group].value==1);
    }
    /* A second scripted impulse replaces the same currently playing sound
       and any queued repeat, while an unrelated conversation line stays. */
    voice_read=0;voice_write=3;voice_started=1;
    voice_queue[0].tag=42;voice_queue[1].tag=99;voice_queue[2].tag=42;
    int prior_stops=stop_calls;
    campaign.pending_valid=1;campaign.pending=(campaign_event_t){904,CAMP_DIALOGUE,42,1,1};
    assert(campaign_events(0)==0 && !campaign.pending_valid);
    assert(stop_calls==prior_stops+1 && !voice_started);
    assert(voice_read==1 && voice_write==3 && voice_queue[1].tag==99 && voice_queue[2].tag==42);
    /* #191 CAMP_SOUND_AT: the impulse of tag 77 queued with its source (an object name; an ai reference with no living unit: none), volume and distances */
    voice_read=voice_write=0;voice_started=0;
    campaign.pending_valid=1;campaign.pending=(campaign_event_t){906,CAMP_SOUND_AT,77u|128u<<24,192u|1280u<<16,-6.0f};
    assert(campaign_events(0)==0 && !campaign.pending_valid && voice_write==1);
    assert(voice_queue[0].tag==77 && voice_queue[0].volume==128 && voice_queue[0].source==(VOICE_OBJECT|5u) && voice_queue[0].distance==(192u|1280u<<16) && voice_queue[0].participant==0xFFFFu);
    campaign.pending_valid=1;campaign.pending=(campaign_event_t){907,CAMP_SOUND_AT,78u|3u<<16|255u<<24,192u|1280u<<16,(float)(2u<<22|200u<<14|16000u)};
    assert(campaign_events(0)==0 && voice_write==2 && voice_queue[1].tag==78 && voice_queue[1].volume==255 && voice_queue[1].source==0xFFFFFFFFu);
    voice_read=voice_write=0;
    /* Erase discards saved combat state; a later place starts fresh. */
    assert(campaign.spawn_count);
    const campaign_spawn_t *first=&campaign.spawns[0];
    uint32_t datum=first->encounter;
    int actor=gameplay_spawn(&gameplay,first->id,(uint16_t)first->encounter,first->model_tag,
                             (uint8_t)first->kind,(uint8_t)first->faction,first->pos,first->yaw);
    assert(actor>=0);
    gameplay.actors[actor].health=7;
    gameplay_suspend_actor(&gameplay,actor);
    campaign.pending_valid=1;campaign.pending=(campaign_event_t){905,CAMP_ERASE,datum,0,0};
    assert(campaign_events(0)==0 && !campaign.pending_valid);
    campaign.pending_valid=1;campaign.pending=(campaign_event_t){906,CAMP_SPAWN,datum,0,0};
    assert(campaign_events(0)==0 && !campaign.pending_valid && campaign_spawn_alive(&campaign,first->id));
    actor=gameplay_spawn(&gameplay,first->id,(uint16_t)first->encounter,first->model_tag,
                         (uint8_t)first->kind,(uint8_t)first->faction,first->pos,first->yaw);
    assert(actor>=0 && gameplay.actors[actor].health>7);
    /* Mission chain (work item I): main.c main_won_map_private level+1 -> ui_set_next_level. A won compiled map begins the next compiled map at the same
       difficulty with a won save; the last compiled map ends on the thanks screen; Continue after a win walks the same chain. */
    {
        scene_skip=1;set_map_calls=0;save_wins=0;thanks_calls=0;
        map_select(MAP_A10);win_stub=1;
        assert(level_campaign(1,2,NULL,NULL,180)==1);
        assert(set_map_calls==1 && set_map_last==1 && map_current()==1 && save_wins==1 && thanks_calls==0 && campaign.state.difficulty==2 && campaign_valid);   /* a10 -> a30 */
        map_select(1);set_map_calls=0;save_wins=0;win_stub=1;
        assert(level_campaign(1,3,NULL,NULL,180)==1);
        assert(set_map_calls==1 && set_map_last==2 && map_current()==2 && save_wins==1 && thanks_calls==0 && campaign.state.difficulty==3);   /* a30 -> a50, not the thanks screen */
        map_select(2);set_map_calls=0;save_wins=0;win_stub=1;
        assert(level_campaign(1,3,NULL,NULL,180)==1);
        assert(set_map_calls==1 && set_map_last==3 && map_current()==3 && save_wins==1 && thanks_calls==0 && campaign.state.difficulty==3);   /* a50 -> b30 (work item K1), not the thanks screen */
        set_map_calls=0;save_wins=0;win_stub=1;
        assert(level_campaign(1,3,NULL,NULL,180)==1);
        assert(set_map_calls==1 && set_map_last==4 && map_current()==4 && save_wins==1 && thanks_calls==0 && campaign.state.difficulty==3);   /* b30 -> b40 (work item L1), not the thanks screen */
        for(unsigned next=5;next<MAP_COUNT;next++) {   /* disc 2 bring-up: every map is compiled, b40 -> c10 -> c20 -> c40 -> d20 -> d40 */
            set_map_calls=0;save_wins=0;win_stub=1;
            assert(level_campaign(1,3,NULL,NULL,180)==1);
            assert(set_map_calls==1 && set_map_last==next && map_current()==next && save_wins==1 && thanks_calls==0 && campaign.state.difficulty==3);
        }
        set_map_calls=0;save_wins=0;win_stub=1;
        assert(level_campaign(1,3,NULL,NULL,180)==0);
        assert(set_map_calls==0 && save_wins==1 && thanks_calls==1 && !campaign_valid && !checkpoint_valid && !audio_live);   /* d40 is the last map (main.c: past the last level, the credits): thanks + won save */
        /* CONTINUE after a win (the VMU file decides): the next compiled map, or the last one again */
        save_t *won=calloc(1,sizeof(*won));assert(won);
        static const struct { unsigned saved, expect; } continues[] = { {0,1}, {1,2}, {2,3}, {3,4}, {4,5}, {5,6}, {6,7}, {7,8}, {8,9}, {9,9} };
        for(unsigned i=0;i<10;i++) {
            won->map=(uint8_t)continues[i].saved;won->difficulty=1;won->won=1;won->bsp=0;
            vmu_size=save_pack(won,vmu_blob,sizeof(vmu_blob));assert(vmu_size);
            set_map_calls=0;set_map_last=99;
            assert(level_campaign(5,3,NULL,NULL,180)==1);
            assert(set_map_calls==1 && set_map_last==continues[i].expect && map_current()==continues[i].expect && campaign.state.difficulty==1);
        }
        free(won);vmu_size=0;map_select(MAP_A10);
        /* a save of another build of the package (save_apply refuses it, as the harness stub always does): nothing of it is applied, the level starts anew at the
           saved difficulty, no error, and the loading screen says so (the per-difficulty squads of encounters.c:2205 changed every package) */
        save_t *old=calloc(1,sizeof(*old));assert(old);
        old->map=0;old->difficulty=2;old->won=0;old->bsp=0;
        vmu_size=save_pack(old,vmu_blob,sizeof(vmu_blob));assert(vmu_size);
        banner_text=NULL;campaign_error[0]=0;set_map_calls=0;
        assert(level_campaign(5,3,NULL,NULL,180)==1);
        assert(map_current()==MAP_A10 && campaign.state.difficulty==2 && campaign_valid && !campaign_error[0] && banner_text && strstr(banner_text,"ANOTHER BUILD"));
        free(old);vmu_size=0;
    }
    campaign_free(&campaign);
    fail_scene_load=1;
    assert(level_campaign(1,1,NULL,NULL,180)<0);
    assert(!campaign_valid && !checkpoint_valid && !audio_live);
    assert(campaign_error[0]);
    puts("level campaign integration: watched/skip parity, complete checkpoint values, stable event acknowledgements passed");
    return 0;
}
'''
        (ROOT / "build").mkdir(exist_ok=True)   # a fresh clone has no build/ (gitignored); the scratch stays off C:
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:
            tmp = Path(tmp)
            path = tmp / "integration.c"
            path.write_text(prefix + "static struct {\n" + checkpoint.group() + "} checkpoint;\n" + "\n".join(functions) + main)
            exe = tmp / "integration.exe"
            subprocess.run([gcc, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Wno-unused-function", "-Werror",
                            "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(path),
                            *[str(ROOT / "src" / name) for name in ("campaign.c", "ai.c", "ai_nav.c", "autosave.c", "cinematic.c", "gameplay.c",
                                                                    "devices.c", "weapon.c", "map.c", "savegame.c", "vehicle.c")],
                            "-lm", "-o", str(exe)], check=True)
            subprocess.run([str(exe), str(package), str(scene_data)], check=True)


if __name__ == "__main__":
    unittest.main()
