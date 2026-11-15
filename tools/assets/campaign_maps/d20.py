"""d20 (Keyes) as a campaign map: disc 2 bring-up module of the generic compiler (same method as b40, work item L1).

d20 follows c40 in OpenCE main.c scenario_paths (:712); d40 follows it. Nothing is hand-built: the tracks are the automatic entry points of the scenario scripts.
Unsupported operations are skipped and logged (spec D1). VEHICLES is True since 2026-10-29 (Banshee, banshee_oldplayback, Ghost, covenant gun turret; the c_dropship is not simulated: docs/VEHICLES.md "d20").
"""
NAME = "d20"
PLAYABLE = True
STRICT = False
PRUNE_UNUSED_GLOBALS = True
PARK_THREADS = True   # PARK_THREADS: (sleep -1 <script>) of another thread parks it until a (wake) (CAMP_WAKE aux 1 / 0), as OpenCE hs_runtime.c:2575-2655 hs_evaluate_sleep and :1468-1509 hs_wake; without it the Flood spawners and managers a script parks ran on forever (docs/plans/FEATURE_GAPS.md F-PARK-THREADS)
# dc-halo-vehicles 2026-10-29 (lead order: every vehicle on every map): the palette is simulated as on c40 (9c P5a): the Banshee and its recorded-playback variant (the two ending
# banshees, the enc3_3 / enc3_9 pairs), the Ghost, the covenant gun turret. The c_dropship (enc5_7_dropship, outro_dropship) needs traced recordings (recorded_paths.py chains) and stays
# unsimulated: its ops are skipped and logged as before. The ending gates (enc7_2 game_won on vehicle_test_seat_list, banshee_safety_net) now wait on a real banshee
# (docs/CAMPAIGN_RUNTIME.md "d20's ending gates").
VEHICLES = True
# 2026-10-30 census (tests/test_vehicle_routes.py): the four enc3_3 / enc3_9 Banshees are made only by the static scripts enc3_3_banshees (called by no script) and enc3_9_banshees (called only by
# the dormant enc3_9_banshee_hook, which no script wakes): dead code in the retail scenario, so OpenCE never creates them (object_new_from_scenario, not automatic).
NEVER_CREATED_VEHICLES = ("enc3_3_banshee1", "enc3_3_banshee2", "enc3_9_banshee1", "enc3_9_banshee2")
SIMULATED_VEHICLES = ("banshee", "banshee_oldplayback", "ghost", "c gun turret", "c_dropship")
SEAT_LABELS = {"banshee": ("B-driver",), "banshee_oldplayback": ("B-driver",), "ghost": ("G-driver", "G-driver elite"), "c gun turret": ("GT-gunner",),
               "c_dropship": ("c_dropship driver", "CD-passengerL01", "CD-passengerL02", "CD-passengerL03", "CD-passengerL04", "CD-passengerR01", "CD-passengerR02", "CD-passengerR03",
                              "CD-passengerR04", "gunseat", "cargo_ghost01", "cargo_ghost02", "cargo_ghost03", "cargo_wraith")}   # the d20 tags' seats (checked against vehicles.json)
# object_set_permutation: the skin divers (and the enc1_2 unit) show the "~damaged" permutation of their head / left arm / every region (hs_library_external.c:638, objects.c object_permute_region)
PERMUTATIONS = (("head", "~damaged"), ("left arm", "~damaged"), ("right arm", "~damaged"), ("", "~damaged"), ("head", "punched_head-100"))
# #370: cutscene_captain punches keyes_flood's face off (object_set_permutation keyes_flood "head" "punched_head-100"); OpenCE keeps the object and its permutation after the scene
# (the scene never destroys keyes_flood, nothing recreates it: objects.c object_permute_region), so the scene VM replays it after its object_create_anew (appended: the indices above stay)
FLAGS = 0
BANSHEE_LIST_PILOTS = True   # ending_banshees: enc7_4/elites1 and elites2 (one unit each) fly ending_banshee1 / 2 and leave at recording_time
VEHICLE_PATH_OBJECTS = ("enc5_7_dropship", "outro_dropship", "ending_banshee1", "ending_banshee2")   # the two dropships of enc5_7_dropship_delivery and outro_dropship fly baked recordings (recorded_paths.py D20_PLANE_CHAINS); #353: the ending Banshees fly theirs (D20_BANSHEE_RECORDINGS)
RECORDING_PLAY_ENDS_IN_HOVER = True   # enc5_7_dropship_delivery: recording_play (no end action) of the dropship, destroyed after its recording_time (OpenCE leaves the ship to its physics at the end; the port holds the last pose)
PLACED_DEAD_OBJECTS = True   # the scenario bipeds 0_*, 1_*, 2_*, 2x_* (flags 1, not placed) are placed-dead bodies: section1 / enc4_8 / enc3_8 destroy and create them by name (campaign/bodies.bin, as c10 / d40)
# OpenCE encounters.c:2158 encounter_create places min_count actors (Easy, Normal), the average (Hard) or max_count (Impossible): a squad whose counts are both 0 places nothing (as b40).
OPENCE_ZERO_COUNT = True
INLINE_DORMANT = ()
MOVIES = ()
# SILENT_CONVERSATIONS is gone (2026-10-30): d20 streams its dialogue, the scenes' audio with lip sync, music and unit vocals (build_map.py DIALOGUE_MAPS).
SKIPPED_STATICS = {}
# The four in-level cutscenes, each a static with cinematic_start inside, called through cinematic_intro (mission), cinematic_lift (enc3_8), cinematic_drop (section1) and
# cinematic_captain (enc6_3). Only the opening has a skip window: mission runs `(if (cinematic_skip_start) (begin (set ...) (wake intro_cutscene_aux) (cinematic_intro)))` then `(cinematic_skip_stop)`;
# OpenCE cinematic_skip_start (cutscene/cinematics.c:163) opens it and saves, accept reverts to that save (main.c:2037) and game_reverted keeps the body from running again, after a skip or a death.
# Same compile as c20 (SKIPPABLE_BODIES). The other scenes cannot be skipped (CINEMATIC_SCENE_LOCKED), as in OpenCE. Each is a baked scene (build_cinematics.py)
# and the campaign VM runs, in the script's order around it, what the gameplay after the scene keeps (option vm, dc-halo-01's C3): the BSP switch, the players' teleports,
# the woken scripts, the objects the script creates or destroys (they stay in the world after the scene), the globals it sets, the saves and the AI it places or erases.
D20_SCENE_VM = ("switch_bsp", "object_teleport", "wake", "object_create", "object_create_anew", "object_destroy", "object_destroy_containing", "set", "game_save",
                "game_save_no_timeout", "player_enable_input", "ai_place", "ai_erase", "ai_kill", "object_set_permutation")
SKIPPABLE_BODIES = ("cinematic_intro",)
CINEMATIC_SCENES = (("insertion", "cutscene_insertion", {"skippable": True, "vm": D20_SCENE_VM, "movie_at": "cinematic_start"}),
                    ("captain", "cutscene_captain", {"vm": D20_SCENE_VM, "movie_at": "cinematic_start"}),
                    ("lift", "cutscene_lift", {"vm": D20_SCENE_VM, "movie_at": "cinematic_start"}),
                    ("fall", "cutscene_fall", {"vm": D20_SCENE_VM, "movie_at": "cinematic_start"}),
                    # the ending (2026-10-30, the census of in-level cutscenes neither compiled nor baked): enc7_2 calls cinematic_outro with no skip window, then game_won;
                    # the outro places outro_cov (the Banshees of outro_banshees fly past the camera) and shows outro_1 / outro_2
                    ("outro", "cinematic_outro", {"bsp": 3, "vm": D20_SCENE_VM, "movie_at": "cinematic_start"}))   # bsp 3 = d20_hangar: no switch_bsp in the script, and the outro's camera and Banshee sit inside the hangar's bounds, not d20_start's (default 0 = black void)
# #148: cinematic_outro's (ai_place outro_cov) as baked scene actors (Halo: DCE DEPARTURE, no AI in a baked scene, as c10 x50): squad elites places 3 on every difficulty (normal and insane
# counts 3, encounters.c:2205), the first 3 of its 4 starting locations in order (convert_campaign squad_location_row; OpenCE picks at random), each its actor palette row's unit
# (elite specops plasma rifle: elite_special holding the plasma rifle, ai/actors.c:2440-2455); no command list: they stand guarding. The Chief in ending_banshee1's driver seat stays
# an approximation (vehicle_load_magic of (player0): no cast object, build_cinematics player_seated_in_cast_vehicle).
CINEMATIC_BAKED_PLACES = {"outro": {"encounter": "outro_cov", "squad": "elites", "waves": ((0, 1, 2),)}}
CINEMATIC_WAKE_INLINE = ("outro_banshees", "captain_music", "fall_music")   # the music scripts: the campaign VM only woke them after the scene, the music plays inside it
CINEMATIC_WAKE_VM_SKIP = ("captain_music", "fall_music")
CINEMATIC_MUSIC_CARRY = ("d20_captain_music", "d20_fall_music")   # their loops outlast the scene by 15.5 s / 18 s: OpenCE plays them on into the level (MUSIC value[0] = 1, the runtime carry is Senior's)
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of d20 through the generic compiler (disc 2 bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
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
