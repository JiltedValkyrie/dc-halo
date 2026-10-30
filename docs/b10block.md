# b10 blockers (brief for Codex)

Status 2026-10-29: all sessions stopped by the owner. Nothing committed. Nothing booted. Tests not passing since the break below. Owner decides when the pipeline (apply, shard tests, commit, one numbered image b10) starts.

## 1. Compile break (fix first)

- `src/campaign.h` line 146: stray leading comma, `, CAMP_VQ_HEALTH };` after `CAMP_VQ_GOING,`. Breaks about 160 compile units (every test or tool that includes `vehicle.c` or `campaign.h`).
- Fix: make the enum `CAMP_VQ_GOING, CAMP_VQ_HEALTH };` (one line). Check `src/campaign.c` (about line 300) and `src/level.c` (about line 26156) use the same name.
- Owner: dc-halo-ai (AI gate work, `unit_get_health`). It was told to finish this first, with no test runs and no agents.

## 2. Uncommitted, mixed ownership

161 files are modified in the shared tree (HEAD `ade013e`). Commit by file list only.

- Hunks that mix several sessions' work, owner unknown: `src/campaign.c`, `src/campaign.h`, `tools/assets/campaign_maps/a50.py`, `tools/assets/campaign_maps/b40.py`, `tools/assets/convert_campaign.py`, `docs/CAMPAIGN_RUNTIME.md`. Ask the owner (dc-halo-ai) what is in each before committing.
- Shared files touched by several sessions (split by hunk with -U3, not -U0): `src/level.c`, `src/gameplay.c`, `src/gameplay.h`, `src/fx.c`, `src/fx.h`, `src/menu_draw.c`, `docs/CONTROLS.md`, `docs/GAME_GUIDE.md`, `docs/PERF_NOTES.md`, `tests/fx_test.c`, `tests/gameplay_test.c`.
- Compile the staged blob against a clean `git archive` of HEAD before each commit.

## 3. Sessions with unknown state

- **performance:** status 2026-10-29. `perf_REBASED_on_tree.patch` was NOT written: the rebase agent was stopped by the user before it delivered, and no agent is running. Only an unfinished scratch copy of its work exists in the performance scratch folder; it is not a patch and must not be applied. Nothing from the performance lane is committed.
  - Patch files that exist (each applies clean on HEAD, LF, in this order): `perf_A_collision`, `perf_BCD_controller`, `perf_T_framefar`, `perf_fix_review`, `perf_S1_accessor`, `perf_S1_hands_step`, `perf_S1_hands_fix`; then `perf_P_pickups` and `perf_P_fix`, which were made on the shared tree and need hand merges (P_pickups: its CULLING.md section goes after the Underground bullet; P_fix: one level.c hunk, add `const float lone = lone_far(pl);` before the draw_models cluster cull and use `lone * lone`).
  - Already in the working tree: BCD (an older form of it), `perf_S1_accessor`, `perf_P_pickups`, and propstrees' hands gate (`!dyndist_s1_active(&dd_ctl)` in `draw_hero_detail` and on the `fp_arms_detail` line).
  - Still unapplied: `perf_A_collision` (PHYSDIAG and the single find_hit sweep; clashes with the uncommitted PERF_NOTES and PROFILING appends), `perf_T_framefar` (src/framefar.h, tests/framefar_test.c, the FRAME FAR rewrite), `perf_fix_review`, `perf_S1_hands_step`, `perf_S1_hands_fix`, `perf_P_fix`. Without them the hand step 0 sheds nothing, because nothing feeds `dyndist_s1_shed`.
  - Known conflicts when applying on the working tree: level.c (frame_far_sat block, render_world drift, leaked_cluster vs leaked), CULLING.md, GAME_GUIDE.md and CONTROLS.md context lines edited by other sessions, and CRLF worktree files (normalise to LF or use --ignore-whitespace). Take the patch version over the tree's older performance copy; do not merge both.
- **graphics:** coded in the tree, NOT committed, host tests for the last edits not run (stopped on request). Rumble default 75 %: done (settings.c, menu.c/.h, menu_draw.c, RUMBLE.md, GAME_GUIDE, CONTROLS, settings_test.c, menu_test.c, test_first_start.py). Flashlight sensitivity row: done in code and docs (EFFECTS tab after FLASHLIGHT ON OBJECTS; `video_flashlight_sens` in menu.h/menu.c; HALOCFG byte 325, SETTINGS_SIZE 326, no version step; menu.h/.c, menu_draw.c, settings.c/.h, gallery.h, GAME_GUIDE, CONTROLS, settings_test.c, menu_test.c, video_costs_test.c, test_vehicle_particles.py); level.c side (one static plus one line in `video_apply_options`, read by `flash_sensitivity()`) belongs to propstrees. Settings v40 plus FAR PROPS default ON: coded; one combined commit by file list (CONTROLS.md built by hand), patches in the shared patch folder. Also in the tree: scorch-on-structure (scorch_probe.h, level.c, gameplay.c/.h blast direction, tests) with hunks interleaved with other sessions in gameplay.c and level.c: hunk-split needed. Nothing half-applied.
- **AI gates (dc-halo-ai):** a50 `ai_allegiance_broken` and `unit_get_health`, then b40 `dialog_ext_a_c`, then d20 safety net and `enc7_2`. Status from dc-halo-ai: the stopped gate agent left no patch and no report. Not finished. Its edits are unclear: `tools/assets/campaign_maps/a50.py`, `tools/assets/campaign_maps/b40.py`, `tools/assets/convert_campaign.py`, `src/campaign.c` and `docs/CAMPAIGN_RUNTIME.md` show modified and may hold partial work from that agent. Owner review needed before any commit of those files. No predicate was implemented by dc-halo-ai in this session.
- **campaign.h fix (dc-halo-ai):** done. `src/campaign.h` line 146 now reads `CAMP_VQ_GOING, CAMP_VQ_HEALTH };`. SH-4 compile of `src/level.c` since the fix: exit 0, empty log.
- Phase 1 reviewed and accepted by the lead, nothing to discard, patch files not to be re-applied.
- **enemies (dc-halo-enemies):** two pieces, both finished, reviewed, nothing committed, nothing booted. Both are already in the working tree (edited in place) and also exist as patch files in the shared patches folder, each made against the HEAD of that day.
  - **Hunter fuel rod charge cycle** (`hunter_charge.patch`): Hunters fired about 10 shots a second for a whole burst. Now an actor with a charging single-trigger weapon shoots nothing on the first press, then one shot per cycle of charge + 1 + interval ticks (41 for the Hunter) while the trigger stays down; a blocked line or lost firing decision lets go and restarts the cycle. A 2 s burst gives one shot. Files: `src/ai_fire.h` (`ai_fire_in_t.charge_ticks`, `ai_fire_t.held`, `aif_aim`), `src/gameplay.c` (one line feeding `t->charging_ticks`), `tests/gameplay_test.c`, `tests/test_weapons.py`. No `weapons.bin` change, no version bump. OpenCE basis in the PERF_NOTES entry "Hunter fuel rod: the charge cycle" (`items/weapons.c` rate ramp 3425-3446, `weapon_trigger_begin_firing` 2863-2935, charging 3324-3350, `weapon_trigger_release_charge` 2963-2988). Assumption not verified: the runtime rate ramp equals the exported `rof_accel` (1.0). No overcharge or `charged_time` model.
  - **Corpse fades** (`corpse_fade_all.patch`; it supersedes the older no-clip-only patch, which is recycled): (1) a dead actor with no death clip fades over its 1 s dying time instead of vanishing (`placement_veil` in `src/level.c`); (2) eviction fade: when fewer than 3 of the 15 actor slots are free, the oldest bodies whose clip has ended (not placed, player or hero) start an early 20 tick fade, at most 4 at once (`corpse_pressure` in `src/corpse.c`), and a new kill takes a free slot, then the most faded body, then the old rule. `corpse_fade_factor` holds the alpha math. `CORPSE_MAX` unchanged; `corpse_t` 48 to 56 bytes. Files: `src/corpse.c`, `src/corpse.h`, `src/level.c` (`corpse_never_fades`, `corpse_fade_alpha`, `corpse_tick`, `placement_veil`), `tests/corpse_test.c`, `tests/test_placed_dead.py`, `tests/test_actor_death.py` (harness stubs).
  - **Docs** (`perf_notes_2026_10_29.patch`): my three 2026-10-29 sections of `docs/PERF_NOTES.md` only, split out because both code patches would otherwise clash at the end of that file.
  - **Stack order** on HEAD: `hunter_charge`, `corpse_fade_all`, `perf_notes_2026_10_29`. Checked on a temporary index at the time: each applies alone and all three stack. Recheck with `git apply --check --cached --recount` against the current HEAD before use.
  - **Shared files, split by hunk with -U3:** `src/level.c`, `src/gameplay.c`, `docs/PERF_NOTES.md`. The other sessions' spatter patches duplicate the Hunter hunks (`in.charge_ticks`, `test_actor_charge_is_fed_to_the_fire_model`) and clash at the end of PERF_NOTES: regenerate them against the tree, do not apply both.
  - **Compile state:** `corpse.o`, `level.o`, `gameplay.o` compiled for SH-4 with 0 warnings and the touched host tests passed before the campaign.h break and the later shared edits; rerun both after the tree compiles.

- **3d assets (dc-halo-3d-assets):** status 2026-10-29. Nothing committed, no agents running, no tests run since the last edits except the new data tests (pass).
  - **Crate (wired, reviewed by one haiku agent, no problems):** `import/3d/{a50,b30,b40,c10,c40,d20}/scenery/c_storage/c_storage.obj` and `.mtl` (new, 12 files, six identical copies, 112 triangles from 208, re-cut 2026-10-29 after her review: sealed cut of Halo's mesh, no grey texels, fins welded); `src/level.c` two FIREFIGHT rows (b30, c40) 208 -> 112 (hunk-split, shared file); `tests/outpost_props_test.c`, `tests/firefight_props_live_test.c`, `tests/firefight_props_slide_test.c` (crate rows only, not compiled); `tests/test_prop_models.py` (`HAND_CUT_PROPS` +1); `tests/test_crate_recreate.py` (new); `docs/PROP_REDUCTIONS.md` (table row + "Covenant storage crate" section, shared file with the marine hunks).
  - **Plain marine far arms (approved, wired):** `import/3d/{a30,a50,c10}/characters/marine/marine.obj` and `marine.skin.json` (new, untracked); `tests/test_marine_armored_far.py` sibling `tests/test_marine_far_arms.py` (new); doc paragraph in `docs/PROP_REDUCTIONS.md` and `docs/ASSETS.md`.
  - **marine_armored far arms and six helmet faces (option B, wired):** six modified OBJ copies (`import/3d/characters/marine_armored/` for a10, and `import/3d/{a30,a50,b30,b40,c10}/characters/marine_armored/`); `tests/test_marine_armored_far.py` (new); 314 row and paragraph in `docs/PROP_REDUCTIONS.md`.
  - **Blended-skin tooling:** `tools/assets/import_3d.py` (sidecar, `check_skin_rows`), `tools/assets/convert_models.py` (blended parts never decimated); tests `tests/test_import_3d_blend.py`, `tests/test_convert_models_blend.py`. Patches `blend_import3d_v4` and `decimate_exempt_v2` in the patch folder.
  - **Commit plan (lead commits, by file list, -U3 hunks, compile staged blob first), in this order:** 1 `blend_import3d_v4`; 2 `decimate_exempt_v2`; 3 plain-marine data + its doc paragraph; 4 armored data + 314 row + paragraph; 5 crate files + level.c rows + fixtures + HAND_CUT_PROPS + test + doc section. `docs/PROP_REDUCTIONS.md` and `docs/ASSETS.md` hold several of these in one hunk each: split by hand.
  - **Rebake I need:** marine (a30, a50, c10) and marine_armored (a10, a30, a50, b30, b40, c10): `convert_models` (character tiers, blob grows about 4.9 KB per armored tier), impostors, models stage; crate: models for a50, b30, b40, c10, c40, d20, impostors, b30 FIREFIGHT restage.
  - **Open:** armored helmet shells unchanged by choice; boot check of the seated Warthog crew far arms and the crate look.

## 4. Build prerequisites (not started)

- Restage a30 arenas (`assets_build/disc/a30/arenas.bin` is stale; `test_a10_arenas_staged` fails until restaged). Needed for the contract 3 pit seal.
- Rebake models for a50, b30, b40, c10, c40, d20 (crate, `c_storage` 112 tris), plus impostors and the b30 FIREFIGHT restage.
- Rebake a30 and c10 (bridge additive fix).
- Rebake all maps for `weapons.bin` v11 (spatter and needler data). Rebake a50 doors (`doorcoll`/`doorfeat`; c20 mainshaft excluded).
- Rebake for the H2 horn needs `shared.map` under `export/h2/maps`. Without it, no horn; the build still works.
- Check the `-O2` internal compiler error in `stuck_list_near` against the real build log (b9 flags); HEAD hits it too.

## 5. Not compiled since last edits

- `src/level.c` SH-4 compile: rerun after the campaign.h fix. The contract 3 pit code (`src/outpost_pit.h`, `firefight_pit_tick`) is not compiled yet.
- Host tests: none passing since the break. Test run is blocked on section 1 and on owner go-ahead.

## 6. Decisions still open (owner)

- a50 `game_lost_script` and other AI gates: implement per OpenCE, or per-map skip values (each a departure).
- Pit kill on contract 3: implemented (kills any enemy in the river pocket). Owner ruling already given; confirm once compiled.
- Dynamic LOD first-person hands detail: owner ruling is "drop under dynamic LOD only". Implemented; confirm on boot.
- Enemy boot checks (not blockers for commit): a Hunter fight (one slow shot per 2 s burst, first shot about 1.4 s after it starts aiming, no instant death); kill many enemies in one fight (bodies fade out, none pops while the pool is under pressure; a hero or placed body stays); kill a model with no death animation (it fades, does not vanish).
- Boot checks (not blockers for commit): a50 brig doors open/closed, c10 and d40 bashed doors, b40 giant door, c20 mainshaft walkable, b40 bugs from the boot list (`docs/plans/TODO_BOOT_2026_10_29.md`).

## 7. Stale or stuck

- dc-halo-6d: a50 ending cutscene. DONE, reviewed, fixed; not committed, not booted. Report (the earlier silence was a missed hand-off, not a block):
  - Cause: `a50.py` skipped `cutscene_extraction` (SKIPPED_STATICS), so `game_win_script` showed only a wall and went straight to `game_won`. Second bug: the skipped `unit_get_health` read 0, so `game_lost_script` (woken by `mission_prison`) fired its lost sequence at once.
  - Fix: the extraction is a baked, skippable scene (CINEMATIC_SCENES, SKIPPABLE_BODIES, vm switch_bsp + object_teleport; OpenCE cinematics.c:163/:171). `SKIP_VALUES = {"unit_get_health": 1.0}` makes the lost script wait (OpenCE hs/hs.c:7333, unit_scripting_commands.c:171). `build_map.py` now runs the campaign and cinematics steps before aivox so the scene's audio tags are built.
  - Patch: `a50_ending.patch` in the patches folder, a diff vs HEAD with only our hunks (`a50.py`, `tests/test_campaign_a50.py`, `build_map.py`, FEATURE_GAPS a50 rows, one CAMPAIGN_RUNTIME hunk). Apply `easywins_ai_ops` first, or the a50 census test reads 131 instead of 130.
  - Tests: `tests/test_campaign_a50.py` (25 tests OK); 192 related tests no failures; full suite not run.
  - Open for owner: rebuild a50 (cinematics.bin not built yet); the step reorder also changes a30, c10, c40, d40, confirm; boot check of the shots, marines and Pelican; `tools/mapeditor/formats.py` `EDITOR_SCENES = SCENES[:3]` will name a50's scene "x10".

## Order for Codex

1. Fix campaign.h line 146. Compile the tree.
2. Ask the owners of section 2 and 3 for their hunks. Do not commit mixed files blind.
3. Run the sharded tests only after the owner says go.
4. Pipeline (apply, tests, commit, image b10) only after the owner says go.

## Section: CUTSCENE DETAIL + draw distance (this session)

- Open work, uncommitted, not compiled, not tested, no image: Balanced and Fidelity DRAW DISTANCE 90%; new CUTSCENE DETAIL row on the OBJECTS tab (Performance and Balanced Medium, Fidelity High, Xtreme Super high); Balanced gameplay characters use Halo's low models (OBJECT DETAIL still reads Medium).
- Files edited: src/gallery.h, src/level.c, src/menu.c, src/menu.h, src/menu_draw.c, src/settings.c, src/video_costs.c, docs/GAME_GUIDE.md.
- Settings: CUTSCENE DETAIL is byte 323 bits 5-7 (value + 1), no version step; old saves migrate in settings_unpack.
- Blocked: SH-4 compile check not done. Tests that assert Balanced 40% or the old row list will fail: tests/menu_test.c, tests/settings_test.c, tests/menu_layout_test.c, tests/video_costs_test.c. docs/PERF_NOTES.md still says 40%.
- Mixed-file warning: level.c, menu.c, menu.h, settings.c hold only my hunks for this work; the owner of other hunks in those files must split them. I do not commit.

## Section: DOOR COLLISION (all maps, dc-halo session "doors")

- State 2026-10-29: DONE and reviewed, NOT committed, NOT rebaked, NOT booted. Final patch: `a50_door_collision_r3.patch` in the patches folder, a diff vs HEAD (apply with `git apply -p0`, checked clean on a HEAD export). It holds all the door work; it replaces `a50_door_collision.patch` and `a50_door_collision_r2.patch` (both superseded, recycle them).
- Cause: `machine_collides` only baked collision for tag paths under a `\doors\` folder (a10 layout). a50, d20, c20 had an empty `doorcoll.pak`; b40, c10, c40, d40 had only part. So many doors never blocked. The animation was always fine.
- Fix: a machine collides if its path has `\doors\` OR its tag name contains "door" OR the map lists it in `COLLIDING_MACHINES`; a map may exclude one in `NOT_COLLIDING_MACHINES`. Departure (her decision): c20 `door_mainshaft` stays walkable (its clip turns a square plug in place, no passage ever opens). Prison door (a50 brig, no animation graph): the collider is passable exactly when `door_open_hidden` hides the mesh (`open_hidden`, `devices_box_open_passable`, in devices.c and the level.c objects gather).
- Files in the patch: `src/devices.h`, `src/devices.c`, `src/level.c` (3 hunks, shared file: split by hunk), `src/campaign.h` (comment only), `tools/assets/convert_campaign.py` (only `machine_collides` and the alpha_package call; shared file), `tools/assets/convert_door_collision.py`, `tools/assets/campaign_maps/c20.py`, `docs/CAMPAIGN_RUNTIME.md` (items 6 and 8), `docs/plans/doors/SPEC.md`; tests `tests/devices_test.c`, `tests/door_open_walk_test.c`, `tests/test_door_collision.py`, `tests/test_device_controls.py`.
- Rebake list (doorcoll.pak and doorfeat.pak, `convert_door_collision.py`): a50, d20, c20 (were empty), b40, c10, c40, d40 (grow). a10, a30, b30 are byte-identical to what is built. RAM floor of every map stays under the 11.0 MiB ceiling (largest: a10 10.32, c40 10.16, b40 10.11).
- Test state: `test_door_collision` OpenDoorTests fails on the stale built paks until the rebake; it passed on a rebaked mirror (c20 pin removed with the exclusion). `test_device_controls` and `devices_test` passed. level.c is not host-compilable: the three hunks were hand-reviewed only, so the SH-4 compile is still open.
- Boot checks: a50 brig cells and small doors block when closed, open on approach or script, and the prison door can be walked through once open; c10 and d40 bashed doors; b40 giant door; c20 mainshaft walkable; a corner of a door panel at floor level can be slipped through by about 0.13 wu (collision data, known).
- Follow-up, not done: the prison door energy fade (its shader function is driven by position and power; the renderer shows it static). Open question for her later: should the brig cells open visually (the tag has no graph).

## Section: KEYBOARD MENU INPUT + GLOW/FX PLACEMENT (dc-halo-58, status added by the lead on its behalf)

- Keyboard-menu input fix (menu_key_input refactor) and the new Glow/FX placement feature (.pl format bump to 48 bytes per row plus a file-size validation guard): done, compiled and linked for SH-4, tests passing per 58.
- Handed off earlier as two split patches plus exact level.c hunk locations, for review and commit. 58 has no other uncommitted work and is not blocked.
- The 48-byte .pl rows were already pinned by a test fixture fix in commit 10d5bc4.

## Section: BLOOD ON BODY HITS / spatter (dc-halo-a8)

- State 2026-10-29: done and reviewed, NOT committed, NOT booted, no image. Patch: `spatter_only.diff` in the patches folder (18 files), a diff vs HEAD to apply AFTER `hunter_charge.patch`, `corpse_fade_all.patch`, `perf_notes_2026_10_29.patch` (checked clean in that order on a temp index). The working tree already holds all of it: do not apply it to the shared tree.
- What: a round that hits a body sends `GP_EVENT_BODY_IMPACT` (gameplay.c); level.c `body_impact_fx` makes tinted smoke-sprite blood in the PARTICLES ring and one splat in the scorch decal pool (BSP-only ray, two-sided sheets skipped); `draw_decals` draws scorches then blood. The Chief's armour bleeds red (her ruling). Data: weapons.bin v11 spatter block, 12 B rows, 13 body-material columns, static table 2,368 B (was 12,416).
- Files: src/gameplay.c, src/gameplay.h, src/level.c (shared: blood hunks only), src/fx.c, src/fx.h, src/weapon.c, src/weapon.h, tools/assets/export_weapons.py, tests/fx_test.c, tests/gameplay_test.c, tests/test_weapons.py, tests/weapon_test.c, tests/test_impact_fx.py, tests/test_actor_kinds.py, tests/test_zoom_sound.py, docs/GAME_GUIDE.md, docs/CONTROLS.md, docs/PERF_NOTES.md.
- Tree / tests: host C tests (gameplay v10 + v11, fx, weapon_test v10 + v11) and the SH-4 compile (level.c at -O1: the -O2 GCC ICE in `stuck_list_near` is at HEAD too) pass on HEAD + the stack. Python touched modules: 2 errors in test_actor_kinds from another session's unfinished src/campaign.h edit (`CAMP_VQ_HEALTH` undeclared, campaign.h:146): spatter does not touch campaign.h; those tests pass once that edit compiles.
- Needed before blood shows in game: rebuild every map's weapons.bin to v11 (a v10 file loads with no blood). Doc conflicts after spatter lands (rebase them): fog_edge_ramp.diff, needle_ce_shape.patch (GAME_GUIDE), settings_v40_*_vs_HEAD.diff (CONTROLS), scorch_structure_only_perf_notes.diff (PERF_NOTES end).

## Section: CULLING, WARTHOG LIGHTS + HORN, HANDS GATE, FLASHLIGHT (dc-halo-propstrees)

- State 2026-10-29: all done and reviewed, all already in the working tree (edited in place), NOT committed, NOT booted. Do not re-apply any propstrees patch; commit by hunk (-U3) and compile the staged blob first. Last whole-tree SH-4 compile of `src/level.c`: exit 0, empty log. Touched host tests passed (cull_leaks 13, visibility 5, vehicle_lights 11, flashlight 3, warthog_horn 20, vehicle_audio 42, object_detail_runtime 5, frame_far 8, dyndist 6); `test_hud` once showed 5 errors and passed 19 of 19 on a rerun, the first run's errors were not captured.
- **Culling (a50 ship section):** F1 `walk_skipped[]` (portal-walk overrun no longer turns rect culling off for the frame; refused clusters get the full screen), F3 last home cluster for the gameplay camera only, A3 degenerate portals walked full screen. F2 was reverted to the old rule (leaked props skip both tests) because the narrower rule could make props pop at doors. F4 not done on purpose: 264 of about 11.3k placement/BSP pairs have no cluster (b40 89, c40 77, a50 18), dropping them hides real props. The tag 2639 debug print is behind `HALO_CULL_PROBE` (off). Files: `src/level.c`, `docs/CULLING.md`, `docs/PERF_NOTES.md`, tests `test_cull_leaks.py` (new), `test_visibility.py`, `test_level_regressions.py`. The hand cut of the crate belongs to the 3d-assets section above, not here.
- **Warthog lights:** taillights = brake flag, headlights = driver seat power x the flashlight auto switch, one additive glow per marker instance (4 headlight, 2 taillight), no rebake. The 12 wu spot light on the BSP is NOT done. Files: `src/level.c` (`glow_quad`, `vlight_*`, `draw_vehicle_lights`), `docs/VEHICLES.md`, `tests/test_vehicle_lights.py` (new).
- **Horn (Halo 2 horn, Halo: DCE departure):** LT / Z / middle mouse (the ZOOM action), driver only, ignored while fire is held, campaign only (none in FIREFIGHT), no hint line. `in` sound once, then the loop while held, positional, AI does not hear it, loop stops on pause. Files: `src/controls.c/.h`, `src/vehsound.c/.h` (`vehicle_horn_gate`), `src/level.c` (small hooks), `tools/assets/vehicle_audio.py`, `tools/assets/h2map.py`, docs CONTROLS / VEHICLES / AUDIO, tests `controls_test.c`, `vehsound_test.c`, `test_vehicle_audio.py`, `test_warthog_horn.py` (new), `test_vehicle_draw.py`. **Rebake need:** the vehicle-audio bake needs the Halo 2 `shared.map` under `export/h2/maps`; without it there is no horn and the build still works. Not heard; gain and range are guesses. The Halo 2 tag notes are committed on branch `dce-notes` of the Halo 2 decomp clone (commit 1e028a58), not pushed.
- **Hands gate:** the first-person hands' second armour-detail pass is back and is skipped only while `dyndist_s1_active(&dd_ctl)` is true (`draw_viewmodel`, `draw_hero_detail`). `dd_frame` feeds `dyndist_s1_shed(&dd_ctl, 0)`: a placeholder until performance's FRAME FAR ramp step 0 lands, so the hands never drop yet. Player text says only that armour and hands have the grain. Waits on performance: feed the S1 inputs above the `!dd_on` early return in `dd_frame` (today they are not fed unless DRAW DISTANCE is DYNAMIC, and a stale shed could stick across menu switch, pause or a FIREFIGHT load), clear them when frame far is off or the mode is not campaign, then restore the under-load sentence in menu_draw.c, GAME_GUIDE and CONTROLS (the TODO is in the PERF_NOTES hands entry). The hysteresis is `FRAME_FAR_CALM` plus `dyndist_s1_may_recover`; `dyndist_s1_active` keeps no state. The claim that OpenCE applies the detail stage inside its single hands draw rests on a code comment, `render_model` itself was not read.
- **Flashlight sensitivity:** `flashlight_update_scaled` multiplies both auto-switch thresholds (0.12 on, 0.22 off at 100 %) by the sensitivity, clamp 0.25 to 4, non-finite = 1.0, hysteresis kept; the Warthog headlights share the same `flash` switch (pinned, no second threshold). `level.c` uses `flash_sens`, default 1.25 (+25 %). **Getter line, waiting on me, not yet added:** `menu.h` now declares `video_flashlight_sens`, but nothing in `level.c` calls it; the one line `flash_sens = video_flashlight_sens(video);` still has to go into `video_apply_options`, and the stale TODO comment at `flash_sens` updated. Waits on graphics: the row and its settings byte (graphics owns `settings.c` and the menu files), and the flashlight player text for GAME_GUIDE / CONTROLS, which arrives with the row.
- **Patch order / conflicts:** `perf_T_framefar` (two `level.c` hunks, frame_far_sat block and render_world drift) and `perf_fix_review` (needs `framefar.h` from T) must be re-cut against the tree; `perf_BCD_controller` is partly in the tree; the spatter whole-file diff and the earlier culling snapshot diff contain hunks that are already applied (lights, culling), do not apply them; the settings v40 diff conflicts with the horn Zoom row and the hands Armour detail row in CONTROLS.md, rebase those hunks after graphics lands v40. The `-O2` compiler error in `stuck_list_near` was not reproduced in my compiles; check the real build log.

## Section: GRAPHICS (dc-halo-graphics): bridge, fog edge, door decals, scorches, FAR PROPS + settings v40, RUMBLE, FLASHLIGHT SENSITIVITY

State 2026-10-29: everything below is coded in the working tree (edited in place) and NOT committed, NOT booted, NOT SH-4 compiled after the last two edits (rumble 75, flashlight row). Reviews were done by agents for the bridge, fog, decal, scorch and v40 work. Host tests for the last edits (rumble, flashlight row, docs) were NOT run (stopped on request). No agents are running. Nothing is half-applied.

**Patch files** (shared patch folder, diffs against HEAD, hunk-only; do not re-apply the ones marked IN TREE):
- Bridge torpedo shader (`tools/assets/convert_bsp.py` river_flow only for alpha blend; `tests/test_water.py`): `bridge_additive_flow_fix.diff`. IN TREE. Needs the a30 and c10 models/bitmaps re-bake. `tools/verify_build_inputs.py` now lists `convert_bsp.py` for those steps (`verify_build_inputs_convert_bsp.diff`, IN TREE, `tests/test_verify_build_inputs.py`).
- Fog edge ramp (`src/atmofog.c/.h`, `src/level.c` update_fog, `fog_atmo`, `fog_tinted`): `fog_edge_ramp.diff` + `fog_edge_ramp_level.diff`. IN TREE. Tests: `tests/atmofog_test.c`, `tests/test_depth_cues.py`. Docs: CONTROLS, GAME_GUIDE, PERF_NOTES.
- Door decal z-bias (`MODEL_DECAL_Z_BIAS` in `src/env_reflect.h`, `part_z_scale` in `src/level.c`): `door_decal_zbias.diff` + `door_decal_zbias_level.diff`. IN TREE. Test: `tests/test_detail_fade.py`.
- Scorches only on structure (`src/scorch_probe.h`, `fx_scorch_on_structure` in `src/level.c`, fx.h and VEHICLES.md comment lines): `scorch_structure_only_level.diff`, `_new.diff`, `_comments.diff`, `_perf_notes.diff` (needs the 2026-10-29 PERF_NOTES patch first). IN TREE. Blast direction and actor bullets: `scorch_blast_actor_*.diff` (level, gameplay, tests, perf_notes), IN TREE; these files are STALE against the tree (the needle branch moved on), do not re-apply, commit by hunk from the tree. Tests: `tests/scorch_probe_test.c`, `tests/test_scorch_structure.py`, `tests/gameplay_test.c`, `tests/test_needle_pop.py`. gameplay.c and level.c hunks are interleaved with other sessions (needle detach, body impact, blood): hunk-split needed. Open: scripted_effect is not probed; the 25 wu / 4 per frame gates are kept.
- FAR PROPS default ON: `far_props_default_on.diff`. IN TREE. Settings v40: `settings_v40.diff` and `settings_v40_with_farprops_on_vs_HEAD.diff`. IN TREE.

**FAR PROPS + settings v40 = ONE combined commit by file list.** HALOCFG is version 40 (same size, no new byte for it): a v39 or older save loads FAR PROPS ON once, every other option kept, a v39 preset save stays that preset; a v40 save reads its bit. Files: `src/settings.c`, `src/menu.h`, `src/menu.c`, `src/menu_draw.c`, `src/level.c` (two comment hunks only), `docs/GAME_GUIDE.md`, `docs/CONTROLS.md`, `tests/settings_test.c`, `tests/menu_test.c`, `tests/test_far_props.py`, `tests/test_firefight.py`, `tests/test_first_start.py`, `tests/test_frame_pace.py`, `tests/test_vmu_cortana.py`. CONTROLS.md must be built by hand (it carries other sessions' lines: horn row, Draw/Detail distance, blood, needle): take the Far props bullet, the preset row `Far props ON`, the fog sentence and the `HALOCFG is version 40` paragraph from the tree, nothing else of that file. The `needle_ce_shape` patch then needs `--exclude=docs/CONTROLS.md` and its one line placed by hand.

**RUMBLE default 75 %: done.** New profile and RESTORE DEFAULTS give 75 %; a stored value is kept; a save without the rumble bits takes 75 %. No version step (byte 321 bits 5-7). Files: `src/menu.h` (RUMBLE_STRENGTH_DEFAULT 3), `src/menu.c`, `src/menu_draw.c`, `src/settings.c`, `docs/RUMBLE.md`, `docs/GAME_GUIDE.md`, `docs/CONTROLS.md`, `tests/settings_test.c`, `tests/menu_test.c`, `tests/test_first_start.py`. The old default 100 % cannot be told from an untouched default in an existing save, so it is kept.

**FLASHLIGHT SENSITIVITY row: done in code and docs, tests written, not run.** EFFECTS tab, after FLASHLIGHT ON OBJECTS. Steps 50 / 75 / 100 / 125 / 150 / 200 %, default 125 % (index 3), 100 % = OpenCE thresholds 0.12 / 0.22. A plain option: no QUALITY preset sets it, it never makes a preset CUSTOM, RESTORE DEFAULTS resets it. Stored in HALOCFG byte 325 (optional, `SETTINGS_SIZE` is now 326, no version step; a save without the byte, which every v39 and 325 byte v40 save is, takes 125 %). Getter in `src/menu.h` / `src/menu.c`: `float video_flashlight_sens(const video_t *v)` (0.5 .. 2.0) and `video_flash_sens_pct[]`. Files: `src/menu.h`, `src/menu.c`, `src/menu_draw.c`, `src/settings.c`, `src/settings.h`, `src/gallery.h`, `docs/GAME_GUIDE.md`, `docs/CONTROLS.md`, `tests/settings_test.c`, `tests/menu_test.c`, `tests/video_costs_test.c`, `tests/test_vehicle_particles.py` (pins the EFFECTS row list and `SETTINGS_SIZE 326`). Other tests that pin the size or the EFFECTS row list may still need a look when the suite runs.
- **OPEN, propstrees owns it (graphics does not edit level.c for this):** in `src/level.c` add one static float (default 1.25f) and one line in `video_apply_options`: `flash_sens = video_flashlight_sens(video);`, and return it from `flash_sensitivity()` in place of the stub.

**Overlap with the CUTSCENE DETAIL / draw distance session (76).** Both sessions edited `src/settings.c`, `src/menu.c`, `src/menu.h`, `src/menu_draw.c`, `src/video_costs.c`, `src/gallery.h`, `src/level.c`, GAME_GUIDE, CONTROLS and the same test files. Where the hunks collide:
- `src/menu.c` `video_presets[]` rows: 76 changed the preset values (Balanced and Fidelity draw distance 90 %, the cutscene detail column) and graphics added the last FAR PROPS column on the same three lines, so those lines must be merged by hand: keep 76's values and the trailing FAR PROPS value 1 in every row.
- `src/menu.h`: `video_preset_t` typedef (cutscene_detail column and far_props), the `video_t` fields (`far_props`, `flash_sens`, `cutscene_detail`) and the `VROW_*` enum (`VROW_CUTSCENE_DETAIL` on the OBJECTS tab, `VROW_FLASHLIGHT_SENS` on EFFECTS) sit next to each other: separate hunks, apply both.
- `src/settings.c`: 76's CUTSCENE DETAIL byte 323 bits 5-7 migration (near the end of `settings_unpack`) and graphics' FAR PROPS read, RUMBLE default, byte 325 read/write and the `VERSION 40` comment block touch different lines but the same functions; `VERSION` is 40 and only graphics bumped it.
- `src/menu_draw.c` `video_row_text` and `video_chips`: 76 added the CUTSCENE DETAIL row text and chips; graphics added FLASHLIGHT SENSITIVITY text and chips and edited the FAR PROPS and RUMBLE notes.
- `src/video_costs.c`: 76's CUTSCENE DETAIL figures; graphics changed nothing there (the new row has no figure).
- Tests that assert the preset list or the row list (`tests/menu_test.c`, `tests/settings_test.c`, `tests/menu_layout_test.c`, `tests/video_costs_test.c`) carry both sessions' edits.
- Land order that works: 76's CUTSCENE DETAIL and Balanced/Fidelity 90 % first or in the same commit as graphics' FAR PROPS + v40 + RUMBLE + FLASHLIGHT set, split by hunk, then compile `src/menu.c` and `src/settings.c` and run the settings and menu tests before anything else.

## Section: HOLOGRAPHIC DISPLAYS (dc-halo-hologram)

**Status: generator fix A + B done, tests/test_texanim.py green (22 run, 4 skipped), NOT baked (the lead rebakes, phase 5), nothing committed.**

OpenCE trace (rasterizer_xbox_transparent_geometry.c in the OpenCE checkout): `struct shader_transparent_generic_map` :406-423 (a map has no colour function, unlike chicago); every map of the tag is bound and its uv animation evaluated :1975-1995, :2065-2104; the stages combine the maps :2308-2320. Confirmed: all three maps of the holo control draw in OpenCE. NOT traced: the per stage combiner inputs (multiply / mask per stage) - the port ADDS layers instead (DREAMCAST ADAPTATION: one texture per shader, PVR single pass), so the look is brighter than the tag's mask maths.

Cause: the sotr `holo control` shader (map 0 `static blue band vert` u slide, map 1 `holo control` still face, map 2 `holo readout` v slide) drew map 0 only, so the face and readout never showed.

Changes:
- `tools/assets/texanim.py` `layer_rows` (fix A, left by easywins): sotr maps are layers without the colour-function test; test fixture `holo_sotr`.
- `tools/assets/convert_bsp.py`: new `holo_face_index(shader)`, `base_map` uses it (hunk after the reflection rule). `tools/assets/texanim.py` `drawn_map` uses the same helper (parity). Rule: sotr, framebuffer blend add, 2d first map, map 0 animates, map 1 still -> base = map 1.
- `tests/test_texanim.py`: holo test now expects drawn_map (1, False), base_map == face, shader_record None ("drawn map static"), layers = band + readout, alpha blend sotr unchanged.

Maps that change (shader `holo control`, one family): a30 tag 1948, b30 tag 2190, c10 tag 1571, c20 tag 481. EXTENSION (her ruling): the b30 room display + ring shaders 2167, 2170, 2248, 2251, 2252 (`component max`, drawn additive by base_map) take the same rule: `holo_face_index` accepts blend add or component max, `layer_rows` accepts component max for sotr. Real-disc scan: each now has base = still picture (map 1) + the moving band as one layer. Pinned by `test_holo_component_max_face_is_base` (tests/test_texanim.py).

Zone table (read-only scan of every map's reachable sotr shaders; before = base map 0 band, 1 layer if any):

| map | tag | shader | before | after |
|---|---|---|---|---|
| a30 | 1948 | b30 holo control | base band, layers readout | base FACE, layers band + readout |
| b30 | 2190 | holo control | same | same fix |
| c10 | 1571 | holo control (b30 tag) | same | same fix |
| c20 | 481 | holo control (b30 tag) | same | same fix |
| a10, a50, c10, d20, d40 | a50 holo control / blink / readout / map / map b | map 0 is already the face, layers noise + readout | unchanged (layers came with fix A) |
| c20 | 1414/1416/1417 c20 holo control (+blink) | face base | unchanged, layers |
| b30 | 2167, 2170, 2248, 2251, 2252 room display + ring markers / edge | `component max`, band base, picture dropped | base picture + band layer (extension) |
| b30 | 2249 holo ring innards | add, 2 moving maps | readout layer (fix A) |
| b30 | 2172, 2184, 2247 holo beams | add, moving | unchanged |
| b40, c40 | holo rings | decorative | skipped |

Reference from her (a30 basement screenshot): dark panel with cyan line art (the face) as the picture, orange readout blocks and a bright scrolling band on top. That is the fix B result: face base, band + readout added.

Risks: 2 extra layer bitmaps per holo model in the models pak (band + readout, small indexed bitmaps shared across a30/b30/c10/c20 copies, VRAM only while that model is loaded); each layer is one extra additive pass on a small quad model (fill cost low, same path as the bridge deck, level.c extra additive pass). Rule is gated to additive sotr with moving map 0 and still map 1: the zone scan shows only the b30 holo control family hits it.

Needs her call: (1) additive stand-in instead of the tag's multiply / mask maths; (2) DONE by her ruling: b30 room display and ring `component max` extended; (3) cutscene c10/c20 copies share the fix.
