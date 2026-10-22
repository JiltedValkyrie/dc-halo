"""d20 (Keyes) as a campaign map: disc 2 bring-up module of the generic compiler (same method as b40, work item L1).

d20 follows c40 in OpenCE main.c scenario_paths (:712); d40 follows it. Nothing is hand-built: the tracks are the automatic entry points of the scenario scripts.
Unsupported operations are skipped and logged (spec D1). VEHICLES is False: the palette (Banshee, banshee_oldplayback, Ghost, c_dropship, covenant gun turret) is not simulated, so
every vehicle op is skipped and logged and the vehicles are not baked (docs/CAMPAIGN_RUNTIME.md "c40 and d20 as compiled campaigns").
"""
NAME = "d20"
PLAYABLE = True
STRICT = False
PRUNE_UNUSED_GLOBALS = True
VEHICLES = False
FLAGS = 0
# OpenCE encounters.c:2158 encounter_create places min_count actors (Easy, Normal), the average (Hard) or max_count (Impossible): a squad whose counts are both 0 places nothing (as b40).
OPENCE_ZERO_COUNT = True
INLINE_DORMANT = ()
MOVIES = ()
# No dialogue stream is built for d20 (as a50, b30, b40): ai_conversation lines are timed from the snd! source length, only the voice is missing.
SILENT_CONVERSATIONS = True
SKIPPED_STATICS = {}
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of d20 through the generic compiler (disc 2 bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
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
