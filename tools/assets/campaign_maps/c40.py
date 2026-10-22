"""c40 (Two Betrayals) as a campaign map: disc 2 bring-up module of the generic compiler (same method as b40, work item L1).

c40 follows c20 in OpenCE main.c scenario_paths (:712); d20 follows it. Nothing is hand-built: the tracks are the automatic entry points of the scenario scripts.
Unsupported operations are skipped and logged (spec D1). VEHICLES is False: the palette (Banshee, Ghost, Wraith, Warthog, c_dropship, covenant gun turret) is not simulated, so every vehicle op is
skipped and logged and the vehicles are not baked (docs/CAMPAIGN_RUNTIME.md "c40 and d20 as compiled campaigns").
"""
NAME = "c40"
PLAYABLE = True
STRICT = False
PRUNE_UNUSED_GLOBALS = True
VEHICLES = False
FLAGS = 0
# OpenCE encounters.c:2158 encounter_create places min_count actors (Easy, Normal), the average (Hard) or max_count (Impossible): a squad whose counts are both 0 places nothing (as b40).
OPENCE_ZERO_COUNT = True
INLINE_DORMANT = ()
MOVIES = ()
# No dialogue stream is built for c40 (as a50, b30, b40): ai_conversation lines are timed from the snd! source length, only the voice is missing.
SILENT_CONVERSATIONS = True
# The four scenes of the opening cinematic (static cutscene_insertion, called from mission_c40 under `(if (cinematic_skip_start) ..)`). Their bodies are camera_set shots,
# custom_animation clips of the Chief and Cortana and the monitor's command lists: the monitor is made a FREE actor with ai_attach_free (ai_script.c:3513 ai_scripting_attach_free ->
# actor_create_for_unit with no encounter), which the port has no row for (a spawn row belongs to an encounter and squad), so ai_command_list_by_unit of it is skipped and the three
# `(sleep_until (= 2 (ai_command_list_status monitor)) 1)` of return / handoff could never pass (no timeout: 3 deadlock risks in the census). Skipping the scenes keeps the frame of
# cutscene_insertion (switch_bsp 2, the player teleports to flags 33 then 35, the fades, cinematic_start / _stop, the object_destroy of the cutscene bipeds), which the rest of the
# mission needs. DREAMCAST ADAPTATION (spec D3b, as a50's cutscene_rescue / _extraction): the opening is not shown.
SKIPPED_STATICS = {
    "return": "in-level cutscene (spec D3b): the monitor is an ai_attach_free actor whose command lists the port cannot run; its ai_command_list_status waits have no timeout",
    "handoff": "in-level cutscene (spec D3b): the monitor is an ai_attach_free actor whose command lists the port cannot run; its ai_command_list_status wait has no timeout",
    "chill_woman": "in-level cutscene (spec D3b): camera_set, custom_animation and the free monitor's command lists are not in the port (same scene as return / handoff)",
    "revelation": "in-level cutscene (spec D3b): camera_set, custom_animation and the free monitor's command lists are not in the port (same scene as return / handoff)",
}
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of c40 through the generic compiler (disc 2 bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
LIMITATIONS = [
    "Unsupported operations are skipped and listed under `skipped`; a skipped predicate takes the proceed value of its call site (spec D1)",
    "Disc 2 bring-up: vehicles (Banshee, Ghost, Wraith, Warthog, c_dropship, gun turret), the opening cinematic's four scenes and the monitor's free-actor command lists are not supported yet",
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
