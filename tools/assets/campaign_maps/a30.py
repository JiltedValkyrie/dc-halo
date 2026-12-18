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
# 2026-10-30 census (tests/test_vehicle_routes.py): river_pipe_cship (a dropship) and test_jeep_2 are `not automatic` and no script creates them (river_pipe_cship is only a script name that
# mission_first wakes; test_jeep_2 is named by nothing): OpenCE objects.c object_new_from_scenario makes a not-automatic object only for object_create / _anew / _containing.
NEVER_CREATED_VEHICLES = ("river_pipe_cship", "test_jeep_2")
VEHICLE_PATH_OBJECTS = ("foehammer_first", "foehammer_rubble", "foehammer_cliff", "foehammer_river",   # P-C2: the scenario objects whose recordings are baked into vehpaths.bin (recorded_paths.py A30_PLANE_CHAINS)
                        "lz_cship", "pass_cship", "fort_cship", "pipe_cship", "back_cship", "rubble_rock_cship", "rubble_middle_cship", "rubble_boat_cship", "river_boat_cship",
                        "midcliff_cship_1", "midcliff_cship_2", "midriver_cship_1", "midrubble_cship_1")   # P-C3: the 13 dropship chains
VEHICLE_PATH_OBJECTS += ("lifeboat_1", "lifeboat_2", "lifeboat_3", "intro_pod", "intro_pod_2")   # P-C5: the five lifepod_entry placements (recorded_paths.py A30_POD_CHAINS)
# P-C3: the seat labels of the palette types whose squads are loaded and unloaded by a seat TEXT (units.c uses a lower case substring match, the compiler turns it into a seat mask over these,
# in the tag's seat order = the order of vehicles.bin). tests/test_vehicle_squads.py compares them with assets_build/a30/vehicles.json.
SEAT_LABELS = {"warthog": ("W-driver", "W-passenger", "W-gunner"),   # work item E: ai_go_to_vehicle picks seats by the same lower case substring rule (units.c vehicle_scripting_find_available_seats)
              "pelican": ("P-driver", "P-riderLF", "P-riderLM", "P-riderLB", "P-riderRF", "P-riderRM", "P-riderRB", "cargo", "P-riderRB01", "P-riderRB02", "P-riderLB02", "P-riderLB01"),
              "banshee": ("B-driver",),   # P-C4: its one seat is driver and gunner in the tag (flags 28)
              "c_dropship": ("c_dropship driver", "CD-passengerL01", "CD-passengerL02", "CD-passengerL03", "CD-passengerL04", "CD-passengerR01", "CD-passengerR02", "CD-passengerR03",
                              "CD-passengerR04", "gunseat", "cargo_ghost01", "cargo_ghost02", "cargo_ghost03", "cargo_wraith"),
              "lifepod_entry": ("driver lifepod", "stand")}   # A2: the Chief's unit_enter_vehicle of cutscene_intro
# A2 (a30 opening): the scenario bipeds the port has only as a camera. cutscene_intro seats `chief` in the "stand" seat of intro_pod_2, puts the first person camera on him
# (camera_set_first_person) and plays chief_intro_cam (recording 60) on him. The seat has _unit_seat_invisible_bit in the tag (vehicles.json flags 0x80000001), so OpenCE
# never draws him there: only his camera (first_person_camera.c) and his aim (the recording) are visible. The compiler takes the seat only when it is one of CAMERA_SEATS.
CAMERA_UNITS = ("chief",)
CAMERA_SEATS = (("lifepod_entry", "stand"),)
# A2: the cutscene_intro staging that stays skipped, with the reason the audit shows (OpenCE traced, not ported; docs/VEHICLES.md "Lifepods and the a30 opening").
# objects_attach / objects_detach: pilot_intro on the pod's "driver" marker (objects.c object_attach_to_marker); custom_animation: the pilot's "idle" / "heads_up" of the x30 cinematic
# graph (antr 1305) and the pod's "vehicle airbrakes-off" (antr 1699, units.c unit_start_user_animation).
UNPORTED_STAGING = {
    "objects_attach": "the flying pilot_intro is not drawn (no attached biped in the runtime; his clips are compressed x30 cinematic animations that a30's anims.pak does not bake, only death_pose and stand talk)",
    "objects_detach": "the flying pilot_intro is not drawn (no attached biped in the runtime)",
    "custom_animation": "the pilot's x30 cinematic clips (idle, heads_up) are not in a30's anims.pak and the runtime has no custom animation state for a vehicle (the pod's vehicle airbrakes-off)",
}
# P-A5, Decision 3 (HYPOTHESIS, needs ): True makes the first vehicle_unload of a squad that vehicle_load_magic put into a c_dropship place the squad on a ring
# around the dropship's landing flag (AI order CAMP_AI_OP_LAND). False (default): vehicle_unload is skipped and logged, the squad stays where ai_place put it; the audit's
# `dropship_squads` lists them either way. Not OpenCE: OpenCE delivers the squad by the dropship itself (phase P-C3). Since P-C3 the c_dropship is simulated, so the squads ride it and
# this flag has no effect on a squad that vehicle_load_magic seats.
DROPSHIP_INTERIM = False
# The scenario bipeds placed dead (OpenCE units.c unit_place, _scenario_unit_dead_bit) become campaign/bodies.bin (tools/assets/placed_bodies.py):
# corpse-pool bodies at their placement, or at the objects_attach marker setup_dead gives them. a10 and the Alpha maps do not set this.
PLACED_DEAD_OBJECTS = True
# The scripts whose objects_attach / custom_animation / ai_disregard on those bipeds are baked into bodies.bin (setup_dead puts the three dead marines
# and the dead pilot into the crashed pod). cutscene_intro attaches and animates pilot_intro too, but in the flying entry pod and alive: not baked.
PLACED_DEAD_SCRIPTS = ("setup_dead",)
# Machines (mach tag paths) besides the `\doors\` ones whose OpenCE collision model is baked into doorcoll.pak and added as device boxes (convert_door_collision.py,
# convert_campaign.py machine_collides). OpenCE collides every machine's coll tag (objects collision_model, physics/collisions.c); the port bakes the ones a map needs.
# a30: the torpedo bridge over the 18 wu floor gap of the cave (measured, tests/bridge_test.c) (device group `bridge_control_position`, driven by the `bridge_control` control): solid where it is posed.
# Work item E: the scenario bipeds the scripts turn into units of a squad. mission_first runs object_create @gunner, unit_enter_vehicle @gunner @jeep "w-gunner" and ai_attach @gunner
# first_marine/left_back (OpenCE ai_script.c ai_scripting_attach): the marine of the Warthog's gun. The port has no unit outside the AI actors and the player, so the biped is one more spawn row
# of that squad (convert_campaign.named_bipeds, campaign.h CAMPAIGN_SPAWN_NAMED_SHIFT): created by its object_create (not by the ai_place of first_marine), seated by name, an actor of the squad.
NAMED_BIPEDS = {"gunner": ("first_marine", "left_back")}
# OpenCE encounters.c:2158 encounter_create places min_count actors per squad (Easy/Normal; max_count on Impossible) and none for a squad with counts 0/0. The compiler's
# `len(locations)` fallback for such a squad (a10 depends on it, a50 has 44 of them: not changed) put 5 extra grunts into wave 2 of mission_first, past the 8 seats of the dropship.
OPENCE_ZERO_COUNT = True
COLLIDING_MACHINES = ("levels\\a30\\devices\\torpedo_bridge\\torpedo_bridge",)
FLAGS = 0
MOVIES = ()
# Work item F. The in-level cutscene bodies the player may skip: `(if (cinematic_skip_start) (body))` of mission_a30 and of the three extractions. OpenCE skips by reverting the game to the save that
# cinematic_skip_start makes (player_control.c:1820 -> main.c:2037 main_skip_cinematic -> game_state_revert; game_reverted then makes the `if` false), and the script goes on to
# cinematic_skip_stop and, in an extraction, game_won. docs/CUTSCENE_CENSUS.md piece C1: the three extraction bodies (mission_extraction_*_skip, which end the map) are skippable too. The revert puts back
# the state of the save, the Pelican in flight with the player seated (vehicle_load_magic runs before the window opens): it is restored the way a death in the extraction is
# (tests/pelican_route_test.c test_extraction_revert) and the script ends the map at once, so nothing of that world is ever shown.
SKIPPABLE_BODIES = ("cutscene_intro", "mission_extraction_cliff_skip", "mission_extraction_rubble_skip", "mission_extraction_river_skip")
SKIPPED_STATICS = {}
# docs/CUTSCENE_CENSUS.md C3: mission_cave's `(cutscene_bridge)` (the holo showcase of the torpedo bridge) is a baked scene of the cave BSP a30_a (index 0). OpenCE has no
# cinematic_skip_start there, so it is not skippable. The campaign keeps what is not picture and sound: the AI and the player's input are switched off, the players are teleported
# to player0_bridge_base before and to player0_bridge_done after, save_cave_bridge is woken (game_save_totally_unsafe), the input and the AI come back.
CINEMATIC_SCENES = (("bridge", "cutscene_bridge", {"bsp": 0, "vm": ("ai", "player_enable_input", "object_teleport", "wake"), "movie_at": "cinematic_start"}),)
# Bypass of the bridge scene (cutscene_bridge). True: the scene plays no picture and no movie.
# The bridge is set out at once: the scene's device_set_position becomes a snap before the `if`
# that guards the scene. The campaign keeps the statements the scene's VM runs inside that `if`.
# False: the scene plays as before. Rebuild the a30 campaign package after changing this.
CUTSCENE_BRIDGE_BYPASS = True
CINEMATIC_BYPASS = ("cutscene_bridge",) if CUTSCENE_BRIDGE_BYPASS else ()
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of a30 through the generic compiler; unsupported operations are skipped and logged, not complete HSC emulation"
LIMITATIONS = [
    "Unsupported operations are skipped and listed under `skipped`; a skipped predicate takes the proceed value of its call site (spec D1)",
    "The Warthog is real (create, destroy, enterable, teleport, seat tests, volume tests, enter, exit, rider freeing: vehicles spec P-B5); the Pelican is real since P-C2 (baked recording paths, recording_time, hover, cargo seat, player load_magic); dropship, Banshee and lifepod ops, recorded unit control and unload are skipped and logged until phase C",
    "The marines board (work item E): ai_go_to_vehicle / ai_going_to_vehicle are real for the resident units of the reference (they walk to the floor under the seat and sit down, no enter clip, no facing test); the Warthog gunner seat holds a marine (the named biped gunner) that fires nothing",
    "cutscene_bridge plays no picture while CUTSCENE_BRIDGE_BYPASS is on (the bridge is set "
    "out at once, its campaign statements run); cutscene_intro (P-C5, F3, A2) plays its "
    "camera (relative camera with OpenCE's penetration check), fades, sounds, the two pods "
    "and the Chief's first person last shot (his seat is invisible, his recording drives the "
    "aim), and skips the pilot attach / detach and the three custom animations (the pilot's "
    "x30 cinematic clips are not in anims.pak, the runtime has no vehicle custom animation "
    "state)",
]


def bsp_names(pack, scn):
    return [pack.tags[pack.dep(e, "structure bsp")].path.split("\\")[-1] for e in scn["structure bsps"]]


def threads(inventory, scripts):
    """The automatic entry points in inventory order, gate 0 (no stage gates)."""
    return tuple((inventory["scripts"][k]["name"], 0) for k in scripts["automatic_entrypoints"])


def startup_tracks(c, k, start_point):
    """The encounters OpenCE creates at map load. encounters.c:1735 encounters_create_for_new_map calls encounter_create (which places every squad of the
    encounter, :2150) for each encounter whose flags bit 0 (_encounter_not_initially_created_bit, :394) is clear. a10 does the same in its opening track.
    a30 has one: mid_cliff_1 (3 jackals guarding the cliff); the other 21 are placed by scripts. One track with the spawn events, gate 0, runs once on the first tick."""
    initial = [i for i, e in enumerate(c.inv.get("encounters", [])) if not e["flags"] & 1 and any(s["starting locations"] for s in e["squads"])]
    if initial:
        c.track("dc_initial_encounters", 0, lambda: [c.event("spawn", i) for i in initial], loop=False)


def initial_encounters(inventory):
    """The names startup_tracks places (runtime_audit.json `initial_encounters`, tools/assets/audit_a30_spawns.py)."""
    return [e["name"] for e in inventory.get("encounters", []) if not e["flags"] & 1 and any(s["starting locations"] for s in e["squads"])]


def point_bsp(name):
    return None
