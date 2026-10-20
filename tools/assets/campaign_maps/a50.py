"""a50 (Halo) as a campaign map: the module of the generic compiler (work item J1 of the a30/a50 plan, vehicles spec D1).

a50 is Truth and Reconciliation, the map after a30 in OpenCE main.c:712 scenario_paths. Nothing is hand-built. The tracks are the automatic entry points of
the scenario scripts (1 startup, 18 continuous in the 2026-10-19 inventory): `mission_a50` starts with the map, the continuous ones loop. Every other
script is woken by them. Flags 0: a50 has no stage gates on BSP switches (3 bsp switch volumes: 1->2, 2->3, 3->2). Cutscene scripts are skipped and
logged (spec D3b).

This is a BRING-UP module (J1): the package compiles and the encounters, scripts and checkpoints run; a50 is not complete (see docs/CAMPAIGN_RUNTIME.md "a50").
"""
NAME = "a50"
PLAYABLE = True
STRICT = False
# The scenario has 128 globals, the runtime table 128 with 12 scratch slots (convert_campaign.py SHAKE_TEMP .. STAGE_GLOBAL): the globals no script node reads or
# writes are left out of the table (convert_campaign.Compiler gslot_map). The pruned names are listed in runtime_audit.json `pruned_globals`.
PRUNE_UNUSED_GLOBALS = True
# The vehicle palette: c_dropship (3 placements), c gun turret (14), pelican (1), wraith (palette only, no placement, no script op). vehicles.bin carries all of them (export_vehicles.py).
# The runtime simulates a plane kinematically from baked recordings (vehicles spec phases P-C2 / P-C3): the Pelican and the c_dropship. The gun turret (vehicle_type 6, a
# fixed gun that a marine or elite boards, 43 ai_go_to_vehicle calls) and the Wraith (no placement, no script op) have no runtime support yet: their ops are skipped and logged.
VEHICLES = True
SIMULATED_VEHICLES = ("pelican", "c_dropship")
# The ships' recordings, baked into vehpaths.bin by recorded_paths.py A50_PLANE_CHAINS (insertion_pelican plays 7 chains from 7 flags, c_dropship_a 2, hangar_dropship_b 1).
RECORDING_PLAY_ENDS_IN_HOVER = True   # the six plain recording_play calls of the Pelican: OpenCE recorded_animations.c :361-378, see convert_campaign.py
VEHICLE_PATH_OBJECTS = ("insertion_pelican", "c_dropship_a", "hangar_dropship_b")
# The seat labels of the two ships are the a30 tags' (same pelican and c_dropship tags): units.c matches the script's text as a lower case substring ("rider", "passenger",
# "p-riderrf", "cd-passengerl01"). tests/test_vehicle_squads.py compares them with assets_build/<map>/vehicles.json.
SEAT_LABELS = {"pelican": ("P-driver", "P-riderLF", "P-riderLM", "P-riderLB", "P-riderRF", "P-riderRM", "P-riderRB", "cargo", "P-riderRB01", "P-riderRB02", "P-riderLB02", "P-riderLB01"),
              "c_dropship": ("c_dropship driver", "CD-passengerL01", "CD-passengerL02", "CD-passengerL03", "CD-passengerL04", "CD-passengerR01", "CD-passengerR02", "CD-passengerR03",
                              "CD-passengerR04", "gunseat", "cargo_ghost01", "cargo_ghost02", "cargo_ghost03", "cargo_wraith")}
FLAGS = 0
MOVIES = ()
# The in-level cutscene scripts of a50 (OpenCE plays them with camera_set, custom_animation and recorded unit control, none of which the port has).
SKIPPED_STATICS = {
    "cutscene_rescue": "in-level cutscene (spec D3b): camera_set, custom_animation and recorded unit control are not in the port",
    "cutscene_extraction": "in-level cutscene (spec D3b): camera_set, custom_animation and recorded unit control are not in the port",
}
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of a50 through the generic compiler (bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
LIMITATIONS = [
    "Unsupported operations are skipped and listed under `skipped`; a skipped predicate takes the proceed value of its call site (spec D1)",
    "Bring-up (work item J1): the Pelican and the c_dropship are simulated (kinematic, baked recordings); the gun turrets (43 ai_go_to_vehicle calls) and the Wraith have no runtime support, so their script ops are skipped and logged",
    "cutscene_rescue and cutscene_extraction are skipped and logged; cutscene_insertion and cutscene_energy_lift compile as written",
]


def bsp_names(pack, scn):
    return [pack.tags[pack.dep(e, "structure bsp")].path.split("\\")[-1] for e in scn["structure bsps"]]


def threads(inventory, scripts):
    """The automatic entry points in inventory order, gate 0 (no stage gates)."""
    return tuple((inventory["scripts"][k]["name"], 0) for k in scripts["automatic_entrypoints"])


def startup_tracks(c, k, start_point):
    """The encounters OpenCE creates at map load. encounters.c:1735 encounters_create_for_new_map calls encounter_create (which places every squad of the
    encounter, :2150) for each encounter whose flags bit 0 (_encounter_not_initially_created_bit, :394) is clear. a50 has none (all 33 set bit 0: the scripts place
    them), so the track is not emitted; the code stays so a changed scenario cannot silently lose its initial encounters."""
    initial = [i for i, e in enumerate(c.inv.get("encounters", [])) if not e["flags"] & 1 and any(s["starting locations"] for s in e["squads"])]
    if initial:
        c.track("dc_initial_encounters", 0, lambda: [c.event("spawn", i) for i in initial], loop=False)


def initial_encounters(inventory):
    return [e["name"] for e in inventory.get("encounters", []) if not e["flags"] & 1 and any(s["starting locations"] for s in e["squads"])]


def point_bsp(name):
    return None
