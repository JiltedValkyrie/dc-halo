"""d40 as a campaign map: disc 2 bring-up module of the generic compiler (same method as b40, work item L1).

d40 in OpenCE main.c scenario_paths (:712). Nothing is hand-built: the tracks are the automatic entry points of the scenario scripts.
Unsupported operations are skipped and logged (spec D1). VEHICLES is True for the Warthog only (the escape; docs/CAMPAIGN_RUNTIME.md "d40 Warthog").
"""
NAME = "d40"
PLAYABLE = True
STRICT = False
PRUNE_UNUSED_GLOBALS = True
# The escape: the scenario places 8 Warthogs (trench_jeep1..4, asspain_1..3 and one unnamed); OpenCE's finale is a drive through the trench. The runtime simulates the Warthog
# (docs/VEHICLES.md P-B, the same tag as a30 / b30), so it is placed and drivable. The Banshees, banshee_cinematic, pelican_crashing, c_dropship and gun turrets are not
# simulated here: their script ops are skipped and logged (as b40 / c40 / d20).
VEHICLES = True
SIMULATED_VEHICLES = ("warthog",)
SEAT_LABELS = {"warthog": ("W-driver", "W-passenger", "W-gunner")}   # the a30 tag's seats (tests/test_campaign_disc2.py compares them with assets_build/d40/vehicles.json)
FLAGS = 0
# OpenCE encounters.c:2158 encounter_create places min_count actors (Easy, Normal), the average (Hard) or max_count (Impossible): a squad whose counts are both 0 places nothing (as b40).
OPENCE_ZERO_COUNT = True
INLINE_DORMANT = ()
MOVIES = ()
# No dialogue stream is built for d40 (as a50, b30, b40): ai_conversation lines are timed from the snd! source length, only the voice is missing.
SILENT_CONVERSATIONS = True
# The ending cinematic (x70) and its easter egg switch to d40_space (BSP 9), which has no surfaces and is never converted (EMPTY_BSPS): endgame_cinematics calls
# (cinematic_finale) -> (x70_finale) then (game_won), so the skip keeps the win. DREAMCAST ADAPTATION (spec D3b): the ending is not shown.
SKIPPED_STATICS = {
    "x70_finale": "the ending cinematic (spec D3b): it plays in d40_space (BSP 9), which has no surfaces and is not converted; game_won follows it in endgame_cinematics",
    "happy_easter": "the ending cinematic's easter egg: it switches to d40_space (BSP 9), not converted",
}
strict_starts = False
# The bipeds the scripts make actors with ai_attach_free (ai_script.c:3513: no encounter): the engine / bridge sentinels (engine_sentinels_*, sentinels_enter_*), the hangar Flood that pursue the player (flood_pursuit), launch_1, food_nipple_test. Each is a named spawn row in no scenario encounter, made by its
# object_create(_anew)(_containing), put on its flag by object_teleport and driven by ai_command_list_by_unit (convert_campaign.py FREE_ACTORS, docs/CAMPAIGN_RUNTIME.md "Free actors").
FREE_ACTORS = True
# The escape's HUD timer (show_hud_timer, hud_set_timer_time, pause_hud_timer, hud_get_timer_ticks) is not in the port, so every timer op is skipped. endgame_cinematics reads
# (<= (hud_get_timer_ticks) 0): with the skip's default 0 the end would always be cinematic_time_up (the lost ending) and game_won would never run. The skipped read is
# one tick left instead: the timer never runs out. DREAMCAST ADAPTATION: no time limit on the escape (the Warthog is simulated, "d40 Warthog"; the HUD timer is not).
SKIP_VALUES = {"hud_get_timer_ticks": 1.0}
# d40_space (scenario BSP 9) has no surfaces: the final cutscene's set, never converted (src/map.c lists the nine others). It owns no device and has no start point.
EMPTY_BSPS = ("d40_space",)
SCOPE = "Dreamcast gameplay adaptation of d40 through the generic compiler (disc 2 bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
LIMITATIONS = [
    "Unsupported operations are skipped and listed under `skipped`; a skipped predicate takes the proceed value of its call site (spec D1)",
    "Disc 2 bring-up: vehicles (Banshee, Ghost, c_dropship, gun turret) and the scripted spawners' ai_spawn_actor are not supported yet; in-level cutscenes compile as far as the port has their ops",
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
