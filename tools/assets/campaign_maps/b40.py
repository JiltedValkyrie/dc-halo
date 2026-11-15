"""b40 (Assault on the Control Room) as a campaign map: bring-up module of the generic compiler (work item L1, same method as b30 K1).

b40 follows b30 in OpenCE main.c scenario_paths (next is c10, an Alpha map). Nothing is hand-built: the tracks are the automatic entry points of the scenario scripts.
Unsupported operations are skipped and logged (spec D1); cutscene scripts are skipped (spec D3b). VEHICLES is True since 9c P5a: the whole palette
but the Scorpion is simulated (docs/VEHICLES.md "Vehicles on b40 and c40 (9c P5)").
"""
NAME = "b40"
PLAYABLE = True
STRICT = False
PRUNE_UNUSED_GLOBALS = True
PARK_THREADS = True   # MAP_STARTS P4: (sleep -1 <script>) of another thread (kill_all_continuous, dialog_*_clear) parks it until a wake (CAMP_WAKE aux 1), as OpenCE hs_evaluate_sleep
# 9c P5a: the palette is simulated as in OpenCE: the Ghost and the Wraith (alien scout, vehicle.c G solver, VEHICLES P4 drivers), the Banshee (alien fighter, the P-C4 pilot flown from its
# command lists), the gun turrets (fixed, J2b), the Warthog (human jeep), the Pelican and the c_dropship (kinematic on baked paths, P-C2 / P-C3). 9c P5b: the Scorpion (human tank,
# OpenCE units/vehicles.c:1877 update_human_tank_physics) for the player and its marine riders; an AI never drives it (vehicle flags: bit 11 without 12 / 13).
VEHICLES = True
SIMULATED_VEHICLES = ("ghost", "wraith", "banshee", "c gun turret", "warthog", "pelican", "c_dropship", "scorpion")   # 9c P5b adds the Scorpion (human tank)
SEAT_LABELS = {"warthog": ("W-driver", "W-passenger", "W-gunner"), "ghost": ("G-driver", "G-driver elite"), "wraith": ("wraith-driver",), "banshee": ("B-driver",),
               "c gun turret": ("GT-gunner",),
               "pelican": ("P-driver", "P-riderLF", "P-riderLM", "P-riderLB", "P-riderRF", "P-riderRM", "P-riderRB", "cargo", "P-riderRB01", "P-riderRB02", "P-riderLB02", "P-riderLB01"),
               "c_dropship": ("c_dropship driver", "CD-passengerL01", "CD-passengerL02", "CD-passengerL03", "CD-passengerL04", "CD-passengerR01", "CD-passengerR02",
                              "CD-passengerR03", "CD-passengerR04", "gunseat", "cargo_ghost01", "cargo_ghost02", "cargo_ghost03", "cargo_wraith"),
               "scorpion": ("scorpion-driver", "scorpionLF", "scorpionRF", "scorpionLB", "scorpionRB")}   # the b40 tags' seats in tag order (tests/test_campaign_b40.py compares them with vehicles.json)
# P-C2: the ships whose recordings are baked into vehpaths.bin (recorded_paths.py B40_PLANE_CHAINS, traced from the scripts 2026-10-25: pelican / pelican_up / cutscene_insertion_b,
# cinematic_ext_a_pelican, ext_b_a_dropship_a, ext_b_b_dropship_a, ext_b_b_dropship_b)
VEHICLE_PATH_OBJECTS = ("insertion_pelican", "pelican_a", "c_dropship_b")
RECORDING_PLAY_ENDS_IN_HOVER = True   # insertion_pelican rec 19 and pelican_a rec 0 are plain recording_play, each followed by recording_time waits then the next play (OpenCE recorded_animations.c :361-366)
PELICAN_SQUAD_LOADS = True   # #361 (2026-11-14, the skip census): cinematic_ext_a_pelican: vehicle_load_magic @pelican_a "rider" (ai_actors ext_a_area_a_marines) seats the ext_a marines (units.c vehicle_scripting_load_magic), vehicle_unload "rider" drops them at the LZ; before, the Pelican landed empty
# 2026-10-30 (as c40, docs/VEHICLES.md "c40 boot fixes"): the bridge turrets, a Ghost and a Banshee stand 2-7 wu outside the small BSPs b40_a1 / a2 / a3 / b3 / c1 next to them; a vehicle exists only in the BSPs of its mask
VEHICLE_BSP_MARGIN = 6.5
# 2026-10-30 census (tests/test_vehicle_routes.py): `not automatic` placements no script creates (object_create / _anew / _containing, OpenCE objects.c object_new_from_scenario; a BSP switch
# re-places scenery and light fixtures only, object_types.c :1046). ext_c_turret_a and the two ext_b_a ghosts are only ai_go_to_vehicle / ai_vehicle_enterable_disable targets (OpenCE does
# nothing for an object that is not there); insertion_banshee_a is only a seat test (help_banshee) and an objects_predict; c_dropship_a is named by nothing.
NEVER_CREATED_VEHICLES = ("ext_c_turret_a", "insertion_banshee_a", "c_dropship_a", "ext_b_a_ghost_e", "ext_b_a_ghost_f")
# 2026-10-30 (FEATURE_GAPS census of skipped hs ops): the 45 scenario bipeds placed dead (flags bit 0: the `*_dump_*_unit_*` loot bodies of ext_a / ext_b / ext_c, a2, b3, b4, b5, c1)
# are bodies (campaign/bodies.bin, as c10 / d40), so mission_*'s object_create_containing "<set>_dump" / object_destroy_containing compile: the set's ammo and weapons and its bodies
# appear and vanish with the mission step. Before, the biped match made the whole call a skip and no dump ever appeared (OpenCE objects.c hs_object_iterate_names_containing :549).
PLACED_DEAD_OBJECTS = True
SOUND_CLASS_ARGS = ("vehicle",)   # sound_class_set_gain strings the scripts pass (sound/sound_classes.c: every class whose name contains the string)
FLAGS = 0
# OpenCE encounters.c:2158 encounter_create places min_count actors (Easy, Normal), the average (Hard) or max_count (Impossible): a squad whose counts are both 0 places nothing. b40 has 86
# starting locations in such squads (a2_top_cov/a_bridge_cleanup 17, ext_b_area_a_cov/squad_y 32, a_bridge/a1_cleanup 14, ...); the fallback of convert_campaign.py would place them all (as a30 did).
OPENCE_ZERO_COUNT = True
# Track table: b40 compiles to 170 tracks and the runtime holds 192 (CAMPAIGN_MAX_TRACKS, CAMPAIGN_VERSION 6; it held 160, so ten dormant scripts that never sleep were compiled at their wake
# site, INLINE_DORMANT, a 1 tick departure from OpenCE hs_wake). Every dormant script has its own track again and is woken by CAMP_WAKE as in OpenCE: 22 tracks of headroom. The
# compiler's INLINE_DORMANT hook stays for a later map that needs it.
INLINE_DORMANT = ()
MOVIES = ()
# No dialogue stream is built for b40 (as a50 and b30): ai_conversation lines are timed from the snd! source length, only the voice is missing.
# SILENT_CONVERSATIONS is gone: the dialogue stream is built (docs/AUDIO.md "Dialogue, music and unit vocals on a50, b30, b40")
SKIPPED_STATICS = {}
# The ending (her b10 boot 2026-10-29: the control room scene after the holo panel was silent, no dialogue, no lip sync): game_win_script runs
# `(if (cinematic_skip_start) (cutscene_extraction))`, then game_won. cutscene_extraction (switch_bsp 2 = b40_c; the Chief plugs Cortana into the
# control room, 21 lines of dialogue, tags 1004 / 1008 / 1015-1033 with mouth data in audio/dialogue_index.bin) was neither compiled nor baked.
# It is a baked scene now, the a50 / c10 / c40 pattern: SKIPPABLE_BODIES compiles OpenCE's skip window (cinematics.c:163 / :171), the save and the
# revert test, START reverts to that save (level.c CAMP_MOVIE, main_skip_cinematic); after the movie the VM runs only what the gameplay keeps.
SKIPPABLE_BODIES = ("cutscene_extraction",)
CINEMATIC_SCENES = (("extraction", "cutscene_extraction", {"bsp": 2, "skippable": True, "movie_at": "cinematic_start", "vm": ("switch_bsp", "object_teleport", "wake")}),
                    # The opening (2026-10-30): mission_b40 calls cutscene_insertion_a inline, no skip window (as OpenCE). The scene's cameras (insertion, gah,
                    # sleepers_rev) and the Pelican the scene wakes (pelican_up, played inline in the scene's cast) are the movie; the VM runs the BSP switch, the
                    # players' teleports and the wake of pelican_up around it, then cutscene_insertion_b as written (intro_dialogue, the ride, cinematic_stop).
                    ("insertion", "cutscene_insertion_a", {"bsp": 3, "movie_at": "cinematic_start", "vm": ("switch_bsp", "object_teleport", "wake")}))
CINEMATIC_WAKE_INLINE = ("pelican_up", "extraction_music")   # extraction_music: the campaign VM only woke it after the scene, the music plays inside it
CINEMATIC_WAKE_VM_SKIP = ("extraction_music",)
# OpenCE wakes pelican_up at tick 300 of cutscene_insertion_a (camera insertion_1b over 300 ticks, `sleep 300`) and the scene runs 270 more (sleep 150, sleep 60,
# camera sleepers_rev_1c over 60, sleep (camera_time) 60), so the gameplay Pelican's recording, which the VM starts after the movie, starts 270 ticks in
# (tests/test_cinematics_flag.py sums the script's sleeps).
RECORDING_HEAD_START = {"pelican_up": 270}
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of b40 through the generic compiler (bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
LIMITATIONS = [
    "Unsupported operations are skipped and listed under `skipped`; a skipped predicate takes the proceed value of its call site (spec D1)",
    "Bring-up (work item L1): in-level cutscenes and new actor types are not supported yet (the Scorpion's tank solver is in, 9c P5b)",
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
