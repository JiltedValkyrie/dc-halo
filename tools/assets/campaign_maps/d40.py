"""d40 as a campaign map: disc 2 bring-up module of the generic compiler (same method as b40, work item L1).

d40 in OpenCE main.c scenario_paths (:712). Nothing is hand-built: the tracks are the automatic entry points of the scenario scripts.
Unsupported operations are skipped and logged (spec D1). VEHICLES is True for the Warthog (the escape; docs/CAMPAIGN_RUNTIME.md "d40 Warthog"), the Banshee and the covenant gun turret (2026-10-29).
"""
NAME = "d40"
PLAYABLE = True
STRICT = False
NOTE_UNRESOLVED = True  # the one squad with a NONE actor palette entry (enc2_2_cov/squad2: squad type -1, 2 of its 3 starting locations -1): runtime_audit.json says why OpenCE places nothing for those (encounters.c:3247)
PRUNE_UNUSED_GLOBALS = True
PARK_THREADS = True   # PARK_THREADS: (sleep -1 <script>) of another thread parks it until a (wake) (CAMP_WAKE aux 1 / 0), as OpenCE hs_runtime.c:2575-2655 hs_evaluate_sleep and :1468-1509 hs_wake; without it the Flood spawners and managers a script parks ran on forever (docs/plans/FEATURE_GAPS.md F-PARK-THREADS)
# The escape: the scenario places 8 Warthogs (trench_jeep1..4, asspain_1..3 and one unnamed); OpenCE's finale is a drive through the trench. The runtime simulates the Warthog
# (docs/VEHICLES.md P-B, the same tag as a30 / b30), so it is placed and drivable. The Banshees, banshee_cinematic, pelican_crashing, c_dropship and gun turrets are not
# simulated here: their script ops are skipped and logged (as b40 / c40 / d20). Since then the Banshee and turret (2026-10-29), c_dropship and pelican_crashing (#355) are.
VEHICLES = True
SIMULATED_VEHICLES = ("warthog", "banshee", "c gun turret", "c_dropship", "pelican_crashing")   # 2026-10-29 (lead order: every vehicle): the trench Banshees (v_trench_banshee_1/2) and the Maw's gun turrets (enc7_7_turret_left/right, placed from the start, enc6_5_turret); #355 (2026-11-14): the c_dropship (enc6_5_dropship) and pelican_crashing (v_trench_pelican) fly their baked recordings, no hull (convert_vehicle_collision.py SOLID); banshee_cinematic stays unsimulated
SCRIPT_SFX_LOOPS = (r"sound\sfx\ambience\d40\engine_critical",)   # #363: enc5_1_manager starts the engine alarm, section6 stops it (game_sound.c:758); baked to the resident play block "scrloop" (tools/assets/weapon_audio.py)
SEAT_LABELS = {"warthog": ("W-driver", "W-passenger", "W-gunner"), "banshee": ("B-driver",), "c gun turret": ("GT-gunner",)}   # the a30 tag's seats (tests/test_campaign_disc2.py compares them with assets_build/d40/vehicles.json)
# 2026-10-30: the two trench Banshees fly a recording (trench_attack_banshee_1 / _2: object_teleport to a flag, recording_play, no end action, then an AI pilot takes over): the
# recordings are baked into vehpaths.bin (recorded_paths.py D40_BANSHEE_RECORDINGS) and the plain recording_play of a ship ends in a hold at its last pose.
# #355: enc6_5_dropship (enc6_5_6, flag 44, recording 0) and v_trench_pelican (trench_attack_pelican, flag 331, recording 8, the trench crash) fly theirs too (recorded_paths.py D40_PLANE_CHAINS).
# #357 (2026-11-14, the skip census): trench_attack_banshee_1 / _2 seat their pilot ((vehicle_load_magic ship "b-driver" (list_get (ai_actors trench_banshee_pilots/pilotN) 0)), 450 ticks
# before the recording ends, then ai_vehicle_encounter): without the flag the load fell to "Omitted staging", the Elites stood at their spawn and the Banshees never fought (vehicle.c fighter_tick
# needs a seated pilot). The d20 list_get branch (convert_campaign.py); units.c vehicle_scripting_load_magic.
BANSHEE_LIST_PILOTS = True
VEHICLE_PATH_OBJECTS = ("v_trench_banshee_1", "v_trench_banshee_2", "enc6_5_dropship", "v_trench_pelican")
RECORDING_PLAY_ENDS_IN_HOVER = True
# enc6_5_dropship2 (c_dropship, not placed): no d40 script names the object (no object_create / _anew / _containing, nor any other object call; the scripts' index-15
# references are a cutscene flag, a squad and a volume), so OpenCE never makes it (objects.c object_new_from_scenario: a not-automatic object exists only by object_create).
# Simulated since #355 (c_dropship in SIMULATED_VEHICLES): listed here, no BSP mask, no model, no VRAM; tests/test_vehicle_routes.py.
NEVER_CREATED_VEHICLES = ("enc6_5_dropship2",)
UNIT_SEAT_NOTES = {"nipple_grunt": ("noncombat", "the grunt antr has no \"noncombat\" seat (stand, alert, crouch only): OpenCE finds no seat of that name and keeps the unit's, so the call changes nothing")}
FLAGS = 0
PLACED_DEAD_OBJECTS = True   # MAP_STARTS P8b: asspain_9 / asspain_10 and the nipple_flood_* are Flood bodies placed dead (scenario flags 1); mission and food_nipple_test create them (campaign/bodies.bin, as c10 / a30)
# Halo: DCE DEPARTURE (her ruling 2026-10-29, after a floor-fall-through boot report, walking the normal route): elevator_blocker (object name "elevator_blocker", scenery
# model levels\a10\devices\doors\door_blast_collision reused as a floor seal next to the elevator) is OpenCE's door_blast_collision class (convert_object_collision.py docs:
# "a10's door_blast_collision seals on containment_1_door_1 etc", a script-created placement no object_create runs for at level load). Its only d40 script reference is
# enc5_3's object_create, gated on the player entering trigger volume enc5_3 (west of the elevator, same floor height) -- on paper reachable on the normal route, but she still
# fell through walking it normally, so the seal is not solid soon enough (or at all) in practice. She asked for it solid from load regardless of route: d40 has no
# object_destroy of this name anywhere (checked the whole compiled script set), so making it start placed cannot break a later scripted removal that does not exist; if one is
# ever added, campaign_object_alive / apply_scripted_objects still honour it exactly as any other named object (the campaign.c mechanism is unchanged, only this one row's
# starting flag). Real collision geometry is confirmed baked (objcoll.pak model tag 1966, 1 part, a flat box lo (0,-1.33,-0.05) hi (0,1.33,1.25) wu, X-thin like a door panel).
# #114 (her S1 report 2026-11-07, THE MAW): REVERTED. That box is not a floor: a vertical panel 2.66 wu wide, 1.3 wu tall across the elevator doorway (x -113.73), so placed
# from load it sealed the cab: the elevator_squad could not come out, she could not get in, no shot passed either way. Back to OpenCE: enc5_3's object_create makes it
# when the player is in the cab (trigger volume enc5_3), sealing the doorway behind him as the lift goes up. The 10-29 floor fall is not this panel's (lift carry: #36).
START_PLACED_OBJECTS = ()
# OpenCE encounters.c:2158 encounter_create places min_count actors (Easy, Normal), the average (Hard) or max_count (Impossible): a squad whose counts are both 0 places nothing (as b40).
OPENCE_ZERO_COUNT = True
INLINE_DORMANT = ()
MOVIES = ()
# SILENT_CONVERSATIONS is gone (2026-10-30): d40 streams its dialogue, the scenes' audio with lip sync, music and unit vocals (build_map.py DIALOGUE_MAPS).
# The ending: endgame_cinematics calls (cinematic_finale) -> (x70_finale), then (game_won), and past the last level main.c:1934 main_roll_credits (src/credits.h).
# x70_finale (hsc) plays hangar_1..3 in d40h (BSP 7), then by game_difficulty_get_real: easy .. heroic launch_1 / launch_2 in d40_terrain (8), legendary happy_easter
# there instead (the Legendary ending, before the credits as in OpenCE), then int_1..4 / space_1..3 in d40_space (9: no surfaces, its sky only, convert_bsp.py
# convert_set) and "cue credits". It is baked as two scenes (build_cinematics.py), one per branch; the compiler replaces the call by the scene of the player's
# difficulty. No cinematic_skip_start surrounds it: OpenCE does not let the player skip it, nor does the port (CINEMATIC_SCENE_LOCKED).
# The other three in-level cutscenes (2026-10-30, the census of in-level cutscenes neither compiled nor baked; after the x70 rows so their scene indices stay):
# mission's `(if (cinematic_skip_start) (cinematic_intro))` -> cutscene_insertion (switch_bsp 8 then 0), enc2_5's `(if (cinematic_skip_start) (cinematic_bridge))`
# -> x70_bridge (switch_bsp 1, 4, 1), endgame_cinematics' cinematic_time_up -> cutscene_lose (switch_bsp 8; no skip window: locked).
D40_SCENE_VM = ("switch_bsp", "object_teleport", "wake", "object_create", "object_create_anew", "object_destroy", "set", "game_won", "game_lost")
SKIPPABLE_BODIES = ("cinematic_intro", "cinematic_bridge")
# #407 (her v0.86 b1 boot: the timer ran out, the Chief appeared under the map and died before the revert): after the lose scene the VM ran switch_bsp and game_lost only, so the
# Chief stood free at his run spot outside every d40_terrain cluster, fell, and the #290 stranded kill came before the 92-tick revert. OpenCE cutscene_lose suspends player0 / player1
# and ends black (its last fade_out, no fade_in, no cinematic_stop) until game_lost reverts (main.c:2213 main_lost_map_private, 92 ticks): those two run around the scene too.
D40_LOSE_VM = D40_SCENE_VM + ("unit_suspended", "fade_out")
# "suppress_bsp_objects": x70_finale starts with `(cinematic_suppress_bsp_object_creation true)` (OpenCE hs.c:10245): the BSPs it loads place none of their scenario objects
CINEMATIC_SCENES = (("x70", "x70_finale", {"difficulty": (0, 1, 2), "suppress_bsp_objects": True}), ("x70_legendary", "x70_finale", {"difficulty": (3,), "suppress_bsp_objects": True}),
                    ("insertion", "cutscene_insertion", {"skippable": True, "vm": D40_SCENE_VM, "movie_at": "cinematic_start"}),
                    ("bridge", "x70_bridge", {"skippable": True, "vm": D40_SCENE_VM, "movie_at": "cinematic_start"}),
                    ("lose", "cutscene_lose", {"vm": D40_LOSE_VM, "movie_at": "cinematic_start"}))
# the threads x70's scripts wake beside the camera thread, played inline from their wake tick (build_cinematics.py WAKE_INLINE): the hangar fires and tanks, the Flood that chase
# the Chief (flood_chase), the launch pyrotechnics, the Elite of happy_easter (x80_elite_speech) and the helmet in int_4
CINEMATIC_WAKE_INLINE = ("sit_pyrotechnics", "flood_chase", "hangar_pyrotechnics_", "flood_army_pyros", "launch_2_pyro", "x80_elite_speech", "helmet",
                         "engine_sentinels_1", "engine_sentinels_2", "sentinels_enter_1", "sentinels_enter_2", "sentinels_fire", "chief_duck", "insertion_dialog", "insertion_music", "bridge_music_1")
CINEMATIC_WAKE_VM_SKIP = ("insertion_music", "bridge_music_1")   # the VM woke these after the scene; the scene plays the music now   # 2026-10-30: the woken scripts the census listed as MISSING (the monitor and bridge sentinels, the Chief ducking, the insertion voices)
SKIPPED_STATICS = {}
strict_starts = False
# The escape's time limit is OpenCE's: the HUD timer (hud_set_timer_time, show / pause_hud_timer, hud_get_timer_ticks; interface/hud_messaging.c :696-910) runs, and when it is out
# endgame_cinematics plays the lost ending (cinematic_time_up -> cutscene_lose) whose game_lost reverts to the last checkpoint 92 game ticks later (main.c:2213), as a death does.
GAME_LOST = True
# enc5_1's manifold detectors are `invisible damage detector` bipeds (collision model: 125 body vitality, no shield): weapons and blasts damage them, unit_get_health reads them and
# object_can_take_damage / object_cannot_take_damage switch them (the oven pistons). The port keeps them as damage targets, spheres of the biped's bounding sphere in the combat
# world (campaign/targets.bin, src/dmgtarget.h; convert_campaign.py build_targets).
DAMAGE_TARGETS = tuple(f"enc5_1_detector_{k}" for k in ("n1", "n3", "s1", "s3", "n1b", "n3b", "s1b", "s3b"))
# The bipeds the scripts make actors with ai_attach_free (ai_script.c:3513: no encounter): the engine / bridge sentinels (engine_sentinels_*, sentinels_enter_*), the hangar Flood that pursue the player (flood_pursuit), launch_1, food_nipple_test. Each is a named spawn row in no scenario encounter, made by its
# object_create(_anew)(_containing), put on its flag by object_teleport and driven by ai_command_list_by_unit (convert_campaign.py FREE_ACTORS, docs/CAMPAIGN_RUNTIME.md "Free actors").
FREE_ACTORS = True
# d40_space (scenario BSP 9) has no surfaces: the set of x70's space shots, a DCBS of its one sky cluster (convert_bsp.py convert_set). It owns no device and has no start point.
EMPTY_BSPS = ("d40_space",)
SCOPE = "Dreamcast gameplay adaptation of d40 through the generic compiler (disc 2 bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
LIMITATIONS = [
    "Unsupported operations are skipped and listed under `skipped`; a skipped predicate takes the proceed value of its call site (spec D1)",
    "In-level cutscenes compile as far as the port has their ops; what is left is listed under `skipped`",
]


def bsp_names(pack, scn):
    return [pack.tags[pack.dep(e, "structure bsp")].path.split("\\")[-1] for e in scn["structure bsps"]]


def threads(inventory, scripts):
    return tuple((inventory["scripts"][k]["name"], 0) for k in scripts["automatic_entrypoints"])


def startup_tracks(c, k, start_point):
    initial = [i for i, e in enumerate(c.inv.get("encounters", [])) if not e["flags"] & 1 and any(s["starting locations"] for s in e["squads"])]
    if initial:
        c.track("dc_initial_encounters", 0, lambda: [c.event("spawn", i) for i in initial], loop=False)


def initial_encounters(inventory):
    return [e["name"] for e in inventory.get("encounters", []) if not e["flags"] & 1 and any(s["starting locations"] for s in e["squads"])]


def point_bsp(name):
    return None
