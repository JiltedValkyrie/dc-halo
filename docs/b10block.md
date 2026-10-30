# b10 / b11 status (brief for Codex)

Updated 2026-10-29 by the lead after her boot test of image b10 (a dirty image built from the tree committed as 839b33f). The earlier version of this file (the b10 blockers, now done) is in git history of 839b33f.

State: 839b33f is committed on main (not pushed). Everything below marked "uncommitted" is in the working tree on top of it. The next image is a clean b11 built from a new commit; b10 was `-dirty` and goes to nobody but her.

## 1. Done since the b10 boot (all uncommitted, `src/level.c` SH-4 syntax check clean after each)

- **Corpses:** every death fades; bodies placed without an actor row had no reach rule and hard-culled at a fixed range (`object_reach_rule` in level.c). Still pops when more than 15 bodies die within about 4 s.
- **Warthog halos:** lights use the sh4der-core feathered disc like Cortana's (`vlight_halo`, constants `VLIGHT_HEAD_SIZE` / `VLIGHT_TAIL_SIZE`).
- **a50 lift:** the particle cloud is 16 sh4der halos (`draw_lift_halos`), the fill budget (`FX_FILL_SCREENS` 3.0) stays as a safety net. New VERBOSE rows: `FILL`, `EMIT` and `DYN` (draw distance state) on the ENERGY / XFAR rows.
- **Cards:** vehicle, character and held-weapon cards are never loaded in gameplay.
- **Impostors deprecated completely** (`IMPOSTORS_DEPRECATED`, level.c and build_map.py): nothing is baked, staged or read; cutscene editor card rows fall back to the mesh. Code and `docs/IMPOSTORS.md` kept, marked deprecated. About 23,000 disc sectors freed (disc 2 was 1,983 over CD-R; by file sizes it now fits, not measured with mkdcdisc).
- **"Press [X] to <unknown>":** the custom-name string list is spelled with spaces on a50, b40, c10 and c40 (63 prompts); fixed in `src/hud_game.c`, fallback word "activate".
- **BSP "no contiguous block" (serial from Keyes / d20):** heap fragmentation. `level_campaign` reserves a placeholder block the size of the map's largest BSP before the small tables and `load_assets` frees it immediately before the real BSP allocation; `player_body_load` now uses the real largest hole. Design note for the unfixed mid-mission BSP switch: `docs/plans/BSP_SWITCH_FRAGMENTATION.md`.
- **d40 elevator floor:** `START_PLACED_OBJECTS = ("elevator_blocker",)` in d40.py (departure, her order): the seal is solid from load. Needs the d40 campaign package rebaked.
- **Far props on every map** (dc-halo-static, code and tests done): plant near/far reduction on c10 and d20 (`PLANT_CUT_*`, departure), rocks without a hand cut get a ~40 triangle far mesh, trees untouched (her 10-26 ruling), cross-quads as fallback.
- **Test pins** fixed for the b30 horn blocks and the plain marine arm allowance (`test_b30_ships`, `test_enemy_far_mesh`).

## 2. In progress (owner)

- **dc-halo-ai:** AI weapon rate-of-fire traced (the infantry fire path was already correct; the plasma pistol charge-ticks wiring gap found and reverted after it regressed a validated hit-rate pin -- not fixed, not her bug). LIFTS done: machine_collides() now covers lift/elevator tags, doorcoll/doorfeat rebaked for b40/c10/c40/d40. D20's "can't reach the button" (device 236, the grav_lift room): grav lift has no push mechanic anywhere in OpenCE, data-complete and closed as an engine-reachability question for a live boot, not a missing feature (docs/CAMPAIGN_RUNTIME.md). AIFIRE diagnostic landed for the next boot.
- **dc-halo-static:** c40 vehicles (no Banshee, Wraith cannot be piloted, walk through vehicles), then the cross-quad renaming (below).
- **dc-halo-graphics:** why the DYNAMIC steps do nothing on a50 (by data the lift is not the cost: facing the long exterior corridor submits about 13,000 vertices at 100% draw distance; the controller only steps when DRAW DISTANCE is DYNAMIC, smoothed frame time over 33 ms for 0.5 s, S1 saturated, no 100 ms hitch; a fill-bound frame hidden as idle is a blind spot).

## 3. Open, not started

- **a50, c20 "BSP error" and the Chief missing on b40 / b30:** the heap fix should cure them; unconfirmed until a boot. Serial lines wanted: "Campaign failure:", "Actor model unavailable:", "Player body unavailable (RAM ...".
- **b40 door sounds and the Chief's HUD sounds missing:** unexplained (devfx.bin loads clean on the host).
- **d20 ending:** d20 simulates its Banshees since 2026-10-29 (`VEHICLES = True`, dc-halo-vehicles): `enc7_2` waits for the player in the driver seat of an ending Banshee before `game_won`, `banshee_safety_net` waits on the real volumes (`docs/CAMPAIGN_RUNTIME.md` "d20's ending gates"). Needs the d20 bake (`build_map.py --map d20`); not booted. The two d20 dropships are still not simulated.
- **c10 cutscene:** x50 and extraction are baked scenes, but the camera is a linear lerp (`src/cinematic.c sample_camera`), not OpenCE's quintic observer; c10 conversations are silent (no dialogue stream); 118 MISSING rows in `docs/cutscenes/c10_x50.md`. Plan: P1 easing (also helps a10 / a30), P3 the cheap missing rows, P2 dialogue (disc space). Her order pending.
- **Prison door energy fade** (a50 brig), Warthog 12 wu BSP spot light, probing of scripted effects for scorches, a50_rock_large cross-quad (UV stretch), the 27,152 B persistent heap chunks (unidentified).
- **LANDFALL arena name, parked (cosmetic):** the ARENA row's free-play pick 2 (the real beach, b30a, baked in `firefight_arenas.h`) and pick 6 (`firefight.h` `ff_arenas[FF_ARENA_LANDFALL]`, OUTPOST mission LANDFALL's flat fallback, no BSP of its own) share the display name "LANDFALL"; `level.c:32735`'s own de-dup already drops the flat one from the row whenever a host has the real beach, so the two never actually appear together on one host. If revisited: rename only `ff_arenas[FF_ARENA_LANDFALL].name` and its copies in `menu_draw.c`/`firefight.h` comments (not `opm_arenas[0].name`, the mission's own name, which stays LANDFALL); "DROP ZONE" (from the mission's own briefing line "DROP ZONE IS HOT") is a grounded candidate. Confirmed safe either way: both the saved HIGH SCORES record (`ffr_entry_t`) and `menu_t.ff_arena` store an index, never the name string.
- **Naming (her ruling):** the XFAR cross-section pieces are called **cross-quads** (docs, comments, strings, identifiers: `cross_quads.pak`, loader falls back to the old `xfar_cards.pak` name for one release); "card" now only names the deprecated impostor cards. dc-halo-static does it after the vehicles.
- `convert_models.py` line 193 has an invalid escape sequence warning (`"vehicles\pelican\pelican"`): make it a raw string.
- Map editor still lists card previews (PC only, untouched).

## 4. Restage and rebake before b11 (the lead)

1. **Restage all ten maps and the discs into a fresh folder** (impostor paks are no longer staged; existing staged folders hold old copies, delete nothing), then `stage_discs.py`.
2. **Rebake:** d40 campaign package (objects.bin); the xfar / cross-quad step for a30, a50, b30, b40, c10, c40, d20 (cross-quads for every tree, plant and rock: 61 models, her approval); models for c10 and d20 only if models.json must be clean (the plant near cut is OFF: `PLANT_CUT_ON = False` until she sees it in Blender); anything dc-halo-static names for the rename.
2b. **d20 now has vehicles (Banshees, Ghost, gun turret): run the full `build_map.py --map d20`** (adds vehicles, vehicle-collision, vehfeat, vehicle-audio and rebuilds campaign, models, anims). Vehicle hull files for a30, a50, b30, b40, c40, d20, d40 were already regenerated in assets_build by dc-halo-vehicles; export_vehicles for c40 too; restage all. Lift/elevator colliders (dc-halo-ai, in progress) need doorcoll for b40, c10, c40, d40.
3. a10 last and alone (`build_map.py --map a10`), per LEADAGENT.md section 4.
4. Commit by file list (an integration commit is the precedent), then build the clean b11 from the commit; BUILDS row; check the title screen string has no `-dirty`.

## 5. Her boot checks for b11

- Capture the serial console for a50, c20, b40, b30 and c40 (lines above), and the VERBOSE `DYN`, `ENERGY`, `PHYSDIAG` and `XFAR` rows on a50 facing the lift and facing away from the same spot.
- a50: loads, brig doors and cells, the ending, Keyes lost script not firing early, lift halos, no choppiness.
- c20, d20: load. d40: elevator floor solid. b30 and b40: the Chief appears; b40 sounds. c40: terminals show names, Banshee and Wraith, no vehicle card UPFAILS.
- Warthog halos and horn (LT), corpse fades (walk away 30-60 m), c10 plants (preview of the reduced plant look), crates and marines.

## 6. Rules in force

- Finish rule (LEADAGENT.md section 8): one review agent on haiku, a fixer only for real misses, tests updated and named. No work agents without a reason: her usage limit is tight.
- The lead messages only sessions younger than 3 hours (LEADAGENT.md section 9), unless she names one.
- No commit without her say; no deletes (Recycle Bin after her yes); no drive letters or user paths in committed text.

## 2026-10-30 dc-halo-static: the Chief's body hole (item 1, b30 / b40 Chief missing)

- Changed: `src/level.c` holds a block of the body's build budget (`PLAYER_BODY_HOLE` 1 MiB = `tools/assets/player_body.py PLAYER_BODY_LIMIT`) from the package load on (`campaign_body_placeholder_reserve`, right after the BSP placeholder) and frees it right before `player_body_load` (and on the `done:` exit). Cause by code: `player_body_load` runs after `load_assets`, and its honest largest-block probe declined on a heap split by the BSP, models and small tables although the total was free (the same fragmentation as the d20 BSP failure). No extra RAM: the body takes those bytes anyway. OpenCE has no such step (its heap is a fixed arena); a Dreamcast RAM adaptation, gameplay unchanged.
- Tests run: tests/test_body_placeholder.py (new), test_campaign_integration (harness stubs added), test_ram_ladder, test_player_death, test_actor_death, test_vehicle_draw, test_level_regressions: OK. SH-4 `-fsyntax-only` of level.c, sfx.c, map.c: clean. test_ff_sprites fails on a weapon-holding pin not touched here.
- Unverified: no boot. Wanted serial rows on b30 / b40 / a30: `Player body: RAM ... largest block ...`, no `Player body unavailable`, no `HEAPFRAG body placeholder`. Risk: on a map tight in TOTAL RAM another load_assets allocation may now fail where the body used to; the serial row names it.

## 2026-10-30 (overnight, dc-halo-vehicles) piece 1: a30 torpedo bridge always drawn (lead's `level.c` change, verified)

- Checked: `src/level.c` compiles for the SH-4 (`sh-elf-gcc -fsyntax-only`, the Makefile's KOS flags, exit 0, no warnings). `model_t.bridge_always` is set only inside the `kind == 5` block from the tag path `torpedo_bridge\torpedo_bridge`; `object_reach_rule` answers `max(far_gameplay, 50)` with no fade before the cinema / distant return. In `cinema_mode` the draw loop never distance-culls (`if (!cinema_mode && ...)`), so the bridge draws in a baked scene by being in a visible cluster; in gameplay the reach is the cull distance (`placement_reach`).
- Test: `tests/test_bridge_always.py` (source rules, 3 tests, pass). One haiku review: no real defect. Noted by it and accepted as the ruling's intent: the editor's "Visible up to" and the doorway `MODEL_FAR` rule no longer apply to this model (it hard-cuts at the far clip, no fade).
- Unverified: a boot (the a30 bridge at distance, and in the bridge cutscene).

## 2026-10-30 piece 2a: b40 platform vehicle masks

- `campaign_maps/b40.py` `VEHICLE_BSP_MARGIN = 6.5` (as c40): the four bridge turrets (2.0-2.6 wu outside b40_a1 / a2), a Ghost (6.5 wu outside b40_c1) and a Banshee now also exist in their neighbouring small BSPs. vehicles.bin 26,676 B, vehicle VRAM worst BSP 463 KB (limit 1,024). Test: `tests/test_c40_vehicles.py` `B40VehicleMaskTests`. Re-export done in `assets_build/b40` (`export_vehicles.py --map b40`); restage b40.
- Unverified: boot (turrets visible from inside the small BSPs).

## 2026-10-30 piece 2b: vehicle particles, sounds, lights audit (data, no code change)

- **Lights (OpenCE `attachments_new`, tag data in `assets_build/c40/attachments.json`):** only the Warthog's tag has attachments that resolve to a light (`headlights`, `headlights_light`, `taillights`; ported, `draw_vehicle_lights`). The Ghost's and Wraith's `cockpit light` / `running lights` and the Banshee's `cockpit light`, `wingtip`, `winglight front/back` have a NONE attachment type (`cls` null, no tag), so OpenCE makes no light for them: no gap. The Scorpion, gun turret and dropship have no light attachments.
- **Sounds:** every type's looping attachment is in the vehicle audio tables of the c40 build (`vehicle_audio_report.json`): Banshee engine + contrail, Ghost, Wraith, Warthog engine, gun turret (`c_turret`, 1 track skipped by the baker), dropship; plus the per-type suspension and crash one-shots. The horn blocks list no BSP on c40 (they load for a driven Warthog). No gap found by data; unverified by ear.
- **Particles:** the tag data gives vehicles no particle attachment beyond the death / partial-damage effects (`vehfx.json`: the Wraith death explosion is shared by Ghost and Banshee as in the tags) and the tyre material effects (matfx). Dust and exhaust are not tag attachments. Not audited by running the game.
- **Warthog BSP spot light (`headlights_light`, 12 wu):** NOT implemented. It would need a second light source in the per-vertex BSP lighting (`flashlight_term` and its per-chunk gating are built around the player's single `flash`), a hot SH-4 loop; no way to profile it without a boot. The existing departure stands: the Chief flashlight's automatic switch lights the road ahead from the seated camera. Her call whether to spend a render-loop change on it.
- **Chief seated visible / a30 Chief body:** the player-body load belongs to dc-halo-static; nothing changed here.

## 2026-10-30 overnight, dc-halo-graphics: corpses, cross-quads, holo displays

**Changed (uncommitted, in the tree).**
- Corpses (`src/level.c`, `src/corpse.h`, `src/actor_mover.h`): a body is drawn out to the far plane (`object_reach_rule` returns `far_gameplay`) and its alpha is `corpse_fade_alpha` alone: the veil no longer fades a body by distance (`actor_veil_frame`, `actor_veil_body`). `CORPSE_MAX` 16 -> 20 (19 actor bodies), `AMOVE_CORPSES` 20: four spare slots so a burst of kills fades the oldest instead of taking its slot at once; a body is still taken immediately only when 19 bodies are in their hold or fade (about 4 s). The far key of a body (`frame_far_key`, FF_KEY_BODY) now packs the slot in 5 bits (review finding). Still culled by wall occlusion (character_hidden, her 2026-10-19 ruling) and by the far clip itself.
- Cross-quads (`xfar_load_cross_quads`): `XFAR_VRAM_RESERVE` 256 KB -> 96 KB (a map whose world and models left under 256 KB free lost every 7.4 KB quad: suspected on b30, b40, c10, c40, d20); serial line "XFAR: cross-quad skipped (tag ...): n KB VRAM free" says why. The paks themselves exist and carry the right tags for b30, b40, c10, c40, d20 (checked against models.json); the b10 image predates the extended paks, so a restage is also needed.
- Holo displays (`src/level.c`): an unlit screen whose shader tag path has "holo" draws at `HOLO_SCREEN_GLOW` 1.0 (SCREEN_GLOW 0.58 stays for other screens) and its extra animated layers play without a device (`draw_holo_screen`). OpenCE shader: sotr `levels30\devices\interior tech objects\holo control\shaders\holo control`, blend add, two stage combiners (map 2 readout x map 1 alpha, then x constant colour 0 + map 1 face x map 0 band), band slides in u (b out), readout in v (a out).

**Tests.** `tests/corpse_test.c`, `test_corpse_reach.py` (+2), `test_actor_mover.py`, `test_frame_far.py`, `test_lazy_reserve.py`, `test_holo_display.py` (new), `test_texanim.py`; `level.c` syntax/compile for SH-4 -O1 rc 0.

**Unverified.** None booted. Whether a30's holo control model has the band/readout layer rows baked (`texanim` rows in a30 models.json show none for it): if not, a models rebake of the maps with holo controls is needed for the animation, the brightness change works without it. Cross-quads: confirm on b30/b40/c10/c40/d20 serial that "XFAR: n cross-quads" prints.

Review follow-up (haiku): `shader_is_holo` narrowed to "holo control" / "holo panel" / "holo state" without "ring" or "halo" (the rings, halos and Cortana's keep their levels). OPEN, needs a decision and a models rebake: `convert_models.py` (about line 1289-1292) writes texanim layer rows only for device-driven models, and the a30 holo control model has no texanim section at all, so the band and readout layers are NOT in a30's models.pak; the brightness change works without them, the animation needs the baker gate widened for holo shaders (`texanim.layer_rows` / `holo_face_index`). XFAR 96 KB reserve: boot check the VRAM ledger and the UPFAIL count on b30, b40, c10, c40, d20 and a30.

## 2026-10-30 dc-halo-static: b40 opening baked, recordings with a head start (item 2a)

- Changed: `tools/assets/campaign_maps/b40.py` bakes `cutscene_insertion_a` as a non-skippable scene (bsp 3, movie_at cinematic_start, vm switch_bsp / player teleports / wake; `CINEMATIC_WAKE_INLINE = ("pelican_up",)` puts the Pelican and the seated players in the cast) and sets `RECORDING_HEAD_START = {"pelican_up": 270}`. `convert_campaign.py` encodes a recording's head start in the CAMP_VEH_RECORDING value (mode + 4 x ticks), `src/campaign.c` validates it, `src/vehicle.c vehicle_record_head_start` starts the path that far in, `src/level.c` applies it. OpenCE checked from the b40 scripts (events.json / scripts.json): mission_b40 calls cutscene_insertion_a inline with no skip window; it wakes pelican_up at tick 300 (camera insertion_1b 300, sleep 300) and runs to 570 (sleep 150, sleep 60, camera 60, sleep camera_time); pelican_up creates insertion_pelican, teleports it to flag 63, plays recording 19 and seats both players; cutscene_insertion_b waits recording_time, so the remaining 341 of 611 ticks fly in gameplay. Departure: the port's VM waits for the movie, so the woken thread starts after the scene with the path 270 ticks in (OpenCE runs it during the cinematic).
- Baked here (b40 only, campaign, vehicle-paths, campaign-runtime, cinematics, aivox): insertion 19.0 s, 44 events, 7 camera keys, 1 vehicle path; extraction 121.4 s, 181 events, 46 camera keys; cinematics.bin 10,856 B. Not staged.
- Tests run: tests/test_cinematics_flag.py (B40Opening: scene + inline wake, head start = the script's sleeps after the wake, runtime wiring), test_campaign_b40 (skip census 52 -> 43), every test_vehicle* / test_campaign_* (only test_campaign_disc2 RealC10 fails, waiting for the c10 bake), kos-cc -fsyntax-only level.c, vehicle.c, campaign.c: clean.
- Unverified: no boot. Check: the opening plays (insertion, gah, sleepers shots), then the ride from the Pelican's position at the scene's end, drop-off, cinematic_stop; no 'Vehicle: no baked path for recording 19'.

## 2026-10-30 dc-halo-static: c40 ending baked; route harnesses decode the head start

- Changed: `tools/assets/campaign_maps/c40.py`: `cutscene_extraction` is a skippable baked scene (bsp 5, movie_at cinematic_start, vm switch_bsp / player teleports; `extraction_music` inline). OpenCE checked from c40's scripts: `end` runs `(if (cinematic_skip_start) (cutscene_extraction))`, then game_won; the script wakes extraction_music, switches to BSP 5, then cameras and lines. Baked here (c40: campaign, campaign-runtime, cinematics; not staged): extraction 39.5 s, 52 events, 13 camera keys; cinematics.bin 21,512 B with the opening.
- Review fix (head start): tests/{a50_ship,b30_ship,banshee,dropship,pelican,pod}_route_test.c decode CAMP_VEH_RECORDING's mode as value & 3, as level.c.
- Tests run: test_campaign_disc2 (c40 pins: 92 tracks, 17 silent lines, 2 scenes, skip census), test_a50_ships, test_b30_ships, test_banshee, test_dropship, test_pelican_glue, test_pods, test_cinematics_flag: OK.
- Unverified: no boot. Check: c40's end plays the extraction scene with its lines, START skips it, then the chain continues.
