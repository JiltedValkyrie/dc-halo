"""a30 (Halo) as a campaign map: the module of the generic compiler (vehicles spec D1).

Nothing is hand-built. The tracks are the automatic entry points of the scenario scripts (2 startup, 16 continuous in the 2026-10-15
inventory): `mission_a30` and `mission_killer` start with the map, the continuous ones loop. Every other script is woken by them.
Flags 0: a30 has no stage gates on BSP switches. Cutscene scripts are skipped and logged (spec D3b).
"""
NAME = "a30"
PLAYABLE = True    # P-A4: main() writes the full package (the wake model of P-A3, the a30 audio manifest, the a30 runtime tables)
STRICT = False
VEHICLES = True    # P-B1: the map has gameplay vehicles: build_map.py runs convert_models --vehicle-lod, convert_anims --vehicles and export_vehicles
SIMULATED_VEHICLES = ("warthog",)   # P-B5: the palette types whose script ops are real (the runtime simulates them); every other vehicle op stays skipped and logged until phase C
FLAGS = 0
MOVIES = ()
SKIPPED_STATICS = {
    "cutscene_intro": "in-level cutscene (spec D3b): camera_set, custom_animation and recorded unit control are not in the port; follow-up F3",
    "cutscene_bridge": "in-level cutscene (spec D3b): camera_set, custom_animation and recorded unit control are not in the port; follow-up F3",
}
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of a30 through the generic compiler; unsupported operations are skipped and logged, not complete HSC emulation"
LIMITATIONS = [
    "Unsupported operations are skipped and listed under `skipped`; a skipped predicate takes the proceed value of its call site (spec D1)",
    "The Warthog is real (create, destroy, enterable, teleport, seat tests, volume tests, enter, exit, rider freeing: vehicles spec P-B5); Pelican, dropship, Banshee and lifepod ops, recorded unit control, unload / load_magic and hover are skipped and logged until phase C",
    "In-level cutscenes (cutscene_intro, cutscene_bridge) are skipped and logged",
]


def bsp_names(pack, scn):
    return [pack.tags[pack.dep(e, "structure bsp")].path.split("\\")[-1] for e in scn["structure bsps"]]


def threads(inventory, scripts):
    """The automatic entry points in inventory order, gate 0 (no stage gates)."""
    return tuple((inventory["scripts"][k]["name"], 0) for k in scripts["automatic_entrypoints"])


def point_bsp(name):
    return None
