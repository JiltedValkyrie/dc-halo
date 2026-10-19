"""a30 (Halo) as a campaign map: the module of the generic compiler (vehicles spec D1).

Nothing is hand-built. The tracks are the automatic entry points of the scenario scripts (2 startup, 16 continuous in the 2026-10-15
inventory): `mission_a30` and `mission_killer` start with the map, the continuous ones loop. Every other script is woken by them.
Flags 0: a30 has no stage gates on BSP switches. Cutscene scripts are skipped and logged (spec D3b).
"""
NAME = "a30"
PLAYABLE = True    # P-A4: main() writes the full package (the wake model of P-A3, the a30 audio manifest, the a30 runtime tables)
STRICT = False
VEHICLES = True    # P-B1: the map has gameplay vehicles: build_map.py runs convert_models --vehicle-lod, convert_anims --vehicles and export_vehicles
SIMULATED_VEHICLES = ("warthog", "pelican", "c_dropship", "banshee", "lifepod_entry")   # P-C5 adds the lifepod_entry (the lifeboats and the intro pods, baked paths). P-C4 adds the Banshee (kinematic, flown from its pilots' command lists, baked paths). P-B5: the palette types whose script ops are real (the runtime simulates them); P-C2 adds the Pelican (kinematic, baked paths), P-C3 the c_dropship (the same, plus riders); every other vehicle op stays skipped and logged until phase C
VEHICLE_PATH_OBJECTS = ("foehammer_first", "foehammer_rubble", "foehammer_cliff", "foehammer_river",   # P-C2: the scenario objects whose recordings are baked into vehpaths.bin (recorded_paths.py A30_PLANE_CHAINS)
                        "lz_cship", "pass_cship", "fort_cship", "pipe_cship", "back_cship", "rubble_rock_cship", "rubble_middle_cship", "rubble_boat_cship", "river_boat_cship",
                        "midcliff_cship_1", "midcliff_cship_2", "midriver_cship_1", "midrubble_cship_1")   # P-C3: the 13 dropship chains
VEHICLE_PATH_OBJECTS += ("lifeboat_1", "lifeboat_2", "lifeboat_3", "intro_pod", "intro_pod_2")   # P-C5: the five lifepod_entry placements (recorded_paths.py A30_POD_CHAINS)
# P-C3: the seat labels of the palette types whose squads are loaded and unloaded by a seat TEXT (units.c uses a lower case substring match, the compiler turns it into a seat mask over these,
# in the tag's seat order = the order of vehicles.bin). tests/test_vehicle_squads.py compares them with assets_build/a30/vehicles.json.
SEAT_LABELS = {"banshee": ("B-driver",),   # P-C4: its one seat is driver and gunner in the tag (flags 28)
              "c_dropship": ("c_dropship driver", "CD-passengerL01", "CD-passengerL02", "CD-passengerL03", "CD-passengerL04", "CD-passengerR01", "CD-passengerR02", "CD-passengerR03",
                              "CD-passengerR04", "gunseat", "cargo_ghost01", "cargo_ghost02", "cargo_ghost03", "cargo_wraith")}
# P-A5, Decision 3 (HYPOTHESIS, needs the user's yes): True makes the first vehicle_unload of a squad that vehicle_load_magic put into a c_dropship place the squad on a ring
# around the dropship's landing flag (AI order CAMP_AI_OP_LAND). False (default): vehicle_unload is skipped and logged, the squad stays where ai_place put it; the audit's
# `dropship_squads` lists them either way. Not OpenCE: OpenCE delivers the squad by the dropship itself (phase P-C3). Since P-C3 the c_dropship is simulated, so the squads ride it and
# this flag has no effect on a squad that vehicle_load_magic seats.
DROPSHIP_INTERIM = False
FLAGS = 0
MOVIES = ()
SKIPPED_STATICS = {
    "cutscene_bridge": "in-level cutscene (spec D3b): camera_set, custom_animation and recorded unit control are not in the port; follow-up F3",
}
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of a30 through the generic compiler; unsupported operations are skipped and logged, not complete HSC emulation"
LIMITATIONS = [
    "Unsupported operations are skipped and listed under `skipped`; a skipped predicate takes the proceed value of its call site (spec D1)",
    "The Warthog is real (create, destroy, enterable, teleport, seat tests, volume tests, enter, exit, rider freeing: vehicles spec P-B5); the Pelican is real since P-C2 (baked recording paths, recording_time, hover, cargo seat, player load_magic); dropship, Banshee and lifepod ops, recorded unit control and unload are skipped and logged until phase C",
    "cutscene_bridge is skipped and logged; cutscene_intro (P-C5, F3) plays its camera, fades, sounds and the two pods, and skips the pilot attach, the custom animations, the Chief and his first person camera",
]


def bsp_names(pack, scn):
    return [pack.tags[pack.dep(e, "structure bsp")].path.split("\\")[-1] for e in scn["structure bsps"]]


def threads(inventory, scripts):
    """The automatic entry points in inventory order, gate 0 (no stage gates)."""
    return tuple((inventory["scripts"][k]["name"], 0) for k in scripts["automatic_entrypoints"])


def point_bsp(name):
    return None
