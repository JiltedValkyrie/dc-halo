# Campaign cutscene hookup: status per scene, ranked by effort (Scholar, 2026-11-02; status CODED / OPEN updated 11-03 per Senior)

Her goal: every cutscene and scripted sequence works like OpenCE. Read-only census, no boot. Sources: docs/cutscenes/<map>_<scene>.md summary tables (CONFIRMED / DEPARTURE / HYPOTHESIS / MISSING), docs/archive/campaign/CINEMATIC_AUDIT_<map>.md, GAMEPLAY_CUTSCENES.md, CAMPAIGN_RUNTIME.md census (line 1886), FEATURE_GAPS F11 F33 F151, b3 / b7 logs. OpenCE script = the hs script in the map scenario (OPENCE_SOURCE cutscene/cinematics.c, hs/hs.c); anim tag `cinematics\animations\<map>\<scene>`.

Status: WORKING (rows confirmed, voices heard or a10-b40 stream), SILENT (rows play, no dialogue stream on console: F11, c20 c40 d20 d40; c10 voices staged, boot HEAR), HYPOTHESIS (recordings / custom anims compiled, never seen booted), MISSING (op not in the scene), WRONG (differs from OpenCE on hardware boot). Two shared gaps NOT counted per scene: `unit_set_emotion` MISSING everywhere (faces stay neutral: x10 7 rows, x20 15) and `cinematic_screen_effect_*` MISSING everywhere (Dreamcast departure, b1 owner, PARKED).

## Baked scenes (cinematics.bin)

| # | map | scene (OpenCE script) | len | C / D / H / M | status | gap vs OpenCE | effort |
|---|---|---|---|---|---|---|---|
| 1 | a10 | x10 (`mission_a10` -> `x10`) | 3:43 | 696/42/68/14 | WORKING, her b3 boot | emotion x7 (Keyes, Cortana); render_lights x2; device_machinery gain x2; 4 BSP swaps 3.7-5.4 s black (F58 hold) | S faces (shared), M BSP hold |
| 2 | a10 | x20 + x20_handover (`cinematic_x20`) | 2:26 | 304/15/0/15 | WORKING | emotion x15 (Cortana handover) | S shared |
| 3 | a10 | x30 (`mission_final`) | 1:24 | 366/14/0/5 | WORKING | filters only | 0 |
| 4 | a30 | cutscene_bridge (`mission_cave`) | 0:24 | 42/1 | WORKING | none | 0 |
| 5 | a50 | cutscene_energy_lift (`mission_area5`) | 0:14 | 69/1/1/4 | WORKING | filters | 0 |
| 6 | a50 | cutscene_rescue (`mission_prison`) | 1:46 | 145/7/9/0 | WORKING; 9 recordings (Keyes cell) boot check | none known | 0 |
| 7 | a50 | cutscene_extraction (`game_win_script`) | 0:41 | 77/6/2/1 | WORKING | filter stop | 0 |
| 8 | b30 | cutscene_map (`obj_shafta_goal`) | 0:14 | 40/1 | WORKING | holo pose (GAMEPLAY_CUTSCENES gap 4) | S |
| 9 | b30 | cutscene_ledge (`flavor_cutscene_ledge`) | 0:20 | 43/2/1 | WORKING; rock anim F36 unverified | census says custom_animation / recording / attach / scenery_anim skipped (RUNTIME 1898) vs doc 43 CONFIRMED: reconcile | S |
| 10 | b30 | cutscene_extraction_exit (`obj_shafta_goal`) | 0:51 | 96/6/2/1 | WORKING | vehicle_hover Pelican not compiled | S |
| 11 | b40 | cutscene_insertion (`cutscene_insertion_a/b`) | 0:19 | 41/4/2/2 | WORKING (Pelican head start) | player unit_enter_vehicle x2 not compiled (seat on boot?) | S |
| 12 | b40 | cutscene_extraction (`game_win_script`) | 2:01 | 211/6/2/1 | WORKING | game_won not compiled (win path elsewhere) | 0 |
| 13 | c10 | x50 (`mission_control`) | 5:16 | 598/43/33/20 | WRONG on hardware boot: empty Pelican, marines "shoot each other", Pelican geometry | wake the_horror / control_infection / door_open MISSING (Flood absent); vehicle_hover; set_video x2; 33 HYPOTHESIS recordings; capital-X anim names (X50_4110Mendoza + 7) lookup; Pelican seats + inside tier (F-CINEMA-INSIDE coded) | CODED (F-C10-X50: Flood scripts, seats, anim case), needs bake + boot |
| 14 | c10 | cutscene_extraction (`mission_swamp_b`) | 0:34 | 73/6 | voices staged, boot HEAR ("I am 343 Guilty Spark") | none | 0 |
| 15 | c20 | cutscene_insertion (`mission` -> `cinematic_intro`) | 0:36 | 64/8 | SILENT: F11 CODED (voice rows), needs bake + boot | skip flag in doc fixed 11-02 | S (= F11) |
| 16 | c20 | cutscene_extraction (`cinematic_floor1_door1_opened` / `enc7_10`) | 1:04 | 93/12 | SILENT: F11 CODED (voice rows), needs bake + boot | 12 DEPARTURE = pvs / predict only | S (= F11) |
| 17 | c40 | cutscene_insertion (`mission_c40`) | 3:52 | 466/41/6/9 | SILENT: F11 CODED, bake + boot; 46 voice rows (Cortana's warning, longest talk) | filters; 6 HYPOTHESIS | M (F11 + boot) |
| 18 | c40 | cutscene_extraction (`end`) | 0:40 | 72/2 | SILENT: F11 CODED (voice rows), needs bake + boot | none | S (= F11) |
| 19 | d20 | cutscene_insertion (`mission` -> `cinematic_intro`) | 0:50 | 94/17/0/1 | F11 CODED + WRONG on hardware boot ("opening cutscene broken") | object_pvs_set_object pvs_rifle not compiled (no visual); skip flag fixed 11-02 | CODED (F-D20-BOOT), needs bake + boot |
| 20 | d20 | cutscene_lift (`cinematic_lift`) | 0:08 | 35/4/0/8 | SILENT: F11 CODED (voice rows), needs bake + boot | filters only | S |
| 21 | d20 | cutscene_fall (`cinematic_drop`) | 0:06 | 40/3 | SILENT: F11 CODED (voice rows), needs bake + boot | none | S |
| 22 | d20 | cutscene_captain (`cinematic_captain`) | 0:43 | 76/6/1 | SILENT: F11 CODED, bake + boot (Keyes consumed, 5 voice rows) | none | S |
| 23 | d20 | cutscene_outro (`cinematic_outro`) | 0:15 | 19/0/1/4 | SILENT: F11 CODED; Banshees CODED (Senior triage 11-03: nothing to do), needs bake + boot | vehicle_test_seat_list, vehicle_load_magic banshee2, unit, list_count not compiled (player1 only), no visual gap | 0 |
| 24 | d40 | cutscene_insertion (`mission` -> `cinematic_intro`) | 1:14 | 96/11/2 | SILENT: F11 CODED (voice rows), needs bake + boot | none | S |
| 25 | d40 | cutscene_bridge (`enc2_5` -> `cinematic_bridge`) | 2:06 | 265/33/0/4 | SILENT: F11 CODED, bake + boot; 21 voice rows; bridge display shatter skipped (F151) | filters | M (F11 + shatter) |
| 26 | d40 | cutscene_lose (`cinematic_time_up`) | 0:12 | 25/3/0/4 | SILENT: F11 CODED (voice rows), needs bake + boot | filters | S |
| 27 | d40 | x70 (`endgame_cinematics` -> `cinematic_finale` -> `x70_finale`) | 2:47 | 392/124/2/19 | SILENT: F11 CODED, bake + boot; 124 DEPARTURE (bomber interior camera: keep the 8 parts) | filters; suppress_bsp_object_creation (port draws BSP objects OpenCE creates none) | M |
| 28 | d40 | x70_legendary | 2:47 | 353/95/2/19 | SILENT: F11 CODED, bake + boot; same + Johnson / Elite hug | same as 27 | M (shares 27) |

## In-level scripted sequences (campaign VM, not baked)

| map | sequence (OpenCE script) | status | gap | effort |
|---|---|---|---|---|
| a10 | cryo `tutorial_setup` / `tutorial_action`, titles | WORKING (hardware boots) | filters | 0 |
| a30 | `cutscene_intro` (skippable) | WORKING | pilot attach + 3 custom_animation skipped (census C5) | S |
| a30 | `mission_extraction_{cliff,rubble,river}` + `_skip` + `cutscene_one_rescued_*` | WORKING | 500 -> 480 ticks (gap 5) | 0 |
| a50 | `cutscene_insertion` (locked) | WORKING (Pelican simulated) | projectiles gap 2 | 0 |
| a50 | `game_lost_script` | WRONG: camera_set_dead rejected (gap 1) | death camera | S |
| b30 | `cutscene_insertion` | WORKING; Pelican marines canon fix (F-B30 acceleration overlay) | gap 2 | S |
| b30 | `cutscene_shaftb_goal` | WORKING | gun hidden 180 ticks (gap 3) | S |
| b40 | `pelican`, titles | WORKING | debug path | 0 |
| c10 | `insertion` (Foehammer, V933 loop) | voices staged, boot HEAR | gap 5 ticks | 0 |
| c10 | `ini_crazy_marine`, lift collapse, Dubbo marines, swamp Flood emitter, sentinels | compiled, boot | none | 0 |
| c20 | Spark floor monologue 33 lines (`monitor1_x`, `monitor2_x`, `monitor3_1`); 28 `*_spawner` waves (`ai_spawn_actor` x49) | F11 CODED; Spark guide OPEN (Senior now); her STUCK | free-actor Monitor command lists OPEN (RUNTIME 1672): Spark does not lead | L (`ai_attach_free` + `ai_command_list_by_unit`) |
| c40 | `chapter_c40_1..4`, `e40_a e46_a e50_a e60_a` | WORKING (hardware boot, most of level) | none | 0 |
| d20 | `chapter_d20_1..3`; `enc3_8 enc6_3 enc7_2 section1` triggers | WORKING | none | 0 |
| d40 | `timer_begin`, Warthog run, `trench_pelican_thread` Echo 419 shoot-down | CODED option A (wt-hookup 4152faa, 11-03), waits its bake + boot | options in D40_TRENCH_PELICAN.md; F151 | 0 (bake) |
| d40 | `bridge_1` / `chief_duck` Cortana holo flash | sound only, no sprite | CUTSCENE_CENSUS "Cortana's holo flash" | S |
| all | `unit_set_emotion` faces | CODED (Senior triage 11-03); only a10 gate left (F78/F82 frozen: byte-identical proof before a10 on) | OpenCE units.c:4089 emotion animation overlay | S (a10 gate) |
| all | `cinematic_screen_effect_*` | MISSING everywhere | Dreamcast departure (post pass), b1 owner | PARKED |

## Ranked for Senior (effort x her pain)

1. c10 x50: Flood scripts, Pelican seats, anim name case: CODED (F-C10-X50), needs bake + boot. hardware boot broke here.
2. d20 cutscene_insertion "broken": CODED (F-D20-BOOT), needs bake + boot.
3. F11 disc-2 dialogue streams c20, c40, d20, d40: CODED (voice rows), needs bake + boot; 14 SILENT scenes (rows 15-28) turn WORKING on HEAR.
4. c20 Spark guide (OPEN, Senior now 11-03): `ai_attach_free` + `ai_command_list_by_unit` for the free-actor Monitor (also c10, d40). Her STUCK.
5. d20 outro Banshees: CODED, nothing to do (Senior 11-03). d40 Echo 419 fly-in: CODED option A (4152faa), waits bake + boot.
6. `unit_set_emotion` face overlay: CODED, only a10 gate open (x10 / x20 faces need a10 frozen proof).
7. Small compile gaps: vehicle_hover (b30 exit, x50), b40 player seats, x10 render_lights + machinery gain, b30 ledge census reconcile, a50 camera_set_dead, a30 intro pilot attach.
8. x70 suppress_bsp_object_creation; d40 bridge display shatter.
9. Screen filters: PARKED (departure) unless she asks.

Boot gate for every row: her serial log HEAR line per voice, UPFAIL 0, HEAP after load >= 2 MB on gameplay return.
