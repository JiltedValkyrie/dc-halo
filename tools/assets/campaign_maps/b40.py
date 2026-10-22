"""b40 (Assault on the Control Room) as a campaign map: bring-up module of the generic compiler (work item L1, same method as b30 K1).

b40 follows b30 in OpenCE main.c scenario_paths (next is c10, an Alpha map). Nothing is hand-built: the tracks are the automatic entry points of the scenario scripts.
Unsupported operations are skipped and logged (spec D1); cutscene scripts are skipped (spec D3b). VEHICLES is False: the palette (Scorpion, Wraith, Ghost, Banshee, turrets)
is not simulated, so every vehicle op is skipped and logged and the vehicles are not baked (docs/CAMPAIGN_RUNTIME.md "b40 as a compiled campaign").
"""
NAME = "b40"
PLAYABLE = True
STRICT = False
PRUNE_UNUSED_GLOBALS = True
VEHICLES = False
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
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of b40 through the generic compiler (bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
LIMITATIONS = [
    "Unsupported operations are skipped and listed under `skipped`; a skipped predicate takes the proceed value of its call site (spec D1)",
    "Bring-up (work item L1): vehicles (Scorpion, Wraith, Ghost, Banshee, turrets), in-level cutscenes and new actor types are not supported yet",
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
