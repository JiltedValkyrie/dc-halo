"""a50 (Halo) as a campaign map: the module of the generic compiler (work item J1 of the a30/a50 plan, vehicles spec D1).

a50 is Truth and Reconciliation, the map after a30 in OpenCE main.c:712 scenario_paths. Nothing is hand-built. The tracks are the automatic entry points of
the scenario scripts (1 startup, 18 continuous in the 2026-10-19 inventory): `mission_a50` starts with the map, the continuous ones loop. Every other
script is woken by them. Flags 0: a50 has no stage gates on BSP switches (3 bsp switch volumes: 1->2, 2->3, 3->2). Its in-level cutscene cutscene_rescue is skipped and
logged (spec D3b); the ending cutscene_extraction is a baked scene (CINEMATIC_SCENES).

This is a BRING-UP module (J1): the package compiles and the encounters, scripts and checkpoints run; a50 is not complete (see docs/archive/campaign/CAMPAIGN_RUNTIME.md "a50").
"""
NAME = "a50"
PLAYABLE = True
STRICT = False
# The scenario has 128 globals, the runtime table 128 with 12 scratch slots (convert_campaign.py SHAKE_TEMP .. STAGE_GLOBAL): the globals no script node reads or
# writes are left out of the table (convert_campaign.Compiler gslot_map). The pruned names are listed in runtime_audit.json `pruned_globals`.
PRUNE_UNUSED_GLOBALS = True
# The vehicle palette: c_dropship (3 placements), c gun turret (14), pelican (1), wraith (palette only, no placement, no script op). vehicles.bin carries all of them (export_vehicles.py).
# The runtime simulates a plane kinematically from baked recordings (vehicles spec phases P-C2 / P-C3): the Pelican and the c_dropship. Work item J2b: the gun turret (vehicle_type 6,
# a fixed gun that a marine or elite boards, 43 ai_go_to_vehicle calls) is a FIXED vehicle (src/vehicle.c vehicle_type_fixed): created at its placement, a squad unit walks to its
# "GT-gunner" seat and sits in it; it does not fire and the player cannot man it (docs/archive/feature/VEHICLES.md "Gun turrets"). The Wraith has no placement and no script op in a50 (palette
# only; the c_dropship's cargo_wraith seat is never loaded), so it needs no runtime support here.
VEHICLES = True
SIMULATED_VEHICLES = ("pelican", "c_dropship", "c gun turret")
# The ships' recordings, baked into vehpaths.bin by recorded_paths.py A50_PLANE_CHAINS (insertion_pelican plays 7 chains from 7 flags, c_dropship_a 2, hangar_dropship_b 1).
RECORDING_PLAY_ENDS_IN_HOVER = True   # the six plain recording_play calls of the Pelican: OpenCE recorded_animations.c :361-378, see convert_campaign.py
VEHICLE_PATH_OBJECTS = ("insertion_pelican", "c_dropship_a", "hangar_dropship_b")
PELICAN_SQUAD_LOADS = True   # J2b: vehicle_load_magic @insertion_pelican "rider" (ai_actors X) seats the squad (convert_campaign.py); a30's Pelicans carry the player and Warthogs only
NOTE_UNRESOLVED = True  # J2b: runtime_audit.json explains the one squad with no actor type (hangar_marines/marines_ini: counts 0 and palette NONE, OpenCE places nothing either)
SHIP_EXTRA_BSPS ={"insertion_pelican": (2,)}   # J2b: export_vehicles.py ORs these BSPs (a50_hangar) into the Pelican's mask: it is placed in the exterior and pelican_hangar_a / _b fly it into the hangar
# The seat labels of the two ships are the a30 tags' (same pelican and c_dropship tags): units.c matches the script's text as a lower case substring ("rider", "passenger",
# "p-riderrf", "cd-passengerl01"). tests/test_vehicle_squads.py compares them with assets_build/<map>/vehicles.json.
SEAT_LABELS = {"pelican": ("P-driver", "P-riderLF", "P-riderLM", "P-riderLB", "P-riderRF", "P-riderRM", "P-riderRB", "cargo", "P-riderRB01", "P-riderRB02", "P-riderLB02", "P-riderLB01"),
              "c_dropship": ("c_dropship driver", "CD-passengerL01", "CD-passengerL02", "CD-passengerL03", "CD-passengerL04", "CD-passengerR01", "CD-passengerR02", "CD-passengerR03",
                              "CD-passengerR04", "gunseat", "cargo_ghost01", "cargo_ghost02", "cargo_ghost03", "cargo_wraith"),
              "c gun turret": ("GT-gunner",)}   # J2b: the scripts say "gunner" (substring of the lower case label); the turret's one seat is a driver and gunner seat (flags 28)
# Work item J2a: the scenario bipeds the scripts make units of a squad with ai_attach (OpenCE ai_script.c ai_scripting_attach), after an object_create. Each is one more spawn row of its squad
# (convert_campaign.named_bipeds, campaign.h CAMPAIGN_SPAWN_NAMED_SHIFT, a30's gunner is the first): the seven insertion marines of cutscene_insertion (left squad 1-3, right 4-7), Keyes and the three
# jailed marines of the prison (enc_spawn_captain / enc_spawn_marines), the freed captain and marines (ini_post_rescue) and the seven marines the second Pelican brings to the gravity pad
# (pelican_area5_b). A biped the scripts attach but never create (ini_marine_3 and _6, ship_marine_2 and _6: the original scripts skip them) has no row alive, as no object exists in OpenCE.
# final_hunter_1/2 (cutscene_extraction, the baked ending scene) and the lift marines (not scripted) are not listed.
NAMED_BIPEDS = {
    "ini_marine_1": ("marines_initial", "marines_ini_left"), "ini_marine_2": ("marines_initial", "marines_ini_left"), "ini_marine_3": ("marines_initial", "marines_ini_left"),
    "ini_marine_4": ("marines_initial", "marines_ini_right"), "ini_marine_5": ("marines_initial", "marines_ini_right"), "ini_marine_6": ("marines_initial", "marines_ini_right"),
    "ini_marine_7": ("marines_initial", "marines_ini_right"),
    "keyes_prison": ("prison_marines_ini", "captain"),
    "jailed_marine_1": ("prison_marines_ini", "marines_cellblock_d"), "jailed_marine_2": ("prison_marines_ini", "marines_cellblock_d"), "jailed_marine_3": ("prison_marines_ini", "marines_cellblock_d"),
    "captain_keyes": ("prison_captain", "mig_cap_u"),
    "free_marine_1": ("prison_marines", "mig_marines_u"), "free_marine_2": ("prison_marines", "mig_marines_u"), "free_marine_3": ("prison_marines", "mig_marines_u"),
    "ship_marine_1": ("marines_area5", "gravity_pad_fodder"), "ship_marine_2": ("marines_area5", "gravity_pad_fodder"), "ship_marine_3": ("marines_area5", "gravity_pad_fodder"),
    "ship_marine_4": ("marines_area5", "gravity_pad_fodder"), "ship_marine_5": ("marines_area5", "gravity_pad_fodder"), "ship_marine_6": ("marines_area5", "gravity_pad_fodder"),
    "ship_marine_7": ("marines_area5", "gravity_pad_fodder"),
}
# Work item J2a: a50 has no dialogue stream (audio/ was converted with the sound effects only, `map_has_dialogue(a50)` is 0), so its 39 ai_conversation calls had no clip duration and were
# skipped. OpenCE times a conversation line by its sound (ai_communication.c: the line ends when the sound has played, then its line delay; game_sound.c scripted_sound_new takes the
# snd! longest permutation length): the compiler takes that length from the audio manifest's `source_sound_duration_ms` instead, so the scripts wait as they do in OpenCE,
# ai_conversation_status runs 1 then 6, and only the voice is missing (docs/archive/campaign/CAMPAIGN_RUNTIME.md "a50 conversations").
# SILENT_CONVERSATIONS is gone: the dialogue stream is built (docs/archive/audio/AUDIO.md "Dialogue, music and unit vocals on a50, b30, b40"), conversation lines take the clip lengths of the index
# 2026-10-30 flow audit: a50 is one of the two retail maps with a game_lost (script game_lost_script: Captain Keyes dies -> the level is lost, hs.c:10273 main_lost_map_evaluate).
# The wait on his health was already compiled (convert_campaign.py object_health) but the game_lost itself was skipped because only d40 opted in. camera_set_dead is compiled (CAMP_CAMERA_DEAD, 2026-10-30).
GAME_LOST = True
# 2026-10-30 hs custom_animation (units.c unit_start_user_animation): the jailed marines sit in their cells (a50cellsit, the celebrate clips when they are freed) and Captain Keyes sits
# (a50keyessit). The clips are in level specific antr tags (cinematics, animations, ... a50): convert_anims.py bakes them as one extra DCN2 per base graph (CUSTOM_CLIP_SOURCES, CUSTOM_KEY)
# and src/level.c appends them to the graph; CUSTOM_CLIPS is the name table of campaign/customanim.bin that the CAMP_ANIM events index. The hunters' a50energylift is a compressed clip
# (convert_anims.py decodes it). NOT done: the lift marines and chief_lift of mission_area5 (no actors in the port).
CUSTOM_CLIPS = ("A50CellSit", "A50CellCelebrate01", "A50CellCelebrate02", "A50KeyesSit", "A50energylift")
CUSTOM_CLIP_SOURCES = {
    "characters\\marine\\marine": ("cinematics\\animations\\marines\\level_specific\\a50\\a50", ("A50CellSit", "A50CellCelebrate01", "A50CellCelebrate02")),
    "characters\\captain\\captain": ("cinematics\\animations\\captain\\level_specific\\a50\\a50", ("A50KeyesSit",)),
    "characters\\hunter\\hunter": ("cinematics\\animations\\hunter\\level_specific\\a50\\a50", ("A50energylift",)),
}
# object_set_permutation (objects.c object_permute_region): the prison cell doors switch to the "door_off-100" permutation of their shield region when they power down
PERMUTATIONS = (("", "door_off-100"),)
SOUND_CLASS_ARGS = ("vehicle", "vehicle_engine")   # sound_class_set_gain strings the scripts pass (sound/sound_classes.c: every class whose name contains the string)
UNIT_SEAT_NOTES = {f"lift_marine_{k}": ("alert", "the area 5 lift marines are scenery-like bipeds the port has no actors for (no unit to pose)") for k in range(1, 7)}   # unit_set_seat "alert"
FLAGS = 0
MOVIES = ()
# The in-level cutscene of a50 that is still skipped (OpenCE plays it with camera_set, custom_animation and recorded unit control, none of which the VM has).
SKIPPED_STATICS = {
}
# The ending: game_win_script waits for the marines' cheer, runs extraction_cleanup (the fade out, the marines killed silently), then `(if (cinematic_skip_start) (cutscene_extraction))`,
# then game_won. cutscene_extraction is a Pelican taking the Chief and the marines off the roof (camera_set shots, a Pelican recording, the final hunters, scenery_animation_start,
# unit_custom_animation_at_frame). It is a baked scene (build_cinematics.py) inside the skip window of OpenCE (cinematics.c:163 cinematic_skip_start, :171 cinematic_skip_stop):
# SKIPPABLE_BODIES compiles the window, the save and the revert test, and START in the scene reverts to that save (level.c CAMP_MOVIE, as main_skip_cinematic; the same window as c10).
# After a revert the body is not run. The campaign VM runs after the movie the statements the gameplay after the scene keeps (option vm: the BSP switch to 2 and the players' teleports;
# the scene's cameras, cast and sounds are the movie's).
SKIPPABLE_BODIES = ("cutscene_extraction", "cutscene_rescue", "cutscene_energy_lift")
# The rescue of Keyes (2026-10-30, was a skipped static): mission_prison runs `(if (cinematic_skip_start) (cutscene_rescue))` then ini_post_rescue; the scene switches to BSP 3.
# A baked skippable scene; the VM keeps the objects the script creates or destroys (Keyes and the marines go on in the gameplay), the BSP switch and the players' teleports.
CINEMATIC_SCENES = (("extraction", "cutscene_extraction", {"bsp": 2, "skippable": True, "movie_at": "cinematic_start", "vm": ("switch_bsp", "object_teleport")}),
                    ("rescue", "cutscene_rescue", {"bsp": 3, "skippable": True, "movie_at": "cinematic_start",
                                                   "vm": ("switch_bsp", "object_teleport", "object_create_anew", "object_destroy")}),   # the _containing forms are not compiled on a50
                    # The area 5 energy lift (2026-10-30, was compiled as written with 8 custom animations and 3 relative cameras skipped): mission_area5 runs `(if (cinematic_skip_start)
                    # (cutscene_energy_lift))` after the gravity pad trigger, then switch_bsp 1 and the players' teleports. The scene is the Chief and six marines riding the lift (their
                    # a50energylift clips, the camera shots); the VM keeps what the gameplay needs of the body: the allegiances, the erase of every AI, the players' teleports.
                    ("energy_lift", "cutscene_energy_lift", {"skippable": True, "movie_at": "cinematic_start",
                                                             "vm": ("ai_allegiance", "ai_erase_all", "volume_teleport_players_not_inside", "object_teleport")}))
# game_lost_script (woken by mission_prison) is `(sleep_until (<= (unit_get_health captain_keyes) 0))` then the lost sequence (conversation, letterbox, input off, camera): it is
# CAPTAIN KEYES's health, not the player's (the compiled argument is object name index 49, captain_keyes, one of NAMED_BIPEDS above -- an earlier note here wrongly assumed
# `(unit (list_get (players) 0))`). OpenCE: hs/hs.c:7333 unit_get_health_definition -> units/unit_scripting_commands.c:171 unit_scripting_get_health (the body vitality fraction
# [0,1], -1 for no unit). unit_get_health is a real compiler case now (convert_campaign.py: player0/players -> CAMP_P_PLAYER_HEALTH, a NAMED_BIPEDS biped or a SIMULATED_VEHICLES
# vehicle -> CAMP_P_OBJ_HEALTH), so this is no longer skipped and SKIP_VALUES is not needed: src/campaign.c object_health reads Keyes's real spawn-row body vitality each tick
# (campaign_set_body_vitality follows his damage).
# UNPLACED_ALIVE (lead's ruling 2026-10-29, Dreamcast departure): object_health returns -1 while a NAMED_BIPEDS row is not yet active (not placed), and a bare `-1 <= 0` would read
# true, firing game_lost_script's lost sequence before captain_keyes exists. Trace of the compiled a50 data (2026-10-29): enc_spawn_captain (track index 115, its first statement an
# unconditional object_create -- see NAMED_BIPEDS) is woken by mission_prison's statement 3 of 34; game_lost_script (track index 125) is only woken by mission_prison's LAST statement
# (34), with several sleep / sleep_until statements between them (so several ticks pass; every track runs strictly in its own index order each tick, and enc_spawn_captain's track
# index 115 is well below game_lost_script's 125). This is strong but not boot-proven (a skipped prison section, an interrupted tick, or a checkpoint revert mid-wait are not ruled
# out), so the lead's ruling is to guard it anyway rather than rely on the trace alone: captain_keyes is listed here, so convert_campaign.py's unit_get_health case substitutes a
# per-call expression that reads an unplaced biped as full health (alive), not as the -1 / "<=0 passes" value; a real death still reads as 0 (see the compiler case's own comment).
# This does not change object_health itself or any other map/use of unit_get_health (b40's dialog_ext_a_c wraith checks are untouched).
UNPLACED_ALIVE = {"captain_keyes"}
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of a50 through the generic compiler (bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
LIMITATIONS = [
    "Unsupported operations are skipped and listed under `skipped`; a skipped predicate takes the proceed value of its call site (spec D1)",
    "Bring-up (work item J1): the Pelican and the c_dropship are simulated (kinematic, baked recordings); the gun turrets (43 ai_go_to_vehicle calls) and the Wraith have no runtime support, so their script ops are skipped and logged",
    "cutscene_rescue and cutscene_extraction are baked scenes (CINEMATIC_SCENES); cutscene_insertion compiles as written",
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
