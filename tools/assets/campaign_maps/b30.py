"""b30 (The Silent Cartographer) as a campaign map: bring-up module of the generic compiler (work item K1, vehicles spec D1).

b30 follows a50 in OpenCE main.c scenario_paths. Nothing is hand-built. The tracks are the automatic entry points of the scenario scripts.
Unsupported operations are skipped and logged (spec D1); cutscene scripts are skipped (spec D3b). Bring-up: not complete (docs/CAMPAIGN_RUNTIME.md "b30").
"""
NAME = "b30"
PLAYABLE = True
STRICT = False
PRUNE_UNUSED_GLOBALS = True
# Work item K2 (b30 ships). The vehicle palette: warthog (3 placements: jeep, downed_hog and one unnamed that exists from the start), banshee (3, no script op), lifepod (palette
# only), pelican (6: insertion_pelican_1/_2, temp_pelican, hog_pelican, extraction_pelican, extraction_pelican_2), c_dropship (4: lid_cship, shafta_cship, shafta_inv_cship, ghost_cship),
# b30_falling_box (7, only object_teleported by the extraction cutscene, never created) and ghost (4, no script op). vehicles.bin carries all seven types (export_vehicles.py).
# The runtime simulates what the scripts use: the Warthog (the beach jeep the hog_pelican delivers; docs/VEHICLES.md P-B), the Pelican and the c_dropship (kinematic, baked recordings,
# P-C2 / P-C3). The Banshees and Ghosts are never created by a script (their objects are `not placed`, no object_create names them) and the falling boxes only teleport, so none of
# them needs runtime support.
VEHICLES = True
SIMULATED_VEHICLES = ("warthog", "pelican", "c_dropship")
# The ships' recordings, baked into vehpaths.bin by recorded_paths.py B30_PLANE_CHAINS (cutscene_insertion 2 Pelicans x 2, mission_beach_lz hog_pelican x 2, obj_shafta_goal
# extraction_pelican x 2 + extraction_pelican_2, the three flavor ship scripts: lid_cship, shafta_inv_cship, shafta_cship x 2 alternatives).
VEHICLE_PATH_OBJECTS = ("insertion_pelican_1", "insertion_pelican_2", "hog_pelican", "extraction_pelican", "extraction_pelican_2", "lid_cship", "shafta_cship", "shafta_inv_cship")
RECORDING_PLAY_ENDS_IN_HOVER = True   # extraction_pelican's rec 20 and extraction_pelican_2's rec 22 are plain recording_play (no hover after): OpenCE recorded_animations.c :361-366 leaves the ship to its physics, the port holds the last pose
PELICAN_SQUAD_LOADS = True   # cutscene_insertion: vehicle_load_magic @insertion_pelican_1/_2 "rider" (ai_actors left_marine / right_marine) seats the beach marines (convert_campaign.py)
CAMERA_RELATIVE_JUMP = True  # cutscene_extraction_exit: camera_set_relative 13:20 240 @extraction_pelican has a 240 tick transition the runtime does not have (src/level.c script_camera_set_relative jumps); compiled as the jump
# No SHIP_EXTRA_BSPS (work item K2, corrected 2026-10-20). An earlier pass added b30b (index 1) to extraction_pelican, extraction_pelican_2 and shafta_inv_cship on the belief that they fly
# while obj_shafta_goal's `switch_bsp 1` is in force. They do not: every b30 ship flies while b30a (index 0) is loaded.
#  * OpenCE players.c :5072-5114 switches the structure BSP when a player stands in a scenario bsp switch trigger volume whose source is the loaded BSP. b30 has `bsp0,1` (corner 4.94 -14.11
#    3.57, size 1.8 x 2.5 x 2.7) and `bsp1,0` (11.62 -14.25 6.01, 1.2 x 2.2 x 2.2). They sit on the walkway that climbs out of shaft A (floor z 3.6 at x 5 to 6.3 at x 13 along y -13, floor in
#    both BSPs). The corridor beyond it (x 13 .. 15, y -12 .. -25) has b30b floor only up to y -18; from y -19 on, and on the pickup platform, only b30a has floor. So the player leaves
#    the control room (b30b), crosses bsp1,0 and is in b30a before he can reach vol:shaftA_entrance.
#  * obj_shafta_goal waits without a timeout for the player in vol:shaftA_entrance (corner 12.9 -25.7 7.2, size 2.8 x 10 x 5), then wakes flavor_shafta_inv_cship, waits 210 ticks and creates the
#    extraction Pelican; the player boards it from the pickup platform (floor z 9.0, x 19.6 .. 35). A ray probe of bsp/b30b.dcc finds no floor above z 5 east of x 16 (the platform), bsp/b30a.dcc has it at z 9.0.
#  * 0 of the 12081 tick poses of the 13 baked b30 recordings lie inside b30b's bounding box (bsp_index.json lo / hi: x -42.4 .. 29.2, y -37.9 .. -7.3, z -108.7 .. 18.9). Rec 19 ends at (33.07 -18.11 11.26) in the built vehpaths.bin (baked over b30a, floor 9.05; the
#    first bake, over b30b, ended at (36.8 -20.5 10.6): docs/CAMPAIGN_RUNTIME.md "b30 ship BSP correction").
# A mask that names b30b would only load the Pelican and c_dropship models and their loops (vehl1, 95 KB) into b30b for nothing (export_vehicles.py ship_extra_masks and vehicle_audio.py read
# SHIP_EXTRA_BSPS; a50 still uses it for its hangar). A ship exists exactly where its placement is: b30a.
# Placements no script ever creates: the seven b30_falling_box objects are only object_teleport'ed by cutscene_extraction_exit (hs_library_external.c hs_object_teleport :1037 does nothing for an
# object that is not there) and no object_create / object_create_anew / *_containing names them. export_vehicles.py gives their placements no BSP (0xFFFF: never created, no model loaded);
# tests/test_b30_ships.py proves from the compiled scripts that nothing creates them.
# The same holds for the four Ghosts beach_ghost_1..4 (placement flag bit 0, `not placed`, and no script names them): since 9c G simulates the alien scout, a live Ghost placement would load
# the Ghost model and textures into b30a for an object that can never exist.
NEVER_CREATED_VEHICLES = tuple(f"falling_box_{i}" for i in range(1, 8)) + tuple(f"beach_ghost_{i}" for i in range(1, 5)) + ("temp_pelican", "ghost_cship")
# 2026-10-30 census (tests/test_vehicle_routes.py): temp_pelican and ghost_cship are `not automatic` and no script creates them: temp_pelican is only compared in mission_beach_lz, ghost_cship
# is only named by dead wakes; OpenCE objects.c object_new_from_scenario makes a not-automatic object only for object_create / object_create_anew / object_create_containing (BSP switches
# re-place scenery and light fixtures only, object_types.c :1046).
# The seat labels of the three simulated types are the a30 tags' (the same warthog, pelican and c_dropship tags): units.c matches the script's text as a lower case substring ("rider",
# "w-driver", "gunner", "passenger", "p-riderlf"). tests/test_b30_ships.py compares them with assets_build/b30/vehicles.json.
SEAT_LABELS = {"warthog": ("W-driver", "W-passenger", "W-gunner"),
               "pelican": ("P-driver", "P-riderLF", "P-riderLM", "P-riderLB", "P-riderRF", "P-riderRM", "P-riderRB", "cargo", "P-riderRB01", "P-riderRB02", "P-riderLB02", "P-riderLB01"),
               "c_dropship": ("c_dropship driver", "CD-passengerL01", "CD-passengerL02", "CD-passengerL03", "CD-passengerL04", "CD-passengerR01", "CD-passengerR02", "CD-passengerR03",
                              "CD-passengerR04", "gunseat", "cargo_ghost01", "cargo_ghost02", "cargo_ghost03", "cargo_wraith")}
SOUND_CLASS_ARGS = ("vehicle",)   # sound_class_set_gain strings the scripts pass (sound/sound_classes.c: every class whose name contains the string)
UNIT_SEAT_NOTES = {"chief": ("alert", "a cutscene biped of cutscene_extraction_exit (a baked scene): its seat is the movie's, not an actor's")}   # unit_set_seat "alert"
FLAGS = 0
MOVIES = ()
# b30 has no dialogue stream built (as a50, work item J2a): its ai_conversation lines are timed from the snd! source length (convert_campaign.py silent_conversation_durations),
# so the scripts wait as in OpenCE (ai_communication.c: a line ends when its sound has played, then its line delay) and only the voice is missing.
# SILENT_CONVERSATIONS is gone: the dialogue stream is built (docs/AUDIO.md "Dialogue, music and unit vocals on a50, b30, b40")
SKIPPED_STATICS = {}
strict_starts = False
SCOPE = "Dreamcast gameplay adaptation of b30 through the generic compiler (bring-up); unsupported operations are skipped and logged, not complete HSC emulation"
LIMITATIONS = [
    "Unsupported operations are skipped and listed under `skipped`; a skipped predicate takes the proceed value of its call site (spec D1)",
    "Bring-up (work item K1): in-level cutscenes and new actor types are not supported yet; work item K2: the Pelicans, c_dropships and the beach Warthog are simulated (baked recordings), the Banshees and Ghosts are never created by a script",
]


# 2026-10-30 (static's leftover c): the one flavour cutscene b30 plays in the level, cutscene_ledge (flavor_cutscene_ledge: the player reaches the shaft A ledge, `game_all_quiet`; the
# Chief kicks a rock from the ledge, the b30ledge custom animation, the rock_kick scenery animation, recording 30 of the chief with the rifle in his hand), is a baked locked scene (no
# cinematic_skip_start around it in the retail scripts); the campaign VM runs the BSP switch, the players' teleports, the music wake, the AI switch, the scene globals and the save around it.
B30_SCENE_VM = ("switch_bsp", "object_teleport", "wake", "set", "game_save", "game_save_no_timeout", "ai", "player_enable_input", "object_create", "object_create_anew", "object_destroy")
# 2026-10-30 (her standing order: every cutscene): the extraction cutscene after the player boards extraction_pelican (obj_shafta_goal: `(if (cinematic_skip_start) (cutscene_extraction_exit))`,
# then game_won). Its Pelican chain, dust / falling box scenery teleports and the camera are the movie (before: VM-compiled with 24 skipped scenery teleports and no cast).
SKIPPABLE_BODIES = ("cutscene_extraction_exit", "cutscene_map")   # cutscene_map: obj_shafta_goal `(if (cinematic_skip_start) (cutscene_map))`
# 2026-10-30 (GAMEPLAY_CUTSCENES gap 4): cutscene_map (the Halo control centre holo map after the cave: switch_bsp 1, the Chief on the b30holomap custom animation with his rifle, the four camera points, Cortana's line) is a baked
# locked scene too (it was compiled in the level with unit_custom_animation_at_frame and objects_attach rejected, the stand-in Chief without the holo pose); the VM runs the BSP switch and the players' teleports.
CINEMATIC_WAKE_INLINE = ("ledge_music", "extraction_music")   # the campaign VM only woke them after the scene, the music plays inside it
CINEMATIC_WAKE_VM_SKIP = ("ledge_music", "extraction_music")
CINEMATIC_SCENES = (("ledge", "cutscene_ledge", {"vm": B30_SCENE_VM, "movie_at": "cinematic_start"}),
                    ("extraction_exit", "cutscene_extraction_exit", {"skippable": True, "vm": B30_SCENE_VM, "movie_at": "cinematic_start", "precreated": {"extraction_pelican": 10}}),
                    ("map", "cutscene_map", {"bsp": 1, "skippable": True, "vm": B30_SCENE_VM + ("ai_conversation", "fade_in"), "movie_at": "cinematic_start"}))   # last: the scene index is the row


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
