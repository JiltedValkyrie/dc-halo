"""c10 as a campaign map: disc 2 bring-up module of the generic compiler (same method as b40, work item L1).

c10 in OpenCE main.c scenario_paths (:712). Nothing is hand-built: the tracks are the automatic entry points of the scenario scripts.
Unsupported operations are skipped and logged (spec D1). VEHICLES is False (Pelican, c_dropship, the cinematic vehicles): every vehicle op is skipped and logged
(docs/CAMPAIGN_RUNTIME.md "c10, c20 and d40 as compiled campaigns").
"""
NAME = "c10"
PLAYABLE = True
STRICT = False
PRUNE_UNUSED_GLOBALS = True
PARK_THREADS = True   # PARK_THREADS: (sleep -1 <script>) of another thread parks it until a (wake) (CAMP_WAKE aux 1 / 0), as OpenCE hs_runtime.c:2575-2655 hs_evaluate_sleep and :1468-1509 hs_wake; without it the Flood spawners and managers a script parks ran on forever (docs/plans/FEATURE_GAPS.md F-PARK-THREADS)
# 2026-10-29 (lead order: every vehicle): the five covenant gun turrets (turret_1, turret_2 and three unnamed, all placed from the start) are simulated as on a50 (fixed, J2b). 2026-10-30:
# the Pelican is simulated too (the opening ride, below); x50_pelican_1 is of the same type but only flies inside the baked x50 scene, so no VM script names it (tests/test_c10_opening_ride.py).
VEHICLES = True
SIMULATED_VEHICLES = ("c gun turret", "pelican")   # 2026-10-30: insertion_pelican carries the players through the opening ride (`insertion`: seats p-riderlf / p-riderrf, recordings 1 and 0)
SEAT_LABELS = {"c gun turret": ("GT-gunner",),
               "pelican": ("P-driver", "P-riderLF", "P-riderLM", "P-riderLB", "P-riderRF", "P-riderRM", "P-riderRB", "cargo", "P-riderRB01", "P-riderRB02", "P-riderLB02", "P-riderLB01")}
VEHICLE_PATH_OBJECTS = ("insertion_pelican",)
NEVER_CREATED_VEHICLES = ("x50_pelican_1",)   # flies only inside the baked x50 scene: no VM script creates it
# 2026-10-30: ini_crazy_marine creates marine_suicidal and ai_attach's it to int_b_crazy_marine / crazy_marine, a squad with no starting location: the placement is that squad's spawn row (NAMED_BIPEDS)
NAMED_BIPEDS = {"marine_suicidal": ("int_b_crazy_marine", "crazy_marine")}
FLAGS = 0
PLACED_DEAD_OBJECTS = True   # MAP_STARTS P5a: the 69 scenario bipeds placed dead (25 in swamp A) are bodies (campaign/bodies.bin, src/level.c placed_bodies_*), as a30
# OpenCE encounters.c:2158 encounter_create places min_count actors (Easy, Normal), the average (Hard) or max_count (Impossible): a squad whose counts are both 0 places nothing (as b40).
OPENCE_ZERO_COUNT = True
INLINE_DORMANT = ()
MOVIES = ()
# SILENT_CONVERSATIONS is gone (2026-10-29): c10 streams its dialogue and the scenes' audio with lip sync (build_map.py DIALOGUE_MAPS, DIALOGUE_CATEGORIES:
# music and unit vocals included); conversation lines take the clip lengths of the index.
SKIPPED_STATICS = {}
# The two skippable cinematics: mission_control runs `(if (cinematic_skip_start) (x50))` (Jenkins' helmet camera, the statics setup, intro, pelican, door, check, lab,
# final: 37 shots, 308.8 s) and mission_swamp_b `(if (cinematic_skip_start) (cutscene_extraction))`. Each is a baked scene (build_cinematics.py) in a real skip window
# (SKIPPABLE_BODIES: the window, the save, the revert test; START reverts to that save, level.c CAMP_MOVIE, as OpenCE main_skip_cinematic); the campaign VM runs around it
# what the gameplay after the scene keeps (option vm, dc-halo-01's C3): the globals x50 sets, the devices, the objects left in the world, the BSP switch, the players'
# teleports, the woken scripts.
SKIPPABLE_BODIES = ("x50", "cutscene_extraction")
CINEMATIC_SCENES = (("x50", "x50", {"bsp": 2, "skippable": True, "movie_at": "cinematic_start",
                                    "vm": ("set", "device_set_position", "object_destroy", "object_create_anew_containing", "switch_bsp", "object_teleport", "wake")}),
                    ("extraction", "cutscene_extraction", {"bsp": 5, "skippable": True, "movie_at": "cinematic_start",
                                                           "vm": ("wake", "switch_bsp", "object_teleport", "device_set_position")}))
# the threads x50 wakes beside the camera thread, played inline from their wake tick (build_cinematics.py WAKE_INLINE, d40 precedent): door_open (sleep 234, then device_set_position 1.0:
# the bashed door opens at 3:15 of the scene) and the_horror (Jenkins' 9 infection forms, FREE_ACTORS). control_infection is NOT listed (62-102 forms, Senior's call, 2026-11-02)
CINEMATIC_WAKE_INLINE = ("door_open", "the_horror", "control_infection", "extraction_music")   # extraction_music: the campaign VM only woke it after the scene, the music plays inside it
CINEMATIC_WAKE_VM_SKIP = ("extraction_music",)
# control_infection's ai_place rows as baked scene actors (Halo: DCE DEPARTURE, no AI in a baked scene, F-C10-X50): OpenCE's 3 places of control_room_f (24 each) and back_r 18 + back_l 12 are 62-102 forms, here 24, 8 per place (+0, +91, +181),
# at their real starting locations, walking their own command lists. Same-list forms share one path (54 of 64 CINE_PATH_COUNT used): the route is offset by the form's start.
# The 4th and 5th places ("back"): back_r 6 of 18 and back_l 4 of 12, a third as the waves, at 4:31.5 (+271); their list forward_3s is one move immediate of 15 s (the form runs where it faces).
CINEMATIC_BAKED_PLACES = {"x50": {"encounter": "infection", "squad": "control_room_f", "template": "infection_1", "waves": ((10, 11, 0, 6, 18, 24, 27, 12), (13, 14, 1, 7, 19, 25, 28, 17), (15, 2, 8, 20, 26, 29, 16, 3)),
                                  "back": (("back_r", (0, 5, 10, 15, 20, 25)), ("back_l", (0, 8, 16, 24)))}}
strict_starts = False
# The bipeds the scripts make actors with ai_attach_free (ai_script.c:3513: no encounter): the_horror: Jenkins' infection forms (9), the extraction cutscene's marines (skipped scenes keep theirs uncreated). Each is a named spawn row in no scenario encounter, made by its
# object_create(_anew)(_containing), put on its flag by object_teleport and driven by ai_command_list_by_unit (convert_campaign.py FREE_ACTORS, docs/CAMPAIGN_RUNTIME.md "Free actors").
FREE_ACTORS = True
SCOPE = "Dreamcast gameplay adaptation of c10 through the generic compiler (disc 2 bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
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
