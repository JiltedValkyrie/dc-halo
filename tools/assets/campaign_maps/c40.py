"""c40 (Two Betrayals) as a campaign map: disc 2 bring-up module of the generic compiler (same method as b40, work item L1).

c40 follows c20 in OpenCE main.c scenario_paths (:712); d20 follows it. Nothing is hand-built: the tracks are the automatic entry points of the scenario scripts.
Unsupported operations are skipped and logged (spec D1). VEHICLES is True since 9c P5a (docs/VEHICLES.md "Vehicles on b40 and c40 (9c P5)").
"""
NAME = "c40"
PLAYABLE = True
STRICT = False
PRUNE_UNUSED_GLOBALS = True
PARK_THREADS = True   # PARK_THREADS: (sleep -1 <script>) of another thread parks it until a (wake) (CAMP_WAKE aux 1 / 0), as OpenCE hs_runtime.c:2575-2655 hs_evaluate_sleep and :1468-1509 hs_wake; without it the Flood spawners and managers a script parks ran on forever (docs/plans/FEATURE_GAPS.md F-PARK-THREADS)
# 9c P5a: the palette is simulated as in OpenCE: the Ghost and the Wraith (alien scout, G solver, P4 drivers), the Banshee (alien fighter, P-C4 pilots on baked command list flights), the gun
# turrets (fixed), the Warthog. c40 places no c_dropship (it is in the palette only).
VEHICLES = True
SIMULATED_VEHICLES = ("ghost", "wraith", "banshee", "c gun turret", "warthog")
SEAT_LABELS = {"warthog": ("W-driver", "W-passenger", "W-gunner"), "ghost": ("G-driver", "G-driver elite"), "wraith": ("wraith-driver",), "banshee": ("B-driver",),
               "c gun turret": ("GT-gunner",)}   # the c40 tags' seats (tests/test_campaign_disc2.py compares them with vehicles.json)
# c40 boot 2026-10-29: the platform Banshees (ban_plat1_a, ban_plat2_a) stand 2-3 wu outside the small platform BSPs c40_c2 / c40_b1 the player is in (export_vehicles.py VEHICLE_BSP_MARGIN)
VEHICLE_BSP_MARGIN = 6.5
FLAGS = 0
# OpenCE encounters.c:2158 encounter_create places min_count actors (Easy, Normal), the average (Hard) or max_count (Impossible): a squad whose counts are both 0 places nothing (as b40).
OPENCE_ZERO_COUNT = True
INLINE_DORMANT = ()
MOVIES = ()
# SILENT_CONVERSATIONS is gone (2026-10-30): c40 streams its dialogue, the scenes' audio with lip sync, music and unit vocals (build_map.py DIALOGUE_MAPS).
# The opening cinematic: mission_c40 runs `(if (cinematic_skip_start) (cutscene_insertion))` then `(cinematic_skip_stop)`. cutscene_insertion is the frame (switch_bsp 2, the
# players to flag 33, cinematic_start, the four scenes return / handoff / chill_woman / revelation, cinematic_stop, the players to flags 35 / 36, sleep 15, fade_in) around 88
# camera shots, the Chief's, Cortana's and Keyes' custom animations and the monitor (an ai_attach_free actor) flying its command lists. It is baked as one scene
# (build_cinematics.py: the monitor's flights from OpenCE's flying biped physics, units/bipeds.c:2368 / :3889; ai_command_list_status from the baked end of each list)
# and the campaign VM runs the frame's switch_bsp, the players' teleports, the sleep and the fade_in around it (option vm, dc-halo-01's C3). OpenCE wraps it in a skip
# window (cinematics.c:163): SKIPPABLE_BODIES compiles the window, the save and the revert test, START in the scene reverts to that save (level.c CAMP_MOVIE, main.c:2037)
# and the body's statements after the scene are not run, as in OpenCE.
# The ending (2026-10-30, the census of in-level cutscenes neither compiled nor baked): `end` runs `(if (cinematic_skip_start) (cutscene_extraction))`, then game_won;
# cutscene_extraction wakes extraction_music, switches to BSP 5, then plays its shots and lines. The a50 / b40 pattern: a skippable baked scene, the music thread inline.
SKIPPABLE_BODIES = ("cutscene_insertion", "cutscene_extraction")
CINEMATIC_SCENES = (("insertion", "cutscene_insertion", {"bsp": 2, "skippable": True, "vm": ("switch_bsp", "object_teleport", "sleep", "fade_in"), "movie_at": "cinematic_start"}),
                    ("extraction", "cutscene_extraction", {"bsp": 5, "skippable": True, "vm": ("switch_bsp", "object_teleport"), "movie_at": "cinematic_start"}))
# the threads the scene's scripts wake beside the camera thread, played inline from their wake tick (build_cinematics.py WAKE_INLINE): the music cue, the Chief's puzzled
# walk (a recording), the wait of animation_fix_1, the chip's removal at the console
CINEMATIC_WAKE_INLINE = ("insertion_music_1", "chief_puzzled", "animation_fix_1", "chip_insert", "extraction_music")
SKIPPED_STATICS = {}
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of c40 through the generic compiler (disc 2 bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
SPAWNER_SQUADS = (("e65_a", "sentinel"), ("e66_a", "sentinel"))   # convert_campaign: count 0/0, only ai_spawn_actor fills them
LIMITATIONS = [
    "Unsupported operations are skipped and listed under `skipped`; a skipped predicate takes the proceed value of its call site (spec D1)",
    "The opening cinematic is a baked scene (CINEMATIC_SCENES); vehicles are simulated (SIMULATED_VEHICLES); the player cannot pilot the Wraith (the Chief has no wraith-driver seat, as in OpenCE)",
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
