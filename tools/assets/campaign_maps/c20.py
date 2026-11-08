"""c20 as a campaign map: disc 2 bring-up module of the generic compiler (same method as b40, work item L1).

c20 in OpenCE main.c scenario_paths (:712). Nothing is hand-built: the tracks are the automatic entry points of the scenario scripts.
Unsupported operations are skipped and logged (spec D1). VEHICLES is False (none placed by a script): every vehicle op is skipped and logged
(docs/CAMPAIGN_RUNTIME.md "c10, c20 and d40 as compiled campaigns").
"""
NAME = "c20"
PLAYABLE = True
STRICT = False
PRUNE_UNUSED_GLOBALS = True
PARK_THREADS = True   # PARK_THREADS: (sleep -1 <script>) of another thread parks it until a (wake) (CAMP_WAKE aux 1 / 0), as OpenCE hs_runtime.c:2575-2655 hs_evaluate_sleep and :1468-1509 hs_wake; without it the Flood spawners and managers a script parks ran on forever (docs/plans/FEATURE_GAPS.md F-PARK-THREADS)
VEHICLES = False
# Halo: DCE DEPARTURE (her decision 2026-10-29): c20's door_mainshaft stays walkable. OpenCE collides every machine's coll tag (the tag-name door rule of convert_campaign.machine_collides
# would too), but this door opens by turning a 1.4 wu square plug 90 degrees in place: its footprint never opens, and the Dreamcast collider only follows a door's pose by position
# (no passage can open), so it would be a permanent wall. Remaining difference: the closed shaft door does not block.
NOT_COLLIDING_MACHINES = ("levels\\c20\\devices\\door_mainshaft\\door_mainshaft",)
FLAGS = 0
# OpenCE encounters.c:2158 encounter_create places min_count actors (Easy, Normal), the average (Hard) or max_count (Impossible): a squad whose counts are both 0 places nothing (as b40).
OPENCE_ZERO_COUNT = True
INLINE_DORMANT = ()
MOVIES = ()
# The opening intro is skippable: mission runs `(if (cinematic_skip_start) (begin (set cinematic_ran true) (wake intro_cutscene_aux) (cinematic_intro)))` then `(cinematic_skip_stop)`.
# OpenCE cinematic_skip_start (cutscene/cinematics.c:163) opens the skip window and saves at tick 0 (game_save_totally_unsafe); accept in the window reverts to that save
# (player_control.c:1820, main.c:2037 main_skip_cinematic -> game_state_revert) and the body does not run (game_reverted). Same compile as a30 cutscene_intro / c40 cutscene_insertion.
SKIPPABLE_BODIES = ("cinematic_intro",)
# The two cutscenes (2026-10-30, the census of in-level cutscenes neither compiled nor baked): cinematic_intro (the skip window above) calls cutscene_insertion
# (cinematic_start, switch_bsp 0, the shots); enc7_10 calls cutscene_extraction with no skip window, which ends in game_won. Both are baked scenes; the VM runs
# what the gameplay keeps around them. intro_cutscene_aux (woken in the window just before) plays inline in the opening.
C20_SCENE_VM = ("switch_bsp", "object_teleport", "wake", "object_create", "object_create_anew", "object_destroy", "set", "game_won")
CINEMATIC_SCENES = (("insertion", "cutscene_insertion", {"skippable": True, "vm": C20_SCENE_VM, "movie_at": "cinematic_start"}),
                    ("extraction", "cutscene_extraction", {"bsp": 3, "vm": C20_SCENE_VM, "movie_at": "cinematic_start"}))
# #108 (her CE side-by-side 2026-11-07): the extraction has no switch_bsp, so OpenCE plays it in the BSP the player ends the level in, c20_4 (index 3, the index chamber:
# the bsp 2,3 switch is the last, rex_test = switch_bsp 3 before the end encounter). Without "bsp" it baked onto c20_1 (grey walls, no blue index-room light).
CINEMATIC_WAKE_INLINE = ("intro_cutscene_aux",)
# SILENT_CONVERSATIONS is gone (2026-10-30): c20 streams its dialogue, the scenes' audio with lip sync, music and unit vocals (build_map.py DIALOGUE_MAPS).
SKIPPED_STATICS = {}
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of c20 through the generic compiler (disc 2 bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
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
