# Roadmap and status

Start here after a context reset. This file is the live status of the full-game plan; update it at the end of every milestone or
sub-phase (status, date, what the user verified on boot, what comes next).

- Full plan (approved 2026-10-15, background and per-milestone design): [plans/FULL_GAME_PLAN.md](plans/FULL_GAME_PLAN.md)
- Current specs in progress: [plans/weapons/SPEC.md](plans/weapons/SPEC.md), [plans/doors/SPEC.md](plans/doors/SPEC.md), [plans/vehicles/SPEC.md](plans/vehicles/SPEC.md)
- **M8 perf plan (approved 2026-10-18, read before any perf/render/AI/collision/culling work): [plans/PERF_PLAN.md](plans/PERF_PLAN.md)**
- **CE fidelity plan (approved 2026-10-21, 14 items: attachments, lights, emitters, texanim, glass, shadows, splashes, vehicle/gun sounds, Banshees, vehicles, x10 Autumn): [plans/CE_FIDELITY_PLAN.md](plans/CE_FIDELITY_PLAN.md). Phase A coded 2026-10-21 (see the log), phase B next.**
- Rules: [../AGENTS.md](../AGENTS.md) (OpenCE authoritative, SH4ZAM math, dev image only, never boot the emulator)

Status words: **todo**, **next**, **wip**, **coded** (host tests pass, in dev image), **booted** (user booted the dev image and
accepted it), **promoted** (copied to `out/halo-dce.cdi`, only on the user's word), **skipped**.

## Milestones

| M | What | Status | Doc |
|---|---|---|---|
| M0 | HUD meter: per-round thresholds from byte 0, OpenCE combiner colours | coded, in dev image | [HUD.md](HUD.md) adaptation 2 |
| M1 | Model markers, weapons.bin (DCWP v2), variant table, per-weapon sounds, pickups by tag | coded, in dev image | [WEAPON_AUDIT.md](WEAPON_AUDIT.md) M1 |
| M2 | NPCs hold weapons as cards at the hand marker; stance clips by weapon class | booted 2026-10-15 ("fine") | [IMPOSTORS.md](IMPOSTORS.md) Held weapons, [WEAPON_AUDIT.md](WEAPON_AUDIT.md) M2 |
| M7 | All 10 maps, level select, Alpha banner, map.bin v2, generic sky, DCAM v3, sbsp strip, dialogue 11025 Hz, PC-only files kept off disc | booted 2026-10-16 (user booted the dev image) | [MAPS.md](MAPS.md), [AUDIO.md](AUDIO.md) |
| D | Doors and device machines as OpenCE: groups, tag speeds, script events, animated panels, collision follows the panels. A10 and all ten maps (same converter) | **coded** (host tested, in dev image out/halo-dce-dev.cdi) | [plans/doors/SPEC.md](plans/doors/SPEC.md), [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) Devices |
| W | All 8 player weapons (sniper, shotgun, rocket, needler + the 4 a10 ones), 2-slot inventory, projectile pool. Pulled forward from M3 by the user | W1-W9 coded 2026-10-16, in dev image, **waiting for the user's boot test** | [plans/weapons/SPEC.md](plans/weapons/SPEC.md) |
| M3 | Rest of M3: FP throw/melee/overheat states, grenade models + bounce, tag-driven fx baker, material impacts, enemy fire effects | partly done: the player's **melee** is coded 2026-10-19 (FP swing, tag damage, door bash, hit sound; dev image, boot pending); rest todo | plan M3, [WEAPON_AUDIT.md](WEAPON_AUDIT.md) Player melee |
| M4 | Death, hard/soft ping, fire overlay, persistent per-actor animator, corpse pool, player death (Chief body, dead camera, 92-tick revert) | **coded** 2026-10-16 (host tested); in the dev image after the next rebuild, **waiting for the user's boot test** | [WEAPON_AUDIT.md](WEAPON_AUDIT.md) M4, [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) Actor and player death |
| M5 | AI vocals and combat sound (`ai_vox.c`, positional sfx) | todo | plan M5 |
| M6 | VMU campaign save (quit-to-menu + map won), CAMPAIGN page Continue; the disc swap rides on the won save (Continue starts the next map) | **coded** (host tested, in dev image out/halo-dce-dev.cdi, not booted) | [SAVEGAME.md](SAVEGAME.md) |
| M8 | Perf gate (16 fps now, target stable 30 or a measured floor); outdoor map perf | **plan approved 2026-10-18**, implementation queued (Ultracode); boot ladder A-E. 2026-10-19: PERFORMANCE preset texture cap (128 px for actors and landscape only, `src/texcap.h`, [ASSETS.md](ASSETS.md) "Performance texture cap"): coded, host tested, halves nothing on today's paks (the converter already caps them at 128), not booted | [plans/PERF_PLAN.md](plans/PERF_PLAN.md) |
| M9 | HSC census + generic campaign compiler; **shared tag pack per disc** (deferred here from M7) | **wip**: census (V P-A1), compiler split (V P-A2), runtime capacity and wake (V P-A3) and the a30 package with the non-alpha switch (V P-A4) done 2026-10-18; dropship waves (V P-A5) coded 2026-10-19 (audit + streaming test, interim off). Coded, in dev image (2026-10-19), not booted | [plans/vehicles/CENSUS.md](plans/vehicles/CENSUS.md), plan M9 |
| M10-11 | Vehicles: Warthog core, then gunner, Ghost, Scorpion, Banshee | **Warthog core coded, in dev image, not booted** (P-B1 to P-B6, P-B3b below; host tested, 2026-10-19 integration build). Gunner weapon, Ghost, Scorpion and the player-flyable Banshee: todo. The AI-flown a30 Banshees are P-C4 and the lifepods P-C5 (coded 2026-10-19, below). **Completeness pass (SPEC Definition of done, 2026-10-19): items 1-7 host verified, boot pending; item 6 was NOT met until the same day's F1 work: the bridge control (`ctrl` examine / toggle, action key, prompt) and the torpedo_bridge collision are now in the port (coded, in the dev image, not booted)** ([VEHICLES.md](VEHICLES.md) "Definition of done", F1 below) | [VEHICLES.md](VEHICLES.md), plan M10-11 |
| M12-13 | Multiplayer: 2P Slayer on Blood Gulch, then game types + 13 MP maps | todo | plan M12-13 |
| M14-16 | AI pathfinding/vehicle AI, new actor types (Jackal, Hunter, Flood, Sentinel), dropships/recordings | todo | plan M14-16 |
| M17+ | One Alpha map at a time to full campaign: a30, a50 (OpenCE order), b30, b40, then disc 2 | b30 compiler bring-up K1 (2026-10-20, not complete, see log); a50 compiler bring-up J1 (2026-10-19, not complete, see log); a30 **coded as a compiled campaign, in dev image, not booted** (P-A4 package, Warthog, cave objective wait). Dropship waves (P-A5) coded 2026-10-19 (squads stay at their start, interim off); the rest of a30 (Part C), b30 and later: todo | plan M17+ |
| K | **OpenCE's biped mover for the actors AND the player** (`src/bipmove.c` = `collision_move_pill` / `biped_update_physics`, `src/actor_mover.c` glue): the port's trace step-up redo (`coll_slide_height`) and `device_step` are DELETED, lips are climbed by edge cylinders, the support rule decides ground and air; placed scenery is a feature source of the same move (`objfeat.pak`); the crouch stand-up gate is OpenCE's cannot-stand test; a missing or stale `.dcm` / `objfeat.pak` fails the disc build (`tools/assets/mover_files.py`) | **coded**, host tested 2026-10-21 (oracle-tested against the compiled OpenCE function, 1.66 M random feature points, 268 k player walks), dev image once the lead builds it, **not booted**. Open: the user's ruling on the player's speeds and acceleration (the port's model is kept), door panels as features (stage 6b), SH4 timing (the `MOVE` row of VERBOSE), the first boot at the a30 pod / bridge / b30 ramps | [PERF_NOTES.md](PERF_NOTES.md) "K2-C3" (the list of what is still not OpenCE), [ASSETS.md](ASSETS.md) |

Image 2026-10-19: a30 campaign-runtime + vehicle-paths and a10 campaign-runtime rebuilt, all ten maps restaged with `DC_VEHICLE_PREVIEW=1` (`a30/vehicle_preview.flag` present), profile bake ran, `out/halo-dce-dev.cdi` rebuilt (741,033,897 bytes; elf 5,878,868). `src/level.c` TEXCAP printf had a raw newline in the string (compile error), fixed with a newline escape. `halo-dce.cdi` untouched (2026-10-18 18:46:51). Nothing booted.

The user skipped M3 once ("Just skip m3. Make all maps available and with level select. Then do M3."), so M7 ran before M3, and
then asked for the extra weapons first ("Add those weapons first").

## a10 mission gaps (2026-10-16, coded, in the dev image, not booted)

The scripted gaps of a10 are filled; every row has its OpenCE trace and its remaining difference in [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md)
("a10 script gaps filled", "AI orders...", "The opening"), [HUD.md](HUD.md), [CAMPAIGN_PRESENTATION.md](CAMPAIGN_PRESENTATION.md), [SAVEGAME.md](SAVEGAME.md).

* Done: waypoint nav points; the collision flank-bump fix; `effect_new`, actor staging flags, `wake`, NPC volume tests, `objects_can_see_*`, `game_all_quiet`;
  help text, objectives, the PAGE_HELP screen, checkpoints as requests (`autosave.c`); `object_create/destroy` (`objects.bin`); AI (`ai.c`, `ai_nav.c`, `ai.bin`:
  command lists, squads, firing positions, migration, A* over the cluster graph); conversations bound to actors; chapter titles, fades, the letterbox;
  camera shake; music alternates; ambient flavor scripts; the real `tutorial_setup` / `fast_setup` (input lock, vitality, the zapper flash, look and accept tests,
  the scripted camera, `cameras.bin`, source cryotube hatch and Chief exit clips); recorded biped movement in x10 (`recorded_paths.py`, `cinematic_paths.bin`); the VMU save and CONTINUE (M6).
* Not done, and why: vehicle recordings (bombers, pelicans, the scorpion: 23 plays) hold a pose
  (vehicle simulation is M10-11 / M14-16); the screen filters of `cinematic_screen_effect_*`; actor speech is placed nowhere; seated bridge crew
  (`vehicle_load_magic`); `ai_conversation` actors do not walk to the player.
* To check on the boot: the Normal opening (voice lines, prompts, HUD pieces appearing one by one, the zap flash, the camera move and fades at the
  tube exit), the marines walking their command lists, the x10 crew and Keyes walking, camera shake in the airlocks, Continue after quitting to the title.

## Vehicles and a30 (V) phases

Spec: [plans/vehicles/SPEC.md](plans/vehicles/SPEC.md) (Part A a30 as a campaign map, Part B Warthog driver core, Part C the rest of a30). Settled by the user
2026-10-18: Halo-64 mesh policy (about 600 triangles, one textured LOD, never cards); the first Warthog is created at its scenario placement and physics settles it;
enter/exit on the action/reload button; the driver is drawn seated (seated clip baked, RAM measured). Deferred until the user says: all of Part C. P-A5 is coded (2026-10-19), its interim is off.

| Phase | What | Status |
|---|---|---|
| P-A1 | Evidence and census: `tools/assets/hsc_census.py`, `tests/test_hsc_census.py`, spec D3/D12 regenerated, `VEHICLE_MAX` 10 | **done 2026-10-18** (host tested; no runtime code, no image change) |
| P-A2 | Compiler split (`campaign_maps/a10.py`, `a30.py`), skip-and-log mode, static inlining, `begin_random`, a10 byte-identical gate | **done 2026-10-18** (host tested; golden gate green; a30 stays the Alpha package, `--dry-run` compiles it; no image change) |
| P-A3 | Runtime capacity and wake (`CAMPAIGN_VERSION` 5, tracks 160, conversations 64, `CAMP_WAKE`, dormant tracks, `SAVE_VERSION` 2) | **done 2026-10-18** (host tested; all ten `.dccp` rebuilt and restaged as v5; no dev image yet, it follows P-A4) |
| P-A4 | a30 package + non-alpha switch (dev image) | **done 2026-10-18** (host tested; a10 byte-identical to the end-of-P-A3 golden; `out/halo-dce-dev.cdi` built, not booted by the agent; `halo-dce.cdi` untouched) |
| P-A5 | Encounter capacity and dropship waves: audit `dropship_squads` (12 loads, 100 units), 250 spawns streamed through `GP_MAX_ACTORS` 32, the Decision 3 interim (`DROPSHIP_INTERIM`, `AI_OP_LAND`) built and **off** | **coded 2026-10-19** (host tested; no image rebuilt, nothing booted). Default package bytes unchanged. Open: Decision 3 needs the user's yes (interim is a HYPOTHESIS, not OpenCE); the interim lands units at the flag's height (dropship hover z, ground snap not verified) and is not saved in a checkpoint; final delivery is P-C3 (done 2026-10-19: the squads ride the ship, the interim is superseded and compiles nothing) |
| P-B1 | Export: `export_vehicles.py` (`vehicles.bin` `DCVH`), `DCVS` anim blobs (vehicle graphs, the Chief's seat clips), `convert_models.py --vehicle-lod` (600 triangle meshes), budget report | **done 2026-10-18** (host tested; a10 `models.pak` / `anims.pak` byte-identical to the golden; a30 assets rebuilt; no dev image, nothing booted) |
| P-B2 | Warthog solver: `src/vehicle.c` (OpenCE `vehicle_update` / `physics_update_new` port on a point-ray ground adapter), `tests/vehicle_test.c`, `tests/vehicle_timing.c`, [VEHICLES.md](VEHICLES.md) "The solver" | **done 2026-10-18** (host tested on a fixture and the real a30 file, and on the real a30 collision BSPs; nothing calls it in the game yet; no dev image, nothing booted) |
| P-B3 | Warthog placement and drawing: `vehicle_node_pose` / `vehicle_lod`, `level.c` reconcile (object bits), mesh draw with steering / wheel / suspension overlays, the seated Chief, VERBOSE `VEHICLES` row, dev preview flag | **done 2026-10-18** (host tested; `out/halo-dce-dev.cdi` built with `DC_VEHICLE_PREVIEW=1`; not booted by the agent; `halo-dce.cdi` untouched) |
| P-B4 | Warthog driver mode: seat choice and action priority, enter / exit with the Chief's baked clips, driving on the action map, chase camera, prompts, exit spot (`vehicle.c`, `level.c`, `controls.c`, `hud_game.c`) | **done 2026-10-18; observer smoothing added 2026-10-19** (host tested: 2,597 vehicle checks, a level.c glue harness, controls test; the dev image is `out/halo-dce-dev.tmp.cdi` because Demul held `halo-dce-dev.cdi` open; not booted by the agent; `halo-dce.cdi` untouched. 2026-10-19: the 1 s observer ease between first person and chase view, `src/chasecam.c` (116 host checks, the recurrence follows the quintic to 3e-5 wu), `vehicle_camera` split into command + place, `level.c chase_camera_frame`; NOT in any dev image yet, not booted. Left out on purpose: observer parameters 3 and 4 (field of view, orientation: identical in both views). Open: the on-foot start pose of a boarding is the last on-foot eye (HYPOTHESIS), the penetration check is still one trace) |
| P-B5 | Warthog scripts and gameplay flow: `CAMP_VEHICLE`, `CAMP_P_VEH_SEAT_TEST` / `CAMP_P_VEH_IN_VOLUME`, enter / exit / teleport / enterable / rider freeing, actor riders (`GP_AI_SEATED`), the vehicle rule of `game_safe_to_save`; `objective_cave` waits for the jeep's driver seat | **done 2026-10-18** (host tested: 44 vehicle checks, campaign route on the real a30 package, 18 script tests, a level.c glue harness; dev image `out/halo-dce-dev.cdi` built 2026-10-18 with `DC_VEHICLE_PREVIEW=1`, not booted by the agent; `halo-dce.cdi` untouched) |
| P-B6 | Warthog: checkpoint, save and perf: `vehicles_t` and the player's seat in the checkpoint (a revert restores the table bit for bit and puts the player back at the wheel, a saved game puts him on foot beside the truck and the trucks at their placements, F11), `VEHICLE_TRACE_BUDGET` 140 per-frame gate (100 held the second vehicle at a normal frame), timing proxy, [VEHICLES.md](VEHICLES.md) completed | **done 2026-10-18** (host tested: trace budget checks, revert / save / BSP harness; the dev image keeps `DC_VEHICLE_PREVIEW=1`, an empty Warthog 9 wu ahead of the a30 start, because the scripted first Warthog is six waves away; not booted by the agent; `halo-dce.cdi` untouched). **Open for the user's boot:** revert while driving, quit while seated then Continue, feel and frame cost |
| P-B3b | Warthog pose fix (dev image screenshot): wheels, turret and gun drawn far from the chassis. Root cause: the vehicle graph was baked with the machine rule `overlay_offsets`, so every overlay clip added each node's rest pose again (children at twice their distance, the chassis lifted 0.42 wu). `convert_anims.py` now keeps exactly the nodes the antr flags for vehicle overlays (`bake_values tag_flags`), as OpenCE `overlay_animation_apply`; `tests/vehicle_pose_test.c` + `tests/test_vehicle_pose.py` pin every node of the real a30 Warthog to its bind position (1777 checks) | **done 2026-10-18** (a30 `anims.pak` rebuilt, a10 untouched; `out/halo-dce-dev.cdi` rebuilt with `DC_VEHICLE_PREVIEW=1`, not booted by the agent; `halo-dce.cdi` untouched). The dev image keeps the preview Warthog (empty, 9 wu ahead of the a30 start) because the scripted first Warthog is six waves away |
| P-V0 | Vehicles default to Model (card rule removed): every kind, vehicles included, is a mesh unless the editor marks Card (OpenCE `render_object_list`; Halo-64 vehicle models); an unmet Card degrades to the mesh, `IMPOSTOR_CARD_HIDE` / `vehicle_card` gone ([IMPOSTORS.md](IMPOSTORS.md)). `cinematics.bin` must be rebuilt; unedited x10/x20/x30 cutscene vehicles now cost mesh VRAM and vertices, watch VRAM on x10 (scorpion, BSP 8) | **coded 2026-10-18**, dev image, boot pending |
| P-C1 | Evidence spike for scripted air vehicles: OpenCE plane physics traced (`update_human_plane_physics`, `physics_update_old`, `vehicle_hover`, the tick order), `recorded_paths.py` extended (plane solver port, ground adapter on the real collision BSP, DCVP codec, 17 a30 chains), decision **baked paths, not runtime plane physics** | **done 2026-10-19** (host tested: `tests/test_recorded_paths.py` 26 checks; no runtime code, no image, nothing booted). Bake vs reference over all 38 paths 0.049 wu / 1.88 deg (bound 0.5 / 5); format DCVP stride 4, 95,534 bytes. [SPEC appendix](plans/vehicles/SPEC.md). **Open:** contact chains (14 of 17) are sensitive and checked against real OpenCE in one place only (`first_drop`, 0.41 wu); the Banshee (no recording plays on it; AI pilot + `physics_update_new` unread for numbers) and the lifepods (`update_alien_fighter_physics_old`) are not covered; no runtime reader yet (P-C2) |
| P-C2 | Pelican + cargo: `vehpaths.bin` (`DCVQ`, the 9 baked `foehammer_*` paths, 28,052 B) read by `vehicle.c`; carrier / cargo parent link (the jeeps ride the cargo seat marker), `recording_play_and_hover` / `_and_delete`, `recording_time`, `vehicle_hover`, `vehicle_load_magic` of the player, the Pelican created, drawn and enterable (`p-riderlf` / `p-riderrf`), `camera_time` (so the extraction cutscene can end), `game_won` | **done 2026-10-19** (host tested: `tests/vehicle_path_test.c` 1,354 checks, `test_vehicle_paths.py`, `test_pelican_glue.py` with the level.c glue on the real a30 files, `tests/pelican_route_test.c` = the compiled a30 package through mission_first and one extraction; no CDI built, nothing booted). Host route result: jeep let go 1.7 wu from the `first_drop` centre; `objective_cave` woken only after the 1,258 tick flight; extraction waits for the seat, then `game_won`. [VEHICLES.md](VEHICLES.md) "Pelican and cargo". **Open:** the cargo seat marker pose and the real Pelican model are NOT checked in the host (synthetic markers): look at the jeep drop and the boarding on a dev image; contact chains (P-C1) are judged there too; the marines never board (`ai_go_to_vehicle` skipped); a BSP switch while a Pelican flies drops it (not in a30's scripts); the Pelican has no sound, no engine effect, no door animation; `vehicle_load_magic` is exact label, instant, player only |
| P-C3 | c_dropship + riders: the 13 scripted dropship chains baked into `vehpaths.bin` (96,036 B, 38 paths) and flown as kinematic ships; `vehicle_load_magic` of an encounter squad = `CAMP_VEH_LOAD_SQUAD` (a compile-time seat mask of OpenCE's substring rule), `vehicle_unload` = `CAMP_VEH_UNLOAD` (one seat, scripts sleep 5 ticks between), riders reserved by spawn id and bound to an actor slot while resident (kept resident), `vehicle_ride_*` in `src/vehicle.c`, glue in `src/level.c`; the P-A5 interim landing is superseded | **coded 2026-10-19** (host tested: `tests/dropship_route_test.c` = the compiled a30 package, 12 squads / 100 units / 94 seated, 96 unloads, every seat emptied, unloads exactly 5 ticks apart at 1/30 s frames, 13 of 14 placements flown, 4 fly-bys deleted; `vehicle_test.c test_squad_rides`, `test_dropship.py` 14 tests, the real `level.c` glue in `test_vehicle_scripts.py`; skipped nodes 322 -> 117; a30 `vehpaths.bin` and `a30.dccp` rebuilt, no CDI built, nothing booted). **Open:** (1) the exit is instant: no exit clip for covenant and marines (the baker has only the Chief's seat clips), the unit appears beside the seat and is put on the floor below at once (no gravity for actors), riders stand in the idle pose; (2) [doors and the collideable flag: work item F below] `unit_open` / `unit_close` doors not drawn, `object_set_collideable` of the dropship skipped, no engine sound, no collision; (3) squads larger than 8 leave the extra units outside (as OpenCE) but riders are kept resident: the host route peaks at 16 pinned actor slots of 32; (4) `level.c` itself could not be built here (no KOS toolchain, and the TEXCAP printf noted under P-A5): its glue functions are compiled and run in a host harness, `populate_actors` only as a syntax check, `vehicle.c` not compiled for the SH4 (scalar code only); (5) the contact chains of the dropship paths (P-C1: 14 of 17 touch the BSP) and the seat marker heights are judged on a dev image; (6) `ai_go_to_vehicle` is still skipped; `river_pipe_cship` (the 14th placement) has no script; (7) `test_scripted_impostors.py` fails to compile `src/impostor.c` in this tree (not touched by P-C3). [VEHICLES.md](VEHICLES.md) "Dropships and riders" |
| P-C4 | Banshee (AI-flown): the pass Banshees fly their pilots' command lists (`lz_banshee_1..3`) as baked paths in `vehpaths.bin` (42 paths, 104,532 B), pilots are riders of the fighter's driver seat, a lost or `die`-killed pilot drops the ship (ballistic fall, floor rest, wall slide), the mid Banshees stand at their flags with a pilot. Compiler: `vehicle_load_magic` driver = `CAMP_VEH_LOAD_SQUAD`, `ai_command_list` of a Banshee pilot = `CAMP_VEH_RECORDING` 900 + list (mode 2 = ends with `die`) + `banshee_flights` in `runtime_audit.json`; baker `recorded_paths.py fly_list`. [VEHICLES.md](VEHICLES.md) "Banshees" | **coded 2026-10-19** (host tested: `tests/banshee_test.c` 43 checks, `tests/banshee_route_test.c` = the compiled a30 package with the real vehicle table and the real a30_a collision BSP, `tests/test_banshee.py` 27; a30 skipped nodes 117 -> 109; no CDI built, nothing booted; `src/level.c` not built on the host, covered by source rules and the glue harness). **Open:** the flight model is the port's own (OpenCE speed seek and turn law, NOT `physics_update` with antigrav): sway, bank, slip lean, avoidance missing and never compared with a real OpenCE flight (HYPOTHESIS: arrival tolerance, first order turn); the mid Banshees do not fly or fire (AI combat flying not ported); no damage on ships (only a dead pilot brings one down); wreck has no tumble, bounce or crash damage, the pilot corpse stays where he died (check for a body hanging in the air); player-flyable Banshee and its weapon are M11; dev image check list in VEHICLES.md |
| P-C5 | lifepod_entry / cutscene vehicles (`update_alien_fighter_physics_old`; with F3 in-level cutscenes): the 5 pods (3 lifeboats of `mission_first`, 2 intro pods of `cutscene_intro`) baked into `vehpaths.bin` (47 paths, 115,116 B) by a port of OpenCE's fighter-old solver with the antigrav probe (`recorded_paths.py pod_model` / `simulate_pod`); `cutscene_intro` is compiled (no longer a skipped static), `recording_play` of a pod and `camera_set_relative` (`CAMP_VEH_CAMERA` 14, the camera follows the pod) are real | **coded 2026-10-19** (host tested: `tests/test_pods.py` 21, `tests/pod_route_test.c` = the compiled a30 package through the opening and `mission_first` with the real vehicle table: all 5 pods created, put on their flags, flown and (lifeboats) deleted after their recording, the camera on `intro_pod` 161 ticks into its flight; skipped nodes 109 -> 112; `a30.dccp` and `vehpaths.bin` rebuilt; no CDI built, nothing booted). **Open:** (1) absolute pose of the pods is a HYPOTHESIS: they skim the canyon (up to 24 wu / 46 deg between the ground-and-antigrav run and free flight), the ground is the point ray of P-B2 and the antigrav a plain downward ray on the collision BSP, no objects; judge on a dev image; (2) the relative camera is the object's centre plus the camera point (observer.c unread); (3) the opening has no pilot, no Chief, no pod animations (`objects_attach`, `custom_animation`, `camera_set_first_person @chief`: 11 skipped nodes) so the last ~9 s keep the old camera; (4) the opening cannot be skipped (`cinematic_skip_start` approximated true); (5) `cutscene_bridge` still skipped; (6) `level.c` not built on the host. [VEHICLES.md](VEHICLES.md) "Lifepods and the a30 opening" |
| P-C6 | ground and vanishing ships: dropship seat markers matched without case, unload retries above the floor, ships get draw priority and a low-mesh fallback, scripted camera clamped above the floor, x10 path actors snapped to the floor | **coded 2026-10-19** (host: `tests/test_ground_fixes.py` and the vehicle test files; a30 `vehicles.bin` rebuilt; no CDI built, nothing booted, `level.c` not built on the host). **Open:** judge on a dev image; baked pod paths still dip into solid for a few ticks. [VEHICLES.md](VEHICLES.md) "Ground and vanishing ships" |
| P-C7 | Vehicle sound (F7): the `lsnd` attachments of the a30 vehicles (Warthog, Pelican engine / wind / jet, c_dropship, Banshee engine / contrail, lifepod) play; `tools/assets/vehicle_audio.py` (build step `vehicle-audio`) bakes `sfx/vehsfx.bin` `DCVF` and the play blocks `vehl<n>` / `vehs0` (the stereo `lifeboat_crash` made mono and playable), `src/vehsound.c` runs the OpenCE function chain and the gain / pitch law on 2 loop voices (nearest wins), `sfx_loop_set_pitch` (AICA frequency packet), `src/sndmath.h` shared with `ambient.c` | **coded 2026-10-19** (host: `tests/vehsound_test.c`, `tests/test_vehicle_audio.py`, `tests/sfx_test.c`; a30 `sfx` rebuilt, +198 KB resident in a30_a; no image built, nothing booted or heard). **Open:** the path ships' hover / thrust / speed are derived from their motion, not traced (HYPOTHESIS); `level.c` hooks not compiled on the host; machine and control `lsnd` (bridge, b30 computers) still silent; a30 has no scripted sfx loop to play. [AUDIO.md](AUDIO.md) "Vehicle sound" |

P-A1 findings that change later phases: the D1 skip rule can deadlock a value-position wait (`mission_cave` on `device_group_get`), so that op must be real in P-A4;
`ai_conversation` needs 64 slots (indices up to 58); a30 needs a vehicle-in-volume predicate (27 uses); `VEHICLE_MAX` is 10. See [plans/vehicles/CENSUS.md](plans/vehicles/CENSUS.md).

P-A2 findings: all 12 a30 `begin_random` sites have 8 children, so they run in order (labelled departure; exact order needs a runtime op, offered not coded); the a30 dry run is 103 tracks (96 fit),
77 woken scripts past the 8 free globals (P-A3), 19 gated waits with one deadlock risk; the single audio manifest is a10's (a30 audio is P-A4). `python tools/assets/convert_campaign.py --map a30 --dry-run` prints it all and writes nothing.

P-A4 findings: a30 is a compiled campaign (alpha 0, scripts, 250 AI units across both BSPs, 32 checkpoint sites, the player starts with the assault rifle and pistol of the scenario's starting profile); `device_group_get`,
`game_safe_to_save/speak`, `ai_living_fraction`, `game_time`, `ai_disregard`, `ai_maneuver_enable`, `ai_free_units`, `ai_erase_all` and `volume_teleport_players_not_inside` are real now (the dry run has 7 gated waits, none a deadlock
risk, and 423 skipped nodes in 27 groups, all vehicle class, cutscene or logged by decision). **Open item for the user (log 40), closed by F1 on 2026-10-19:** the cave's `device_group_get` waits for the scenario's bridge control (`bridge_control`, group 1). The control is in the port now (F1 below), so the cave can be passed once the player uses it. Dialogue, music, cutscenes and unit
vocals of a30 were absent at P-A4 (adaptations 11 and 15, F3 and F4): dialogue, music and unit vocals are in since 2026-10-19 (F4, section "a30 dialogue, music and vocals" below); in-engine cutscenes are still F3.

P-A3 findings: `wake` is OpenCE's "sleep_until = 0 on a live thread" (it also ends a `sleep_until` whose condition is false, and it never queues), so the 77 woken-script counters are gone from the global table and the a30
dry run is 103 tracks (160 fit); a10 does not depend on a queued wake (same route frames and checkpoints as before); the worst-case a30 save is 12,078 of 14,208 bytes; the 28 `ai_conversation` sites of a30 now compile. Rebuild note:
`test_campaign_conversion.test_real_a10_machine_rows` calls `package()` without the pinned profile and overwrites `assets_build/a10/campaign/a10.dccp`; rerun `build_a10.py --only campaign-runtime` and `--stage-only` after a full test run.

P-B1 findings: `vehicles.bin` (14.8 KB) and the `DCVS` blobs are baked from the cache tags; the Warthog matches the confirmed dump (15 mass points, 2 powered, mass 5000, 3 seats flags 20 / 96 / 408 with no requires_driver bit, 4 suspension
rows, nine camera points per track). The Chief's antr has enter clips for all three Warthog seats and his seat clips are already inside the resident cyborg graph, so the seated driver costs an index (396 B), not RAM
(player body 824 KB of 1 MiB). Vehicle meshes: Warthog 558 near / 408 far triangles, Pelican 601 / 370, c_dropship 617 / 346, lifepod_entry 603 / 348, Banshee 181 / 181; textures 139 KB / 109 KB per BSP of 1 MB. `VEHICLE_MAX_SEATS`
must be 16 (Pelican 12 seats, c_dropship 14). The only ground material scale in a30 is ice (friction 0.125). See [VEHICLES.md](VEHICLES.md).

P-B3 findings: the object-name bits that `object_create` already sets are the vehicle state (no `CAMP_VEHICLE` create / destroy); the seated Chief makes the vehicle gate 2,753 triangles (8,259 of 12,000 object vertices, 68.8%) against 1,374 without him, because his model has one 1,379 triangle geometry: **open item for the user** (profile it on the dev image, VERBOSE row `VEHICLES`; a cheaper seated body is a change to his model). `vehicle.c` did not compile for the SH4 (gcc internal error on the quaternion transform inlined in the point loop), fixed without changing the numbers. The dev image needs `DC_VEHICLE_PREVIEW=1` at staging to show a Warthog (all four are script-created). Vehicles are reset by a BSP load or a revert until P-B6.

P-B4 findings: `player_examine_nearby_objects` only examines for a unit with no parent, enter outranks the weapon swap in the action enum (8 against 6), and a PLAYER driver's control reaches the vehicle in every animation state, so the player drives while the 50 frame enter clip plays; `crouched` in `following_camera_update` only drives observer smoothing, it does not shift the track (the SPEC said it did); the following camera is the seat's first track at the facing's pitch, turned by the facing's heading. **Open items for the user:** (1) the observer's camera smoothing (the 1 s transition between the first person and the chase view, parameter timers) was not read, the camera cuts; (2) the Chief's pelvis height for the 1.0 wu seat test and the seated eye are estimates; (3) passenger and gunner seats use the chase camera with their own track (OpenCE would use the vehicle's block / the gun); (4) a BSP switch while seated puts the player on foot at the seat position until P-B6; (5) feel (steering rate, camera, 50 frame enter) is for the user's boot.

## Weapon expansion (W) phases

Spec: [plans/weapons/SPEC.md](plans/weapons/SPEC.md). Decisions D1-D6 there are settled (8 kinds in order pistol, AR, plasma
pistol, plasma rifle, sniper, shotgun, rocket, needler; hitscan below 4.0 wu/tick; one 64-slot projectile pool; 2-slot inventory,
hold reload 7+ ticks to swap; FP rigs resident per BSP; AI projectiles last).

| Phase | What | Status |
|---|---|---|
| W1 | weapons.bin v3 (v4 since 2026-10-17, v3 is refused by the loader): 8 kinds, projectile + response tables, FP slots 11/23-25, zoom fields, header 48 B | **coded** 2026-10-16 (host tested, all 10 maps re-exported, in dev image out/halo-dce-dev.cdi, not booted); see [WEAPON_AUDIT.md](WEAPON_AUDIT.md) W1 |
| W2 | Two-slot inventory, swap, ready lockout, shotgun shell reload | **coded** 2026-10-16 (host tested, in dev image, not booted) |
| W3 | Pickups, swap prompt, drops (player and actor death), dropped-weapon drawing, grenade type switch | **coded** (same) |
| W4 | Projectile pool replacing grenades: homing, attach, area damage, needler super-combine | **coded** (same) |
| W5 | Player firing: error cone, pellets, distance damage, overpenetration, zoom, charged bolt | **coded** (same) |
| W6 | FP rigs for all kinds (shared hands), convert_anims WEAPONS, per-map FP budget | **coded** (same; per-BSP fallback not built) |
| W7 | Projectile/tracer rendering, per-map fx sheets | **coded** (same) |
| W8 | AI projectiles behind `GP_AI_PROJECTILES` | **coded** (same); reworked 2026-10-17: OpenCE burst aim model, 8 in flight, damage through the OpenCE chain (see "Difficulty, enemy fire and headshots") |
| W9 | Tests, docs (departures into WEAPON_AUDIT.md) | **coded**: [WEAPON_AUDIT.md](WEAPON_AUDIT.md) W2-W8; waits for the user's bulk boot test |

## Vehicles and a30: check on boot (2026-10-19 dev image)

State: M9 (a30 package), M10-11 (Warthog core) and the M17 a30 slice are coded, host tested and in `out/halo-dce-dev.cdi`; **nothing was booted by the agent**,
`out/halo-dce.cdi` is untouched. The dev image is staged with `DC_VEHICLE_PREVIEW=1`: an empty Warthog stands 9 wu ahead of the a30 start because the
scripted first Warthog arrives only after `mission_first`'s six waves (dropship waves: P-A5 coded 2026-10-19, squads stay at their start without the interim, no carrier before P-C3). Other maps (a50 to d40) were not rebuilt by this work
(their `.dccp` are older than `CAMPAIGN_VERSION` 5; they are Alpha maps without a compiled campaign).

On the user's boot, in order: (1) start a30 and find the Warthog 9 wu ahead, side on; (2) walk to a door, the prompt shows, press the reload / action button
(D-pad left on Classic and Southpaw, X on Dual stick) to enter; (3) drive: throttle, steering, handbrake, suspension, speed on slopes and ice; (4) the chase camera (1 s observer ease on boarding and leaving, built 2026-10-19, not booted); (5) exit with the action button, the Chief lands on the exit spot; (6) wheels, suspension arms, turret and gun sit on the
chassis (pose fix P-B3b: no streaks, no doubled offsets); the Chief is drawn seated; (7) VRAM / RAM on the HUD overlay and VERBOSE row `VEHICLES` (VRAM 95% is
a HYPOTHESIS: the impostor card atlas preload fills towards `CARD_VRAM_RESERVE`; the Warthog is 43 KB of VRAM); frame cost with the seated Chief (2,753 triangles on the vehicle gate); (8) revert while driving, quit while seated then Continue; (9) the cave objective
(`objective_cave`) only goes on once you sit in the driver seat; (10) a30_b Warthog at (-408, 45, 46) after the BSP switch.

## Doors and device machines (D)

Spec: [plans/doors/SPEC.md](plans/doors/SPEC.md) (OpenCE evidence table, as-built differences). Done in code: DCAM v4, OpenCE group
model in `devices.c`, six script events, `DCDV` + machine graphs, `pose_device` drawing, `DCD2` collision with live pose. Not done:
rebuild every map, stage, dev image, user boot. Do not build the dev image before the maps are rebuilt (`campaign_load` rejects v3).

Rebuild: `python tools/assets/build_a10.py --only campaign-runtime,door-collision,anims`, then
`python tools/assets/build_map.py --all --only campaign-runtime,door-collision,anims`, then `build_a10.py --stage-only`.

To check on boot: small doors open when approached (0.8 s) and close about 1.5 s after the player leaves; blast doors stay as
scripts leave them and take 14 s when scripted; the half gate stays half and is crouchable; a closed door blocks, an open one does
not, a moving one blocks where its panels are; doors behind the player stay shut after `mission_bsp`; a `space_battle` machine
must not open from far away (radius 100 rule unchecked); doors really animate (the baked clip must be an overlay, unverified).

Follow-ups (out of scope for D):

- F1 controls (`ctrl`): **coded 2026-10-19, host tested, in the dev image, not booted.** The action key, `device_frontfacing`, `device_can_change_position`, `control_toggle` /
  `control_touched` on the position group, the `touch_device` / `custom_device` prompts and the machine collision the a30 bridge needs. Maps a30, a50, b30, b40, c10, c40, d40 (a10 has none).
  Design, OpenCE citations and the measured results: [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "Controls (F1)". a30: pressing the control ends `mission_cave`'s wait (group 1 > 0) and the bridge machine
  slides out in 450 ticks (15 s) along the same group; its collision follows its pose (`tests/bridge_test.c`). **Open:** `cutscene_bridge` stays skipped (the holo showcase and the
  teleport to `player0_bridge_done` next to the control; also `save_cave_bridge`'s checkpoint, which only that cutscene wakes); the control makes no sound (OpenCE plays the tag's `activate_panel` effect from `device_update` when the control starts to move; device effects are F3); no co-op relay; AI and marines do not walk the bridge (their ground check is the BSP only); boot pending.
- F2 elevators (`mach` flag bit2): carry bipeds by the elevator node delta (`units/bipeds.c:3003-3030`).
- F3 door effects: open/close/opened/closed/depowered/repowered effects via positional `sfx_play`; the `locked` cue.
- F4 `objcoll` wiring is separate work; do not break it.
- F5 `device_group_change_only_once_more_set`, `device_one_sided_set`, `device_set_never_appears_locked` events when a map's
  scripts need them (a10 does not); non-door machine collision.

## Death, pings and corpses (M4)

Evidence, departures and tests: [WEAPON_AUDIT.md](WEAPON_AUDIT.md) "M4 (2026-10-16)"; runtime state and lifetimes:
[CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "Actor and player death (M4)"; checkpoint behaviour: [CHECKPOINT_AUDIT.md](CHECKPOINT_AUDIT.md);
assets `DCDA`, `DCFA` and the Chief's body: [ASSETS.md](ASSETS.md). Coded and host tested, not claimed built into an image, not booted.

Rebuild before the dev image (the other maps' `anims.pak` have no `DCDA` / `DCFA` rows yet): `python tools/assets/build_a10.py --only anims`,
`python tools/assets/build_map.py --all --only anims` (prints the player body budget line per map and fails if a piece is missing),
`python tools/assets/build_a10.py --stage-only`, then `.\tools\build-game.ps1` (writes `out/halo-dce-dev.cdi` only).

To check on boot: bodies fall in the direction of the shot (shoot one from behind, from the front, in the head) and **stay** on the floor, they
do not vanish after a second; marines flinch on any hit to the body, elites on shield hits and when the shield breaks, grunts only after a
quarter of their health; a killed actor's weapon drops a moment after the fall starts and can be picked up; idle and walking actors blend
instead of snapping; autosave waits until a falling body has finished; kill more than 15 actors and the oldest bodies are the ones that go;
shooting actors show the recoil overlay (and keep it while walking and shooting). When the player dies: the weapon and HUD panels go at once, the Chief's body falls in third person, the camera snaps to the body
and pulls back for about 3 s with the world still running, there is no "YOU DIED" text and no red rectangle, and the checkpoint loads about
3 s after the death (92 game ticks; pausing extends it); with no checkpoint (every Alpha map) the map restarts at its start point. Read the
VERBOSE PEAK on a10b: the Chief's body costs 824 KB of RAM and 7.5 KB of VRAM (fallback if too much: the camera-only dead camera).

Known differences (all in WEAPON_AUDIT.md): the hit part comes from the hit height, not the collision node (a better table exists in the cache, not
used); no limp-noodle physics; no airborne death; no root motion for a hard ping; the 16-body ring evicts the oldest when all were seen;
bodies are not checkpointed and cannot be hit; `DCDA` rows only exist in the maps rebuilt with `--only anims`.

## Difficulty, enemy fire and headshots (2026-10-17)

User report: Normal feels like Legendary, enemy aim is too good, headshots do no extra damage. Root cause, OpenCE trace, the matg table, the
per-difficulty numbers and every departure: [WEAPON_AUDIT.md](WEAPON_AUDIT.md) "Difficulty, enemy fire and headshots (2026-10-17)". In short:
`weapons.bin` is DCWP v4 (difficulty rows, per-variant firing and vitality data, jpt! material modifiers, per-unit bodies with height bands, the
cyborg 75 / 75); `gameplay.c` runs one OpenCE damage chain and the OpenCE burst aim model (`src/ai_fire.h`); the invented `0.65 + 0.25 d`
enemy scale, the `40 + 12 d` accuracy roll and the 100 / 100 player are gone. Coded and host tested; not in an image, not booted, not
play-tested.

Rebuild before the dev image: the staged `assets_build/disc/<map>/weapons.bin` files are still v3 and the v4 loader refuses them (the game would
fall back to the built-in pistol and rifle with no variant tables). Re-export is done for `assets_build/<map>/`; run
`python tools/assets/build_a10.py --stage-only` (or `build_map.py --stage`), then `.	oolsuild-game.ps1` (writes `out/halo-dce-dev.cdi` only).

To check on boot (HYPOTHESES until played):

- Normal enemies hit about half as hard as before and miss at range: a Normal elite does about 22 dps on a shield and 5 on the body (it was 27 on
  both and never missed), a Normal grunt about 3 (was 13), a hostile marine about 9 (was 6.5, but it now misses at range). Bursts, not a steady
  stream: a first-burst delay, then a pause.
- Easy, Normal and Legendary feel distinct (Normal about 11-19% of Legendary's damage per second; Easy about a fifth of Normal): enemies
  have more or less health and shield (elite 60 / 100 / 120 / 140), shoot faster and straighter on Legendary.
- A pistol (or sniper) head shot kills: on an elite only once the shield is down (about six pistol shots); a marine dies to one head shot through its
  shield; a grunt dies to a head shot from the FRONT only (from behind or the side the methane tank covers the head); jackals are the suspect case
  (the head band is the very top of the capsule, and their shield takes nothing from the pistol). The assault rifle, shotgun and plasma never headshot.
- Marines and elites flinch less: they have real shields now (marine 45, elite 100), so the first hits are soft pings or nothing.
- The player's shield takes 6 s after the last hit to start recharging, then 4 s to fill on Normal (8 / 2.7 / 2 s on Easy / Hard / Legendary);
  player pools are 60 / 75 / 90 / 105 (so Easy enemies hit 0.3x a smaller pool, Legendary 1.8x a bigger one).
- The tutorial (a10, Normal) still shows 100 health and 75 shield; every other map starts at the cyborg's 75 / 75.
- Player weapon balance shifted (OpenCE's material modifiers): plasma rifle bolts hurt elite shields twice as much, the pistol is weaker
  against them (0.8), the pistol and sniper do nothing to a jackal shield.
- Open decision: jackal head shots (GP_HEADSHOT_EXTENT 1 or a wider band), see WEAPON_AUDIT.md.

## Open items carried forward

- Start points for non-start BSPs on Alpha maps are not floor-snapped.
- Outdoor map performance not measured; sky parts use the base map only.
- Detail pass ([DETAIL_MAPS.md](DETAIL_MAPS.md), coded 2026-10-16, not booted; a30/b30 not rebuilt as DCBS v5 yet): fill-rate unmeasured,
  blended ground single layer, tree boughs none. Far ground ~3.5% dark from 565 grey (unverified).
- Detail slider + fade and object detail (DCMD v2, coded, not booted): needs models.pak v2 and a card rebake. Check on a30/b30
  boulders and pine trunks for z-fighting or floating detail, and the fade band at several DETAIL DISTANCE values.
- Resolution and quality presets (2026-10-16, booted and approved, promoted): the render-to-texture scaler is removed (it ran slower than 640x480: 26 fps at 100%,
  21 at 25%). VIDEO > RESOLUTION is now 640x480 or the real 320x240 video mode ([CONTROLS.md](CONTROLS.md), `level_pvr_start`). Check on
  hardware and in the emulator: the switch at level and cutscene start, HUD/text/pause menu/loading screens at 320x240, fps, HALOCFG v4
  migration. Option on the table: more modes (768x480 interlaced exists in KOS; 800x600 does not on real hardware).
- VIDEO MORE options and HALOCFG v3 ([CONTROLS.md](CONTROLS.md)): check they apply after resume and survive a VMU save and reload.
  Draw distance 60% may show the background colour sooner on fog-matched maps.
- Object collision ([CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md), coded, not booted): build and stage `objcoll.pak` (v2) for every
  map. Check blocked by rocks and trees, standing on boulders, walking through shrubs, a10 barricades and doorways. Perm 0 instead
  of OpenCE's random permutation; script-created placements never become solid.
- Culling pass ([CULLING.md](CULLING.md) 2026-10-16, booted and approved 2026-10-16, promoted to halo-dce.cdi): objects take OpenCE's portal-flood
  cluster list and a portal-rectangle test; BSP chunks split per sbsp subcluster cell (a10a 218 -> 642 chunks). User: cutscenes
  at 100% resolution and max settings now beat the old 50% with lower settings. Approved in play 2026-10-16 (was to check: actors no longer drawn
  through walls, Tris facing a wall, no popping of objects at doorways or of world pieces at room edges).
- Footsteps ([AUDIO.md](AUDIO.md) "Footsteps", coded, not booted): listen for cadence (3 steps/s stand, 2/s crouch), the materials on a10 (metal), a30 (dirt)
  and b30 (water), the stop scuff, jump and ledge landing, actors' steps on a10, silent scenery floors (crates, bridges), and that real ground is not NONE.
- Vocals ([AUDIO.md](AUDIO.md) "Vocals", coded, not booted, a10 only): listen for the first-contact shout (108/109) and the 6 s re-sight
  line (110), pain on hits (not on every hit: minor pain has a 15 tick cooldown and 3-sound limit), the one major-pain cry, death
  quiet/violent/flying/instant, a plasma grenade stuck on a grunt or jackal (scream), idle chatter of grunts and elites (3-7 s), lines
  dropped while a scripted line plays, and that marines have 2 voices per BSP. Not done: animation sounds (step 9), flood.
- Release build: two CDIs (Makefile `DISC=1/2`), `mkdcdisc -N` to drop padding, fail if a disc payload > 680 MB.
- All work since commit `f8c265a` is uncommitted. Commit only when the user asks.

## User decisions (standing)

- NPC weapons are sprite cards (vertex budget departure).
- All maps get vehicles; every map except a10 and a30 (compiled campaigns) shows the "Alpha" warning.
- Two discs. Disc 1: a10, a30, a50, b30, b40 + MP. Disc 2: c10, c20, c40, d20, d40 + same MP. Dev image is ONE CDI with all 10 maps.
- All dialogue 11025 Hz mono. A shared tag pack per disc is vital (M9).
- VMU save on quit-to-menu and on map won.
- Multiplayer is built (2P cap on vehicle/outdoor maps).
- The map editor and every file of it (json, reports, previews) stay on the PC; the disc holds runtime binaries only.
- Autopilot: make executive decisions from these choices, build the dev image, the user boots it.

## How to build and test

- Host tests (Bash): `PATH="/c/Program Files/Python312:/c/msys64/mingw64/bin:$PATH" python -m unittest discover -s tests`
  (editor suites need `QT_QPA_PLATFORM=offscreen`). 609 tests green on 2026-10-16; 984 on 2026-10-18 with the known failures (pak decode, `card_policy` in `test_scripted_impostors`).
- Rebuild one Alpha map: `python tools/assets/build_map.py --map a30` (`--all`, `--only step,step`, `--skip-audio`).
- a10 + staging: `python tools/assets/build_a10.py` (`--stage-only` restages every built map into `assets_build/disc`).
- Dev image (PowerShell, repo root): `.\tools\build-game.ps1` writes `out/halo-dce-dev.cdi`. If make says nothing to do after a
  restage, delete `out/halo-dce-dev.cdi` (never `halo-dce.cdi`). Use `-SkipProfileBake` when the map editor is open.
- Harness tests regex-copy functions from `src/level.c`; when level.c gains a symbol they use, add a stub in the fixture.

## Log

- 2026-10-15: plan approved; M0, M1, M2 coded; M2 booted "fine".
- 2026-10-16: M7 coded (all 10 maps, 574 MB staged); PC-only files removed from the disc; weapon spec approved; this file added. All 24 hand-written docs
  audited against the code and brought up to date (none obsolete enough to delete). Detail map pass coded (VIS-08, DCBS v5,
  128 px faded detail maps, TR multiply layers); not booted. Later: pipelined RTT and wait accounting, default 100%, VIDEO MORE
  page (HALOCFG v3), detail distance slider with fade, object detail (DCMD v2), scenery collision (objcoll.pak, DCOC v2) and the
  door collision region fix. All coded and host tested, ELF links, assets not rebuilt, not booted.
- 2026-10-16: doors pass (D) coded: DCAM v4, OpenCE device model, `DCDV` animation, DCD2 collision. Host tests green except one
  pre-existing editor texture test; dev image built 2026-10-16, not booted.
- 2026-10-16: audio pass (footsteps, ambient, AI vocals), steps 1-2 coded: the sound core (`src/sfx.c`: runtime budget, 24 groups,
  index v2 with loop flag and block table, `sfx_preload_block`, loop voices, per-tag no-repeat) and the index builder
  (`tools/assets/sfx_areas.py`: one group per tag, side files, 'play' group, per-BSP budget gate). Details, OpenCE traces and
  departures in [AUDIO.md](AUDIO.md) "Sound core". No feature uses it yet (footsteps, ambient, vocals are steps 3-8); host tests
  green (`tests/test_sfx.py`, `tests/sfx_test.c`); not in an image, not booted.
- 2026-10-16: audio pass, steps 5-6 (ambient) coded: `tools/assets/ambient_bank.py` (build step `ambient`, before `sfx`, in
  `build_map.py` and `build_a10.py`; all ten maps built: bed loops, ssce loops, details, PAS tables as `sfx/ambient.bin` + play
  blocks) and `src/ambient.c` (bed per OpenCE `game_sound_update`, nearest-2 scenery loops by PAS and distance, details, ducking,
  pause; hooks in `level.c` after the sfx preloads, per frame, in the pauses and before every `sfx_shutdown`). Trace, departures and
  the by-ear list in [AUDIO.md](AUDIO.md) "Ambient". Host tests green (`tests/test_ambient.py`, `tests/ambient_test.c`); `level.c` and
  `ambient.c` compile for the SH4; not in an image, not booted, not heard.
- 2026-10-16: audio pass, steps 3-4 (footsteps) coded: DCCB v4 plane/sheet materials (`convert_collision.py`, `collision.c`
  `coll_trace_t.material`), the antr foot frames in the DCN2 rows (`anim_foot_frames`), `tools/assets/export_footsteps.py` (build step
  `footsteps`, before `sfx`, in `build_map.py` and `build_a10.py`: `sfx/footsteps.bin` DCFS + the `footsteps` play block, all ten maps
  exported, 34-205 KB per map at 3 permutations) and `src/footstep.c` (OpenCE foot events on a 30 Hz clock: player on all maps with
  walk/run/shuffle/jump/land, actors on a10; 10 wu cull before the probe, probe 0.15/0.3, 4 per sound with the 200 ms preemption, 6 live;
  hooks in `level.c`). Trace, departures and open points in [AUDIO.md](AUDIO.md) "Footsteps". Host tests green
  (`tests/test_footsteps.py`, `tests/footstep_test.c`, `tests/collision_test.c`); `level.c` and `footstep.c` compile for the SH4; not in an
  image, not booted, not heard. Needs `convert_collision.py` and `convert_anims.py` re-run per map. A flat jump never plays the land
  sound (port jump 1.4 wu/s < OpenCE soft landing 1.5): raising it is a gameplay change for the user to decide.
- 2026-10-16: audio pass, steps 7-8 (vocals, a10) coded: sound class 19 (844 unit dialog tags) moved out of `dialog.bin` into a PC-only
  `aivox.bin` pak (`convert_audio.py category`, `aivox.py split_dialog`: dialog.bin 33.8 -> 3.7 MB, `dialogue_index.bin` rebuilt; the audit
  proves no script, conversation or cutscene plays a class 19 sound), `tools/assets/aivox.py` (build step `aivox`, after `cinematics`
  in `build_a10.py` (it needs `runtime_audit.json` and `cinematics.bin`) and after `audio` in `build_map.py`; LEAN plan `aivox_plan.json`: 7 voices, 84 slots, 411 KB of clips, 155-311 KB resident
  per a10 BSP, one `play` block per voice, `sfx/aivox.bin` DCAV 992 bytes; `sfx_areas.py` reads one side file per exporter) and
  `src/aivox.c` (the OpenCE unit speech machine: priorities, override and queue tables, the pain timers, death/scream/sighted/idle
  speech, team clocks and repeat delays, player rating, scripted-dialogue gate, 3 live voices; `gameplay.c` raises
  `GP_EVENT_ACTOR_HURT/SIGHTED/SCREAM`; hooks in `level.c`). Trace, departures and the by-ear list in [AUDIO.md](AUDIO.md) "Vocals".
  Step 9 (animation sounds, flood) is not done. Host tests green (`tests/test_aivox.py`, `tests/aivox_test.c`, `tests/gameplay_test.c`);
  `aivox.c`, `gameplay.c`, `level.c` compile for the SH4; not in an image, not booted, not heard. Needs `build_a10.py --only aivox,sfx`
  (then `--stage-only`) before the dev image; the a10 audio files were already split in place.
- 2026-10-16: audio pass, OpenCE fidelity review of footsteps, ambient and vocals (re-traced `bipeds.c`, `material_effects.c`,
  `game_sound.c`, `sound_manager.c`, `unit_dialogue.c`, `ai_communication.c`). Fixed in code: AI vocals are mono clips on OpenCE's 3D
  channel, so volume is `min(1, 3 / d)` (cut past 20 wu) and the pan is the `dsound_sdl.c` spatialize formula, not the linear 2D ramp
  and `128 + 90 x side`; a unit's new line stops its own earlier clip (`sound_find_channel` takes over the channel); the player takes no
  steps or stopping scuff during the landing recovery (land state); ambient pan shrinks by d / minimum distance inside the minimum
  distance. Documented as departures: footstep preemption rule, cull centre, one tick animation state lag, no dialogue ducking outside
  the ambient loops, ambient PAS exit/re-entry fades, vocals' encounter based enemy status, missing PVS test in the player rating,
  idle chatter gate (alert mode, dormant) and combat flag proxy ([AUDIO.md](AUDIO.md) Footsteps 8-11, Ambient 8-10, Vocals "Review
  additions"). Host tests green; `aivox.c`, `footstep.c`, `ambient.c` compile for the SH4 without warnings. Not heard.
- 2026-10-16: audio pass, C code review (memory safety, channel leaks, tick logic, KOS use of `sfx.c`, `footstep.c`, `ambient.c`, `aivox.c`, the
  `level.c` hooks, `gameplay.c` events, `collision.c`). Fixed: `ambient_set_paused` now runs out the ramp of loops it already stopped (they hung
  at their volume over the pause menu); `sfx_init` adds its table sizes in 64 bits (a corrupt count could wrap the SH4's 32 bit `size_t`);
  `ambient_init` rejects misaligned bank sections. Regression tests in `tests/ambient_test.c` and `tests/sfx_test.c`. No leak found on the level
  cleanup, cutscene, `level_set_map`, pause and missing-controller paths. Known and left: footstep and vocal clip lengths come from `sfx_duration_ms`, the tag's first
  permutation only. A playing permutation shorter than that one counts as live after it ended, so a later preemption `sfx_stop` could hit a
  reused channel (needs about 32 sounds started in between); a longer one counts as ended early and `aivox_silence` leaves its tail playing
  over the pause menu. Neither seen.
- 2026-10-16: M4 (death, ping, fire overlay, corpses, player death) coded. Bake: `DCDA` (the 176 `unit damage` table, permutation weights, root
  motion, per-biped thresholds; key `0xA0000000 | antr`) and `DCFA` (fire / chamber overlay clips per weapon label; key `0xE0000000 | antr`) in
  `anims.pak`; `tools/assets/player_body.py` checks the Chief's body (824 KB RAM, 7.5 KB VRAM). Code: hit context and damage fractions in
  `gameplay.c`, persistent animators in `gameplay_actor_t` (+3328 B in the checkpoint), `src/corpse.c` (16-body ring), `src/deadcam.c`
  (OpenCE dead camera), pings, deaths, deferred weapon drops and root motion in `level.c`. Corrections found while tracing: idle <-> move blends 6
  ticks (3 is only for a ping or kill), a dying biped holds frame count - 2, the damage direction is the travel direction. A collision node ->
  damage part table exists in the cache but is not used (no per-region collision on the DC). Host tests green except two known failures outside M4;
  `level.c` compiles for the SH4 (`-fsyntax-only`). Not in an image, not booted. Details, OpenCE trace and departures in
  [WEAPON_AUDIT.md](WEAPON_AUDIT.md) "M4 (2026-10-16)". The player's death is the full OpenCE sequence (the Chief's body from the cyborg graph, the dead camera of `src/deadcam.c`, the 92-tick clock of
  `src/death_timer.h`); "YOU DIED" and the red rectangle are gone.
- 2026-10-17: difficulty, enemy fire and headshots coded. Stage 1: `weapons.bin` v4 (`export_weapons.py`, `weapon.h`/`weapon.c`: the 20 matg difficulty
  rows, per-variant actv firing and vitality data resolved through the weapon's firing parameters, jpt! material modifiers, per-unit bodies and
  height bands, the cyborg 75 / 75; the loader refuses v2, v3, v5 and malformed v4; all ten maps re-exported). Stage 2: `gameplay.c` one OpenCE damage
  chain (actv weapon damage modifier, enemy damage by attacker team, shield step, body step, material modifiers, friend divide, headshot instant
  kill of pistol and sniper), vitality scaling by enemy and friend rows, the OpenCE burst aim model (`src/ai_fire.h`), the player's 60 / 75 / 90 / 105
  pools and 6 s shield stun, `GP_AI_MAX_IN_FLIGHT` 3 -> 8. Removed: the `0.65 + 0.25 d` scale, the `40 + 12 d` accuracy roll, flat 8 / 12 / 45
  damage for linked actors. Host tests green (gameplay 50,412 B state, weapon_test 320 checks, test_weapons 32, 913-test suite with the 2 known
  unrelated failures); `gameplay.c` compiles for the SH4 to assembly, no ICE. Not in an image (staged `weapons.bin` is still v3), not booted, not
  play-tested. Details: [WEAPON_AUDIT.md](WEAPON_AUDIT.md) "Difficulty, enemy fire and headshots (2026-10-17)".
- 2026-10-18: vehicles default to Model (card rule removed, V table P-V0): dev image, boot pending. `cinematics.bin` must be rebuilt;
  watch VRAM on x10 (cutscene vehicles are meshes now unless the editor marks Card).

Demo flow (2026-10-19, chain item I): a win begins the next map in map.h order at the same difficulty when `map_info(next)->alpha == 0` (a10 -> a30 -> a50; level.c level_campaign, status 4, label begin_map), after a won save (`save_write(1)`). The THANK YOU screen ("THE TRUTH AND RECONCILIATION COMPLETE", centred and shrunk to fit) shows only at the last compiled map (a50, whose next map b30 is Alpha) and writes the won save. CONTINUE after a won save begins the next compiled map, or the last compiled map again (never an Alpha map). OpenCE: main.c main_won_map_private (level+1, player_profile_save_level_completed, ui_set_next_level -> main_set_map_name; past the last level main_roll_credits). Host test: tests/test_campaign_integration.py runs the real level_campaign through a10 -> a30, a30 -> a50, the a50 thanks and the three Continue cases. Build pending boot.

## A10 parity pass (2026-10-19, coded, assets rebuilt and staged, dev image NOT built yet, nothing booted)

Details and OpenCE traces: [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "A10 parity pass", [PERF_NOTES.md](PERF_NOTES.md) "AI movement (WP7)", [CAMPAIGN_PRESENTATION.md](CAMPAIGN_PRESENTATION.md) "Recorded vehicle movement". Build: `.	oolsuild-game.ps1` (writes `out/halo-dce-dev.cdi` only).
Boot checklist: hangar floor clean (x10hangar .pl 370 to 92 rows); baton marines walk, pelicans 1-3, warthogs, scorpion and bombers move; Chief seated in the pod before the exit clip; all 15 marines visible in Johnson's speech (DRAW row); doors after the cryo room (x10_post); each START POINT lands in its first trigger; AI moves every frame, turns, does not rub walls (FP_PHYSICS and `TRACE move` in a crowd).
Known open: 9 of 60 single-cluster AI legs still blocked (needs sbsp pathfinding surfaces); x10_scorpion_1/2 hold pose; bomber in the floor unconfirmed (hangar rows gone, check first); test failures not from this pass: test_chief_body, test_vehicle_textures, test_maps a30 package, test_cinematic_residency mixed (TEXCAP WIP), test_mapeditor_core pak decode.

## a30 spawns (work item B, 2026-10-19, coded and host tested, assets rebuilt, dev image pending, nothing booted)

Details, OpenCE traces and departures: [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "a30: things that did not spawn". Audit: `python tools/assets/audit_a30_spawns.py --strict` (0 failures).
- 18 scenario bipeds placed dead are bodies (`campaign/bodies.bin`, `corpse_t.placed`: frame `MAX(0, frames - 4)`, never fade, evicted last): the 14 automatic ones and `pilot_intro`, `dead_marine_1..3`, which `setup_dead` creates and attaches to `pod_of_death` (marker positions baked; the pilot plays his `death_pose`, the marines' x30 poses are not in a30's anims: standard dead clip).
- `intro_tree` and `rifle` (script-made scenery) are in the a30 `.pl`, absent until `object_create` (`build_map.py` no longer passes `--skip-not-automatic` to a compiled campaign).
- `cont_*_kill` `object_destroy (list_get (ai_actors ..) 0)` is real (`CAMP_ACTOR_DESTROY`): leftover wave units no longer hold actor slots. 108 -> 92 skipped nodes.
- `the_last_stand/wolf` is faithful (OpenCE places nothing for a squad with no actor type, `encounters.c:3208`); `mid_cliff_1` (the one encounter OpenCE creates at map load) is placed on the first tick (`dc_initial_encounters`, 104 tracks).
- `GP_MAX_PICKUPS` 32 -> 40: 20 placed pickups lie within 3 wu of the crash site, drops hold 16.
- Boot checks: nine dead marines / crewmen in each BSP (cliff / river fights: the pool keeps 6 slots for actor bodies); the four bodies at the crash pod after the intro (look inside the hull?); `rifle` and `intro_tree` do not exist until the cutscene; a30 start still lands in the pod; the three jackals of `mid_cliff_1` guard the cliff from the start; leftover wave units vanish when unseen for 2.5 s (not while in view).
- Not done / unverified: nothing booted; RAM / VRAM of the two extra biped models per BSP and the cost of 9 static skinned bodies are unmeasured; living scripted bipeds (`shotgun`, `chief`) have no unit object (work items C-F); `gunner` became a spawn row in work item E.

## a30 waypoints (work item C, 2026-10-19, coded and host tested, a30 package regenerated, dev image not built by this item, nothing booted)

OpenCE: `hs/hs.c` :14684 `hud_activate_team_nav_point_with_object_evaluate` -> `interface/hud_nav_points.c` :506 / :565 -> :317 `hud_activate_team_nav_point` (team filter :331), :264 `hud_activate_nav_point` (slot identity `(type, reference_index)` :286), render :934-945 and update :1020-1040 (object bounding sphere centre, z offset, dead/missing object dropped), :661-663 (the referenced object does not occlude). Details: [HUD.md](HUD.md) "Waypoints".
- `activate/deactivate_team_nav_point_object` are real: the `jeep` of `objective_cave` (arrow 1, z 0.5) and `foehammer_cliff/rubble/river` of the extractions (arrow 1, z 1.0). Encoded as `CAMP_NAV_ON/OFF` with `arg = CAMP_NAV_OBJECT (0x80000000) | scenario object name`; the snapshot word keeps its place, so `CAMPAIGN_VERSION`, the save and the a10 package are unchanged (`test_campaign_split` green). The loader range checks an object reference as an object name. a30 skipped nodes 92 -> 84.
- `level.c nav_object_position`: scenario vehicle -> `vehicle_bounding_centre` of its live slot; otherwise an `objects.bin` row (placement origin) that `campaign_object_alive` allows. Drawn through the existing `hud_nav_place/hud_nav_render` (arrow scale, clamp, distance digits were already the OpenCE `custom_render_nav_point` port).
- Flag nav points checked in the compiled a30 package: `cliff/river/rubble_nav_flag` are switched on by `mission_obj` (both the "choose" branch and the later re-announce) and off by `mission_rubble`, `mission_river` and the three `obj_*_abandon` scripts; `cave_nav_flag` on/off in `objective_cave`. Arrow 1 (`default_red`) exists in a30's `hudg` and its arrow bitmap is in `hud_sprites.pak`. The conditions are the compiler's translation of the HSC; I did not replay the whole mission.
- Departures: a nav point whose object is not in the vehicle table that frame is skipped and kept (OpenCE deletes it); scenery uses its placement origin, not a bounding sphere. A team other than 1 emits nothing (the port has the one player, on team 1).
- Tests: `tests/campaign_test.c test_nav_object_points`, `tests/test_campaign_conversion.py test_team_nav_point_objects_compile_to_object_events`, `tests/test_campaign_a30.py` (`test_object_nav_points_are_real_work_item_c`, `test_flag_nav_points_of_the_extraction_choice_are_compiled`, skip table 92 -> 84), `tests/test_nav_object.py` (`nav_object_position` copied out of `level.c` against stubs; HUD loop wiring).
- Boot checks: drive toward the cave: a red arrow follows the jeep (until the player takes the seat / the script switches it off) then the cave flag arrow; in each extraction a red arrow rides above the Pelican with a metre count; nothing stays on screen after the pickup; arrows go to the screen edge when the ship is behind you.

## a30 marines boarding (work item E, 2026-10-19, coded and host tested, a30 package regenerated, dev image not built by this item, nothing booted)

OpenCE: `ai/ai_script.c` `ai_scripting_go_to_vehicle(_override)` :2903 / :2930 -> `_internal` :4500, `ai_scripting_going_to_vehicle` :2078, the candidate sort :4481; `ai/actions.c actor_action_try_to_enter_vehicle` :3713; `ai/action_vehicle.c` :207-1011; `units/units.c vehicle_scripting_find_available_seats` :5252; `objects/objects.c object_delete_recursive` :5117. Full trace, departures and the test list: [VEHICLES.md](VEHICLES.md) "Marines boarding".
- The 45 `ai_go_to_vehicle` (25 Pelican, 20 Warthog) and the 4 `ai_going_to_vehicle` of a30 are real (`CAMP_VEH_GO_TO` 15, `CAMP_P_VEH_GOING`; package version 5, a10 bytes unchanged): the resident marines of the reference walk to the floor under the seats whose label holds the text (nearest first, one seat each, `src/vehicle.c vehicle_board_order` / `vehicle_board_step`, steering `src/ai.c AI_U_BOARD`), sit down within 0.7 wu of the seat marker, and leave with a Pelican that `recording_play_and_delete` removes (`vehicle_delete`: the children are deleted). Skipped nodes 84 -> 33; no gated wait is left in the a30 package.
- The named biped `gunner` is spawn row 250 of `first_marine/left_back` (`NAMED_BIPEDS`, `CAMP_AI_NAMED`): `object_create` places it, `unit_enter_vehicle` seats it in `w-gunner` by name (the jeep may be lifted by the Pelican with it inside), `ai_attach` is that row already. Audit: `bipeds:gunner` is ok.
- The four `(= 0 (ai_going_to_vehicle ...))` waits keep the scripts' own periods and have no timeout (the scripts give none). A walk ends by OpenCE's stuck rules (8 x 150 ticks without 5 wu, 50 failed steps) or a Dreamcast backstop of 2 minutes, so no wait can hang (`test_campaign_a30.py`, `vehicle_test.c test_boarding`).
- Host proof: `tests/pelican_route_test.c` (compiled package: 6 marines of `first_marine` walk to and sit in the `foehammer_first` seats, none still walks when recording 53 starts, they are erased with the Pelican, the cliff extraction seats its marines and both reach `game_won`), the real `level.c` glue in `tests/test_vehicle_scripts.py` section 10.
- NOT done: the Warthog gun fires nothing (a seated marine neither shoots nor aims; needs the chaingun in `weapons.bin`, the gunner branches of `actors.c` / `actor_combat.c` / `actor_looking.c` and the turret aim, VEHICLES.md D14); no enter clip or facing test for marines (their seat clips are not baked): the unit appears in the seat; units far from the player (not resident) do not board; `level.c` / `ai.c` changes compiled for the host only (a syntax pass of `level.c` with stub KOS headers, the glue functions in a harness), the SH4 build is the dev image's job. Unverified: the Pelican hover height over its landing spots against the 12 wu floor search (a walk with no floor ends after 50 failed steps and the marines stay).
- Boot checks: see VEHICLES.md "Marines boarding" (gunner in the jeep from its creation, the base marines walk to the jeep and the Pelican and vanish with it, the extractions seat their marines before the player boards, nothing waits for ever).

## a30 dialogue, music and vocals (work item G, F4, 2026-10-19, coded and host tested, assets rebuilt, dev image NOT built by this item, nothing booted)

- `map_has_dialogue` is true for a30 (`src/map.c`); `tests/map_test.c` pins a10 and a30 true and every Alpha map false. `map_has_cinematics` stays a10 only.
- Pipeline: `build_map.py` `DIALOGUE_MAPS = {"a30"}` (all audio categories, then `stitch-music`, `dialogue`, `aivox`), `stitch_music.py --map`, staging of `audio/*.bin`. a30 audio 97 MB -> 22.3 MB staged (dialog 2.9 MB at 11025 Hz,
  music 15.9 MB stitched, cutscene 4.6 MB, index 5 KB); class 19 (32.5 MB) is PC only. Disc: a30 folder 55.9 MB; the dev image grows by about 25 MB (arithmetic, not rebuilt).
- Unit vocals built: 9 voices, 537 KB, a30_a 341 KB / a30_b 482 KB resident (`aivox_plan.json` `maps.a30.bank_cap_kb` 500); `NO_VOCALS_YET` is empty; sound RAM gate 1016 / 1000 KB of 1728 KB (a30 reserves the dialogue streams now).
- Tests: `tests/test_a30_audio.py` (new, 9), `tests/test_maps.py` / `test_sfx.py` / `map_test.c` updates. Evidence and gaps: [AUDIO.md](AUDIO.md) "Dialogue and music on a30". Unverified: everything by ear and on the console (stitched
  seams, stream load time, which music plays where, the resident total with weapons).

## a30 ship presentation and misc gaps (work item F, 2026-10-19, coded and host tested, a30 package and vehicles.bin regenerated, dev image NOT built by this item, nothing booted)

OpenCE: `units/units.c unit_open` :5436 / `unit_close` :5448 / `unit_animation_set_state` (:10551, :10656-:10663 seat animation slots 27 / 28 / 29, `units.h` :247-:249), `unit_update_animation` :10419, `unit_animation_compute_interpolation_frame_count` :10027; `objects/objects.c object_scripting_set_collideable` :763 (`collisions.c` :1794, `vehicles.c` :2677); `ai/ai.c ai_globals_ai_active` :556 / `ai_update` :1946; `objects/damage.c object_cause_damage` :1410 (:1458); `hs_library_external.c hs_damage_object` :807, `hs_object_teleport` :1037; the skip: `cutscene/cinematics.c` :163 / :171 / :201, `game/player_control.c` :1804, `main/main.c main_skip_cinematic_private` :2013, `saved games/game_state.c game_state_reverted` :442. Full trace, departures, tests and the boot list: [VEHICLES.md](VEHICLES.md) "Ship presentation and misc gaps".
- Dropship doors are real: 11 `unit_open` + 23 `unit_close` (`CAMP_VEH_DOOR` 16) play the c_dropship graph's `stand opening` / `stand closing` (14 frames each, seat animation slots 27 / 28, baked into the two former pad bytes of the `vehicles.bin` type row) on the door nodes, blended 6 ticks, last frame held. Finding: the model's default door pose is half open and the idle state has no base animation, so until now every ship was drawn with half open doors; the scripts' `unit_close` after `object_create` is what shuts them.
- `object_set_collideable` (11, `CAMP_VEH_COLLIDEABLE` 17) keeps `_object_no_collisions_bit` on the vehicle (checkpointed). NOTHING READS IT: ships have no collision for the player, the AI or the Warthog in the port, and a30's BSP vehicle floor / ceiling are 0.
- `ai` (3, extraction cutscene bodies) = `AI_OP_ACTIVE`: `ai_update` freezes the actors while off. `damage_object` (4, `con_emitter_death`) = `CAMP_PLAYER_DAMAGE`: 30 to 50 raw damage plus the effect's flash / vibration every 3 s in `beam_emitter_killer_1` / `_2` (the two `(player1)` calls and the 3 `(player1)` teleports are single-player no-ops). a30 skipped nodes 33 -> 12 (`ai_allegiance`, the Chief / pilot staging of `cutscene_intro`, `cutscene_bridge`).
- The opening can be skipped: OpenCE does skip (accept in the `cinematic_skip_start` window reverts to the save the script made), the compiler's always-true predicate was an approximation. a30 `cutscene_intro` is compiled as the real window (`CAMP_CAMERA_SKIP`, a totally unsafe checkpoint, a wait for the save, `CAMP_P_REVERTED`); A / Enter / Space reverts through the death revert's path (the BSP reloads). The three extraction bodies stay unskippable (not exercised). `autosave_frame` keeps `game_saving` true until the checkpoint is written.
- NOT done: the riders' seat and exit clips (data baked: grunt 30, elite 41, marine 22 to 56 frames; needs a one shot animator state and the full seat matrix draw for actors, see VEHICLES.md), the mid Banshees' air combat (157 firing positions exist; needs the 3D fight and ship weapons), `ai_allegiance`, any reader of the collideable flag. Unverified: everything on the console; the pose of the doors against the hull (the clip is the tag's, the node mapping is identity); the revert's BSP reload time; the effect on the player of the `shock explosion` damage (only the amount and the flash / vibration are applied).

## a50 compiler bring-up (work item J1, 2026-10-19, coded and host tested, a50 assets built and staged, dev image NOT built by this item, nothing booted, a50 NOT complete)

Details, OpenCE traces, the skip census and the deadlock list: [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "a50 as a compiled campaign". `campaign_maps/a50.py` (PLAYABLE, 139 tracks, 689 spawns, Pelican and c_dropship simulated with 19 baked recordings; gun turrets and Wraith skipped). 128 scenario globals pruned to 113 (table not raised); `CAMPAIGN_MAX_SPAWNS` 512 to 768, `GP_MAX_PERSISTENT` 768, `SAVE_VERSION` 3 (old saves refused). New compiler ops: `switch_bsp`, and noted omissions `cls` / `inspect` / `object_type_predict`. Three waits can never pass until the `ai_status` predicate exists (`mission_gravity_room`, `mig_marines_area5`, `dialog_area5_guns`). Open: dialogue and vocals, turrets, `ai_attach` of named bipeds, mission chain a30 to a50 (item I), route tests for the a50 ships.

## Mission chain and a30 full route (work item I, 2026-10-19, coded and host tested, dev image NOT built by this item, nothing booted)

**Chain.** `level.c level_campaign` status 4: a won compiled map (`map_info(next)->alpha == 0`) writes the won save and begins the next map of `map.h` order at the same difficulty (a10 -> a30 -> a50); the last compiled map (a50, next is Alpha b30) shows the THANK YOU screen ("THE TRUTH AND RECONCILIATION COMPLETE", centred and shrunk to fit, it was cut at 32 columns) and writes the won save. CONTINUE after a won save begins the next compiled map, or the last compiled map again (was: the next map even when Alpha, a50 as an Alpha map before J1). OpenCE: `main.c` `main_won_map_private` (level+1, `player_profile_save_level_completed`, `ui_set_next_level` -> `main_set_map_name`; past the last level `main_roll_credits`). Departure: no credits yet, and an Alpha map is never entered by the chain. `tests/test_campaign_integration.py` runs the real `level_campaign` through the three chain hops and the three Continue cases (the harness stubs `level_set_map` with `map_select`, `save_write`, `save_vmu_read`). Not in the 20:52 dev image.
**Full a30 route.** `tests/a30_full_route_test.c` (`tests/test_a30_full_route.py`): one run, nothing woken by hand, opening -> cave (the jeep: `objective_cave` waits for the driver seat, the player sits in it, `save_cave_entrance` frees its riders) -> bridge control through `device_control_touch` -> BSP switch -> the three rescues (cliff, rubble, river; three different orders) -> extraction of the LAST rescue (the other two missions only wake their extraction when the other two rescues are done: `mission_x` branch on the globals) -> the player boards `p-riderlf` (the script would also end by its own `$delay_lost` timeout; the test proves it ended by the boarding) -> takeoff -> `game_won`. Real `src/devices.c`, real `src/vehicle.c` (dropships, Pelicans, walking marines through `vehicle_board_order` / `vehicle_board_step`), checkpoints taken at every `CAMP_CHECKPOINT` (38). About 21 to 23 minutes of game time per order. The driver kills hostile units once placed and holds unoccupied Warthogs where they were put (no collision world: a Warthog without ground tips over and the marines' walk to it fails below `up.z` 0.5); it does not claim collision traversal, rendering, frame time or a human playthrough. Fixes it needed in the existing route tests: `dropship_route_test.c` `ride_slot` had `spawn < 250` (a30 has 251 spawns), `checkpoint_route_test.c` gained `CHECKPOINT_ROUTE_LIBRARY` (its `main` is skipped when included).
**a30 blockers still open (host-known, nothing booted):** (1) the glue in `level.c` (jeep seat offer, Pelican seat, `vehicle_script_event` GO_TO / LOAD_MAGIC / CARGO) is only checked through `tests/test_pelican_glue.py` and the real-function harnesses, never on hardware; (2) `cutscene_bridge`, `cutscene_intro` staging (pilot attach, custom animations, Chief first person) and `ai_allegiance` are skipped and logged (`runtime_audit.json` `skipped`, 9 rows); (3) one spawn unresolved (`the_last_stand` / `wolf`, actor type -1); (4) the Warthog gunner fires nothing and the marines have no seat or exit clips; (5) mid Banshee air combat is absent; (6) `tests/test_pelican_glue.py` `test_cargo_flight_and_extraction_in_the_level_glue` fails to compile while J2b's `vehicle_fixed_wanted` is not in its harness stub (another lane's edit of `level.c vehicles_reconcile`).

## a50 script ops (work item J2a, 2026-10-19, coded and host tested, a50 package rebuilt, dev image NOT built by this item, nothing booted)

Details and OpenCE traces: [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "a50 script ops". `ai_status` is a predicate now (the three J1 deadlocks, `mission_gravity_room`, `mig_marines_area5`, `dialog_area5_guns`, wait for a real status); 22 scenario bipeds are squad units (`ai_attach`, `ai_command_list_by_unit`, `ai_migrate_by_unit`, Pelican cargo); `ai_automatic_migration_target` and the OpenCE follow rule; the 39 `ai_conversation` calls run on the source sound lengths (silent, no dialogue stream yet); `ai_renew`, `ai_allow_dormant`; skip census 405 -> 134. A script `switch_bsp` leaves the player where he stands (as OpenCE) and the script teleports him. Not done: `custom_animation` (lift walk-off, cell poses), `ai_link_activation`, the voices of a50.
To check on boot (HYPOTHESES until played): a50 opening (Pelican insertion with seven marines, `forward_4s` exits and `ini_marine_*` lists), `mission_gravity_room` goes on once the pad marines are shot at, the prison (Keyes and the three jailed marines appear when the cell block opens, free marines follow after the rescue), the marines' squad follows the player through the muster bay and the prison halls (automatic migration), conversations pause the scripts for the length of the lines although nobody speaks.

## b30 compiler bring-up (work item K1, 2026-10-20, coded and host tested, b30 package rebuilt and staged, dev image NOT built by this item, nothing booted, b30 NOT complete)

b30 (The Silent Cartographer) is the 4th compiled campaign: `campaign_maps/b30.py` PLAYABLE, `src/map.c` alpha 0, `CAMPAIGN` sets in `build_map.py` / `export_map_info.py`, `campaign.c` BSP names `b30a, b30b` and 1 section, `aivox.NO_VOCALS_YET` b30. b40 is the first Alpha map; the chain is a10 -> a30 -> a50 -> b30 and the THANK YOU screen moves to b30. Compiler: `ai_conversation_line` is a predicate (OpenCE `ai_communication.c:2691`: 999 without a conversation datum; the port's conversation blocks its thread, so 999 after it), `object_create_containing` / `_anew_containing` create every name that contains the string (OpenCE `hs_library_external.c:549, :580, :933`), `SILENT_CONVERSATIONS` times the 19 conversations from the source sound length. Package: 11 entry points + 56 dormant = 67 tracks, 235 spawns, 41 of 74 globals, 102 skipped nodes, 3 gated waits and none can deadlock (the first build had `mission_beach_lz` stuck on `ai_conversation_line`). `ai_allegiance` and `ai_set_blind` stay skipped (traced, not cheap). `a10.dccp` md5 unchanged. Details: [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "b30 as a compiled campaign". Stale pins fixed: `map_test.c`, `menu_test.c` (b40 as the Alpha stand-in), `campaign_test.c`, `test_maps.py`, `test_placed_dead.py`, `test_campaign_a30.py`, `test_campaign_integration.py`; new `test_campaign_b30.py`.

## Dev image 2026-10-19 (a30 + a50 batch; coded, NOT booted)

State: coded, host tested, SH4 built, not booted by any agent. `out/halo-dce-dev.cdi` 741,094,633 bytes (built 2026-10-19 20:52); `out/halo-dce.cdi` untouched (Oct 18). Maps rebuilt this pass: `build_map.py --map a30`, `--map a50`, then `build_a10.py --stage-only` (a10.dccp kept: byte identical after the full test run, harness trap checked). The profile bake ran (no `-SkipProfileBake`). First SH4 compile of `level.c` / `vehicle.c` / `save_world.c` / `vehsound.c` / `objlight.c` / `shadow.c` / `atmofog.c` / `env_probe.c` in this tree: 0 errors, 0 warnings in the final pass (a transient `level.c` reflection-levels error seen mid-pass was another agent's edit in progress, finished before the image).
In the image: a30 (bridge control, placed dead bodies, nav arrows on jeep and Pelicans, vehicle audio loops, marines boarding, ship doors / presentation, dialogue + music + marine vocals, opening skip), a50 bring-up campaign, checkpoint work item H (vehicle table, the seated player and boarding walks in the save, `SAVE_VERSION` 5 with the per spawn arrays packed so a50 fits: old saves are refused; host tested, never booted), reflection levels (VIDEO MORE), object lights / shadows, atmo fog.

Check on boot, in order:
1. a30 cave: walk to the holo control, press action: the bridge extends and you can cross (also after a death and revert, and after quit + Continue past the bridge checkpoint).
2. Crash site: the placed-dead marines and pilot lie as bodies (no standing / falling over), do not fade.
3. Objective arrows: red arrow on the jeep toward the cave, then the cave flag; arrows on the Pelicans in each extraction with a metre count; gone after pickup.
4. Engine loops: dropship, Pelican, Banshee (distance falloff, stop when the ship is deleted, nothing stuck after a checkpoint revert).
5. Marines board the Pelican and the Warthog (walk to the seats, sit, leave with the ship). The Warthog gun still fires nothing.
6. Ship doors open / close at the scripted moments; exit behaviour of the dropship / Pelican (units step out, no collision with ships).
7. a30 dialogue, music and marine vocals (stitched music seams, stream load time, which cue plays where, sound RAM 1016 / 1000 KB gate).
8. Opening cutscene skip (A / Enter / Space reverts to the script's save).
9. a30 win -> a50 start: wired (chain item I, coded after the 20:52 image: the image does NOT have it yet). Winning a30 saves "won" and begins a50; winning a50 shows the THANK YOU screen. Until the next image, winning a30 still shows the thanks screen.
10. a50 is a bring-up campaign: gun turrets stand and take a gunner but do not fire and cannot be manned (the Wraith is not in a50's scripts), `ai_status` missing (three waits never pass: `mission_gravity_room`, `mig_marines_area5`, `dialog_area5_guns`), no dialogue / vocals, ship chains route tested on the host (J2b), a50 save size measured (late game fits, 56 of 200 units, work item H review).
11b. Checkpoint save (work item H review, `SAVE_VERSION` 5): sit in the Warthog (stationary, so a checkpoint is allowed), wait for "Checkpoint... done", quit to title, CONTINUE: you sit in the same seat in the same Warthog; do the same with a dropship wave in the air (the ship resumes its path, the squad aboard); marines mid walk to the Warthog keep walking; the bridge stays out after a Continue past the control. Message on the CAMPAIGN page: blocks used (a30 about 24-27, a50 late game up to 30).
12b. a50 gun turrets and ships (work item J2b, coded after the 20:52 image, so NOT in it): area 2 turrets stand on the ground and take a covenant gunner (no firing, no enter prompt); a turret 110 wu away disappears and returns within 80 wu; the hangar Pelican exists in the hangar and its squad gets out; reinforcement Pelicans of area 4 / 5 carry their squad (5 units) and unload it; `c_turret` hum near a turret. Details in [VEHICLES.md](VEHICLES.md) "Gun turrets and the a50 ships".
11. VRAM / ARAM / frame time on a30 (VERBOSE rows), load time of the a30 audio (+~25 MB on the disc).

Known gaps (honest): Warthog gunner fires nothing; ship collision flag is read by nothing; riders have no seat / exit clips; mid Banshee air combat absent; `ai_allegiance` absent; 9 of 60 single-cluster AI legs on a10 still blocked; H checkpoint code is covered by `tests/checkpoint_route_test.c` and `tests/save_world_test.c` on the host only (never on the console).
Host suite 2026-10-19: 1564 tests. Before my test-fixture edits: 6 failures + 2 errors. Fixed here (stale fixtures / pins, no source change): `test_cinematic_residency` (2 errors, `level.c` gained `xf_oargb`, `material_env_texture`, `world_env`; stubs added), `test_detail_fade` (`chunk_oargb(st[k], a)`), `test_texcap` (3 `texture_land(material_texture[` sites since the reflection pass), `test_mapeditor_core` (catalog now has 77 models, was 76; 3 tests). Still failing: `test_cutscene_profiles.BudgetTests.test_real_pinned_budget` (the pinned profile counts `characters\cortana\cortana` as a card model with key `cs:x20:335` that the profile does not request: Cortana card import, user data / profile, not touched).
- 2026-10-20: a30 `mission_first` stall fixed (host reproduced, not seen on hardware): wave 2 of `first_wave` spawned 11 units for the 8 seats of its dropship (the compiler gave a 0/0 squad `len(locations)` units, OpenCE
  places none); the 3 left in the air kept `(> 3 (ai_living_count first_wave))` false (no timeout in the script) and wave 3 to 6, the Pelican, the jeep and the rescue never came. Fix: `OPENCE_ZERO_COUNT` for a30 (229 spawns, was
  251) plus `vehicle_ride_overflow` (units a flying ship has no seat for are erased: the port has no actor gravity). `a30_full_route_test.c` asserts the Pelican, recordings 51/52/53 and the end of the track; the dev image
  is NOT rebuilt by this item (rebuild `build_map.py --map a30 --only campaign-runtime` is done in `assets_build/a30`; stage + `CDI_OUT=out/halo-dce-dev.cdi` make still to do). Unverified: that this was the user's exact stall.

## Dev image 2026-10-20 (a30 Pelican fix + lanes E/F/G/H/I/J2a/J2b batch; coded, NOT booted)

State: host tested (1609 tests green), SH4 built, not booted by any agent, not promoted. `out/halo-dce-dev.cdi` 741,099,305 bytes (built 2026-10-20 01:50); `out/halo-dce.cdi` untouched (Oct 18). Tree check: no merge markers; lanes meet in `level.c`, `vehicle.c`, `save_world.c`, `campaign.c`, `savegame.h` (`SAVE_VERSION` 5, `CAMP_P_AI_STATUS` after `CAMP_P_REVERTED`) and compile together. Maps: `build_map.py --map a30 --only campaign-runtime` (229 spawns, 104 tracks, 133,348 bytes) and `--map a50 --only campaign-runtime` (a50.dccp rewritten, byte identical to the J2b build: 264,632 bytes, 139 tracks, 711 spawns), then the a10 harness trap repaired (`build_a10.py --only campaign-runtime`, a10.dccp back to the pinned-profile bytes, same md5 as the previous disc staging) and everything restaged. `tools/build-game.ps1` (profile bake on): first SH4 compile of `level.c`, `vehicle.c`, `save_world.c`, `vehsound.c` after the `vehicle_ride_overflow` change: 0 errors, 0 warnings (`ai.c`, `campaign.c` and the rest were current in the object cache). No source change was needed for SH4.
Host suite fixes (stale fixtures only, no source change): `test_cinematic_residency` (stub `sheen_cache` / `sheen_pool`), `test_device_controls` (`pass==0 && p->kind==6`), `test_cutscene_profiles.test_real_pinned_budget` (Cortana is the port's default card, no profile row asks for it), `test_script_names` (a10a `.pl` row numbers move when the pinned editor profile disables a placement: compared per BSP), `test_mapeditor_state` x2 and `test_mapeditor_ui` (the user's working profile disables scenery `h computer bank #8` / `#71` and keeps rows after Default).
What the image fixes: the a30 `mission_first` stall (see the 2026-10-20 entry above): the Pelican of the end of `mission_first` should come once wave 6 is cleared. Not proven on hardware.

Check on boot, in order:
1. a30 `mission_first`: six waves arrive (wave 2 is 6 units now); after wave 6 and the player leaving the first drop volume the Pelican `foehammer_first` arrives with the Warthog, the marines (`first_marine`) walk to it and sit, it flies off. If the Pelican still does not come, enable VERBOSE and note how many hostiles are alive after the last wave and where they stand (3 stranded units stall a `3 >` wait with no timeout).
2. The jeep is delivered, the red arrow follows it, `objective_cave` waits for the driver seat.
3. Cave: the 10 bridge jackals are gone on purpose (OpenCE 0/0 squad); holo control extends the bridge; the cave fight still plays without them.
4. Rescues (cliff, rubble, river): Pelicans arrive, marines board, the player boards, takeoff, `game_won`.
5. a30 win -> a50 starts (chain item I); a50 win -> THANK YOU screen.
6. a50 script ops (J2a): opening Pelican with seven marines, `mission_gravity_room`, `mig_marines_area5`, `dialog_area5_guns` no longer hang, prison, conversations pause the scripts.
7. a50 turrets and ships (J2b): area 2 turrets stand and take a gunner, hangar Pelican and reinforcement Pelicans carry and unload their squad.
8. Checkpoint save/Continue (H, `SAVE_VERSION` 5, old saves refused): in the Warthog, with a dropship wave in the air, marines mid walk to a seat.
9. Ship overflow erase (`vehicle_ride_overflow`): up to 1 enemy fewer on `lz_cship`, `rubble_middle`, `rubble_rock` (departure from OpenCE, which drops them to the ground).
Risks: the stall cause is a host reproduction (confidence medium); the two boat ships (`rubble_boat_cship`, `river_boat_cship`) may leave 1 to 3 units without a floor; `level.c` glue is verified by regex-copied harnesses and reading plus the SH4 compile, never by running; the unit counts are still max(normal, insane), not the OpenCE difficulty counts.

## Dev image 2026-10-20 15:42 (b30 compiled campaign + enemy gaps; coded, NOT booted)

State: host tested, SH4 built (`level.c` and all of `src/` through `tools/build-game.ps1`, no warnings), not booted by any agent, not promoted. `out/halo-dce-dev.cdi` 741,110,985 bytes; `out/halo-dce.cdi` untouched (Oct 18). a10 guards after every step: `a10.dccp` 4010fa6d, a10 `anims.pak` f5691c1d. Harness trap: `test_campaign_conversion.test_real_a10_machine_rows` overwrites `a10.dccp`; rerun `build_a10.py --only campaign-runtime` after it.
What is new (details, OpenCE traces and departures: [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) sections "b30 as a compiled campaign", "b30 ships", "b30 ship BSP correction", "Allegiance and faction tests", "Actor-palette animation graphs", lane A to C notes):
- b30 (The Silent Cartographer) is the 4th compiled campaign (`campaign_maps/b30.py`; 67 tracks, 235 spawns, 0 deadlock risks). The chain is a10 -> a30 -> a50 -> b30; THANK YOU shows at b30 (b40 is Alpha). b30 ships (Pelican, c_dropship, Warthog) fly on b30a only (a reviewer found the first bake on the wrong BSP).
- Jackal and hunter anim graphs (b30), jackal/crewman (a30), jackal/elite special (a50): about +460 KB per map; a50_hangar floor 10.01 MiB, tripwire raised to 10.5 MiB.
- AI melee (hunters, sword and rifle elites, Flood forms): charge + swing with the OpenCE clip (weapon-class slot 39), sword permutation %1, hard-ping rule, `DCMC` rows on every map but a10. Flood, carrier, infection, sentinel, monitor are real actor kinds with OpenCE allegiance (`ai_allegiance` compiles and is saved), weaponless forms charge instead of holding firing positions and stop at body contact; sentinel is a stationary hover and pops on death.
- Fixed from review: ping-with-no-clip keeps the swing (`level_ping_clip` registered), no ghost frame at a carrier pop.
Check on boot: b30 start to end (beach LZ no longer hangs, shaft A extraction Pelican hover end 33.07,-18.11,11.26 and the seat is reachable: UNPROVEN, hull may block), hunters and sword elites swing and hurt, RAM on `b30a` / `a50_hangar` (VERBOSE PEAK; graphs +460 KB), a30 / a50 jackals animate.
Known gaps: carrier burst spawns NO infection forms (needs runtime spawn rows, a package / save change: lead decision), Flood on a map needs a campaign module (c10 onward have none), `marine_suicidal` faction, sentinel / carrier pop spares allies (port area-damage rule, OpenCE hurts all: needs the user's word), melee has no hit sound, skipped b30 nodes remain (`ai_set_blind`, `ai_allegiance` of player+human, cutscene staging, sounds), active camouflage, Flood leap, b40 and later maps have no campaign module.

## Wave 5 (2026-10-20, coded, host tested, in the next dev image, NOT booted)
- b40 (Assault on the Control Room) is the 5th compiled campaign (`campaign_maps/b40.py`, no vehicles, 160 of 160 tracks via INLINE_DORMANT with zero headroom, 628 spawns, 0 deadlock risks, save 13593 of 14208 B, worst floor b40_a 10.15 MiB). The chain ends at b40 (THANK YOU there; c10 is the first Alpha map). 337 nodes skipped (vehicles, create/destroy_containing, ai_allegiance, ai_set_blind, ai_set_deaf).
- Carrier burst now spawns 3-6 infection forms (24 spare in-memory spawn rows, no package or save version change); throw velocity not applied. Never ran in a level (no Flood map has a campaign module).
- Carrier and sentinel pops hurt everyone, as OpenCE jpt flags 32 (damage.c:2507-2517). The "spares allies" departure lines in CAMPAIGN_RUNTIME.md are stale.
- Still open: `marine_suicidal` (needs a 6th faction, a save format change), `ai_set_blind` (needs per-encounter state and a wider `ai_flags`), b40 ships, melee sound.

## Format v6 (2026-10-20, user authorised the save change: no saves existed; coded, host tested, NOT booted)
`CAMPAIGN_VERSION` 6 and `SAVE_VERSION` 6 (old saves and packages are refused). All five compiled packages rebuilt and staged (a10.dccp 9049033e; a10 anims.pak f5691c1d unchanged; patching the version byte back reproduces the old a10/a30/a50 md5s, so only b30 and b40 differ in substance).
- 6th faction `GP_UNUSED6` (marine_suicidal, hostile to all). `ai_set_blind` is real (sight is skipped for a blind encounter; b30 and b40 compile it; checkpointed and saved). `ai_set_deaf` is stored and saved but nothing reads it: the port has no hearing model. A blind actor also stops hearing gunfire (OpenCE would still hear it); damage still alerts.
- `CAMPAIGN_MAX_TRACKS` 192: b40 wakes scripts like OpenCE (INLINE_DORMANT gone, 170 tracks). Save sizes: b40 13773 of 14208 B, a50 late 14147 B (about 61 B of margin: any new save field overflows a50), snapshot 17192 B.
- Carrier burst throw velocity stays unapplied: actors have no gravity or airborne state, adding one is a locomotion design change.
- The wave 5 "still open" lines about marine_suicidal, ai_set_blind and 160 of 160 tracks are closed by this entry.
- 2026-10-21: OpenCE climb (K1, K2, K2-C1 to C3): actors, then the player, then placed scenery walk through `collision_move_pill`; the step-up redo and `device_step` are gone. K2-C3: stand-up gate = `BIPMOVE_OUT_CANNOT_STAND`, door test with the real device pose, a30 bridge test on the player path, the mover is a disc build requirement (the fallback mover cannot leave the a30 pod), a derived RAM reserve for `amove_load`, an AI-on-props guard. Host tests green; not booted, SH4 never timed. The list of what remains an invention: PERF_NOTES "K2-C3".
- 2026-10-21: CE fidelity plan ([plans/CE_FIDELITY_PLAN.md](plans/CE_FIDELITY_PLAN.md)) phase A coded, host tested, SH4 compiled, dev image NOT built, nothing booted. A1 gun sounds: every weapon tag is a common-group root in `sfx_areas.py` (needler a30 / b30, rocket c10 / d20, shotgun d20 were in no pak), a build gate on weapons.json sounds, runtime pins of AI weapon / projectile / response / grenade sounds, actor shots use the variant's own trigger sound (all ten maps' sfx rebuilt). A2 needles: the `needler contrail` map, 0.04 wu, additive ([WEAPON_AUDIT.md](WEAPON_AUDIT.md) "Needles"). A3 Warthog suspension / crash one-shots (DCVF v2, a30 / a50 / b30 rebuilt; [AUDIO.md](AUDIO.md) "CE fidelity plan, phase A"). A4 round feathered shadows, straight down, OBJECT SHADOWS 16 CAST (OpenCE lean) on Fidelity / Xtreme, HALOCFG v20 (README, CONTROLS.md, [CAMPAIGN_PRESENTATION.md](CAMPAIGN_PRESENTATION.md)). A5 `cinematic_set_near_clip_distance` compiled (`CAMP_CAMERA_NEAR_CLIP`; a30 skips 12 -> 11, b40 333 -> 332; a10.dccp unchanged). Not done in A: `observer_check_penetration` for the a30 relative camera, the plasma charging and needler super-combine sounds. Restage (`build_a10.py --stage-only`) before the next dev image. Boot checks: needler fire / impacts / hunters' fuel rod audible on b30 / c10 / d20; needles pink and visible; Warthog thump on landings and wall hits; round shadows under marines (16 CAST leans on Fidelity); the a30 opening close shots not cut by the near plane.
