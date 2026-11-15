/* Compact a10 campaign adaptation. Disk data contains no pointers or raw HSC. */
#ifndef CAMPAIGN_H
#define CAMPAIGN_H
#include <stdint.h>

#define CAMPAIGN_VERSION 7u   /* 2: campaign_spawn_t.flags (dce-map-editor 'disabled' spawns); 3: header flags, 16 BSPs;
                               * 4: machine rows (type, groups, tag velocities, bounds), device group table;
                               * 5: CAMP_WAKE and dormant tracks (vehicles spec D2), 160 tracks, 64 conversations;
                               * 6: 192 tracks, spawn faction 5 (GP_UNUSED6), AI_OP_SET_BLIND / AI_OP_SET_DEAF (same row layouts as 5);
                               * 7: campaign_spawn_t without its 8 x 3 waypoint block (156 -> 60 bytes): waypoint_first / _count index the waypoint table
                               *    after the groups (header reserved[1] = its points); nearly no row has waypoints (c40 758 of 781 none) */
#define CAMPAIGN_FACTION_LAST 5   /* campaign_spawn_t.faction: GP_NEUTRAL..GP_UNUSED6 (gameplay.h; level.c asserts it equals GP_FACTIONS - 1) */
#define CAMPAIGN_MAX_BSPS 16  /* b40 and c40 have 13 */
#define CAMPAIGN_FLAG_A10_STAGES 1u   /* a10's cryo / bridge stage gates hold BSP switches (an Alpha package has none) */
#define CAMPAIGN_MAX_TRACKS 192  /* a10 needs 96 or fewer; a30 compiles to 103 (18 automatic entry points and the dormant scripts they wake); b40 compiles to 170 without INLINE_DORMANT (160 until CAMPAIGN_VERSION 6) */
#define CAMPAIGN_TRACK_GATE_MASK 0xffu   /* campaign_track_t.gate: the stage the track starts at (0..2) ... */
#define CAMPAIGN_TRACK_DORMANT 0x100u    /* ... and bit 8: a dormant script, not running until a CAMP_WAKE of it (hs_runtime.c script type dormant) */
#define CAMPAIGN_MAX_GLOBALS 128
#define CAMPAIGN_RANDOM_SITES 64      /* begin_random sites with their own run mask (#359): a50 compiles 48 (13 nested in another's child), b40 26, a30 12, d40 7 */
#define CAMPAIGN_RANDOM_CHILDREN 16   /* children of one site the 16-bit mask holds (OpenCE allows 32, hs_compile.c:430; the most any map has is d40's 14); more run in order */
#define CAMPAIGN_MAX_ENCOUNTERS 96   /* c40 has 67 scenario encounters, c20 81 (64 until the disc 2 bring-up; a multiple of 32: the blind / deaf bit arrays) */
#define CAMPAIGN_DISC1_ENCOUNTERS 64 /* the encounter limit of the maps before c10 (map index < CAMPAIGN_DISC2_MAP, convert_campaign.py enforces it): their save files keep the
                                     * 64 encounter wide blind / deaf arrays of SAVE_VERSION 6 (savegame.c save_encounter_words), byte for byte the v0.3.0 layout */
#define CAMPAIGN_DISC2_MAP 5         /* map.h index of c10, the first map of disc 2 */
#define CAMPAIGN_MAX_OBJECTS 640   /* a10 needs 522, b40 491; level.c DEVICE_NAMES must equal this */
#define CAMPAIGN_MAX_GROUPS 32     /* scenario device groups (a50 has 26) */
#define CAMPAIGN_MAX_SPAWNS 1280  /* c10 1249 rows, d40 958, c20 854, c40 781 (one per actor of the largest difficulty count, encounters.c:2205, tools/assets/convert_campaign.py MAX_SPAWNS; OpenCE places one unit per actor,
                                   * an infection form's too: actors.c:2650 actor_swarm_attach_unit); a multiple of 32 (the spawn bit arrays). Only the snapshot's arrays are this size; the heavy
                                   * per-spawn tables (ai.h ai_state_t, gameplay.h persistent records, level.c scratch) are sized to the campaign's rows at load */
#define CAMPAIGN_DISC1_SPAWNS 768  /* the row limit of the maps before c10 (map index < CAMPAIGN_DISC2_MAP, convert_campaign.py enforces it): their save files keep the 768 row layout of
                                   * SAVE_VERSION 6 (savegame.c save_spawn_rows), byte for byte the v0.3.0 files */
#define CAMPAIGN_NONE 0xffffffffu
#define CAMPAIGN_GLOBAL_STAGE 127u
#define CAMPAIGN_MAX_NAV 4   /* OpenCE MAXIMUM_NUMBER_OF_NAV_POINTS (hud_nav_points.c) per player */

enum { CAMP_MOVIE, CAMP_SPAWN, CAMP_ERASE, CAMP_CHECKPOINT, CAMP_OBJECTIVE,
       CAMP_EQUIPMENT, CAMP_TELEPORT, CAMP_DOOR, CAMP_DIALOGUE, CAMP_WIN,
       CAMP_BSP, CAMP_TUTORIAL, CAMP_KILL, CAMP_MUSIC,
       CAMP_RUMBLE_SET, CAMP_RUMBLE_START, CAMP_RUMBLE_STOP,
       CAMP_NAV_ON, CAMP_NAV_OFF,     /* NAV_ON: arg cutscene flag (or CAMP_NAV_OBJECT | scenario object name), aux hudg arrow, value z offset; NAV_OFF: arg likewise */
       CAMP_EFFECT,                   /* effect_new at a cutscene flag: arg flag, aux the effect's snd! tag (CAMPAIGN_NONE none), value fireball radius */
       CAMP_ACTOR,                    /* staging op on an ai reference: arg the ai ref, aux CAMP_ACTOR_*, value the absolute health for CAMP_ACTOR_HEALTH */
       CAMP_HELP,                     /* scripted HUD help: aux CAMP_HELP_*, arg the bool / message index / help screen */
       CAMP_OBJECT,                   /* object_create (aux 0) / object_destroy (aux 1) of the named scenario object arg (hs_library_external.c:451, :474) */
       CAMP_AI,                       /* scripted AI order (src/ai.h AI_OP_*, the event value): arg an ai reference, aux the second reference, a list or a flag */
       CAMP_CONVERSATION,             /* ai_conversation arg: aux 0 begins (the level decides conv_status: 1 plays, 5 unable), aux 1 ends (status 6) */
       CAMP_SCREEN,                   /* presentation: aux CAMP_SCREEN_*, arg the flag / string index / ticks, value the packed rgb of a fade; TITLE: value = up_time ticks | no_shadow << 12 */
       CAMP_SHAKE,                    /* player_effect_set_max_translation (aux 0) / _rotation (aux 1): arg the first of three consecutive globals */
       CAMP_PLAYER,                   /* the player's unit and controls: aux CAMP_PLAYER_*, arg and value as listed there */
       CAMP_CAMERA,                   /* scripted camera and cinematic mode: aux CAMP_CAMERA_* */
       CAMP_WAKE,                     /* wake a dormant HSC track; aux 1 = PARK it: (sleep -1 <script>) (hs_runtime.c hs_evaluate_sleep :2570-2645) puts the thread to sleep until a wake = its dormant bit again */
       CAMP_CHOREO,                   /* a10 cryotube's render-only unit animation state */
       CAMP_VEHICLE,                  /* a script op on a gameplay vehicle (vehicles spec P-B5): aux = CAMP_VEH_* | vehicle object name << 8, see below */
       CAMP_ALLEGIANCE,               /* ai_allegiance (value 1) / ai_allegiance_remove (value 0): arg and aux the two OpenCE game teams, see below */
       CAMP_HUD_TIMER,                /* the scripted HUD timer (interface/hud_messaging.c): aux CAMP_TIMER_*, see below; campaign_ack applies it to the snapshot */
       CAMP_LOST,
       CAMP_TARGET,
       CAMP_ANIM,
       CAMP_PERM,
       CAMP_SOUND_CLASS,
       CAMP_GC,
       CAMP_SOUND_AT };               /* #191 sound_impulse_start with a source object (game_sound.c:525 scripted_sound_new): arg = the snd! tag | list_get n << 16 | volume (scale * 255) << 24;
                                       * aux = minimum | maximum << 16 distance in 1/64 wu; value = the source: >= 0 an ai reference (scope << 22 | child << 14 | encounter, CAMP_AI_NAMED: scope 3,
                                       * the named biped in the encounter bits), < 0 the scenario object name -(value + 1). Otherwise the CAMP_DIALOGUE aux 1 impulse. */                     /* garbage_collect_now (objects.c:514 object_globals->force_garbage_collection): the unseen, not placed bodies go (level.c, corpse_collect) */            /* sound_class_set_gain (sound/sound_classes.c): arg the class name's entry in campaign/customanim.bin, aux the ticks to get there, value the gain */                   /* object_set_permutation (hs_library_external.c:638 -> objects.c object_permute_region): aux 0: arg the scenario object name; aux 1: arg an ai reference and value bits 8.. the unit's index in it + 1 (list_get n); value low byte: the region|permutation entry of campaign/customanim.bin */                   /* custom_animation / custom_animation_list (aux 1) / unit_stop_custom_animation (aux 0) on an ai reference: arg the ai ref, value = clip name index (campaign/customanim.bin) | 256 when the animation interpolates in */                 /* object_can_take_damage (aux 1) / object_cannot_take_damage (aux 0) of a damage target (src/dmgtarget.h, d40's invisible damage detectors): arg the object name */                   /* game_lost (hs.c:10279 main_lost_map): the level reverts to the checkpoint 92 game ticks later, as after the player's death (main.c:2213) */
/* CAMP_HUD_TIMER aux. SET hud_set_timer_time (:696): arg the first of two consecutive globals, minutes then seconds (d40 passes difficulty globals); ticks = 30 * (60 * minutes +
 * seconds) as a short; restarts the timer, unpaused and shown. WARNING hud_set_timer_warning_time (:715): the same two globals give the flash cutoff. POSITION hud_set_timer_position (:723): arg = x | y << 16 (shorts), value the corner (pinned 0..4). SHOW show_hud_timer (:736): value 0 / 1.
 * PAUSE pause_hud_timer (:784): value 0 / 1. */
enum { CAMP_TIMER_SET, CAMP_TIMER_WARNING, CAMP_TIMER_POSITION, CAMP_TIMER_SHOW, CAMP_TIMER_PAUSE };
/* CAMP_ALLEGIANCE (ai/ai_script.c:3297 ai_scripting_allegiance -> game/game_allegiance.c:477 game_allegiance_create; :2758 ai_scripting_allegiance_remove -> :555
 * game_allegiance_remove). arg and aux are game team indexes (game.h _game_team_*: default 0, player 1, human 2, covenant 3, flood 4, sentinel 5, unused6 6 (the sixth port faction, marine_suicidal), unused7..9; below
 * CAMPAIGN_GAME_TEAMS), value 1 makes the pair friendly (not enemies), 0 makes them enemies again. The level maps the teams to the port's factions with
 * gameplay_faction_of_team and edits gameplay_t.friend_mask (gameplay_set_allegiance), which the checkpoint and the save keep (save_t.allegiance): the campaign state
 * itself holds nothing. The compiler (convert_campaign.py allegiance) emits it only for a pair of two different, real factions; player+human is a real pair (GP_PLAYER, GP_HUMAN), friends at the map's start. */
#define CAMPAIGN_GAME_TEAMS 10   /* NUMBER_OF_GAME_TEAMS (game/game_allegiance.h) */
/* CAMP_PLAYER aux. INPUT: arg 0 / 1, player_enable_input (players.c:899). HUD_SHOW / HUD_BLINK: arg the CAMP_HUD_* piece, value 0 / 1 (hud_show_*, hud_blink_*,
 * hud.c). MAX: unit_set_maximum_vitality (unit_scripting_commands.c:21), value the body maximum, arg the shield maximum (0 takes the shield away).
 * CURRENT: unit_set_current_vitality (:46), value the body, arg the shield, both absolute. INVERT_PITCH: arg 0 / 1 (player0_look_invert_pitch).
 * RUMBLE: one motor impulse, value the scale, arg = ticks | motor << 16 (0 low frequency, 1 high).
 * DAMAGE (work item F, hs damage_object on the player: damage.c object_cause_damage): value the upper and arg the lower bound (the bits of a float) of the effect's
 * random_range(damage_lower_bound, damage_upper_bound) (damage.c:1474); the runtime draws the amount and puts it through the shield and body pools. */
enum { CAMP_PLAYER_INPUT, CAMP_PLAYER_HUD_SHOW, CAMP_PLAYER_HUD_BLINK, CAMP_PLAYER_MAX, CAMP_PLAYER_CURRENT, CAMP_PLAYER_INVERT_PITCH, CAMP_PLAYER_RUMBLE, CAMP_PLAYER_DAMAGE,
       CAMP_PLAYER_FACING, /* object_set_facing (player0) flag: arg = the cutscene flag (a point), the player's look turns to its yaw and pitch (hs_library_external.c hs_object_orient :948) */
       CAMP_PLAYER_SUSPENDED, /* unit_suspended (player0) on / off: arg 0 / 1, units.c:2308 unit_scripting_suspended: the unit's physics holds its position (bipeds.c:4003), no fall, no walk */
       CAMP_PLAYER_IGNORED, /* ai_disregard (players) on / off: arg 0 / 1, ai_script.c:4044 ai_scripting_ignore: the actors' perception skips the players (_unit_ignored_by_actors_bit) */
       CAMP_PLAYER_GRENADES, /* ai_grenades on / off: arg 1 / 0, ai.c:1905 ai_globals->grenades_enabled (the AI throws no grenade while off; the default is on) */
       CAMP_PLAYER_PREFERRED, /* ai_prefer_target (players) on / off: arg 1 / 0, ai_script.c:4073 (_unit_preferred_target_bit, actor_perception.c:3816 prop->preferred_target) */
       CAMP_PLAYER_NO_DAMAGE, /* object_cannot_take_damage (players) / object_can_take_damage: arg 1 / 0, damage.c:780 _object_cannot_take_damage_bit (the player's shield and body take no damage, :955, :1229) */
       CAMP_PLAYER_DIALOGUE_TRIGGERS, /* ai_dialogue_triggers on / off: arg 1 / 0, ai.c:566 ai_globals->dialogue_triggers_enabled (off: no idle chatter, no ai_communication_event line; ai_communication.c :3041, :6198; the default is on) */
       CAMP_PLAYER_DAMAGE_SCALE, /* the next CAMP_PLAYER_DAMAGE of this script: arg the shield modifier (float bits), value the body modifier (0: only_hurts_shields), damage.c:923, :1222, :1824 */
       CAMP_PLAYER_UNZOOM /* players_unzoom_all (player_control.c:933): the zoom level goes to none, the zoom sound watcher plays the zoom out */ };
enum { CAMP_HUD_CROSSHAIR, CAMP_HUD_HEALTH, CAMP_HUD_SHIELD, CAMP_HUD_MOTION };
/* CAMP_CAMERA aux. CINEMATIC: arg 0 / 1, cinematic_start / _stop (cinematics.c:188, :242). CONTROL: arg 0 / 1, camera_control (the scripted camera
 * replaces the player's view). SET: camera_set, arg the cutscene camera point (campaign/cameras.bin), value the transition in ticks
 * (camera_scripting.c:277). */
enum { CAMP_CAMERA_CINEMATIC, CAMP_CAMERA_CONTROL, CAMP_CAMERA_SET,
       CAMP_CAMERA_SKIP,     /* cinematic_skip_start_internal / _stop_internal (cutscene/cinematics.c:163, :171): arg 1 / 0, the window in which the accept button reverts the game to the save made right after it */
       CAMP_CAMERA_NEAR_CLIP,
       CAMP_CAMERA_DEAD };   /* camera_set_dead (camera_scripting.c scripted_camera_set_dead :150, dead_camera.c): arg = CAMP_AI_NAMED | the named biped (a spawn row), the scripted camera becomes the dead camera of that unit */   /* cinematic_set_near_clip_distance (rasterizer_cinematics.c:474-482): value the distance, 0 the default; cinematic_stop resets it (cinematics.c:257) */
enum { CAMP_SCREEN_LETTERBOX, CAMP_SCREEN_HUD, CAMP_SCREEN_TITLE, CAMP_SCREEN_FADE_IN, CAMP_SCREEN_FADE_OUT,
       CAMP_SCREEN_FLASH,     /* a damage effect's screen flash (player_effects.c:1282): arg = ticks | alpha8 << 16, value the rgb */
       CAMP_SCREEN_FX };      /* #364 hs cinematic_screen_effect_* in play (src/cinematic.h cinematic_play_screen_fx): aux | op << 8; start arg bit 0 clear; set_filter arg = light lo | hi << 8 |
                               * desaturation lo << 16 | hi << 24 (bytes / 255), value the seconds; tint arg = r << 16 | g << 8 | b */
/* cinematic_show_letterbox (cinematics.c:295), show_hud (hud.c:301), cinematic_set_title (:509; arg = the help text string), fade_in / fade_out
 * (player_effects.c:432, :448; arg = ticks, value = r << 16 | g << 8 | b) */
#define CAMPAIGN_MAX_CONVERSATIONS 64   /* a10 has 20, a30 59 (indices up to 58) */
enum { CAMP_OBJECT_CREATE, CAMP_OBJECT_DESTROY, CAMP_OBJECT_PVS_SET, CAMP_OBJECT_PVS_CLEAR };   /* F103a: object_pvs_set_object / object_pvs_clear (objects.c:550, :575) */
/* CAMP_VEHICLE (vehicles spec P-B5, D4 and D12). aux = op | (the vehicle's scenario object name << 8). The create / destroy of a vehicle are CAMP_OBJECT (P-B3).
 * TELEPORT (hs_object_teleport): arg the cutscene flag. ENTER (unit_scripting_enter_vehicle): arg the unit (CAMP_VEH_UNIT_PLAYER, or an ai reference whose
 * (value >> 16) - 1'th living unit is meant, 0 the first), value & 0xffff the seat label hash (campaign_label_hash: the label is compared whole and without
 * case, like _stricmp). EXIT (unit_scripting_exit_vehicle): the same unit, or CAMP_VEH_UNIT_SELF, the vehicle itself as a unit (a cargo vehicle leaving its
 * carrier). ENTERABLE (unit_set_enterable_by_player): arg 0 / 1. FREE_RIDERS (ai_free_units over vehicle_riders): the actors seated in the vehicle leave AI control.
 * P-C2 (vehicles spec, Pelican + cargo): LOAD_MAGIC (units.c vehicle_load_magic of the player into a seat, at once, no enter clip): arg CAMP_VEH_UNIT_PLAYER, value the seat
 * label hash; HOVER (vehicle_hover): arg 0 / 1; RECORDING (recording_play_and_hover / _and_delete): arg the scenario recording index, value 0 hover at the end, 1
 * delete at the end, 2 (P-C4, a Banshee flown from its pilot's command list: recording = 900 + the list) the pilot dies at the end of the path and the ship falls; CARGO (unit_enter_vehicle of a VEHICLE into a carrier's seat, units.c unit_scripting_enter_vehicle): aux names the CARRIER, arg the cargo vehicle's
 * object name, value the seat label hash.
 * P-C3 (vehicles spec, c_dropship + riders): LOAD_SQUAD (units.c vehicle_scripting_load_magic of an `ai_actors` list): arg the ai reference, value the SEAT MASK (bit n = the
 * n'th seat of the vehicle's type whose lower case label contains the script's substring; the compiler resolves it, the labels are the map module's SEAT_LABELS); the
 * living units of the reference take the free seats of the mask in tag order, at once. UNLOAD (units.c vehicle_scripting_unload): value the seat mask; every unit seated in a
 * seat of the mask leaves it (arg unused, 0). 6 stays reserved.
 * P-C4 (Banshee): LOAD_SQUAD with the driver seat's mask seats the pilot (the Banshee's seat is driver and gunner in the tag); RECORDING plays a flight baked from a command list.
 * P-C5 (lifepods, in-level cutscene F3): CAMERA (camera_set_relative, camera/camera_scripting.c scripted_camera_set with a relative object): aux names the vehicle the camera follows,
 * arg the cutscene camera point (campaign/cameras.bin), value the transition ticks, which must be 0 (a30's one use); the point's position is an offset from the vehicle.
 * Work item E (marines boarding): GO_TO (ai/ai_script.c ai_scripting_go_to_vehicle(_override)): aux names the vehicle, arg the ai reference, value = the SEAT MASK (as LOAD_SQUAD) | 65536 for the
 * override form. The living, placed and resident units of the reference that are not seated walk to the free seats of the mask (src/vehicle.c vehicle_board_order) and sit down. ENTER of a
 * named biped (CAMP_AI_NAMED | the scenario object name as arg, value = hash | 1 << 16) seats the unit of that name at once, resident or not (vehicle_ride_reserve).
 * Work item F (ship presentation): DOOR (units.c unit_open :5436 / unit_close :5448): arg 1 opening, 0 closing; the vehicle plays its unit seat animation slot 27 / 28 once and holds
 * the last frame (a type whose graph has no such clip draws nothing). COLLIDEABLE (objects.c object_scripting_set_collideable :763): arg 1 collideable, 0 the _object_no_collisions_bit.
 * 6 stays reserved. */
enum { CAMP_VEH_TELEPORT = 2, CAMP_VEH_ENTER = 3, CAMP_VEH_EXIT = 4, CAMP_VEH_ENTERABLE = 5, CAMP_VEH_FREE_RIDERS = 10,
       CAMP_VEH_LOAD_MAGIC = 7, CAMP_VEH_HOVER = 8, CAMP_VEH_RECORDING = 9, CAMP_VEH_CARGO = 11, CAMP_VEH_LOAD_SQUAD = 12, CAMP_VEH_UNLOAD = 13, CAMP_VEH_CAMERA = 14,
       CAMP_VEH_GO_TO = 15, CAMP_VEH_DOOR = 16, CAMP_VEH_COLLIDEABLE = 17,
       /* A2 (a30 opening): FIRST_PERSON = camera_set_first_person of a unit the port has only as a camera (the map module's CAMERA_UNITS), seated by its earlier unit_enter_vehicle
        * in an INVISIBLE seat: aux names the vehicle, arg the seat index, value 0. AIM = recording_play of that unit: aux the vehicle, arg the recording, value 0; the aim is the
        * vehpaths.bin row (vehicle object, recording) (recorded_paths.py bake_aim_tracks). */
       CAMP_VEH_FIRST_PERSON = 18, CAMP_VEH_AIM = 19,
       /* 9c P1: AI_EXIT = ai_exit_vehicle (ai/ai_script.c:3840 ai_scripting_exit_vehicle): every living actor of the ai reference (arg) that sits in a vehicle tries to get out
        * (unit_try_and_exit_seat); aux names CAMP_VEH_ANY, value 0. */
       CAMP_VEH_AI_EXIT = 20,
       /* 9c P3 (AI boarding vehicles on their own): AI_ENCOUNTER = ai_vehicle_encounter (ai/ai_script.c :3063): arg the ai reference (CAMPAIGN_NONE: none), value 0; the riders move into
        * that encounter and squad and go back on exit (src/level.c vehicle_rider_encounters). ENTERABLE_DISTANCE / _TEAM / _TYPE / _ACTORS / _DISABLE = ai_vehicle_enterable_* (:1774-1915):
        * DISTANCE value the radius (wu), arg 0; TEAM arg the port faction (GP_*, 255: a team with no port faction), value 0; TYPE arg the port actor kind (GP_*, 255: an actor type
        * with no port kind), value 0; ACTORS arg the ai reference, value 0; DISABLE arg 0, value 0. src/vehicle.h vehicle_enterable_*. */
       CAMP_VEH_AI_ENCOUNTER = 21, CAMP_VEH_ENTERABLE_DISTANCE = 22, CAMP_VEH_ENTERABLE_TEAM = 23, CAMP_VEH_ENTERABLE_TYPE = 24, CAMP_VEH_ENTERABLE_ACTORS = 25,
       CAMP_VEH_ENTERABLE_DISABLE = 26,
       CAMP_VEH_NO_DAMAGE = 27 };   /* object_cannot_take_damage / object_can_take_damage of a vehicle: b = 1 / 0 (damage.c:780 / :758, _object_cannot_take_damage_bit: the body takes none, :1229) */
/* An ai reference of a NAMED biped (work item E, a30 gunner): a scenario biped that the script ai_attach turns into a unit of a squad is a campaign spawn row of that squad, created by its
 * object_create, never by an ai_place. Kind 3 (the top two bits; 0..2 are encounter / platoon / squad) | the scenario object name: matches the one spawn whose flags name that object.
 * Its membership in the encounter and squad (ai_living_count, ai_go_to_vehicle, migration) is the plain encounter / squad match. */
#define CAMP_AI_NAMED 0xC0000000u

#define CAMP_VEH_ANY 1023u   /* the object name field of an EXIT of whatever vehicle the unit sits in (player or actor) */
#define CAMP_VEH_UNIT_PLAYER 0xFFFFFFFFu
#define CAMP_VEH_UNIT_SELF 0xFFFFFFFEu
/* Seat labels travel as 16 bit hashes (FNV-1a over the lower case text, folded): the package has no string table and the labels of one map are checked to be
 * distinct by tests/test_vehicle_scripts.py. Identical to campaign_maps / convert_campaign.py label_hash. */
static inline uint32_t campaign_label_hash(const char *s) {
    uint32_t h=2166136261u;
    for (; *s; ++s) h=(h^(uint32_t)(unsigned char)((*s>='A' && *s<='Z') ? *s+32 : *s))*16777619u;
    return (h^(h>>16))&0xffffu;
}
/* The level answers the vehicle predicates (it owns the vehicle table); no callback: no vehicle exists (false). kind CAMP_VQ_SEAT_TEST: is the occupant of a
 * seat labelled (code & 0xffff) hash in the unit list (code >> 16: 0 = the players)? CAMP_VQ_POSITION: where is the bounding sphere centre of the vehicle named
 * `name` (returns 0 when it does not exist). */
enum { CAMP_VQ_SEAT_TEST, CAMP_VQ_POSITION,
       CAMP_VQ_REC_TIME,
       CAMP_VQ_GOING,        /* ai_going_to_vehicle: the count of units walking to the vehicle (0 when it does not exist) */   /* recording_time (cutscene/recorded_animations.c recorded_animation_time): the ticks the object's recording has left, 0 when none plays */
       CAMP_VQ_HEALTH };   /* unit_get_health of a named vehicle (units/unit_scripting_commands.c:171): -1 when the vehicle does not exist, else its body vitality in thousandths (0 once dead) */
/* a10's cryotube unit-seat animation, kept render-only because its stationary vehi has no physics runtime here.
 * arg: scenario object name (cryotube_1 / cryotube_2); aux: opening, closing, or player exit. */
enum { CAMP_CHOREO_HATCH_OPEN, CAMP_CHOREO_HATCH_CLOSE, CAMP_CHOREO_PLAYER_EXIT, CAMP_CHOREO_PLAYER_ENTER };   /* ENTER: unit_enter_vehicle of the player into a cryotube (units.c unit_scripting_enter_vehicle) */
/* show_hud_help_text, enable_hud_help_flash, hud_set_help_text (hud_messaging.c:624,629: the message only takes while help is shown),
 * display_scenario_help (a modal help screen, ui_widget.c:4789) and player_action_test_reset (player_control.c:1627) */
enum { CAMP_HELP_SHOW, CAMP_HELP_FLASH, CAMP_HELP_TEXT, CAMP_HELP_SCREEN, CAMP_ACTION_RESET };
/* player_control_action_test_*: the actions seen since the last reset (player_control.c:1756 player_control_action_test_note) */
enum { CAMP_ACT_PRIMARY = 1, CAMP_ACT_GRENADE = 2, CAMP_ACT_JUMP = 4, CAMP_ACT_ACTION = 8, CAMP_ACT_ZOOM = 16,
       CAMP_ACT_LOOK_LEFT = 32, CAMP_ACT_LOOK_RIGHT = 64, CAMP_ACT_LOOK_UP = 128, CAMP_ACT_LOOK_DOWN = 256,
       CAMP_ACT_LOOK_ALL = 32 | 64 | 128 | 256, CAMP_ACT_ACCEPT = 512, CAMP_ACT_BACK = 1024 };
/* object_cannot_take_damage / object_can_take_damage (damage.c:764), unit_doesnt_drop_items (units.c:2277),
 * units_set_current_vitality (unit_scripting_commands.c:103, shield 0 only) on the units of an ai reference. */
enum { CAMP_ACTOR_INVULNERABLE, CAMP_ACTOR_VULNERABLE, CAMP_ACTOR_NO_DROP, CAMP_ACTOR_HEALTH,
       /* object_destroy (hs_library_external.c:479 -> object_delete) of (list_get (ai_actors ref) n): the nth living unit of the reference is deleted,
        * no death, no body, no drop, the slot is freed (value = n, campaign_nth_living_spawn). The a30 cont_*_kill scripts use n = 0. */
       CAMP_ACTOR_DESTROY,
       /* units_set_desired_flashlight_state (units.c:1564) over (ai_actors ref): value 1 on, 0 off, on the living units of the reference (CAMPAIGN_SPAWN_F_FLASHLIGHT; src/actor_flashlight.h) */
       CAMP_ACTOR_FLASHLIGHT,
       /* #365 vehicle_load_magic of the living units of the reference into an a10 bridge chair (units.c vehicle_scripting_load_magic): value the chair's scenario object name; level.c
        * chair_seats_frame holds each at the chair's "seat" marker in the seat's idle */
       CAMP_ACTOR_SEAT };
#define CAMPAIGN_SPAWN_F_INVULNERABLE 1u
#define CAMPAIGN_SPAWN_F_NO_DROP 2u
#define CAMPAIGN_SPAWN_F_HEALTH 4u   /* spawn_health is waiting for an actor that has not been created yet */
#define CAMPAIGN_SPAWN_F_FLASHLIGHT 8u   /* the unit's integrated light is on (CAMP_ACTOR_FLASHLIGHT) */
enum { CAMP_PLAYING, CAMP_CINEMATIC, CAMP_FINISHED, CAMP_FAILED };
enum { CAMP_OP_END, CAMP_OP_WAIT, CAMP_OP_DELAY, CAMP_OP_SET, CAMP_OP_EVENT,
       CAMP_OP_BRANCH, CAMP_OP_JUMP,
       CAMP_OP_SWITCH };   /* #359 begin_random: a, b one CAMP_P_RANDOM_PICK of n children; goes to entry `pick` of the CAMP_P_JUMP_TABLE rows from predicate c (n + 1 entries: the children,
                            * then the way out); value 1 on the site's first entry: the run mask clears before the pick */
enum { CAMP_P_CONST, CAMP_P_GLOBAL, CAMP_P_VOLUME, CAMP_P_BSP, CAMP_P_LIVING,
       CAMP_P_DEVICE, CAMP_P_DIFFICULTY, CAMP_P_NOT, CAMP_P_AND, CAMP_P_OR,
       CAMP_P_EQ, CAMP_P_NE, CAMP_P_LT, CAMP_P_LE, CAMP_P_GT, CAMP_P_GE,
       CAMP_P_ADD, CAMP_P_SUB, CAMP_P_MUL, CAMP_P_MAX, CAMP_P_STRENGTH, CAMP_P_SOUND_TIME,
       CAMP_P_RANDOM_RANGE,
       CAMP_P_ACTORS_VOLUME,     /* volume_test_objects(_all) on (ai_actors arg) [list_get n]: value = ((n + 1) * 256 + volume) * 2 + all, n + 1 = 0 the whole list */
       CAMP_P_CAN_SEE,           /* objects_can_see_object / _flag from the player: see CAMP_SEE_* for arg, value = (n + 1) * 1024 + degrees */
       CAMP_P_QUIET,             /* game_all_quiet: not campaign_t.busy, published by the level */
       CAMP_P_ACTION,            /* player_action_test_*: every CAMP_ACT_ bit of arg has been seen since the last reset */
       CAMP_P_GRENADES,          /* unit_get_total_grenade_count of the player: campaign_t.player_grenades */
       CAMP_P_SAVING,            /* game_saving: campaign_t.saving, a checkpoint request is waiting for a safe moment */
       CAMP_P_CL_STATUS,         /* ai_command_list_status of the units of an ai reference: campaign_t.cl_status (1 finished, 2 waiting, 3 running) */
       CAMP_P_SHIELD,            /* unit_get_shield of the player: campaign_t.player_shield, 0..1 (above 1 is overcharge) */
       CAMP_P_RANDOM_INT,        /* binary: random_range a b, the integer in [a, b) */
       CAMP_P_CONV_STATUS,       /* ai_conversation_status (ai_communication.c:2570): 0 not begun, 1 running, 5 unable to begin, 6 finished */
       CAMP_P_LOOK_INVERTED,     /* player0_look_pitch_is_inverted: campaign_t.look_inverted, set by the level */
       CAMP_P_JOYSTICK_NORMAL,   /* player0_joystick_set_is_normal: campaign_t.joystick_normal (a look stick of its own), set by the level */
       /* appended for a30 (vehicles spec P-A4, D3/D4): enum values are never reused */
       CAMP_P_GROUP,             /* device_group_get (devices.c:824 device_group_get_value): the group's actual value, campaign_t.group_value[arg], set by the level */
       CAMP_P_SAFE_SAVE,         /* game_safe_to_save (game.c:538): not campaign_t.unsafe_save, set by the level */
       CAMP_P_SAFE_SPEAK,        /* game_safe_to_speak (game.c:595): not campaign_t.unsafe_speak, set by the level */
       CAMP_P_LIVING_FRACTION,   /* ai_living_fraction (ai_script.c:2026): living units of an ai reference over the units ever placed, 0 when none was */
       CAMP_P_GAME_TIME,         /* game_time: the game tick, campaign_t.game_ticks, set by the level */
       /* appended for the vehicles (P-B5, D12) */
       CAMP_P_VEH_SEAT_TEST,     /* vehicle_test_seat_list (units.c unit_scripting_vehicle_test_seat_list): arg the vehicle's object name, value = seat label hash | list << 16 (0 = players) */
       CAMP_P_VEH_IN_VOLUME,     /* volume_test_objects(_all) over one named vehicle (hs_library_external.c hs_trigger_volume_test_objects: its bounding sphere centre in the volume, false when it
                                  * does not exist): arg the vehicle's object name, value = trigger volume * 2 + 1 for volume_test_objects_all */
       /* appended for the Pelican (P-C2) */
       CAMP_P_VEH_REC_TIME,      /* recording_time of one named vehicle: arg its object name; the ticks its recording has left (the level answers, CAMP_VQ_REC_TIME), 0 when none plays or it does not exist */
       CAMP_P_CAMERA_TIME,
       CAMP_P_WEAPON_READIED,    /* unit_has_weapon_readied of the player (unit_scripting_commands.c:274): the current weapon's definition is arg = the port's weapon kind (WPN_*); campaign_t.player_weapon, set by the level each frame */
       CAMP_P_NIGHT_VISION,
       CAMP_P_VEH_GOING,         /* ai_going_to_vehicle (ai_script.c :2078): the units whose action is the vehicle action toward the vehicle named by arg (the level answers, CAMP_VQ_GOING) */
       CAMP_P_REVERTED,          /* game_reverted (game_state.c game_state_reverted): the game state has just been reverted to a checkpoint, campaign_t.reverted, set by the level and cleared by the window's close */    /* unit_solo_player_integrated_night_vision_is_active (units.c:2441): zoomed with a weapon that enables integrated night vision, campaign_t.night_vision, set by the level each frame */     /* camera_time (camera/camera_scripting.c scripted_camera_time = timer * 30): the ticks the scripted camera's transition has left, campaign_t.camera_ticks, set by the level each frame; 0 when never set */
       /* appended for a50 (work item J2a) */
       CAMP_P_AI_STATUS,         /* ai_status (ai_script.c:2988 ai_scripting_status): the highest status (0..6) of the living units of an ai reference, campaign_t.ai_status (the level answers, src/ai.c ai_status) */
       /* appended for c40 / d20 (disc 2 bring-up) */
       CAMP_P_NONSWARM };        /* ai_nonswarm_count (ai_script.c:2014, :4656): current_count - current_swarm_count, the living units of an ai reference that are not swarm units; only the
                                  * infection type is a swarm (actor_type_infection.c:164 swarm TRUE, every other actor_type_definition FALSE), so the spawns of kind CAMPAIGN_KIND_INFECTION are left out */
#define CAMP_P_HUD_TIMER (CAMP_P_NONSWARM + 2)   /* hud_get_timer_ticks (hud_messaging.c:822 scripted_hud_get_timer_ticks): campaign_hud_timer_ticks */
#define CAMP_P_OBJ_HEALTH (CAMP_P_NONSWARM + 3)      /* unit_get_health of a named biped (its spawn row) or a named vehicle (the level answers, CAMP_VQ_HEALTH): arg the object name; -1 when the object does not exist (unit_scripting_get_health, unit_scripting_commands.c:171) */
#define CAMP_P_PLAYER_HEALTH (CAMP_P_NONSWARM + 4)   /* unit_get_health of the player: campaign_t.player_health, 0..1, 0 when dead; set by the level each frame */
#define CAMP_P_DEVICE_POWER (CAMP_P_NONSWARM + 5)    /* device_get_power (OpenCE hs device_get_power: the device's power): arg the machine / control's object name; campaign_t.state.door_power, which the level writes back from the device every frame */
#define CAMP_P_ALLEGIANCE_BROKEN (CAMP_P_NONSWARM + 6)   /* ai_allegiance_broken (ai_script.c:2778) of the player with the humans (arg 0) or the sentinels (arg 1): campaign_t.allegiance_broken bit arg, set by the level each frame; any other pair is never broken (a constant 0) */
#define CAMP_P_CONV_VARIANT (CAMP_P_NONSWARM + 7)   /* the variant a conversation participant speaks (ai_communication.c :3531-3600: a unit whose own dialogue variant is not in the participant's list takes one of the list at
                                                 * random, seed_random_range): arg = conversation | participant << 8 | candidates << 16; value = (the conversation's seed + participant x 3) mod candidates, the seed
                                                 * being bits 3..7 of conv_status, drawn by the level when the conversation begins (stable for every line of it, saved with the state) */
#define CAMP_CONV_STATUS(s) ((s) & 7u)   /* conv_status low bits: 0 not begun, 1 running, 5 unable, 6 finished; bits 3..7 the variant seed (CAMP_P_CONV_VARIANT) */
#define CAMP_P_CONV_HOLD (CAMP_P_NONSWARM + 8)   /* arg a conversation k: 1 while the level holds its begin (trigger_distance); arg k + CAMPAIGN_MAX_CONVERSATIONS: while it holds a flagged line (a participant still running to the player: wait_until_speaker / everyone_nearby); 0 otherwise;
                                                 * campaign_t.conv_hold, set by the level each frame. The compiled conversation waits on `not conv_hold` with a hard timeout, so a hold can never hang a thread */
#define CAMP_P_RANDOM_PICK (CAMP_P_NONSWARM + 9)   /* one entry of begin_random (hs_runtime.c:2368-2423 hs_evaluate_begin_random, #359): arg the site, value the children n
                                                   * (<= CAMPAIGN_RANDOM_CHILDREN); draws random_range(0, n) (random_math.c:202 seed_random_range on the saved random_seed) and returns the
                                                   * first child not yet run at (draw + index) % n, setting its bit in random_mask[site]; n when every child has run (that entry draws too, as
                                                   * OpenCE's, and the mask clears). The site's first CAMP_OP_SWITCH (value 1) clears the mask first (the bit vector csmemset of the first entry) */
#define CAMP_P_JUMP_TABLE (CAMP_P_NONSWARM + 10)   /* not an expression: two CAMP_OP_SWITCH targets a row, arg = entry 2k | entry 2k + 1 << 16 (instruction indices) */
#define CAMP_P_LAST CAMP_P_JUMP_TABLE
#define CAMP_CONVERSATION_LINE_GATE 2   /* CAMP_CONVERSATION aux 2: a line with wait_until_speaker_nearby (value 1) / wait_until_everyone_nearby (value 2) comes next; arg the conversation, value = kind + 16 x the speaker's participant */
#define CAMP_P_DIV (CAMP_P_NONSWARM + 1)   /* binary `/` (hs_runtime.c:2289 *result = *result/argument: the float quotient, as written; d20's enc1_5_spawner); appended after the enum so the
                                          * older values never move */

/* CAMP_CHECKPOINT aux (autosave.h): 0 game_save, 1 game_save_no_timeout, 2 game_save_totally_unsafe, 3 game_save_cancel */
/* CAMP_P_CAN_SEE targets: an ai reference (arg < 0xC0000000, the nth living unit of value >> 10, 0 = the first), or a tagged id */
#define CAMP_SEE_DOOR 0xC0000000u   /* | object name: a placed machine (hs_unit_can_see_object: the object's centre) */
#define CAMP_SEE_FLAG 0xC1000000u   /* | cutscene flag index (hs_unit_can_see_flag) */

typedef struct { char name[32]; float origin[3], basis[9], extent[3]; } campaign_volume_t;
typedef struct { uint32_t volume, source, destination; } campaign_switch_t;
/* pos is Halo ground-space, not the renderer's eye position. */
typedef struct { char name[32]; float pos[3], yaw, pitch; uint32_t bsp; } campaign_point_t;
/* flags bit 0 CAMPAIGN_SPAWN_DISABLED: the dce-map-editor profile left this spawn out of the Dreamcast build. It is never
 * activated by a CAMP_SPAWN event, so living/strength predicates count it as never placed (scripts waiting for the squad to
 * die proceed as if it were). OpenCE has no such switch; this is the user's departure (docs/archive/build/DCE_MAP_EDITOR.md). */
#define CAMPAIGN_SPAWN_DISABLED 1u
/* flags bits 1-2: the dce-map-editor per-spawn character LOD (profile spawn 'lod'): 0 auto, 1 high, 2 low (level.c
 * placement_t.lod; 3 is invalid, the package is rejected). A Dreamcast departure (docs/PERF_NOTES.md), drawing only. */
#define CAMPAIGN_SPAWN_LOD_SHIFT 1u
#define CAMPAIGN_SPAWN_LOD_MASK (3u << CAMPAIGN_SPAWN_LOD_SHIFT)
/* flags bits 3-6: bit CAMPAIGN_SPAWN_SKIP_SHIFT + d set = the row is not placed on difficulty d (0 easy .. 3 impossible). OpenCE ai/encounters.c:2205
 * encounter_create places min_count actors of a squad on easy and normal, (min_count + max_count) / 2 on hard, max_count on impossible; the package holds a
 * row for every actor of the largest count (tools/assets/convert_campaign.py squad_difficulty_counts) and marks those a difficulty does not place. Such a row is
 * never placed on that difficulty and never counted, as CAMPAIGN_SPAWN_DISABLED. */
#define CAMPAIGN_SPAWN_SKIP_SHIFT 3u
#define CAMPAIGN_SPAWN_SKIP_MASK (15u << CAMPAIGN_SPAWN_SKIP_SHIFT)
/* flags bits 8..: the scenario object name + 1 of a named biped the scripts attach to this spawn's squad (work item E). 0: an ordinary spawn. The ai_place of its encounter or squad does not
 * create it; the CAMP_SPAWN of its CAMP_AI_NAMED reference does (the script's object_create). Dreamcast row: OpenCE creates the unit with object_create and makes it an actor with ai_attach. */
#define CAMPAIGN_SPAWN_NAMED_SHIFT 8u
#define CAMPAIGN_SPAWN_NAMED_MAX 1023u   /* object names below CAMPAIGN_MAX_OBJECTS (640) fit in the bits above the shift */
#define CAMPAIGN_SPAWN_NAMED_MASK (CAMPAIGN_SPAWN_NAMED_MAX << CAMPAIGN_SPAWN_NAMED_SHIFT)   /* bits 8..17: the name + 1 */
/* flags bits 18-19: the unique leader of a marine squad (FEATURE_GAPS F35; ai/encounters.c:2220-2264 encounter_create): 0 none; 1 sergeant johnson (variant number 100); 2 sergeant lehto (101);
 * 3 a random leader (100 + random(0..2): the port takes 100 + the row id mod 3). Set on the squad's FIRST row only (initial_variant goes to the first actor placed, :2265-2267). The variant
 * number picks the model region permutations (objects.c:5024-5070 object_select_random_region_permutations_by_variant; level.c region_permutation). */
#define CAMPAIGN_SPAWN_LEADER_SHIFT 18u
#define CAMPAIGN_SPAWN_LEADER_MASK (3u << CAMPAIGN_SPAWN_LEADER_SHIFT)
static inline unsigned campaign_spawn_leader_variant(uint32_t flags, uint32_t id) {
    const unsigned code = (flags & CAMPAIGN_SPAWN_LEADER_MASK) >> CAMPAIGN_SPAWN_LEADER_SHIFT;
    return code == 0u ? 0u : code == 1u ? 100u : code == 2u ? 101u : 100u + id % 3u;
}
typedef struct {
    uint32_t id, encounter, squad, platoon, model_tag, variant_tag, bsp, kind, faction;
    float pos[3], yaw;
    uint16_t waypoint_first, waypoint_count;   /* the row's waypoints: campaign_t.waypoints[first .. first + count), count <= 8 (CAMPAIGN_VERSION 7) */
    uint32_t flags;
} campaign_spawn_t;
/* One row per machine placement (door, platform or gear), 128 bytes. The first 12 fields are the v1-3 row (the editor unpacks
 * row[:12]). position/power are the initial values: the group's initial value when grouped, else the placement flags
 * (OpenCE devices.c device_add_scenario_information). Velocities are the tag's per-tick values (OpenCE names in comments). */
typedef struct {
    uint32_t object_name, model_tag, bsp, flags;
    float pos[3], yaw, radius, height, position, power;
    uint32_t type;          /* mach machine type: 0 door, 1 platform, 2 gear; 3 a control placement (ctrl: groups only, its behaviour is campaign/controls.bin, devices.h) */
    uint32_t machine_flags; /* placement: bit0 does not operate automatically, bit1 one sided, bit2 never appears locked, bit3 opened by melee */
    uint32_t device_flags;  /* placement: bit0 initially open, bit1 initially off, bit2 can change only once, bit3 position reversed, bit4 not usable */
    uint32_t tag_flags;     /* devi: bit0 position loops, bit1 animation not interpolated; bits 8..15 the machine tag's flags: bit 10 = _machine_is_elevator_bit (device_definitions.h, machine_update carries the bipeds on it) */
    uint32_t power_group, position_group;   /* scenario group index or CAMPAIGN_NONE */
    float v_pow, a_pow;     /* inverse power transition / acceleration time */
    float v_pos, a_pos;     /* inverse position transition / acceleration time */
    float v_dep, a_dep;     /* inverse depowered position transition / acceleration time */
    float delay_ticks;
    uint32_t door_open_ticks;
    float bound_offset[3], bound_radius, activation_radius;
    uint32_t graph_tag;     /* antr tag index or CAMPAIGN_NONE */
} campaign_door_t;
/* Door flags: bit0 door collider (convert_campaign.machine_collides: a \doors\ path, a tag name with "door", or a COLLIDING_MACHINES entry), bit1 not machine bit0 (operates automatically); placement flags in high words. */
typedef struct { char name[32]; float initial; uint32_t flags; } campaign_group_t;   /* flags bit0 can change only once */
/* CAMP_DOOR aux (campaign_event_t.aux): 0 device_set_position (group change), 1 device_set_power, 2 device_operates_automatically_set,
 * 3 device_set_position_immediate (group snap), 4 device_group_set (arg = group index), 5 device_group_set_immediate. */
enum { CAMP_DOOR_POSITION, CAMP_DOOR_POWER, CAMP_DOOR_AUTOMATIC, CAMP_DOOR_POSITION_IMMEDIATE, CAMP_DOOR_GROUP, CAMP_DOOR_GROUP_IMMEDIATE,
       CAMP_DOOR_ONE_SIDED,     /* device_one_sided_set (devices.c:803): machine flag bit 1, value 0 / 1 */
       CAMP_DOOR_NEVER_LOCKED,  /* device_set_never_appears_locked (devices.c:568): machine flag bit 2, value 0 / 1 */
       CAMP_DOOR_ONCE_MORE };   /* device_group_change_only_once_more_set (devices.c:834): arg the group, value 0 / 1: can change only once, and the spent bit cleared */
typedef struct { uint32_t start, count, gate; char name[32]; } campaign_track_t;
/* CAMP_OP_WAIT: a, b the predicate range, value the timeout in seconds (< 0 none), c the sleep_until period in ticks (0: every frame, the port's own
 * waits; tools/assets/convert_campaign.py emits OpenCE's default 30 when the script gives none). */
typedef struct { uint32_t op, a, b, c; float value; } campaign_instruction_t;
/* One HUD nav point (hud_nav_point_datum): used 0 free; a reference, the hudg arrow, the script's z offset. The reference is a cutscene flag index
 * (_hud_nav_point_type_flag) or, with CAMP_NAV_OBJECT set, a scenario object name (_hud_nav_point_type_object, hud_nav_points.c:191); OpenCE keeps
 * (type, reference_index) as the identity (:286, :383), here the one word `flag` carries both, so a flag and an object never collide. The word keeps
 * its place and size in campaign_snapshot_t: no format change (CAMPAIGN_VERSION and the save are untouched). */
#define CAMP_NAV_OBJECT 0x80000000u
#define CAMP_NAV_ACTOR 0x40000000u   /* the reference is the first living unit of an ai reference: its kind in bits 24-25, its low 24 bits (a50 gun_runner, F102b) */
typedef struct { uint32_t used, flag, arrow; float z; } campaign_nav_t;
typedef struct { uint32_t op, arg; float value; } campaign_predicate_t;
typedef struct {
    uint32_t id, type, arg, aux;
    float value;
} campaign_event_t;

/* Value-only checkpoint; caller saves player/combat state alongside this. */
typedef struct {
    uint32_t pc[CAMPAIGN_MAX_TRACKS];
    float wait[CAMPAIGN_MAX_TRACKS], globals[CAMPAIGN_MAX_GLOBALS];
    float delay_target[CAMPAIGN_MAX_TRACKS]; /* sleep argument evaluated once on entry; a WAIT with a period: the wait time of its next evaluation (-1 on entry) */
    float door_position[CAMPAIGN_MAX_OBJECTS], door_power[CAMPAIGN_MAX_OBJECTS];
    float spawn_body_vitality[CAMPAIGN_MAX_SPAWNS]; /* fraction of original body health */
    uint32_t spawn_active[CAMPAIGN_MAX_SPAWNS / 32], spawn_dead[CAMPAIGN_MAX_SPAWNS / 32];
    uint16_t spawn_original_count[CAMPAIGN_MAX_SPAWNS]; /* generations placed, including dead/erased */
    uint32_t sound_tags[32];
    float sound_remaining[32]; /* ticks, retained across checkpoint */
    uint32_t bsp, stage, difficulty, status, objective, generation, transition_latch, random_seed;
    campaign_nav_t nav[CAMPAIGN_MAX_NAV];
    uint32_t help_show, help_flash, action_flags;   /* scripted help text shown / flashing; CAMP_ACT_* latched since the last reset */
    int32_t help_message;                           /* hmt message index, -1 none */
    uint32_t object_touched[CAMPAIGN_MAX_OBJECTS / 32], object_alive[CAMPAIGN_MAX_OBJECTS / 32];   /* by object name: scripted create / destroy */
    uint8_t conv_status[CAMPAIGN_MAX_CONVERSATIONS];
    uint32_t dormant[CAMPAIGN_MAX_TRACKS / 32];   /* a bit per track: a dormant script that has not been woken (campaign_start sets it from CAMPAIGN_TRACK_DORMANT) */
    uint8_t spawn_flags[CAMPAIGN_MAX_SPAWNS];     /* CAMPAIGN_SPAWN_F_*: scripted object flags of the current generation of each spawn */
    float spawn_health[CAMPAIGN_MAX_SPAWNS];      /* absolute health a CAMP_ACTOR_HEALTH op set (valid with CAMPAIGN_SPAWN_F_HEALTH or a live actor) */
    /* The scripted HUD timer, OpenCE interface/hud_messaging.c hud_timer_data_definition (:338): reference_time, ticks, flash_cutoff, position, corner, paused, enabled; zero at a
     * new map (hud_messaging_initialize_for_new_map :585 csmemset). Part of the snapshot (a revert brings the time back); a save keeps it for a disc 2 map only (savegame.c). */
    int32_t timer_reference;
    int16_t timer_ticks, timer_flash_cutoff, timer_x, timer_y, timer_corner;
    uint8_t timer_paused, timer_enabled;
    uint16_t pvs_object;   /* F103a (in the tail padding: the snapshot stays 22968 B): the activating object (objects.c:550 object_pvs_set_object), object name + 1, 0 none; in the revert snapshot, not in a disc save */
    uint16_t random_mask[CAMPAIGN_RANDOM_SITES];   /* #359: the children of each begin_random site that have run (the bit vector OpenCE keeps on the thread's stack, which the game state holds); in the revert snapshot and the save (SAVE_VERSION 9) */
} campaign_snapshot_t;

typedef struct {
    void *storage;
    uint32_t volume_count, switch_count, point_count, spawn_count, door_count, group_count;
    uint32_t conv_hold[CAMPAIGN_MAX_CONVERSATIONS * 2 / 32];   /* CAMP_P_CONV_HOLD: a bit per conversation for its BEGIN (arg k) and one for its flagged LINES (arg k + CAMPAIGN_MAX_CONVERSATIONS) the level holds (not saved: the level recomputes it every frame; campaign_start clears it) */
    uint32_t parkable[CAMPAIGN_MAX_TRACKS / 32];   /* a bit per track some CAMP_WAKE aux 1 (park) names: only those may be saved asleep without being a dormant script (campaign_load computes it, not saved) */
    uint32_t track_count, instruction_count, predicate_count, global_count;
    uint32_t package_id;   /* the save's key: the package's layout id (the trailer, convert_campaign.py layout_trailer), else file_hash; a save never loads into another layout */
    uint32_t file_hash;    /* the .dccp body hash of the header (integrity, debug line) */
    uint32_t table_key;    /* #391 R2 (campaign_load): the hash of what a save indexes, but no script code (campaign_resume_prepare / _remap); 0 a synthetic package */
    uint32_t flags;               /* CAMPAIGN_FLAG_*, from the package header */
    campaign_volume_t *volumes;
    campaign_switch_t *switches;
    campaign_point_t *points;
    campaign_spawn_t *spawns;
    campaign_door_t *doors;
    campaign_group_t *groups;     /* group_count rows after the globals */
    const float (*waypoints)[3];  /* waypoint_point_count points after the groups: the spawn rows' waypoints (campaign_spawn_t waypoint_first / _count) */
    uint32_t waypoint_point_count;
    campaign_track_t *tracks;
    campaign_instruction_t *instructions;
    campaign_predicate_t *predicates;
    float *initial_globals;
    campaign_snapshot_t state;
    campaign_event_t pending;
    uint32_t pending_track, pending_valid;
    uint32_t living[CAMPAIGN_MAX_ENCOUNTERS];
    float position[3];
    const float (*spawn_pos)[3];  /* per spawn id, set by the level each frame: where the unit is (NULL: its start position) */
    float view_eye[3], view_dir[3];   /* the player's head and looking vector, set by the level each frame (unit_can_see_point) */
    int saving;                   /* main_saving_map: set by the level each frame */
    uint8_t opening_in_place;     /* campaign_opening_bsp: this map's scene comes before its first BSP switch and needs no level under it (level.c: d20 only). Not in the snapshot */
    int reverted;                 /* game_reverted: the level has just reverted the game to a checkpoint (a cinematic skip, a retry, a death); not part of the snapshot, cleared when the skip window opens or closes */
    int (*cl_status)(void *user, uint32_t ref);   /* src/ai.c ai_command_list_status; NULL (no AI): every list is finished */
    void *cl_user;
    int (*ai_status)(void *user, uint32_t ref);   /* src/ai.c ai_status (ai_script.c:2988 ai_scripting_status): 0 none, 1 idle .. 6 shooting; NULL (no AI): 0 */
    float player_grenades;        /* the player's grenades of every type, set by the level each frame */
    float player_shield;          /* the player's shield, 0..1, set by the level each frame */
    uint8_t allegiance_broken;    /* bit 0: the player's allegiance with the humans is broken, bit 1: with the sentinels (gameplay.c incident counter); set by the level each frame */
    float player_health;          /* the player's body vitality, 0..1 (0 dead), set by the level each frame; unit_get_health */
    int joystick_normal;          /* the control scheme has a look stick or a mouse (Halo's normal joystick set), else the legacy one (the stick turns and walks) */
    int look_inverted;            /* the player's pitch is inverted (the profile setting, or what player0_look_invert_pitch set), set by the level each frame */
    int player_absent;            /* the player has no unit (dead: players.c:821 unit_index NONE, so hs_players lists nobody, hs_library_external.c:187-208): the
                                   * volume tests over the player and its can-see predicates are false. The level sets it each frame; 0 when never set */
    int busy;                     /* not game_all_quiet (game.c:523): the level sets it each frame; 0 (quiet) when never set */
    int unsafe_save;              /* not game_safe_to_save (game.c:538): the level sets it each frame; 0 (safe) when never set */
    int unsafe_speak;             /* not game_safe_to_speak (game.c:595): the level sets it each frame; 0 (safe) when never set */
    uint32_t game_ticks;          /* game_time: the level sets it each frame (the game tick of the running game) */
    float camera_ticks;           /* camera_time: the ticks left of the scripted camera's transition, the level sets it each frame (a30's extraction cutscenes sleep on it) */
    int player_weapon;            /* unit_has_weapon_readied: the WPN_* kind of the player's current weapon + 1, 0 none (dead, not yet armed); the level sets it each frame; 0 when never set */
    int night_vision;             /* unit_solo_player_integrated_night_vision_is_active: zoomed with a night vision weapon (the sniper), the level sets it each frame; 0 when never set */
    float group_value[CAMPAIGN_MAX_GROUPS];   /* device group actual values (devices.c group->actual_value), set by the level each frame; 0 when never set */
    int (*vehicle_query)(void *user, uint32_t kind, uint32_t name, uint32_t code, float point[3]);   /* CAMP_VQ_*, the level's vehicle table; NULL: no vehicles */
    void *vehicle_user;
    /* Dropship interim (vehicles spec P-A5, off unless the package uses AI order CAMP_AI_OP_LAND): per spawn, cutscene flag + 1 where the squad
     * "landed", 0 = its start position. Not part of the snapshot (a checkpoint restore forgets it: the units come back at their start). */
    uint16_t landing[CAMPAIGN_MAX_SPAWNS];
    uint32_t dynamic_count;       /* the last dynamic_count rows of spawns are runtime rows (campaign_dynamic_enable); 0: the package's rows only. Not in the package, not in the snapshot rows */
    char error[128];
} campaign_t;

/* ---- Runtime spawn rows: the units a unit spawns when it is destroyed (the carrier's infection forms) ----
 * OpenCE units.c:2698 unit_destroy -> :1617 unit_test_spawning -> ai/actors.c:2866 actors_spawn_from_unit makes new actors in the carrier's encounter and squad
 * (actor_create_for_unit -> encounter_attach_actor, encounters.c:2068 / :2138: encounter, squad and platoon original_count++). The port counts every unit by a package spawn
 * row, so a package that has a carrier and an infection form gets CAMPAIGN_DYNAMIC_SPAWNS spare rows appended AT LOAD (campaign_dynamic_enable, in memory only: the .dccp bytes,
 * the package id and CAMPAIGN_VERSION are unchanged). A spare row is alive like any other (campaign_spawn_alive, the encounter / platoon / squad references match it, ai.c keeps its
 * unit state, populate_actors makes its actor); it is never placed by CAMP_SPAWN.
 * What a spare row says about itself is DERIVED, so the existing snapshot / save arrays carry it: spawn_original_count[row] = (parent spawn id + 1) << CAMPAIGN_DYN_PARENT_SHIFT |
 * generations placed (low CAMPAIGN_DYN_PARENT_SHIFT bits, 1 once spawned); 0 = unused. The row's encounter, squad, platoon and bsp are the parent's; model, variant, kind and faction
 * are the package's first infection-form row of the parent's encounter (else any): the carrier bipd's `spawned actor` variant is not baked, so a package with no infection form
 * row makes no forms (campaign_dynamic_enable returns 0). campaign_restore / campaign_start rebuild every spare row from the state they are given, so a checkpoint revert or a
 * saved game brings back exactly the rows it had and nothing else. The save header keeps campaign_package_spawns(): a save of a package without spare rows is byte identical. */
#define CAMPAIGN_DYNAMIC_SPAWNS 24u
#define CAMPAIGN_DYN_PARENT_SHIFT 6u
/* Bit 5 of a runtime row's spawn_original_count: the row is a unit ai_spawn_actor placed in its parent's squad (a CLONE of the parent row: its model, variant, kind and faction are the
 * parent's own), not a carrier's infection form (campaign_dynamic_template). The generations placed are the low 5 bits. A save written before this bit existed never has it. */
#define CAMPAIGN_DYN_CLONE (1u << 5)
/* The CAMP_AI value of ai_spawn_actor, equal to ai.h AI_OP_SPAWN_ACTOR (ai.c asserts it): the level makes the unit (campaign_dynamic_spawn_actor), ai.c is not called. */
#define CAMP_AI_OP_SPAWN_ACTOR 27
/* The CAMP_AI value of an object_teleport of a named biped (free actors), equal to ai.h AI_OP_TELEPORT: aux the cutscene flag (validated like CAMP_AI_OP_LAND's). */
#define CAMP_AI_OP_TELEPORT 28
#define CAMPAIGN_KIND_INFECTION 7u   /* gameplay.h GP_INFECTION and GP_CARRIER (level.c asserts both) */
#define CAMPAIGN_KIND_CARRIER 8u

/* Zero-initialize campaign_t before first load; load replaces any existing package. */
int campaign_load(campaign_t *c, const char *path);
/* FIREFIGHT: an in-memory package with `start`, `spawns` empty unit rows and nothing to script (campaign.c). 0 ok, -1 failed (c->error). */
int campaign_synth(campaign_t *c, const campaign_point_t *start, uint32_t spawns);
/* FIREFIGHT: row id becomes the unit (model tag, variant tag, kind, faction) at pos, facing yaw; place 1 puts it in the world (as a CAMP_SPAWN), 0 only fills the row. */
void campaign_synth_unit(campaign_t *c, uint32_t id, uint32_t model_tag, uint32_t variant_tag, uint32_t kind, uint32_t faction, const float pos[3], float yaw, int place);
void campaign_free(campaign_t *c);
void campaign_start(campaign_t *c, unsigned difficulty); /* Halo easy=0, normal=1 */
/* hud_messaging.c:822 scripted_hud_get_timer_ticks at game time c->game_ticks: 0 while the timer is not shown, -1 (NONE) once it has run out and been drawn, else the ticks left
 * (negative past zero until the next frame draws it). */
int campaign_hud_timer_ticks(const campaign_t *c);
/* The state hud_render_timer (hud_messaging.c :853-910) changes as it draws, run by the level once a frame: below the flash cutoff the timer flashes and its ticks are rebased on the
 * cutoff; at zero or below it is out (ticks NONE, the time-up colour, flashing, the reference time set once). Returns 0 when nothing is drawn (not shown), else 1 with the ticks to
 * show (0 or more) in *ticks, *flash and *time_up. */
int campaign_hud_timer_frame(campaign_t *c, int *ticks, int *flash, int *time_up);
void campaign_update(campaign_t *c, float dt, const float player_center[3]);
/* Pending event remains stable until ack. Failed handling leaves event pending. */
const campaign_event_t *campaign_event(const campaign_t *c);
int campaign_ack(campaign_t *c, uint32_t event_id);
int campaign_contains(const campaign_volume_t *v, const float p[3]);
int campaign_spawn_matches(const campaign_spawn_t *spawn, uint32_t ai_datum);
/* AI order value of the dropship interim, equal to ai.h AI_OP_LAND (ai.c asserts it): the squad is put at a cutscene flag, arg the ai reference, aux the flag. */
#define CAMP_AI_OP_LAND 20
/* Where a unit starts: its landing spot (the flag, spread on a fixed ring by spawn id so a squad does not stand in one point) when CAMP_AI_OP_LAND
 * put it there, else its start position. Always writes out[3]. */
void campaign_spawn_start_pos(const campaign_t *c, uint32_t spawn_id, float out[3]);
void campaign_set_dead(campaign_t *c, uint32_t spawn_id);
/* object_delete of one unit: it is gone like an ai_erase of that unit (inactive, no body), its count of placements stays (the level uses it for the riders of a vehicle that was deleted). */
void campaign_erase_spawn(campaign_t *c, uint32_t spawn_id);
/* The spawn id of the named biped of scenario object `name`, -1 when no spawn row carries that name. */
int campaign_named_spawn(const campaign_t *c, uint32_t name);
/* Publish resident actor body vitality after combat; dormant actors retain last value. */
void campaign_set_body_vitality(campaign_t *c, uint32_t spawn_id, float fraction);
int campaign_spawn_alive(const campaign_t *c, uint32_t spawn_id);
/* The number of rows the package itself has (spawn_count without the runtime rows): what a save keeps in its header. */
uint32_t campaign_package_spawns(const campaign_t *c);
/* Appends the runtime rows (above) when the package has a carrier and an infection form, or an ai_spawn_actor event (CAMP_AI_OP_SPAWN_ACTOR), and the row limit leaves room; call
 * once after campaign_load. Returns the rows added. */
uint32_t campaign_dynamic_enable(campaign_t *c);
/* Makes one unit in the encounter and squad of spawn row `parent` at `feet`: the row id, or -1 (no runtime rows, parent without an encounter and a squad (actors.c:2897), no
 * template, or no unused / dead row left). A row whose unit is dead or erased is reused when none is unused (the pool is bounded: DREAMCAST ADAPTATION). The unit is alive (active,
 * vitality 1, one placement counted); the caller makes the actor. */
int campaign_dynamic_spawn(campaign_t *c, uint32_t parent, const float feet[3], float yaw);
/* The row a unit born from spawn row `parent` copies its model, variant, kind and faction from (NULL: none, no unit is born). */
const campaign_spawn_t *campaign_dynamic_template(const campaign_t *c, const campaign_spawn_t *parent);
/* ai_spawn_actor (ai_script.c:3013 ai_scripting_spawn_actor -> encounters.c:1846 encounter_spawn_actor -> :3128 encounter_place_actor(spawning TRUE)): one more unit in the squad of a
 * squad reference, or in the first squad (lowest index) of a platoon reference's platoon; an encounter reference places nothing (squad_index NONE). OpenCE draws an unused starting
 * location of the squad at random (:1520 encounter_get_actor_starting_location); the port draws one of the squad's package rows (its starting locations up to the squad count) with
 * the campaign's random seed and clones it into a runtime row (CAMPAIGN_DYN_CLONE) at that row's start position: the row id, or -1 (no runtime rows, no row of that squad, or no
 * unused / dead row left). The unit is alive, one placement counted; the caller makes the actor. */
int campaign_dynamic_spawn_actor(campaign_t *c, uint32_t ref);
/* The package row a runtime row was made from (its carrier, or the squad row it clones), CAMPAIGN_NONE when the row is not a used runtime row. */
uint32_t campaign_dynamic_parent(const campaign_t *c, uint32_t row);
/* The unit could not be made: the row is unused again. */
void campaign_dynamic_release(campaign_t *c, uint32_t spawn_id);
/* Rebuilds every runtime row from `state` (the rule above); a row whose parent is not a package row is unused and loses its active / dead bits in `state`. */
void campaign_dynamic_rebuild(campaign_t *c, campaign_snapshot_t *state);
/* The nth (0 based) living unit of an ai reference in spawn id order, -1 if there is none: the object list index of list_get (ai_actors ref) n
 * that objects_can_see_object (CAMP_P_CAN_SEE) and object_destroy (CAMP_ACTOR_DESTROY) share, so a script that tests a unit and then deletes
 * "list element 0" tests and deletes the same one. OpenCE order (ai_script.c object_list_from_ai_reference over encounters.c:2091, which links
 * each new actor at the head of the encounter's list) is newest first; the port counts oldest spawn id first: a Dreamcast simplification, the
 * campaign state has no creation order. */
int campaign_nth_living_spawn(const campaign_t *c, uint32_t ai_datum, uint32_t n);
int campaign_spawn_placed(const campaign_t *c, uint32_t spawn_id);   /* ai_place has made it (dead or alive) */
void campaign_save(const campaign_t *c, campaign_snapshot_t *out);
int campaign_restore(campaign_t *c, const campaign_snapshot_t *saved);
/* #391 R2 (her order 2026-11-15: a save from an older build resumes when the map data still matches; Halo: DCE, OpenCE refuses any other build's save). A save keeps each
 * track's place relative to the track and the code hash of every track part way through. A load into another package resumes when campaign_t.table_key matches and
 * every such track's code is unchanged; a track at its start or on its END starts or ends in the new code. */
typedef struct {
    uint32_t table_key;                               /* campaign_t.table_key of the build that wrote it */
    uint32_t live[CAMPAIGN_MAX_TRACKS / 32], at_end[CAMPAIGN_MAX_TRACKS / 32];   /* a bit a track: part way through / on its END (neither: at its start) */
    uint16_t rel[CAMPAIGN_MAX_TRACKS];                /* a live track's pc from its start */
    uint32_t hash[CAMPAIGN_MAX_TRACKS];               /* a live track's code (campaign_track_hash) */
    uint8_t valid;                                    /* 0: none (a version 9 file): the save loads into its own package only */
} campaign_resume_t;
uint32_t campaign_track_hash(const campaign_t *c, uint32_t track);
void campaign_resume_prepare(const campaign_t *c, const campaign_snapshot_t *s, campaign_resume_t *r);
int campaign_resume_remap(const campaign_t *c, campaign_snapshot_t *s, const campaign_resume_t *r);   /* 0: s now runs in c's package; -1: it cannot */
const campaign_point_t *campaign_start_point(const campaign_t *c, unsigned bsp);
/* The load-cost rule of an opening that is a scene (FEATURE_GAPS F61; Halo: DCE DEPARTURE, OpenCE loads the same two BSPs behind fade_out 0 with no loading screen): called right after
 * campaign_start. The VM is run on a copy of its state for CAMPAIGN_OPENING_TICKS ticks with default answers; when, before the first CAMP_MOVIE, it raises exactly one CAMP_BSP and nothing
 * but level-independent events (spawn rows, fades, camera, checkpoint, music, a teleport inside that BSP), the BSP switch is the script's first act and the scene follows: returns that BSP, and
 * the caller starts the level there, so the script's own switch is a no-op (campaign.c: a switch to the loaded BSP does nothing) and one load goes. CAMPAIGN_NONE otherwise (no change). The
 * state is restored to what campaign_start made; only the returned index is new. */
/* opening_in_place (F-D20-OPENING, Halo: DCE DEPARTURE for load cost): no BSP switch is needed before the scene, the sleeps of the VM's ticks are allowed and ai_spawn_actor counts as level-independent: still CAMPAIGN_NONE (the level's
 * BSP stays the start's, so the save of the skip window and a revert land there), *headless 1. The scene loads its own first BSP. */
#define CAMPAIGN_OPENING_TICKS 90
/* F-START-POINT-OPENING (DEPARTURE, developer tool: level select past a map's beginning; OpenCE has no such start): the opening runs in the loaded level with its presentation dropped.
 * Acks a dropped event, the BSP left as it was. Returns 0 not dropped (the caller applies it as usual), 1 dropped, 2 dropped and the opening is over (its scene or cinematic_stop), -1 ack refused. */
#define CAMPAIGN_QUIET_TICKS 4000
int campaign_quiet_ack(campaign_t *c, const campaign_event_t *e);
uint32_t campaign_opening_bsp(campaign_t *c, int *headless);   /* *headless (may be NULL): 1 when every event before the scene was a spawn row, checkpoint request, fade or letterbox/skip/control camera, teleport inside the BSP or wake, i.e. all the level's headless opening pump (level.c campaign_headless_opening) applies without a loaded level */
/* The scenario's second player starting location of that BSP (the package's __startalt_<bsp>), NULL if it has none. OpenCE game/players.c:1281 find_best_starting_location_index rates
 * every location and keeps the best of rating * sqrt(random): with no game engine every location is eligible (game_engine.c:3699 match_game_type) at rating 1, so a single player
 * starts at one of them with equal chance. The level draws between campaign_start_point and this. */
const campaign_point_t *campaign_start_alt(const campaign_t *c, unsigned bsp);
/* The level reports the actions the player took this frame (CAMP_ACT_* bits); they stay latched until a player_action_test_reset. */
void campaign_note_actions(campaign_t *c, uint32_t bits);
/* Whether the named scenario object exists: a script's object_create / object_destroy decides, else `initially` (an automatic placement). */
int campaign_object_alive(const campaign_t *c, uint32_t name, int initially);
/* The level ends an object by itself (a recorded vehicle at the end of recording_play_and_delete, cutscene/recorded_animations.c hs_object_destroy): the same bits a
 * script's object_destroy sets, so the object is not created again. */
void campaign_object_end(campaign_t *c, uint32_t name);
/* #286: the level refuses a script's object_destroy of the object the player rides in (hs_library_external.c:484 object_is_or_contains_player): it stays alive. */
void campaign_object_keep(campaign_t *c, uint32_t name);
/* The BSP file name of section `bsp` of map index `map` (map.h order: 0 a10, 1 a30; NULL otherwise and past the gameplay BSPs), and how many level select
 * sections that map offers (a10 CAMPAIGN_SECTIONS, a30 1, an Alpha map 0: its start points are its BSPs, map.c map_start_count). */
const char *campaign_bsp_name(unsigned map, unsigned bsp);
unsigned campaign_section_count(unsigned map);
/* Level select: where a new campaign may begin. Section 0 is the beginning; the others are the scenario's own developer teleports
 * (the cheat_* cutscene flags of a10, CAMPAIGN_FLAG_A10_STAGES packages only) with the mission scripts of the earlier parts skipped. */
#define CAMPAIGN_SECTIONS 6
const char *campaign_section_name(unsigned section);
/* Call right after campaign_start(). Returns the teleport point of a section (NULL for section 0 or if the package lacks it). */
const campaign_point_t *campaign_begin_at(campaign_t *c, unsigned section);
/* F-DEBUG-START-POINTS (dev TELEPORT only): a10's opening (dc_opening: movie, cryo tutorial, fades) ends at once, as a section start counts it done; x10_post wakes.
 * 1 when it was still running, 0 otherwise (another map, already done). */
int campaign_end_opening(campaign_t *c);
/* The trigger volume a level-select section starts inside (its mission thread's first wait), NULL for the beginning. */
const campaign_volume_t *campaign_section_volume(const campaign_t *c, unsigned section);
#endif
