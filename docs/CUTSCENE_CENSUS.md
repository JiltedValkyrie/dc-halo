# Cutscene census: a10 and a30 (2026-10-22)

Every cutscene of the two story maps, ranked by how many players see it and for how long. Facts come from the compiled scripts (`assets_build/<map>/campaign/scripts.json` read with
`inspect_campaign.expression_text`), `cinematics_report.json`, `runtime_audit.json` and the sources named in the last column. OpenCE (`D:/Workspace-Claude/game-decomps/xbox/OpenCE/source`)
is the rule; every difference below is a gap to close or a named Dreamcast departure. Nothing here was booted.

## How OpenCE skips (CONFIRMED, from the scripts and the C sources already traced in the port)

* `(if (cinematic_skip_start) (body))` then `(cinematic_skip_stop)`. The static `cinematic_skip_start` is `(begin (cinematic_skip_start_internal) (game_save_totally_unsafe)
  (sleep_until (not (game_saving)) 1) (not (game_reverted)))`.
* `cinematic_skip_start_internal` opens the window (`cutscene/cinematics.c:163`); accept pressed inside it is `main_skip_cinematic` (`game/player_control.c:1804`,
  `main/main.c:2013`), a revert to the save made at the window's start. The script resumes after the save with `game_reverted` true, so the body is not run, then `cinematic_skip_stop`
  (`cinematics.c:171`) closes the window (`cinematic_can_be_skipped` :201).
* Only scenes that call `cinematic_skip_start` can be skipped. `tutorial_action`, `fast_setup` and `cutscene_bridge` do not (OpenCE has no skip there either).

Port: a10's three movies (`x10`, `x20`, `x30`) are baked in-engine scenes (`cinematics.bin`, `level.c` scene loop) skipped with START. An in-level body is skipped through the
death revert's path (`level.c skip_window` / `skip_saved`, `CAMP_CAMERA_SKIP`, accept = A / Enter / Space) when the map module lists it in `SKIPPABLE_BODIES` (a30: `cutscene_intro`).

## The table

| Rank | Scene (script) | Seen | Length | Baked | OpenCE skip | Port skip | Gaps against OpenCE | Piece |
| ---: | --- | --- | ---: | --- | --- | --- | --- | --- |
| 1 | **a10 x10, the opening** (`mission_a10` -> `x10`; `autumn_glory_1/2`, `bridge`, `hangar_1/2`, `pep_run`, `cryo`, `hangar_cryo`, dressing and flight scripts) | every player, first thing | 223.5 s | movie 0: 1119 events, 65 cameras, 46 actors | yes | yes (START) | simplified actor poses: 8 of 24 `unit_set_seat` without a seat clip, 5 `unit_set_emotion` unplayed, 37 held weapons by the attach rule only; 2 recordings not replayed (`x10_scorpion_1/2` idle), 2 custom animations without root motion, 1 recording teleported mid-play; vehicles: 21 baked paths, no wheel / steering / suspension animation, no engine sound or dust, riders in their idle clip, no collision with hangar scenery; screen effects (b1) | C6, C7 |
| 2 | **a30 opening** (`mission_a30` -> `cutscene_intro`) | every player | about 23 s | in-level camera events | yes | yes (A) | the pilot of `intro_pod` is not made: `objects_attach` x2, `objects_detach`, `custom_animation` x3 (pilot `idle`, `heads_up`, the pod's `vehicle airbrakes-off`) are skipped and logged; the Chief is in the pod only as the first person camera (OpenCE too: the seat is invisible) | C5 |
| 3 | **a10 cryo exit** (`tutorial_action` on Normal, `fast_setup` otherwise) | every player | about 30 s | in-level camera events | no | no | none known; the stand-up / exit clips play (`unit_open`, `unit_exit_vehicle`) | none |
| 4 | **a10 x20, the bridge** (`mission_bridge` -> `cinematic_x20` -> `x20`: `capt_keyes`, `explosion`, `final_words`) and the in-level Keyes handover that follows | every player | 139.5 s movie + about 5 s | movie 1: 244 events, 59 cameras, 8 actors; the handover is NOT | yes (the movie) | yes (START) | `unit_set_emotion` x11 and 1 seat without clip; the camera shake and rumble (`player_effect_*`) were not played in a baked movie (C4 done 2026-10-22); the handover after the movie (`give_weapon` clip, pistol attach `keyes grip`, the pistol sound) was a teleport ("captain staging delegated"): since C2 (2026-10-22) it is scene 3 of cinematics.bin, 6.2 s, not skippable; still not played: the pilot crewman at the chair, Keyes as an AI actor afterwards (`ai_attach_free`) | C4, C2, C6 |
| 5 | **a10 x30, the escape** (`mission_final` -> `x30`: `into_the_breach`, `launch`, `minimum_safe_distance` ... `atmos_int_2`) | every player who finishes a10 | 83.6 s | movie 2: 361 events, 46 cameras, 22 actors | yes | yes (START) | the 35 `player_effect_*` calls (14 rotation, 8 translation, 8 rumble, 3 `_start`, 2 `_stop`) were not played (C4 done 2026-10-22); `unit_open` / `unit_close` x5 of the lifepod door unplayed; screen effects (b1) | C4 |
| 6 | **a30 ending, one of three** (`mission_extraction_cliff/rubble/river` -> `_skip`) | every player who finishes a30 | 14 s (rubble), 20 s (cliff), 25 s (river) | in-level camera events + the baked Pelican path (`recording_play_and_delete`) | yes | yes (A / Enter / Space) since C1 | none known beyond the vehicle motion (C7) | C1 done |
| 7 | **a30 bridge** (`mission_cave` -> `cutscene_bridge`) | every player, mid level | about 25 s | NOT: `SKIPPED_STATICS`, the player stays where he used the control and the `save_cave_bridge` checkpoint is not written | no | n/a | all of it: the fade, the two teleports, the holo showcase (`b30holomapshort` custom animation of the Chief with the `objects_attach` of a held object at `right hand`), 7 `camera_set` shots, the looping sound, `device_set_position` of the bridge, `wake save_cave_bridge` | C3 |
| 8 | **a30 `cutscene_one_rescued_cliff/rubble/river`** | every player, one of three | 8 lines of voice | sound events only | no | n/a | no camera in OpenCE either | none |

Other scripted camera uses (not cutscenes): a10 `title_*` and a30 `cinematic_set_title` show a chapter title on the letterbox; `fade_out_in` is a dead test script ("this should not show up").

## Pieces, in the order they will be done

| Piece | Scene(s) | What | OpenCE trace | Needs |
| --- | --- | --- | --- | --- |
| C1 (done 2026-10-22) | a30 extractions | the three bodies join `SKIPPABLE_BODIES`: the window, the totally unsafe save, the revert test; after a revert the script goes on to `game_won`. Host proof: `tests/pelican_route_test.c test_extraction_skip` (player seated in the flying Pelican at the save, restore, no camera shot or takeoff recording after, `game_won`), `tests/test_ship_presentation.py`, `tests/test_campaign_a30.py`. Boot check below | `a30` scripts above; `cinematics.c:163/:171/:201`, `player_control.c:1804`, `main.c:2013` | host: `test_campaign_conversion`, `campaign_test`, `pelican_route_test` (revert with the player seated) |
| C4 (done 2026-10-22) | x20 (10 calls), x30 (35 calls) | `player_effect_*` in the baked scenes: the camera shake (translation and rotation, `player_effects.c:900-990`) and the rumble, as the in-level script camera already does (`level.c` scripted camera shake) | `player_effects.c` `player_effect_set_max_translation/rotation/rumble`, `_start`, `_stop` | `build_cinematics.py` SHAKE 30 / RUMBLE 31, `cinematic.c` OP_SHAKE / OP_RUMBLE -> `CINEMATIC_PLAYER_EFFECT`, `level.c play_campaign_scene` applies them (the in-level script's own shake in `set_camera` and `rumble.c`), `cinematic_test.c playereffect`, `test_cinematic.py`. Needs `cinematics.bin` rebuilt (`build_cinematics.py`: x20 254 events, x30 396) |
| C2 (done 2026-10-22) | x20 handover | `cinematic_x20` after `(cinematic_skip_stop)` compiled as a scene of its own (a10.py `CINEMATIC_SCENES` row `x20_handover`, option `tail`): the unit's own camera at `chief_basea10` (eye +0.62 wu, fov 1.2217 rad, both from the cyborg bipd tag), Keyes (`keyesa10`) and the pistol (`pistola10`) from the scenario, the `give_weapon` clip baked for the captain graph, Keyes's line, 186 ticks. Locked (not skippable), as OpenCE has it outside the skip window. The `dc_bridge` track plays it right after the teleport (`movie 3`) | `cinematic_x20` (a10 scenario script), `objects.c:1979` (a missing marker is node 0) | host: `tests/test_cutscene_handover.py`, `tests/cinematic_test.c` (4 scenes, scene 3 locked) |
| C3 | a30 bridge | `cutscene_bridge` compiled like `cutscene_intro` | the script above | the Chief's `b30holomapshort` clip, the held object, 5 cameras |
| C5 | a30 opening | the pilot and the pod's airbrake clip | `cutscene_intro` | the pilot's x30 cinematic clips in `anims.pak` (asset budget) |
| C6 | x10, x20 | seat clips, `unit_set_emotion`, held weapons | `units.c` `unit_scripting_set_emotion`, `unit_animation_set_state` | cinematic graph clips |
| C7 | x10, extractions | vehicle wheels, steering, riders' seat clips | `vehicle_physics` and the recorded unit controls | the `DCCV` sidecar, new animation state |

Out of this list (owned elsewhere): the screen filters of `cinematic_screen_effect_*` (b1); x70 of d40 and the credits (66).

## Unbooted

* **C2 (handover).** Finish the bridge movie (or skip it with START), then watch what follows: a white fade in over a second, the view from the Chief's eyes at the bridge, Keyes 0.5 wu in front handing over the pistol with his line (about 6 s), then control. Checks: Keyes faces the Chief and the pistol sits in his right hand until it disappears 1 s into his line; the pilot's chair is there but EMPTY (the crewman is an AI actor, not cast); no input is accepted during the scene (it is a scene, not gameplay); the pistol is in the inventory afterwards (`level.c` gives it after scene 1, before the handover plays: unchanged). The pistol is attached by node 0 because `weapons\pistol\pistol` has no marker `keyes grip` (OpenCE: a missing marker is node 0).

* **C4 (shake and rumble in the movies).** x20: the explosion before `final_words`; x30: the launch and the atmosphere entry. Expect the view to shake and the Jump Pack to rumble while the script's `player_effect_start` ramps, easing off at `player_effect_stop`; nothing left shaking after the movie ends or is skipped with START (the loop clears the effect at exit). OpenCE applies the effect to every non neutral camera (`main.c set_window_camera_values`, `player_effects.c:882-990`), so scripted cutscene cameras shake too. Departure: the shake uses the in-level port's first order axis rotation and a random drawn once per scene tick, not OpenCE's matrix from angles; the ramp runs on the scene clock (held through BSP loads).

* **C1 (extraction skip).** On each of the three a30 endings: press A / Enter / Space once the Pelican has taken off (the window opens at the fade, after `vehicle_load_magic`). Expect: the screen goes to the mission-complete flow at once, no camera shot of the takeoff, no crash on the revert (`vehicle_checkpoint_apply` puts the flying Pelican and the seated Chief back, then `game_won`). Watch the serial log for a restore error and for `game_won` twice. The risk the previous author named (a Pelican in flight restored with the player seated) is exercised on the host only through the campaign VM and the vehicle table, not through `level.c`'s BSP reload.

Everything in this file about the port's playback is from the build reports, the tests and the code. Nothing was seen running; each piece lists its own boot check when it lands.
