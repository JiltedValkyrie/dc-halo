# Campaign presentation handoff

Campaign scenes now render in-engine. No x10/x20/x30 movie capture required.
Source: owned Xbox scenario, extracted camera points, object flags, sound tags.

| Scene | Camera keys | Timeline events | Duration | Peak named actors |
|---|---:|---:|---:|---:|
| x10 opening | 65 | 945 | 225.8 s | 40 |
| x20 bridge | 59 | 236 | 139.5 s | 8 |
| x30 escape | 46 | 265 | 83.6 s | 22 |

Figures from the current `cinematics_report.json`. They do not claim exact Xbox
timing. Normal difficulty speech branch baked for every gameplay difficulty.

## What works

- Original camera cuts/interpolation, BSP changes, object create/destroy, flag teleports, scale changes.
- Original dialogue and background sound references; incidental SFX kept separate.
- Shortest-angle camera interpolation. One cached reciprocal per camera key.
- Selected source custom animation clips are decoded offline and played on
  named actors. Other actors use an available idle loop or static pose.
- Source marker and vehicle seat attachments follow animated parent nodes.
- Recording waits use each scenario recording's declared tick length; source
  `recording_play_and_delete` removes its actor on the following tick. A token
  prevents a late completion from deleting a re-created actor.
- Skip/restart clears actors and queued cinematic events. Campaign caller owns watched/skipped handoff.
- Generic `video_play()` still available for title intro and other preconverted movies. Explicit missing/invalid/I/O/audio results; complete and skipped results separate.

## Recorded biped movement (`tools/assets/recorded_paths.py`, `campaign/cinematic_paths.bin`)

OpenCE plays a recording by feeding a unit its recorded control every tick (`recorded_animations.c` :279 `recorded_animations_update` -> `unit_control`,
`units.c` :11814): throttle, facing / aiming / looking vectors, control flags, animation state. The unit then moves by its own simulation. The port
decodes the 99 a10 recordings exactly (`recorded_animation_playback.c` :371 `recorded_animation_apply_event_stream`, :540-:790 the event appliers,
`recorded_animation_initialize.c` the initial control; all 99 end on the tick their declared length says) and simulates the biped's side offline,
with the rules traced from `units/bipeds.c`:

| Rule | Source | Port |
| --- | --- | --- |
| each tick the facing turns, then the throttle picks the state, then the root motion of the current frame moves the unit, then the clip advances | `biped_update` :4256-4400 | the same order in `simulate_biped` |
| moving: the body turns toward the recorded facing at `moving turning speed` (a10: 300 degrees a second) and snaps on overshoot; standing: a turn clip starts when the facing is further than the stationary turning threshold (90 degrees) away | `biped_update_turning` :3240-3532 | the same, with the tag values read from the `bipd` |
| throttle: |forward| >= |left| picks move-front / back, else move-left / right; under 0.1 it is zero | `biped_update_moving` :3560-3600, `biped_update` :4297 | the same |
| root motion: the clip's frame info (dx forward, dy left per tick in the unit's frame, dyaw for turns) at the current frame | `biped_update_moving` :3640-3760 | the same, on the graph's real frame info; a turn clip rotates the unit by its dyaw |
| a turn clip plays out unless a move is wanted (`unit_animation_state_interruptable` :7965); move and idle clips loop | `units.c` :7965-8056 | the same |
| control flag bit 9 (force alert) puts the unit in the alert seat: the walking clips (0.7 wu in 31 frames) rather than the stand seat's run (1.5 wu in 20) | `unit_update_animation` :10190 | the seat follows the flag |

Held weapons (2026-10-21, x10 marines had no guns and a pistol pose). OpenCE: `unit_new` (`units.c` :2633) calls `unit_add_initial_weapons` (:2457), which makes every
weapon in the bipd tag's `initial weapons` and `unit_add_weapon_to_inventory` (:8414) keeps it when the stand seat has a weapon class for its label
(`unit_set_or_test_seat_and_weapon_label` :8151, the last matching class wins); `unit_ready_desired_weapon` (:7639) holds it at that class's hand marker, and the
clip family is the weapon label `unit_get_current_weapon_label` (:10163: `unarmed` without a weapon). In the a10 tags `marine_armored` (Johnson, the
hangar marines, the x10 runners) holds the assault rifle (class `rifle`, hand marker `right hand`), `marine_armored_unarmed` and `cyborg_unarmed` nothing.
The port: `build_cinematics.py attach_held_weapons` makes the weapon an actor (object index `0x8000 +` the holder's, `CINEMATIC_HELD_BASE`) right after the holder's
CREATE, attached to the hand marker like `objects_attach` (37 in x10), `cinematic.c` destroys it with him, `level.c cinematic_stance_idle` stands him in the
class of that weapon (anims.pak DCWC) and the baked walks use the same class. Difference: the weapon is a mesh actor with no card; a marine drawn as a card keeps the
baked pistol pose. HYPOTHESIS, not traced: why the pistol pose showed only while Johnson spoke.

Differences and hypotheses, none of them hidden: (the clip family was `pistol` for every biped before the entry above), a unit that is not in its seat's idle at the start of a recording is taken to be; OpenCE blends the pose over 6 ticks at a state
change (`unit_animation_compute_interpolation_frame_count` :10027), the cutscene does not; the height stays (no ground following, no collision, no physics
pill); aiming and looking vectors (the head and torso follow them) are not applied. The path is baked relative to the unit's pose when the recording
starts and chained when a unit has two recordings in a row (`x10_crew_walk_2_start` / `_finish`). It reaches the cutscene as an `OP_PATH` event (op 19)
after the `OP_RECORDING` mark; `cinematic.c update_paths` interpolates the baked samples and hands the clip name and frame to `level.c`, which draws the unit's own
clip from its graph. 47 plays are replayed (every biped in x10; Keyes' four bridge recordings since 2026-10-19, whose graph has only `%N` permutations of the idle names; WP6 added 11: the hangar marines `hangar_marine_1` / `_3`
(613 and 637 ticks) and Johnson's 685 tick `johnson_pep_5a`, which the old 600 tick cap dropped (now 1024, `CINE_PATH_TICKS`; their extent is a few wu, so the 32 wu limit of the
sample format was not reached), and the eight marines of `tank_run_1` / `tank_run_2`, which were never compiled); the cards of distant crew move along their path but keep their baked pose.

## Recorded vehicle movement (WP6, 2026-10-19: `tools/assets/cinematic_vehicles.py`, `campaign/cinematic_vpaths.bin`)

Caveman summary. A recording on a vehicle has no position either: it is controls, and the vehicle's own physics makes the path. The hangar of x10 plays five
Warthog runs, three Pelicans and a Scorpion that way (and the space bombers of the opening), and until WP6 none of them moved: `x10_hog_*`, `x10_tankpel` and
`tank_run_*` were `wake`d scripts the compiler only counted. The compiler now runs those scripts inline from their wake tick, bakes every vehicle recording through
the vehicle's physics on the PC, and the cutscene plays the 6-DoF pose.

OpenCE evidence (every line read for this change; CONFIRMED unless marked):

| What | Source | Establishes |
| --- | --- | --- |
| a recording is controls | `cutscene/recorded_animations.c` `recorded_animation_play_internal` :663-:757, `recorded_animations_update` :279-:381; `units/units.c` `unit_control` :11739 | a thread feeds `throttle`, `desired_facing_vector`, `control_flags` to the unit once per tick, `ticks_left` counts down, the unit is made actively controlled and possessed (:747-:754); nothing sets a position. At the end: `unit_set_possessed(FALSE)`, `hs_object_destroy` for `play_and_delete`, `vehicle_hover(TRUE)` for `play_and_hover` (:362-:381) |
| the driver does not override it | `units/units.c` `unit_update` :5546 | a driver's throttle and facing are copied into the vehicle only when the vehicle is NOT possessed by a recording; so `recording_play @x10_warthog_N` drives the hog although `hog_N_driver` is seated |
| seat power | `units/units.c` :6058-:6100 | `seat_power[0]` ramps up while a driver is seated or the unit is actively controlled (the Warthog and Scorpion powerup time is 1 s, the Pelican's 0) |
| vehicle rules | `units/vehicles.c` `vehicle_update` :2449 | steering angle from the desired facing :2488-:2497; speed seeks the throttle through (max forward, max reverse, acceleration, deceleration) :2565-:2582; a jeep's `turn` is a position seek :2584-:2601, a TANK's `turn` is a speed seek toward `PIN(steering angle * 2/pi) * maximum forward speed` with delta 2 :2602-:2617; the at-rest bit is cleared by the definition's wake flags :2620-:2630; dispatch by vehicle type :2644-:2667 |
| the physics | `update_human_jeep_physics` :2065, `update_human_tank_physics` :1877 (treads left = speed - turn, right = turn + speed, no steering rotation), `update_human_plane_physics` :1492; `physics/physics.c` `physics_update_new` / `_old` as in the vehicles SPEC D7 and P-C1 appendix | the Warthog and Scorpion (physics radius <= 0) run the mass point solver, the Pelican and the fighter bomber (radius 4) the old magic force and torque solver |
| the teleport | `hs/hs_library_external.c` `hs_object_orient` :941-:1032, `objects/objects.c` `object_reset` :1192, `object_set_position` :3375 | `forward = euler(flag facing)`, `up = cross(normalise(fj, -fi, 0), forward)`; both velocities are zeroed and the at-rest bit is cleared; the vehicle's own speeds are reset (`vehicle_reset`). `object.position` is the CENTRE OF MASS: the node matrices are `translation(position) * rotation * translation(-center_of_mass)` (`objects.c` :2690-:2720), so a flag is where the centre of mass starts and the model origin starts `R * center_of_mass` away |
| seating | `units/units.c` `vehicle_scripting_load_magic` :5329 -> `unit_enter_seat` :3050 | the unit takes the first free seat whose label matches and is attached to the seat marker |

Differences and hypotheses (constraint, smallest adaptation, what remains different):

1. **Offline bake instead of runtime physics.** Constraint: CPU (an awake Warthog costs up to 34 traces a tick, a Pelican 19, on a ~16 fps baseline) and determinism, as for the a30 ships. Adaptation: the same physics run once on the PC, the pose stored per tick (below). Remains different: nothing can push a cutscene vehicle off its course.
2. **Planes** (`pelican_astral`, `fighterbomber`): `recorded_paths.py` `simulate_plane`, the P-C1 port of `update_human_plane_physics` + `physics_update_old`, float64, ground contact through the real collision BSP of the shot (`x10hangar.dcc`; `a10_space.dcc` for the bombers, where no mass point ever reaches a surface: free flight and ground give the same path to 0.00000 wu). HYPOTHESIS inherited from P-C1: the point-ray ground adapter stands for the feature query. It matters here: with no ground at all `x10_pelican_2` moves by 6.75 wu and `x10_pelican_1` by 1.3 wu / 8 degrees (`x10_pelican_3` 0: it never touches), so the absolute pose of those two flights is the first thing to judge on the dev image.
3. **Warthog:** the runtime solver itself, `src/vehicle.c` (`update_human_jeep_physics` + `physics_update_new`, vehicles SPEC D7), linked unchanged as a host DLL (`tests/vehicle_bake_probe.c`) and fed the recorded controls: the pose is what the in-game Warthog would do. Its Dreamcast adaptations apply (D7: one vertical ground ray per mass point instead of the feature query, one sweep pass instead of four, no vehicle against vehicle contact, no water) and so does the one this bake adds: no collision with the placed scenery of the hangar (racks, oxygen tanks: `objcoll` is not loaded), the runs were recorded through them.
4. **Scorpion** (`scorpion_cinematic`, human tank, 18 mass points, 2 powered): the same mass point solver with the tank's rules above. `src/vehicle.c make_drive` got a tank branch (left/right tread speeds, no steering rotation; `vehicle_type_simulated` still refuses tanks, so the runtime is unchanged) and `tests/vehicle_bake_probe.c tank_tick` carries the tank `turn` speed seek. HYPOTHESIS: the jeep's powered ground friction path (`point_forces`) is the one the tank's powered points use (`physics_compute_new` is shared in OpenCE; the tread-specific counters `left_tread` / `right_tread` are visual and not kept).
5. The fighter bomber is a *human plane* with radius 4, so `fly_straight` (recording 30) needed no third solver. The scale 0.35 the script sets with `object_set_scale` is NOT applied to the physics (HYPOTHESIS: OpenCE physics does not read the object scale; not checked). Bombers teleported while their recording runs (the compiler supports it, see below) do not occur in x10.
6. **Start pose.** A vehicle `object_create`d and `object_teleport`ed to a cutscene flag starts there at rest (`hs_object_orient`); a vehicle that is never teleported (`x10_scorpion_1` / `_2`, recording `scorpion_idle`: all controls zero) is not baked and keeps its scenario placement pose, where OpenCE would raise it by `bounding_radius * 0.5` and let it settle (a drop of about 0.4 wu).
7. **Drawn pose only.** The vehicle is the actor's idle pose moved along the path: no wheel spin, steering or suspension overlays (the vehicle graphs' overlays are gameplay-only), no engine sound, dust or exhaust; the seated riders (`hog_N_driver`, `_passenger`, `_gunner`) follow the seat marker (`cinematic_mount`, as before) and, new, play the seat's idle clip of their own graph (`W-driver unarmed idle`, `W-passenger rifle idle`, `W-gunner fixed idle`: a constant two sample DCRP path, `build_cinematics.py seat_pose`, `units.c unit_enter_seat` :3050); HYPOTHESIS: a rider that the character LOD draws as a card (non speaking marines beyond the near range, `level.c` character LOD rule) shows the card's baked standing idle, whatever the clip says, and the idle is frame 0, not a loop. The bridge chairs (`x10_chair_*`, clip names with `%0` permutations) keep the stand idle as before.
8. Paths are sampled every 2 or 4 ticks (the longest stride that keeps 0.25 wu / 3 degrees against the per-tick pose, DCVP v1) and positions are quantised to 1/128 wu.
9. Chaos: the same sensitivity as the a30 ships. A start 0.05 wu and 0.5 degrees off moves the hangar paths by at most 0.52 wu (0.05 to 0.34 for the Pelicans, the Scorpion and three of the Warthogs), except `x10_warthog_2` (recording 53) 1.01 wu in the middle (0.06 wu at the end).
10. Independent checks that the port is right (not our own output): `x10_hog_2_run` ends 1.9 wu from the flag `x10_hog_3_base` (the designer's loop through the hangar); the Scorpion of `x10_tankpel` ends 2.2 wu beside the Pelican that `x10_pelican_3_drop` brings down 5.7 wu to the floor; the Warthogs never exceed the tag's `maximum forward speed` 0.255 wu/tick and keep their tyres on the floor.

Compiler (`tools/assets/build_cinematics.py`): `wake` of a script starting `x10_crew_`, `x10_hog_`, `x10_tankpel` or `tank_run_` is played inline from its wake tick without advancing the
camera thread (OpenCE `hs_wake` runs it beside the caller); every `recording_play*` on a vehicle emits RECORDING and then `VPATH` (op 22: arg object, aux path number),
with the vehicle's last teleport flag as the start; `recording_play_and_delete` still destroys the vehicle one tick after the last control, a script `sleep (recording_time ...)` then
`object_destroy` on the last control's tick; a vehicle teleported while its recording runs gets a second VPATH baked from the controls that remain (OpenCE keeps the thread);
`vehicle_load_magic` seat labels match case-insensitively (the tag says `W-driver`) and give the rider its seat clip (counters `seated_unit_seat_clip` 7, `seated_unit_without_seat_clip` 8: the bridge chairs). Failures never stop the build: a vehicle whose bake failed holds its pose and
`cinematics_report.json` (`vehicle_paths.errors`, `recordings_not_replayed`, the `recorded_vehicle_*` counters) says so; `--no-vehicle-paths` skips the bake.

File `campaign/cinematic_vpaths.bin` `DCCV` v1 (staged beside `cinematics.bin`; absent is fine and leaves the vehicles holding their pose): magic, version u32 = 1, count u32 (at most 48), then per
path a u32 size and a DCVP v1 blob (vehicles SPEC "DCVP v1") padded to 4 bytes, at most 2048 ticks and 256 KB in all. Header flag bit 1 (`PATH_FLAG_ORIGIN`) says the keys are MODEL ORIGINS (the a30 `vehpaths.bin` keeps centres of mass).
`cinematic.c` validates every blob (magic, version, stride 1..64, ticks, key count == size, flags, finite start, a unit quaternion per key), keeps float positions
(multiples of 1/128 wu, the running sum is exact) and the key quaternions, and samples a tick as `shz_vec3_lerp` of two keys' origins and `shz_quat_nlerp` of their quaternions (the short way), then
yaw = atan2(forward.y, forward.x), pitch = atan2(-forward.z, |forward.xy|), roll = atan2(left.z, up.z): the extraction `level.c cinematic_mount` makes, so `cinematic_models` needs no change (an actor with
`vpath >= 0` keeps its baked height, unlike a biped `path` that follows the floor). `shz_atan2f` alone is 0.01 rad off, so each angle takes one Newton step with `shz_sincosf` (error < 3e-4 rad). Hand-written: the nine products of three rows of the quaternion's matrix. `OP_MOVE` and any new
`OP_RECORDING` end the path; `recording_kill` freezes the pose it had on that tick.

Baked in x10 (stride, bytes, error of the DCVP codec against the per-tick pose, ticks = the recording's declared length):

| Run | Recording | Flag (centre of mass) | Ticks | Stride | Bytes | Codec error |
| --- | --- | --- | ---: | ---: | ---: | --- |
| `x10_pelican_1` (play_and_delete, `hangar_1` +120) | 0 `x10_pelican_1_out` | 68 (-26.8, 1.2, 6.3) | 660 | 4 | 2,356 | 0.032 wu / 0.64 deg |
| `x10_pelican_2` (play_and_delete, +345) | 1 `x10_pelican_2_in` | 75 (5.0, 45.7, 15.7) | 327 | 4 | 1,194 | 0.037 wu / 0.11 deg |
| `x10_pelican_3` (`x10_tankpel`, +220) | 56 `x10_pelican_3_drop` | 157 (-35.3, -14.4, 9.1) | 453 | 4 | 1,628 | 0.006 wu / 0.01 deg |
| `x10_tank_3a` (`x10_tankpel`, +220) | 55 `x10_tank_1_move` | 150 (-26.8, -15.2, 2.0) | 550 | 4 | 1,978 | 0.024 wu / 0.35 deg |
| `x10_warthog_1` (`x10_hog_1`, 3 riders) | 44 `x10_hog_1_run` | 76 (-45.4, 4.1, 1.3) | 760 | 4 | 2,706 | 0.023 wu / 2.31 deg |
| `x10_warthog_2` (`x10_hog_2`, +345) | 50 `x10_hog_2_run` | 145 (-7.8, 5.6, 3.5) | 318 | 2 | 2,272 | 0.009 wu / 0.93 deg |
| `x10_warthog_3` (`x10_hog_3`, +345) | 49 `x10_hog_3_run` | 144 (-56.9, -0.2, 7.0) | 445 | 4 | 1,600 | 0.022 wu / 2.11 deg |
| `x10_warthog_2` (`x10_hog_4`, `hangar_2`) | 53 `x10_hog_4_run` | 148 (-19.7, 9.8, 1.5) | 307 | 4 | 1,124 | 0.030 wu / 1.02 deg |
| `x10_warthog_3` (`x10_hog_5`, `hangar_2`) | 54 `x10_hog_5_run` | 149 (-30.2, 3.0, 1.0) | 258 | 2 | 1,852 | 0.014 wu / 1.00 deg |
| space bombers: 12 plays of `bomber_flight_1` .. `_6` on 9 distinct start flags (the same recording from the same flag shares a path) | 30 `fly_straight` | flags 117..125 | 1073 | 4 | 3,798 each | free flight |

Total 18 paths for 21 plays, 51,000 bytes (`cinematic_vpaths.bin`); `cinematic_paths.bin` 79,772 bytes (was 56,724; 34 biped paths for the 43 plays, plus 3 two sample seat paths); `cinematics.bin` 67,944 bytes, 926 events with the selected cutscene profile (8,192 bound).
The tick numbers are relative to `hangar_1`'s start (the hangar's first CREATE). Resident in RAM while the cutscene file is loaded: 3,594 keys of 20 bytes (float origin + 4 shorts), 72 KB in all, on top of the 79 KB of biped paths (the file is read whole, both are freed by `cinematic_unload`).
Not replayed (`recordings_not_replayed`): `x10_scorpion_1` / `_2` (idle, never teleported). `keyes_x10`'s four bridge recordings play since 2026-10-19 (permutation-aware idle lookup, see "Keyes' walks" below).
What a boot has to judge (nothing here was booted): the Pelicans' approach and departure over the hangar floor (the ground adapter), the Warthog runs passing the lined-up dressing (no object collision), the Scorpion reaching the Pelican, the seated riders' pose, the 43 peak actors of the host playback (the report's static count says 40) in the hangar shots.

## Approximation still visible

Recorded unit control streams of **bipeds** and (WP6) of **vehicles** are replayed (the two sections above): 68 of the 70 plays in x10 (47 biped plays, Keyes' four since 2026-10-19; 21 vehicle plays that share 18 paths baked offline
through the vehicles' own physics). Only the two idle `scorpion_idle` Scorpions (never teleported, so on their scenario placement) hold a pose.
What stays different for the vehicles: no wheel, steering or suspension animation, no engine sound or dust, riders in their idle clip, no collision with the placed hangar scenery,
and the P-C1 ground adapter hypothesis behind the Pelicans (see "Recorded vehicle movement"). Relative cameras use a static actor transform. Some async cosmetic threads and the cinematic screen effects (convolution blur, desaturation filter) remain omitted; the near clip distance and the screen fades are played (2026-10-19, see the section at the end).
Ship flight, lip movement and some interactions remain incomplete.
`cinematics_report.json` records omitted operations and model dependencies by
BSP. The older 30-tick recording wait fallback is removed; selected custom
animation waits use decoded clip lengths.

Source trace: OpenCE `source/cutscene/recorded_animations.c`
`recorded_animation_play_internal` sets `ticks_left` from scenario length,
`recorded_animation_get_time_left` exposes it to scripts, and
`recorded_animations_update` deletes a `play_and_delete` unit one update after
its stream finishes. `source/cutscene/recorded_animation_playback.c` decodes
unit controls, not world transform samples. OpenCE
`source/hs/hs_library_external.c` `hs_object_create` retains an existing
object, while `hs_object_create_anew` destroys and recreates it. The compiler
keeps those two lifecycles distinct. OpenCE `source/sound/game_sound.c`
`scripted_sound_new` and `scripted_sound_time` time sound waits from the snd!
longest permutation length in milliseconds, truncated to 30 Hz ticks; the
cinematic and campaign compilers share that extraction. Source
`source/units/units.c` `unit_animation_set_state` selects movement by the
current seat and weapon class. The compact DCN2 graph omits that hierarchy, so
`anim_find_related` finds clips within the idle clip's named family and returns
missing when the family has no matching action.

No spoken subtitle transcript found in extracted a10 scenario/string tags. Scene labels are titles, not subtitles. HUD help strings exist; no invented spoken text added.

Dialogue is converted at 11025 Hz (docs/AUDIO.md). Only one voice stream plus one background stream. Concurrent music/foley replace each other. First loop track supported; alternate/multiple tracks not mixed. ADPCM clips restart decoder at loop boundaries; small scheduling gaps possible. Streamed versions now use the source played mask and skip fractions (DCDL v2); exact source pitch selection and random seed still differ. Real hardware audio timing still needs checking.

## Asset and runtime contract

```text
python tools/assets/build_dialogue.py
python tools/assets/build_cinematics.py
```

Staging puts `audio/dialogue_index.bin` beside the music/dialog/cutscene paks
and `campaign/cinematics.bin` under the a10 disc folder (`/cd/a10`).
`cinematics_report.json` is a PC-only build report and is not staged.
No JSON parsing or full sound loading during gameplay.

Current audio index (DCDL v2): 4,730 clips, 24 background loops, 114,120 bytes.
Current cinematic binary: 69,480 bytes (`cinematics.bin`), plus the sidecars `cinematic_paths.bin` (DCRP, 92,164 bytes) and `cinematic_vpaths.bin` (DCCV, 51,000 bytes).

Hard limits: 8,192 audio entries, 256 loops; two 16 KB/channel streams, 64 KB AICA reservation total. Main RAM includes 64 KB stream callback storage plus KOS stereo separation buffers and compact index. Optional `dialogue_enqueue()` FIFO holds 16 pending lines. Root campaign queue separately owns pause/resume policy.

Cinematics: 8,192 total events, 128 active named actors, 64 pending sound events. Malformed data rejected. Elapsed time is bounded by scene end; the oldest queued cue drops if one frame crosses more than 64 cues. The scene clock holds through every BSP load (the first restarts it before audio, later ones resume it after the switch tick's cues; see "Scene clock across a BSP load" below). Bounds include scene ranges, increasing event times, finite camera data and valid references, and the `OP_NEAR` / `OP_FADE` ranges.

Audio ownership: menu shutdown -> dialogue init -> SFX init. SFX shutdown before dialogue shutdown. Scene exits call `dialogue_stop()` and `dialogue_music_kill()`; ordinary music stop may play source stop tail.

## Validation

Host tests: `test_dialogue.py`, `test_cinematic.py`, `test_video.py`, `test_campaign_integration.py`, `test_cinematic_vehicles.py` (the DCCV container, the baker on the real a10 tags and hangar
collision BSP, the compiled x10 hangar timeline, `cinematic.c` against the python DCVP reader to 1e-3 and every damaged sidecar refused, 22 tests).

- Real C audio loader/callback with fake KOS backend: short clip prefetch, completion clock, busy refusal, 16-line queue, start/loop/stop, repeated shutdown, malformed channel metadata.
- Real C cinematic runtime: shortest-angle interpolation, actor move/scale/destroy, skip/restart; malformed ranges/opcodes/NaN/truncation rejected. Complete extracted x10/x20/x30 event traversal. Observed 49/43/23 audio events.
- Video converter: path-like names rejected; missing source preserves all existing movie outputs.
- Actual `level.c` lifecycle helpers, linked with campaign/combat/device/weapon code: watched opening versus skipped opening yields identical handoff state. Checkpoint restores player, inventory/reload, RNG, doors and script state. Failed handlers retain pending event; successful effects acknowledge once. Graphics/sound output stubbed.

Dreamcast object compilation passed in integrated build. No emulator visual run or real Dreamcast performance measurement from these tests. Timeline traversal alone cannot prove camera composition, animated fidelity or full campaign playability.
# Cortana shader visibility

The source a10 `characters\\cortana\\shaders\\cortana_hair` and
`characters\\cortana\\shaders\\cortana_body` transparent-generic tags use
additive framebuffer blending and end with a `color scale by 4` combiner
stage. OpenCE `source/rasterizer/xbox/rasterizer_xbox_transparent_geometry.c`
renders transparent shader stages and
`source/rasterizer/xbox/rasterizer_xbox.c`
`rasterizer_set_framebuffer_blend_function` selects the source additive blend.
The Dreamcast PVR has no matching programmable combiner; bitmap conversion
bakes the source 4× RGB scale into those two textures, preserving alpha and
using the existing one-pass additive draw. Teeth have no 4× source stage and
stay unchanged. The body shader also combines noise and particle maps, which
remain an acknowledged one-pass approximation for the retail Cortana.

**Halo 2 Cortana code rain (2026-10-20, coded, not booted).** The a10 `cortana_body` shader slides two `particle_stream` maps over her (map 3: uv x5,
v slide period 3 s; map 4: uv x4, period 7 s; stage 0 multiplies them by the body map's alpha) and Halo 2's `plasma_alpha` pass does the same with
`trace_a` / `trace_b` (read from the disc: two animated bitmap transforms, 5x / 3 s and 4x / 10 s). The PVR has no uv transform and no second texture
per polygon, so the Halo 2 model draws a second additive pass (`src/level.c rain_replay`): `draw_part` records the vertex order of its strips, then
slides the uv it already holds (x5, v + t / 3 s) and sends the same strips again under a 128 px `trace_a` tile header. No vertex is transformed
twice; the PVR does the texturing and blending. Cost per frame while she is on screen: one strip walk and one extra copy of her triangles in the
translucent list, 7.5 KB of texture memory. Departures from OpenCE, all Dreamcast limits: one stream, not two; no mask by the body alpha (the
rain also covers her face and skin, dim: gain 0.55); the base texture keeps a faint still copy (weight 0.3, was 0.9). Only OBJECT DETAIL Balanced and
Fidelity draw it (hero_tier), and only on the near mesh; Performance and her far LOD are unchanged.

# Chief visor reflection

Status 2026-10-19: coded and host tested, **not booted**. The user asked for a "visor bump map with correct lighting". There is no bump map: the
visor (`characters\cyborg\shaders\visor`, tag 1392) is a `soso` shader_model with a near black base map (the Chief's `cyborg` diffuse, shared with the
armor), a multipurpose map and a gold cube map reflection, and OpenCE bump maps only level shaders (`senv`). The user chose to implement the OpenCE
reflection (not a PVR bump pass). Only the visor PART of the Chief mesh is exempt from the 1200 triangle budget (`FULL_DETAIL_MODELS` and `convert_models.py` `full_visor`: visor 104 triangles / 69 vertices at super high instead
of its 60 share; it is one part on node 12 `bip01 head` and absent from the far mesh, so the far mesh draws no reflection). The armor stays in the budget: converting the whole Chief
undecimated first (2176 triangles instead of 1379 in a30) would have spent about 2023 of the seated Chief's triangles in the a30 Warthog driving scene and broken the
`test_vehicle_draw` triangle gate (3000 triangles, 75% of the object vertices). With the visor exemption the Chief is 1423 triangles (measured on the real tags, budget 1200 as `main()` sets it),
so the gate reads 558 + 1423 + 816 = 2797 (8391 of 12000 object vertices, 70%) once a30 is rebuilt. Review follow-up 2026-10-19.

**Upgrade 2026-10-19 (coded, host tested, not booted; every map's bitmaps.pak and models.pak must be rebuilt):** the user approved four upgrades, now in the code with the
evidence below ("Upgrade 2026-10-19"). (1) The visor part is TESSELLATED offline (4x and 16x triangles, masks fitted again per new vertex): whole pass rms against OpenCE's per
pixel result 10.4 -> 4.9 -> 3.2. (2) The armor has the same reflection (`ENV_SPECS`, the Chief's own model only), at the full quality level only: whole pass rms 12.1, against 22.0 for a
constant mask. (3) The sphere map keeps 128 px but gets its MIP CHAIN (43,696 B); a 256 px map was measured and is NOT worth its 174,768 B (rms 3.13 against 3.18, see "Why not 256 px"), and
the pole fade is narrowed per mesh instead of a second pole-flipped map (two maps: 8 to 12% better, a second texture and a per triangle texture switch). (4) The quality rides on
OBJECT DETAIL (`impostor_detail_t.env_level`, `src/env_levels.h`): Performance = base visor, Balanced = visor 4x, Fidelity and every cutscene = visor 16x + armor; a seated gameplay
driver never gets the armor. Old paks keep working (no table / no alternatives / plain 128 px map: the old look).

## What OpenCE does (CONFIRMED from source)

| Step | Source | What it establishes |
|---|---|---|
| soso branch, reflection fraction | `source/rasterizer/xbox/rasterizer_xbox_models.c:1736-1761` | `camera_distance` = (model centroid - camera) . camera forward; `reflection_cutoff_distance == 0` gives fraction 1 (the visor: cutoff and falloff are both 0) |
| tint constants | `rasterizer_xbox_models.c:2082-2127` | perpendicular rgb = shader tint x `lighting.reflection_tint.rgb`, alpha = fraction x brightness x `lighting.reflection_tint.alpha`; same for parallel; `c[-81]` = perpendicular - parallel, `c[-80]` = parallel. `rasterizer_model_ambient_reflection_tint` (hs `rasterizer_model_ambient_reflection_tint`) would replace both by a flat tint (:2155-2175); a10 and x10 scripts do not call it |
| vertex program | `rasterizer_xbox_vertex_shaders_data.inc`, program 9 at byte offset 0x918 (45 instructions; programs are one header dword `count << 16 \| 0x2078`, `count` x 4 dwords, one pad dword), decoded with `port/linux/src/nv2a_vsh.c` (a throwaway harness around `nv2a_vertex_shader_to_glsl`) | world position and world normal through the node matrices; `E = c[-92].xyz - position` (camera, w = 2.0, `rasterizer_xbox.c:2806-2810`); `oT3 = R = 2 (N.E) N - E` in WORLD space, not normalised; `cos = dot(N, E/|E|)`; `oD1 = cos * (perp - para) + para` (rgb and alpha), clamped by the rasteriser. Programs 10 (point lights) and 17 (planar fog), which `_rasterizer_model_draw` picks instead near point lights or in planar fog (:2030-2062), also write `oT3` and `oD1` (not traced further: HYPOTHESIS that they are the same maths) |
| pixel shader | `rasterizer_xbox_models.c:729-1064` `set_environment_shader_pixel_shader`, called for a soso at :2319 | texture modes 2D, 2D, 2D, CUBEMAP. Stage 0 dots the multipurpose map with `0x00FF0000` (red, the reflection mask) into R1 and with `0x0000FF00` (green, self illumination) into R0. Stage 2 alpha: `R1.a = R1.b * V1.alpha`. Stage 4: `T3 = cube(oT3) * V1.rgb`. Stage 7: `colour = base * detail * V0 + T3 * R1.a`. So the reflection added to the lit base is **cube(R) x V1.rgb x (RED x V1.alpha)**. (An earlier note guessed the weight also takes V1.alpha: confirmed.) |
| default lighting tint | `source/objects/object_lights.c:469-482`, :2347-2353 | `default_object_lighting.reflection_tint_color` = { alpha 0.5, 1, 1, 1 }; with lightmap samples alpha = clamp(1.5 x lightmap brightness + 0.25), rgb = clamp(3 x diffuse + 0.5) x clamp(2 x lightmap + 0.25) |
| cube data layout | `source/cache/xbox_texture_cache.c`, `port/linux/src/xbox_textures.c:205-210, 760-766` | native Xbox texture memory: face major, D3D face order **+X -X +Y -Y +Z -Z**, mip chain per face, each face padded to `D3DTEXTURE_CUBEFACE_ALIGNMENT` 128 bytes (64x64 DXT1, 7 levels = 2744 B -> 2816; 6 faces = 16896 B = the tag's `pixel data size`) |
| cube lookup | `port/linux/src/nv2a_psh.c:391` `_mode_cubemap` | `texture(samplerCube, xT3.xyz)`: the raw `oT3`, the standard cube table (OpenGL 4.6 table 8.19 = Direct3D), no flip, no normalisation |

Visor shader values (a10 tag 1392): perpendicular brightness 1, tint (1, 1, 1); parallel brightness 1, tint (0.447, 0.439, 0.561); falloff and cutoff 0; cube
`characters\cyborg\bitmaps\cubemap mirror surface` (tag 222, 64x64 DXT1, gold). **Direction of the fresnel term:** `cos = 1` (the visor facing the camera) gives the
*perpendicular* values (brightest, white tint), grazing angles give the *parallel* ones (0.447 of it, bluer). So the visor is brightest face on and dims toward the
silhouette. (A task note said "brighter toward grazing angles"; the shader data says the opposite and the port follows the data.)

The `soso` armor shader (`characters\cyborg\shaders\armor`, tag 1390) has the same recipe: cube `characters\cyborg\bitmaps\cyborg reflection armor` (tag 43, 64x64 DXT1 like the visor's,
mean colour 0.56 / 0.61 / 0.54), multipurpose map tag 1391 (512x512; RED mean 44.5, 58% of the texels under 30, 2.3% over 200: a sparse mask), perpendicular and parallel brightness 1 and tint
(1, 1, 1) (`halotags`, read from the tag), falloff and cutoff 0. So the fresnel term is flat and the reflection is `cube(R) x 0.5 x RED` at every angle (0.5 = the default lighting tint, the same
HYPOTHESIS as the visor). Its detail map (tag 62, `detail corroded metal light`, scale 10) is masked by the reflection mask (`detail mask`), which the port's detail pass already refuses
(`detail_entry` reason "mask", docs/DETAIL_MAPS.md), so the armor's diffuse stays exactly as it was: the reflection is only the additive term (colour = base x detail x lit + cube x V1 x RED, of which
the port had base x lit). The first version left it out because its weight is a per pixel mask over a torso; the upgrade adds it as the same additive per vertex pass (below).

## What the port does

* `tools/assets/env_reflect.py` (numpy, host only; `python tools/assets/env_reflect.py report` prints every number below from the real tags, read only).
  * Bakes the 6 cube faces into ONE 2D **sphere map of the world direction**, 128 x 128 RGB565, twiddled, no VQ, since the upgrade WITH the box filtered mip chain
    (8 levels, 43,696 B; 32 KB without it), written by `convert_bitmaps.py` as bitmaps.pak entry (tag 222 the visor's, tag 43 the armor's, data index 0) in place of the old "first face only" conversion,
    for the cube maps named by `ENV_SPECS` only (`ENV_CUBES`; every other cube map converts as before).
  * Mapping, pole -Z (Halo is z up): `u = 0.5 + 0.5 x / sqrt(2 L (L + z))`, `v = 0.5 + 0.5 y / sqrt(2 L (L + z))` for a direction of length `L` (the OpenGL
    `GL_SPHERE_MAP` with the axes turned so +Z is the centre); inverse `d = (2 s.x sqrt(1 - |s|^2), 2 s.y sqrt(1 - |s|^2), 1 - 2 |s|^2)`, `s = 2 (uv - 0.5)`.
    Why: one square texture the bitmap pipeline already handles; seamless everywhere except the single direction -Z (straight down, the darkest face of this cube
    and the rarest reflection of a visor); no per triangle wrap fix up (lat-long needs one) and no per triangle split (dual paraboloid, octahedral); one inverse
    square root per vertex (`|R| = |E|`, which the fresnel term needs anyway).
  * Record: `convert_models.py` writes the env table (below) and, per vertex of an eligible part, the reflection mask in the vertex pad byte.
* `src/env_reflect.h` (host testable, SH4ZAM `shz_vec3_*`, `shz_inv_sqrtf`, `shz_saturatef`, `shz_invf`; the sphere coordinates and the tint lerp are scalar lines, SH4ZAM
  has no equivalent): per vertex `E`, `R = 2 (N.E) N - E`, `cos`, uv, colour `oD1.rgb x (oD1.alpha x mask)`.
* `src/level.c`: `load_model_env`, `env_header`, `draw_env_part`, `env_vertices`, env mode in `draw_part`. The pass runs in the **translucent model pass**
  (`draw_models(1)`, which already poses the Chief for his additive light shield parts, so no extra pose): `draw_regions` sees an opaque shader with an env entry and
  draws that part again through `draw_part` in env mode. The base pass's own `part_vertices` supplies positions, outcodes, projection (same z); `env_vertices` then
  puts the normal in view space through the vertex's first node (as the lighting does), `E = -p` (the camera is the view's origin), rotates `R` to the world with
  the view's axes (`view_mat` rows right, up, forward, so camera shake is included), and writes the sphere uv and colour. Strips, back face culling, clipping, vertex
  budget are the base pass's. The polygon is a TR list poly: additive (ONE, ONE), MODULATE with the vertex colour, bilinear, uv clamped, mips when the entry has its chain, no fog (the base pass
  has it), no z write, depth GEQUAL, nudged nearer by `ENV_Z_BIAS` (1.0003) so equal z survives the rasteriser's rounding. The header is built per draw (no per texture
  header kept). Never drawn for a fading body, in the far mesh (any `lod` other than the near one), in the detail pass or for a part flagged cinematic only outside cutscenes.
* Upgrade 2026-10-19 (`src/env_levels.h`, pure policy, host tested): `env_level_for(preset level, cinematic, seated)` gives the level of the placement being drawn (a cutscene always 3; a gameplay Chief
  seated in a vehicle at most 2); `draw_env_part(m, part, shader, level)` draws the part itself at level 1, its first tessellated alternative at level 2, its second at level 3
  (`env_mesh_for_level`; an alternative absent from an old pak falls back to the next lower mesh), with the pole fade of that mesh (`env_shade_pole`), and a shader whose minimum level
  (record word `ext`) is above the level is not drawn at all (the armor below 3). `env_alt_part` refuses an alternative that is out of range or another shader's.
* Residency: the sphere map is a pak entry like any texture, uploaded on demand (`texture_for`, scope none: never texcap'd), kept by `trim_scene_textures`, preloaded
  with the model's other textures in cutscenes (`preload_model_textures` has a third slot per shader), freed with the others. Which maps stay resident is `env_texture(shader, env_resident_level())`:
  in gameplay the level of a seated driver (the visor's map; the armor's uploads lazily if a corpse or a cutscene needs it), in a cutscene everything.

## Face order convention and the evidence

Convention used: data order D3D `+X -X +Y -Y +Z -Z` (face-major, 128 byte aligned), looked up with the OpenGL / Direct3D cube table by the unmodified world `R`. Evidence:

1. OpenCE `xbox_textures.c:760-766` uploads the native memory as `GL_TEXTURE_CUBE_MAP_POSITIVE_X + face` and `nv2a_psh.c:391` samples with the raw `oT3` (CONFIRMED: this is
   how the OpenCE Linux port draws the same retail data). `rasterizer_xbox_hardware_bitmaps.c:135` `face_mapping_table` (Halo order +X +Y -X -Y +Z -Z to D3D faces) is
   the *tag-side* (PC style) path; the retail Xbox cache data is already native, which the 128 byte face padding proves (`face_stride`: 2816 x 6 = 16896).
2. Independent check on the data, `env_reflect.seam_error`: mean |colour difference| across the 12 cube edges (points one texel to each side), the convention against
   the alternatives. A real environment is continuous across an edge, so a wrong order or orientation shows. Real tag 222:

   | convention | mean | max |
   |---|---|---|
   | **D3D order, GL table (used)** | **0.0146** | **0.0302** |
   | Halo bitmap order (+X +Y -X -Y +Z -Z) | 0.1844 | 0.5533 |
   | D3D order, t flipped | 0.2571 | 0.5566 |
   | D3D order, s flipped | 0.2161 | 0.5784 |
   | D3D order, s and t transposed | 0.2401 | 0.5467 |
   | 24 random face orders | 0.2882 mean | 0.1585 best |

3. What the seam test cannot decide: a global mirror (for example z mirrored) keeps every edge continuous (0.0146 as well). That is decided by OpenCE passing the world
   vector straight to the lookup (the decoded vertex program, no flip) and by the content: the -Z face is by far the darkest (mean 0.15, max 0.45, the others 0.39-0.55),
   which is a floor in a z up world. SUPPORTING HINT only; the boot is the final check (a mirrored environment would show the bright top reflection on the wrong side).

## Oracle error numbers (host, `env_reflect.py report`; 0..255 colour units)

* Sphere map against the direct cube lookup, 20000 random directions: 128 px (used) rms 3.37, p99 12.9, max 33.7 (rms 3.19 without the pole cap z < -0.9); 64 px rms 7.80; 256 px
  rms 1.47 (128 KB, too big). RGB565 quantisation (about 4) is on top.
* Reflection mask. The multipurpose RED at the visor uv is NOT constant (the PowerVR has no second texture): area weighted mean 128, 34% above 200, 24% below 30, a bright
  band fading to black at the top. Per vertex mask (vertex pad byte) fitted by bounded least squares over the visor triangles in uv space: rms 36.8, against 48.1 for
  sampling the texture at the vertex and 97.5 for the best constant. HYPOTHESIS that this looks right; the mask's sharp bands are only approximated.
* Whole pass on the real mesh, 6 cameras at 0.25 to 1.8 world units, software raster at 320x240 of OpenCE's per pixel result (vertex program 9 per vertex, `oT3` interpolated, cube
  lookup per pixel, RED per pixel) against this port's (per vertex sphere uv and colour, RGB565 sphere map): reference mean level 19.6 to 41.6, port rms 10.9 to 14.7 (p99 30 to
  40, max 33 to 70). Mapping alone (exact per pixel mask) rms 4.5 to 8.6; a constant mask rms 29 to 38. So the mask is most of the remaining error.

## Upgrade 2026-10-19: measured numbers (`python tools/assets/env_reflect.py upgrade`, read only, about 4 minutes)

Method, same oracle as above: OpenCE's per pixel result (vertex program 9 per vertex of the BASE mesh, `oT3` and `oD1` interpolated, the cube looked up per pixel, RED per pixel)
against this port (per vertex sphere uv and colour from the mesh being measured, RGB565 sphere map, interpolated vertex mask), software raster at 320x240, focal 260, front faces,
z buffer, error = max channel difference in 0..255, over 90 cameras (3 distances 0.4 / 0.8 / 1.6 world units x 5 elevations -30 / 0 / 30 / 60 / 80 degrees x 6 azimuths; 64 see the
visor; reference mean level 19.7, 19,646 pixels). The elevations up to 80 degrees are the pole sweep.

**1. Tessellation of the visor** (`er.subdivide`: midpoint subdivision, flat, so the pass stays coplanar with the base pass; normals renormalised, uv and weights interpolated; the mask refitted per new vertex by the same bounded least squares):

| Mesh | Vertices | Triangles | Mask fit rms (best constant 97.5) | Whole pass rms | p99 | max | Mapping alone (exact mask) rms | Pole fade |
|---|---|---|---|---|---|---|---|---|
| base (before the upgrade) | 69 | 104 | 36.8 | **10.44** | 32.4 | 69.1 | 6.21 | 0.97 / 0.17 |
| alternative 1 (4x) | 241 | 416 | 20.7 | **4.90** | 17.8 | 40.5 | 2.59 | 0.99 / 0.05 |
| alternative 2 (16x) | 897 | 1664 | 13.5 | **3.18** | 12.2 | 40.8 | 2.01 | 0.995 / 0.03 |

(A third level, 3457 vertices / 6656 triangles, reaches mask rms 4.3 and whole pass 3.73 with the OLD fade, not worth the vertices.) The remaining error at the 16x mesh is
the per vertex mask on the narrow bright bands of the multipurpose map and the RGB565 quantisation. Records: both alternatives are stored in the Chief blob (+1138 vertices, +2080
triangles, +39,872 B on a10: 57,664 -> 97,536 B), the geometry statistics (`models.json` `triangles` 1423, `vertices` 1952) do not count them, `env_tess` lists them.

**2. Pole treatment.** Worst weighted uv error of the linear per vertex uv against the pixel's own reflection vector (the sweep of the earlier review, up to 80 degrees above), acceptance 0.1:

| Mesh | no fade | 0.97 / 0.17 | 0.99 / 0.05 | 0.995 / 0.03 | 0.998 / 0.015 |
|---|---|---|---|---|---|
| base | 0.635 | **0.043** | 0.185 | 0.296 | 0.398 |
| 4x | 0.611 | 0.011 | **0.027** | 0.061 | 0.149 |
| 16x | 0.648 | 0.003 | 0.007 | **0.014** | 0.048 |

The smaller triangles of the tessellations stray less, so they take a narrower fade (`ENV_POLE_START_TESS1/2`, `env_shade_pole`) and lose less of the (dark, mean 0.21) -Z cap reflection. Whole pass rms
by treatment (128 px map; rms / max):

| Mesh | no fade | 0.97 / 0.17 | 0.99 / 0.05 | 0.995 / 0.03 | two maps (pole -Z and +Z, chosen per triangle) |
|---|---|---|---|---|---|
| base | 10.37 / 69 | 10.44 / 69 | 10.20 / 69 | 10.22 / 69 | 9.22 / 65 |
| 4x | 4.95 / 69 | 5.41 / 40 | 4.90 / 40 | 4.82 / 40 | 4.41 / 40 |
| 16x | 3.12 / 63 | 4.07 / 41 | 3.32 / 41 | 3.18 / 41 | 2.91 / 37 |

Decision: **keep a fade, narrower per mesh; no second map.** The task asked to replace the fade with two hemispherical (pole flipped) maps only if measurably better. They are better
(8 to 12% in rms, max error 37 against 41), but cost a second 43.7 KB texture per cube map and a texture switch per triangle in `draw_part`'s strip loop (the triangles would be partitioned by map,
two headers, two vertex uv sets per vertex), for an error the mask dominates. CONFIRMED by measurement; the two map oracle (`er.port_image(pole="twomap")`, `bake_sphere_flipped`) stays in the tools if a boot shows the pole region.

**3. Why not 256 px.** Whole pass rms with the 256 px sphere map: base mesh 10.50 (128 px: 10.44), 16x mesh 3.13 (3.18). The sphere map against the cube lookup itself: 128 px rms 3.37, 256 px 1.47 (visor); armor cube 3.87 / 1.98.
The map is the least of the error because the visor is convex: a few pixels reflect a wide solid angle, so the map is MINIFIED, not magnified. Texels of the 128 px map per screen pixel (median / p90, 320x240;
640x480 halves them): 0.4 world units 1.66 / 2.55, 1.0: 3.9 / 5.7, 2.0: 7.7 / 11, 3.0: 11.5 / 16.5, 5.0: 19 / 27, 8.0: 30 / 44. A 256 px map doubles that, which is why the upgrade is the MIP CHAIN (the old no mip bilinear map
shimmered at any distance: HYPOTHESIS that this was visible, boot item 6 of the first version) and not the size. VRAM: 128 px with chain 43,696 B (the old plain map 32,768 B), 256 px with chain 174,768 B each; the
source cube is 64 px per face, so 256 px only reproduces its bilinear interpolation. The converter constant is `SPHERE_SIDE` in `env_reflect.py` (and `convert_bitmaps.py` follows it); the loader accepts 128 and 256 px
maps, so changing it to 256 and rebuilding needs no code change if a boot shows the visor too soft in a close up.

**4. Armor** (the budgeted Chief's near armor part: 1544 vertices, 1134 triangles; 48 cameras, 0.8 / 1.6 world units x 4 elevations x 6 azimuths around the torso): mask fit rms 29.9 over 156,318 texels (sampled at the vertex:
48.8, best constant 58.6); whole pass rms **12.13** (p99 44.3), with the exact per pixel mask (mapping alone) 7.12, with a constant mask 22.04; reference mean level 18.0. The armor reflection is
a sparse, subtle term (RED mean 44.5): its error is mostly the mask, which a 1134 triangle mesh cannot follow at the sharp edges of the multipurpose map. Tessellating it was not asked for and would
be 4x the vertices of an already 1544 vertex part. A 256 px armor map measured no better (12.15).

**5. Preset mapping and cost.** Per Chief on screen; CPU = vertices x the model cost of 1.8 to 3.2 us per vertex (PERF_NOTES Boot C/D; the flat env pass skips the lighting but adds a normal transform, so this is a
bound, HYPOTHESIS until a boot prints MODSPLIT).

| OBJECT DETAIL | `env_level` | Chief reflection | Vertices | Triangles (TR list) | CPU per Chief | Sphere map VRAM |
|---|---|---|---|---|---|---|
| PERFORMANCE | 1 | visor, base mesh | 69 | 104 | 0.12 to 0.22 ms | 43,696 B |
| BALANCED (default) | 2 | visor 4x | 241 | 416 | 0.43 to 0.77 ms | 43,696 B |
| FIDELITY | 3 | visor 16x + armor | 897 + 1544 = 2441 | 1664 + 1134 = 2798 | 4.4 to 7.8 ms (visor 1.6 to 2.9, armor 2.8 to 4.9) | 87,392 B (visor + armor map) |
| any cutscene | 3 | as Fidelity, whatever the setting | 2441 | 2798 | as Fidelity | 87,392 B |
| gameplay, Chief seated in a vehicle (a30 Warthog) | at most 2 | visor 4x, no armor | 241 | 416 | 0.43 to 0.77 ms | 43,696 B |

Why this mapping: PERFORMANCE keeps what the first version had (the user asked for the visor), cheapest. BALANCED is the default preset, so it gets the biggest error cut per vertex (rms 10.4 -> 4.9 for +172 vertices,
0.3 to 0.6 ms) and no armor (2.8 to 4.9 ms for a subtle sparse term). FIDELITY and the cutscenes, where the Chief is the subject and the user's CPU budget is not at issue, get everything. The seated
cap is a Dreamcast list budget adaptation, not an OpenCE behaviour: the a30 driving gate counts 8391 of 12,000 object vertices (70%) for the seated Chief's geometry; armor reflection would add 1544 vertices
(13% of the share) for a figure mostly hidden by the vehicle. The armor shows in gameplay only on a non fading corpse. Cutscene and cryotube: the a10 cryotube carries a baked Chief (armor shader, cinematic only part,
1105 vertices a tube, eight tubes in the cryo room): `EnvSpec.models` excludes it (8840 extra vertices), only `characters\cyborg\cyborg` reflects.
The menu text (`main.c`, VIDEO MORE): "Lower: simpler models, cards sooner, plainer heroes." and `docs/CONTROLS.md` describe the same.

**6. VRAM headroom.** No build gate counts the Chief's textures: `build_a10.py` / `build_map.py` only call `player_body.py check` (RAM: the Chief body 825 KB of the 1 MiB `PLAYER_BODY_LIMIT`; +39,872 B of
alternatives makes about 864 KB, still inside; the VRAM figure printed there now adds `env_texture_bytes`), `export_vehicles.py` gates vehicle textures at 1 MiB per BSP, and `src/texcap.h` caps only actors and the landscape in the
performance preset (the sphere map is scope none, never capped). The runtime keeps `CARD_VRAM_RESERVE` (768 KB) free after the impostor atlases, and `preload_model_textures` runs BEFORE `load_cards`, so what the sphere
maps take comes out of the card atlases' share, not out of the reserve: gameplay +10,928 B per map against the old file (43,696 - 32,768; 1.4% of the 768 KB reserve, a30 included: the seated driver uses the visor map only), a cutscene at
most +87,392 B (11.1%) with the armor's map. The a30 worst case therefore moves by 11 KB; with 256 px maps it would have been +142 KB per map (18.1% of the reserve) in gameplay and +349 KB in a cutscene. The real resident
total is a runtime number (VERBOSE PEAK on a30 and x10), not derivable from the pak, so boot item 4 below asks for it.

## Departures and hypotheses (everything not CONFIRMED)

| Item | Kind | Detail |
|---|---|---|
| Sphere map instead of a cube map | Dreamcast departure | the PVR has no cube maps; one 128 px sphere map of the world direction, per vertex uv (linear across a triangle, OpenCE interpolates `R` and looks up per pixel); pole -Z has a singular uv for a triangle that spans straight down (fixed by the pole fade, next row) |
| Pole fade (port) | Dreamcast departure | `env_vertex` multiplies the weight by `saturate((R.z/L + start) * slope)`: base mesh and armor start 0.97, width 0.17 (0 at R.z/L = -0.97, 1 from -0.80); since the upgrade the tessellations use 0.99 / 0.05 and 0.995 / 0.03 (`env_shade_pole`, table above), so the cap around the -Z pole (the cube's dark -Z face, mean 0.21 against about 0.6) is dropped. Without it the linear uv of two vertices on opposite sides of the rim runs through the bright +Z centre: on the real 104 triangle visor, 288 cameras (4 distances 0.6-4, 6 elevations -60 to 80, 12 azimuths), cameras with a uv error above 0.1: 0 of 48 at elevation <= 30, 16 of 48 at 60, 48 of 48 at 80 (worst 0.51, 0.64). With the fade none, largest weighted error 0.044 (`test_pole_fade_removes_the_sphere_map_streaks`). OpenCE has no such fade (it looks the cube up per pixel); review 1 of 2026-10-19 found it |
| Mask per vertex instead of per pixel | Dreamcast departure | no second texture on the PVR; numbers above |
| Lighting reflection tint = the default (0.5, 1, 1, 1) | SUPERSEDED by the object light grid (section "Object lighting grid" below: the tint now comes from the lightmap under the Chief when the BSP has a `.dcl`; this row is the no-file behaviour) | (earlier analysis, kept:) the port exports no lightmap sample for objects (`object_lights.c:2347-2353` would give alpha 0.7 to 1.0 in a lit room), so the reflection may differ from a lit Xbox object. Review 1 said 1.4 to 2 times dim; that counted only alpha (`1.5 b + 0.25`) and not the rgb factor (`clamp(3 diffuse + 0.5) x clamp(2 lightmap + 0.25)`, same lines): the reflection multiplies alpha x rgb, which for a grey lightmap brightness b and a diffuse of 0.1 (the object's diffuse is not known here, HYPOTHESIS) is about 0.3 at b 0.2, 0.5 at b 0.3, 0.8 from b 0.5, against the constant 0.5, so the default sits in the middle and is not changed. `_object_artificially_bright_bit` (`object_lights.c:2596`) would give alpha 1. The knob is `ENV_LIGHT_ALPHA` / `ENV_LIGHT_RGB` in `src/env_reflect.h` |
| Sphere map mips | Dreamcast departure, now done | OpenCE's cube has 6 mips (CONFIRMED 64x64 DXT1, mipmap count 6); the sphere map has the full box filtered chain (8 levels, +10.9 KB over the plain map), because the convex visor minifies it 2 to 30 texels per pixel (table in "Why not 256 px"). OpenCE's mip selection is per pixel on the cube; the PVR's is per pixel on the sphere map, so the filtered area differs near the pole |
| Sphere map size 128, not 256 | Dreamcast departure, by measurement | 256 px measured 3.13 against 3.18 rms for 4x the VRAM (174,768 B); rebuildable with one constant |
| Tessellated visor | Dreamcast departure | OpenCE interpolates `R` and looks up the cube per pixel; the PVR interpolates a per vertex uv and mask, so the reflection quality scales with the vertex count. The visor part is subdivided offline (flat, 4x and 16x, `er.subdivide`) and the alternative meshes are drawn instead of the part by the quality level; the surface is the same, the normals are interpolated (a Phong style smooth normal over flat triangles, as the base mesh's lighting already is) |
| Quality levels by OBJECT DETAIL | Dreamcast departure | OpenCE has one quality. Level per preset in the table above; a cutscene always uses the full one; the seated gameplay driver at most level 2 (list budget) |
| Cryotube Chief | Dreamcast departure | the cinematic-only armor of the a10 cryotubes has no reflection (8840 extra vertices), only the Chief's own model |
| Stale bitmaps.pak against a new models.pak | guarded | `load_model_env` accepts the sphere map entry only if it is 128 x 128, RGB565, not VQ and not mipped (`ENV_SPHERE_*` in `env_reflect.h`); an old pak holds the cube's 64 px first face under the same tag and would be sampled as a sphere map. Otherwise the model draws without a reflection |
| Reflection fraction uses the placement origin | approximation | OpenCE uses the object's centroid; the visor's cutoff is 0 so the fraction is always 1 |
| Armor reflection | Dreamcast departure (per vertex mask) | same soso recipe and constants as the visor (CONFIRMED: tag values above, the same pixel shader), mask per vertex (rms 29.9 against the texture, whole pass 12.1) on the budgeted 1134 triangle part, no fresnel (perpendicular = parallel), the diffuse unchanged; lighting tint HYPOTHESIS as the visor's |
| Armor in the far mesh | not drawn | the far mesh (153 triangles) has no mask and no reflection; `draw_regions` skips the pass for any `lod` other than the near one |
| Reflection tint override | not implemented | `rasterizer_model_ambient_reflection_tint`: no a10 / x10 script calls it |
| Fog | not applied to the pass | additive layer; the base pass has fog |
| Programs 10 and 17 | HYPOTHESIS | same maths as program 9 (they write `oT3` / `oD1`), not compared instruction by instruction |
| Vertex normal | approximation | the first node's matrix, as the port's lighting; a blended vertex's second node is ignored |
| Texture animation of the visor | not carried | none on this shader |

## DCMD record (version stays 2)

Header `@80` env_off u32, `@84` env_count u32 (= shader count). Those bytes are the old zero header padding, so every pak built before this loads as it did. The table is written only
when some shader of the model qualifies (blobs of every other model are byte identical), 32 B aligned after the detail table, 56 bytes per shader in shader order,
struct `<IHH3ff3fffffI`:

| offset | field |
|---|---|
| 0 | cube bitmap tag u32 (`0xFFFFFFFF` none); bitmaps.pak holds its SPHERE MAP at data index 0 |
| 4 | flags u16 (bit 0 eligible), 6 mapping u16 (1 = sphere map, pole -Z) |
| 8 / 20 | perpendicular tint rgb f32 x3 / brightness f32 |
| 24 / 36 | parallel tint rgb f32 x3 / brightness f32 |
| 40 / 44 | reflection falloff / cutoff distance f32 |
| 48 | mask scale f32 (1.0: a vertex pad byte of 255 is this) |
| 52 | ext u32 (upgrade): bits 0..7 = the lowest quality level that draws the shader (`env_record_min_level`: visor 1, armor 3; 0 in every older pak = 1), higher bits reserved 0 |

Part record bytes 32..35 (the old pad of the 40 byte part, zero in every older blob): u16 index + 1 of the first tessellated alternative of the part (4x triangles, level 2) and of the second (16x, level 3), 0 none. The
alternatives are parts at the END of the part table that no geometry lists (the geometry's `first_part` / `part_count` ranges are unchanged), with the same shader and flags, their vertices and indices after the
geometry's in the same arrays, and their own fitted masks in the pad bytes. The header's part, vertex and index counts include them; `models.json` `triangles` / `vertices` do not (`env_extra_*`).
Vertex pad byte (byte 15 of the 24 byte vertex, unused before) = the reflection mask of vertices of an eligible near part (0 for all others, far parts included). The loader (`load_model_env`)
rechecks: version >= 2, count = shaders, offset >= 96 and 4 aligned and inside the blob, eligible bit, mapping 1, kind 0 (opaque pass), a base texture, mask scale in 0..4, ext level in 0..3, and a
sphere map in the pak (128 or 256 px square, RGB565, not VQ, with or without the chain: an older bitmaps.pak's plain 128 px map still loads; its 64 px cube face, VQ, other formats and a 512 px map do not);
otherwise the model draws as before. `env_alt_part` refuses an alternative index past the part table or of another shader at draw time. `refresh_materials.py` rewrites shader rows in place and keeps the tail; a shader turning non opaque is refused by
the loader's check, not by that tool.

## Assets to rebuild (nothing was rebuilt; the main session rebuilds at the end)

**Upgrade 2026-10-19: ALL TEN maps' `bitmaps.pak` AND `models.pak`** (the Chief model `characters\cyborg\cyborg` is in every map; the cube tag indices differ per map: 222 / 43 on a10). `convert_models.py --map X` (with the flags
`build_map.py` passes) takes about 6 s more per map for the mask fits; `--only-model <Chief tag>` also works for the models pak, but the bitmaps pak must be rebuilt for the two sphere maps (visor and armor, 43,696 B each,
the armor's cube 43 was a 64 px first face before). Per map: bitmaps.pak +10,928 B (visor, mips) +43,696 B (armor), models.pak +39,872 B (the Chief; the cryotube is unchanged). `tests/test_chief_body.py` pins the Chief blob
at 97,536 B and fails against the old paks until then; `test_vehicle_draw`'s gate stays 2797 triangles (the alternatives are not geometry). Old paks: a new runtime draws the old look from an old models.pak (no alternatives,
no armor) and from an old bitmaps.pak (plain 128 px visor map, the armor's 64 px face refused: no armor reflection).

Before the upgrade (first version):

* `bitmaps.pak` and `models.pak` of every map that carries the Chief model (`characters\cyborg\cyborg`; all ten maps' paks hold every `mode` tag, `player_body.py` note):
  `python tools/assets/convert_bitmaps.py --map X` and `python tools/assets/convert_models.py --map X` (with the flags `build_map.py` / `build_a10.py` pass), or the usual
  build scripts. The `--only-model 1386` path also works for the models pak (the env table is part of `convert()`), but the bitmaps pak must be rebuilt for the sphere map.
* Costs: +32 KB VRAM when the Chief mesh is resident (one texture), +224 B in the model blob, +32 KB bitmaps.pak per map. Old paks keep working (no reflection).

## Tests

Upgrade 2026-10-19: `tests/test_env_reflect.py` now has 42 tests (was 24): `SubdivideTests` (counts, Euler characteristic, area and winding kept, attribute interpolation, skin nodes, the sparse mask fit against the old dense solver,
tessellation following a banded mask), record tests (alternatives, armor level, the Chief-only filter, byte compatibility), the loader on 20 blobs (older plain map, chain, 256 px, 512 refused, ext levels), `env_alt_part` on a synthetic part table,
the level.c wiring, header against Python constants, and on the real a10 tags the tessellation / armor / pole sweeps / sphere map entries / Chief record; `tests/env_reflect_test.c` checks `env_levels.h`, the pole fade per mesh and the flat armor
colour; `tests/impostor_test.c` the preset levels. Wider modules run for this change (all listed in the final report): the only failures left are the ones that existed before (see report).

First version: `tests/test_env_reflect.py` (24 tests, 22 plus the pole fade sweep and the budgeted Chief on the real tags; the loader test also has the stale and wrong format sphere map blobs; `env_reflect_test.c` checks the fade ends: the cube table and its inverse, the face stride, the seam test on a synthetic continuous cube, sphere map round trip and bake error, vertex program
9 formulas, OpenCE's tint multiplications, the C maths against the numpy oracle on 3000 random vertices (colour 2e-4, uv 5e-4 outside the pole cap), level.c's own `env_vertices`, `placement_matrix` and the view matrix lines of `set_camera` compiled on the host against the oracle for 400 random placements and cameras (checks the matrix layouts; a swapped view axis is caught), the model record round trip
including the vertex mask bytes and byte compatibility of models without a reflection, the `load_model_env` parser on 13 good and damaged blobs compiled from `level.c`, the
`level.c` wiring, and a read only class on the real a10 tags: the evidence numbers, the bitmap entry, the Chief's record, mask fit), `tests/env_reflect_test.c`. Not run: no emulator
and no Dreamcast. `level.c` compiles clean with `kos-cc -O2 -Wall -Wextra` (compile only).

## Boot checklist (dev image only; the user boots)

**Deltas of the 2026-10-19 upgrade (rebuild all maps' bitmaps.pak and models.pak first; items 1-8 below still apply):**

* U1. Set VIDEO > MORE > OBJECT DETAIL to each of the three levels and look at the Chief's visor close up (x10 cryo exit, bridge): PERFORMANCE = the first version's look but without shimmer; BALANCED = the same
  gold glint with the band following the glass more closely (fewer flat looking triangles); FIDELITY and every cutscene = smoothest, plus a dim reflection on the armor. If the three look the same, the pak has no alternatives (old models.pak).
* U2. Armor (FIDELITY or a cutscene only): a subtle gold / grey sheen on chest, shoulders and helmet that moves with the camera, sparse (mask mean 44 of 255), NOT a glow or a solid colour, no change to the base colour.
  It must be absent in the a10 cryo tubes (deliberate), on a seated driver in the a30 Warthog (cap), and in PERFORMANCE / BALANCED.
* U3. Pole: camera 60 to 80 degrees above the Chief looking down at the visor and the armor: no bright streaks or lines across the glass at BALANCED and FIDELITY (narrower fade). If streaks show, widen `ENV_POLE_START_TESS1/2` / `SLOPE`.
* U4. Cost: VERBOSE `MODSPLIT` / frame time with the Chief in view at each level (estimates: +0.1-0.2 / +0.4-0.8 / +4.4-7.8 ms) and the `verts left` row in the x10 cryo room and the bridge; VRAM: VERBOSE PEAK VRAM on a30 and x10
  (expected +11 KB gameplay, +87 KB cutscene against the first version). If FIDELITY is too slow in cutscenes the knob is `impostor_detail_t.env_level` of that row (cutscenes use ENV_LEVEL_FULL in `env_level_for`).
* U5. Corpse at FIDELITY (player death): the armor reflection shows until the body starts to fade, then goes (a fading body draws none).
* U6. Mirrored environment and tint checks of the first version apply to the armor too; the armor's brightness is HYPOTHESIS-dim (lighting tint 0.5, mask mean 44/255): if invisible, `ENV_LIGHT_ALPHA` first.

First version's list:

Rebuild models and bitmaps first (above). What a correct visor looks like: the visor is dark with a **gold / amber reflection that slides across the glass as the camera or the Chief
moves** (it follows the camera, it is not painted on), brightest where the glass faces the camera and dimming toward the silhouette, strongest in a band across the lower and middle
glass and fading to dark toward the top corners (the mask). No hard seams or flicker, nothing outside the visor glass, no speckle (z bias), the rest of the Chief unchanged (tint,
diffuse, light shield).

1. x10 cryo room shot (the Chief in the tube, the visor close up): reflection present and gold, moving with the camera cuts and the slow pans.
2. Bridge scenes (a10 bridge): the Chief at normal distance and during turns: gold glint follows the head turn.
3. x10 hangar: distant Chief: no pop, no cost.
4. Gameplay cryo exit and any third person body (vehicle seat, player death body): same look, no extra hitch (watch the VERBOSE stats `MODSPLIT` row; the pass is 104 triangles).
5. Mirrored environment check: with the camera above the Chief looking down at his visor, the bright part of the reflection should come from the upper side of the world (a bright top and a dark
   floor); if it looks upside down the cube is mirrored in z (the seam test cannot tell).

6. Seen from far (3 m or more), watch the visor for shimmer while the Chief walks or the camera pans (sphere map has no mips, see the table). Look at the visor from above (overhead cutscene shot, camera 60+ degrees up):
   no bright streaks across the glass (the pole fade).

Report: too dim or too bright (then `ENV_LIGHT_ALPHA`, see the table; try 0.7-0.8 for lit rooms), a visible band of wrong colour or a flat grey rectangle (mask fit), a seam or a bright dot near straight down reflections
(pole fade, `ENV_POLE_START` / `ENV_POLE_SLOPE`), shimmer at distance (mips), speckled holes (z bias), upside down or left right mirrored reflection (convention), a reflection on the armor (it must not be there), any frame time change in cutscenes.


# Object lighting grid (lightmap lit reflection tint)

Status 2026-10-19: coded and host tested, **not booted, no asset rebuilt** (the `.dcl` files below were written to a temp folder only). The user approved replacing
the Chief reflection's constant lighting tint (0.5, 1, 1, 1) by the tint OpenCE derives from the lightmap under the object. Without a `bsp/<name>.dcl` the game
draws exactly as before.

## What OpenCE does (CONFIRMED from source, `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source`)

| Step | Source | What it establishes |
|---|---|---|
| per object lighting | `objects/object_lights.c` `lights_prepare_for_object_static` :2574-2693 | samples `lights_distant_lighting_at_point` at the bounding sphere centre and at 4 more points (centre +- 0.70710678 x radius on x and y, same z, :2619-2624); the successful samples are summed and, with more than one, divided by the count (directions scaled then normalized, :2660-2691); no success: the last sample, i.e. the default lighting. `_object_artificially_bright_bit` passes `_distant_lighting_brighten_bit` (:2592-2597) |
| refresh | `render/render_objects.c` `object_render_state_refresh` :908-1030 | static lighting is rebuilt when the interval since the last one elapsed (every tick above 400 px, every 3 above 100 px, else 10); a moving object's stored lighting then moves toward the new sample by at most `OBJECT_LIGHTING_MAXIMUM_COLOR_DELTA` 0.03 per component (:152, `interpolate_*` :683-760); a first sample is taken whole |
| the ray | `lights_distant_lighting_at_point` :2388-2572, `structures.c` `structure_test_vector` :838-896, `structure_render_surface_from_point_and_leaf` :517-607 | ray (0, 0, -10) world units (`lightmap_sample_raycast_down`, :486; the 4 sideways rays only for `_object_static_lighting_raycast_sideways_bit`) from the point onto the collision BSP, FRONT facing surfaces only, then the render triangle of the hit leaf with the same plane gives the barycentric `s, t` (weights of vertices 1 and 2). A miss leaves `structure_bsp->default_lighting` (when its ambient red is nonzero, :2411-2415) or `default_object_lighting` (:469-482) |
| lightmap | `sample_lightmap` :591-627, `bitmaps.c` `bitmap_2d_get_pixel` :1069-1214, `rasterizer_geometry.c` :486-492 | lightmap uv of the 3 vertices (`(short u * 2 + 1) / 65535`) shaded by `s, t`; lod 1.0 = mip 0; the NEAREST texel `x = rint(w u - 0.5) & (w - 1)` (rint = FISTP, ties to even, `cseries.h:335`); r5g6b5 expands `v << 3 | v >> 2` (`bitmaps.c:801-810`); no gain, no filter |
| diffuse | `sample_diffuse_texture` :629-665 | the **level surface's** `senv` base map (not the object's) at lod 0.3 = mip `rint(0.7f x mipmap count)`, same nearest texel; only for `shader->base.type == environment` with a lightmap bitmap and a base map (:2447-2481), else the ray counts as a miss |
| normals | :2498-2540, `rasterizer_geometry.c:516-531` | surface normal = the 3 compressed vertex normals shaded and normalized; radiosity normal = the 3 lightmap vertex `incident_radiosity` vectors, each normalized (length kept: `radiosity_accuracy`), shaded, normalized. Compressed vector = signed 11 / 11 / 10 bit, component `(2 s + 1) / (2^bits - 1)` |
| the lighting | `build_distant_lights` :2323-2386 | ambient = lightmap x 0.4 + 0.03 (:2335-2337, constants :497-499); light 0 = lightmap colour along **-radiosity normal**; light 1 = diffuse x 1.0 x brightness along the surface normal; reflection tint alpha = clamp(1.5 brightness + 0.25), rgb = clamp(3 diffuse + 0.5) x clamp(2 lightmap + 0.25), brightness = 0.299 r + 0.587 g + 0.114 b (`bitmap_utilities.c:2265`). The shadow vector / colour (:2355-2371) are not used by the port |

The reflection weight in the pixel shader is `cube(R) x oD1.rgb x (RED x oD1.alpha)` with `oD1` built from `tint x reflection_tint.rgb` and `brightness x reflection_tint.alpha`
(table above, `rasterizer_xbox_models.c:1748-1800`): the lightmap tint scales the whole reflection by `alpha x rgb`. Measured on the real a10 tags (floor hits, see below) that product
ranges 0.06 to 1.0 with a mean of 0.58 to 0.83 per BSP, against the constant 0.5 the port used: mean absolute difference 0.35 to 0.40.

## Why a grid, and the alternatives measured

The DCBS vertices carry only the baked colour (lightmap x `LM_GAIN` 1.6 clipped, then light splitting): no diffuse, no radiosity direction, no exact lightmap. A runtime ray cast
needs the collision BSP plus the lightmap bitmaps in RAM (the used r5g6b5 lightmap pages alone are 0.95 to 1.4 MB per BSP of the 16 MB). So the exporter does OpenCE's ray **offline** at the points of a regular
XY grid and the runtime only blends. Measured on 200 random object positions per BSP (0.2 to 0.8 above a floor, radius 0.35), error = mean |alpha x rgb| against the brute force OpenCE
five point average (`export_object_lights.py` `object_lighting_reference`, scalar re-implementation of the lines above, float64):

| Option | a10a | x10hangar | Notes |
|---|---|---|---|
| constant 0.5 (before) | 0.358 (p95 0.50) | 0.349 | |
| nearest BSP vertex colour (alpha only: lightmap = colour / 1.6) | 0.143 (p95 0.485) | 0.113 (p95 0.442) | needs a spatial index over the BSP vertices in RAM, no diffuse, no direction; rejected |
| 3 vertex inverse distance blend (alpha only) | 0.126 | 0.102 | rejected |
| **object light grid** cell 0.5 wu (a10a) / 1.0 wu (x10hangar, budget) | **0.047 (p95 0.21)** | **0.023 (p95 0.082)** | chosen |
| grid cell 1.0 / 2.0 wu (a10a) | 0.094 / 0.170 | 0.035 / 0.053 | |
| grid cell 0.25 wu (a10a) | 0.032 | 0.011 | 129 KB / 2.4 MB: not worth it |

## The file (`bsp/<name>.dcl`, `tools/assets/export_object_lights.py`, parsed by `src/objlight.c`)

'DCOL' version 1, little endian, every field byte addressed. Header 144 B: magic, version u32, flags u32 (bit 0: default lighting block valid), nx u16, ny u16, cell f32 (world units),
x0, y0, z0 f32, layer count u32, cell count u32 (= nx ny), 6 f32 bounds, then 19 f32 of the BSP default lighting (ambient rgb, tint argb, light 0 rgb + dir, light 1 rgb + dir; valid when the sbsp
`default ambient color` red is nonzero, :2411). Then `(ny + 1)` u32 row bases, `nx ny` u16 column offsets (relative to the row, so a row holds fewer than 65536 layers), and the
layers, 12 bytes: z u16 (`z0 + z / 64`), lightmap rgb u8 x3, diffuse rgb u8 x3, radiosity normal and surface normal as 2 x int8 octahedral (about 1 degree; (-128, -128) = none).
Layers of a column are the front facing (upward) render triangles a vertical line meets, highest first; layers closer than 0.15 wu below the layer above are dropped (shared edges, decals).
The runtime stores **inputs** (lightmap, diffuse, normals) and runs `build_distant_lights` itself per layer, then blends: the nonlinear parts (clamps, the rgb product) happen per
sample, as in OpenCE, and the 8 bit lightmap and diffuse are the exact texel values. The loader (`objlight_parse`) refuses any damage (magic, version, sizes, non finite floats, row / column indexes out of order or range) and
every query then answers `default_object_lighting`.

Sizes (cell = the finest of 0.5, 0.75, 1, 1.5, 2, 3 wu whose file fits `--budget-kb`, default 256; times: map load + geometry decode about 7 to 11 s per BSP, the grid itself 0.2 s):

| BSP | cell | grid | columns / layers | KB |
|---|---|---|---|---|
| a10a | 0.5 | 63x79 | 1566 / 1923 | 32.7 |
| a10b | 0.5 | 178x104 | 3205 / 3435 | 77.0 |
| a10c | 0.5 | 80x79 | 1469 / 1564 | 31.1 |
| a10d | 0.5 | 76x70 | 1377 / 1456 | 27.9 |
| a10e | 0.5 | 92x83 | 2352 / 2811 | 48.3 |
| a10f | 0.5 | 49x123 | 1833 / 2127 | 37.3 |
| a10g | 0.5 | 78x104 | 1906 / 2028 | 40.2 |
| x10hangar | 1.0 (0.5 would be 602 KB: many layered gantries) | 119x109 | 7554 / 10480 | 148.7 |
| a10_space | none (default block only, 154 bytes: `NO_GRID`) | 1x1 | 0 / 0 | 0.15 |
| **a10 total** | | | | **443 KB**, one export run of the whole map 75 s |

The other maps, same tool and budget, run to a temp folder (per map total over its BSPs; cell is the finest that fits 256 KB): a30 311 KB (a30_a 3 wu 119 KB, a30_b 2 wu 192 KB: coarse, the Warthog
maps; `--budget-kb 512` buys 1 to 1.5 wu), a50 580 KB (cell 0.5 to 1), b30 141 KB (b30a, a landscape, fits no cell up to 6 wu: 1.5 MB at 6 wu, so it gets the default block only), b40 1194 KB
(12 BSPs, 1 to 1.5 wu outdoors; b40_b1, b40_b2, b40_c2 have no lit floor), c10 874 KB, c20 811 KB (largest single file 254.5 KB, c20_2), c40 1061 KB (c40_a1, c40_a2: no lightmap bitmap),
d20 622 KB, d40 1134 KB (d40_terrain: default block only). About 7.0 MB of disc for all ten maps (sizes measured before the unlit BSPs got their default block, a few hundred bytes each). A BSP whose lightmap bitmap is NONE (unlit) has no grid by OpenCE's own rule
(`structures.c:889-895`); one with a nonzero `default ambient color` gets that block alone.

The grid of the loaded BSP lives in RAM as one malloc (at most 149 KB, 77 KB in gameplay areas); the file is read once at BSP load (`level.c`). Disc cost 443 KB.
Accuracy (mean |alpha x rgb| error, 200 positions, run to run noise about 0.02, the five point OpenCE average, cell as above): a10a 0.047, a10b 0.043, a10c 0.040, a10d 0.030, a10e 0.045, a10f 0.045, a10g 0.040, x10hangar 0.023 (p95 0.08 to 0.22), against 0.35 to 0.40 for the constant.

## The runtime (`src/objlight.h/.c`, `tests/objlight_test.c`)

* `objlight_load` / `objlight_parse` / `objlight_free`; `objlight_point` (one ray, `lights_distant_lighting_at_point`), `objlight_object` (the five point average,
  `lights_prepare_for_object_static`), `objlight_reflection_tint(grid, centre, radius, out[4])` (what the env pass calls), `objlight_track` / `objlight_state_update` (the 0.03 per refresh
  interpolation of `render_objects.c`, not used by the env pass: the grid blend is smooth already).
* Query: the 4 columns around (x, y); in each the first layer at or below z within the 10 unit ray (`OBJLIGHT_RAY`); the column with the largest bilinear weight is the reference, the
  others join only within `OBJLIGHT_STEP_Z` 0.5 wu of its layer (stairs blend, a deck above a floor does not); each layer goes through `build_distant_lights`; weights renormalized.
  SH4ZAM: `shz_vec3_*` for the directions, `shz_floorf`, `shz_saturatef`, `shz_clampf`, `shz_fabsf`; the per channel colour arithmetic is scalar (SH4ZAM has no such function).
* `level.c`: `light_grid` loaded after the collision file (`bsp/<name>.dcl`, optional), freed in `unload_bsp`; `env_light_update(m, pl)` before a placement with a reflection draws
  (the model box centre and half diagonal as the bounding sphere: HYPOTHESIS for OpenCE's object bounding sphere; yaw ignored); `draw_env_part` pre multiplies the shader tints by the
  lightmap tint rgb and passes the tint alpha as `light_alpha` (`env_reflect.h` itself is unchanged). `ENV_LIGHT_*` remain the no-grid default (they equal `default_object_lighting`).

## Departures and hypotheses

| Item | Kind | Detail |
|---|---|---|
| Ray precomputed on an XY grid, 4 column blend | Dreamcast departure | OpenCE hits at the object's exact x, y; here bilinear over columns 0.5 to 1 wu apart. Error numbers above. Where the floor has a step the nearest column wins |
| Ray against the render triangles, not the collision BSP | approximation | OpenCE intersects the collision BSP (front facing, `_collision_user_structure_lighting`) and maps to the render triangle of the leaf; the exporter takes every front facing (normal z > 0, oriented along the vertex normals) lightmapped `senv` render triangle. A collision surface without a render triangle (invisible clip) ends OpenCE's ray with the default, the grid sees through it; a render triangle without collision (HYPOTHESIS: rare) is hit by the grid only |
| Non `senv` hits are ignored | HYPOTHESIS | OpenCE's first hit on a transparent surface (the `sotr` in a10: 12 to 378 triangles per BSP) returns the default lighting; the grid ignores those triangles and lights from the floor below |
| Diffuse mip | approximation | the stored DXT mip is not decoded: the base map's mip `rint(0.7 count)` is a box reduction of the base level (the diffuse only matters below 0.167 per channel: 0.8 to 11 % of hits) |
| Object bounding sphere | HYPOTHESIS | model box centre and half diagonal at the placement; OpenCE's `bounding_sphere_center / radius` come from the object's model nodes |
| Down ray only | departure | `_object_static_lighting_raycast_sideways_bit` objects (four 10 unit sideways rays) are not exported; they get the down ray |
| Layers within 0.15 wu dropped; z at 1/64 wu; directions 8 bit octahedral | quantisation | below the 8 bit lightmap's own step for the tint |
| a10_space has no grid | departure | open space: a default block only (`structure_bsp->default_lighting`, tint 0.8, 0.286, 0.290, 0.306, which OpenCE gives any object that misses) |
| Temporal smoothing | followed (2026-10-19) | the drawn placements' lighting moves by 0.03 per tick, the shadow vector by 0.012 (`level.c placement_lighting`, `objlight_state_update`); the sample is retaken only when the object moved 0.05 wu, a jump of 2 wu takes it whole (OpenCE's rebuild) |
| Brighten flag | supported, unused | `OBJLIGHT_BRIGHTEN` (`_object_artificially_bright_bit`, :2376-2383, :2596) is in the query, the env pass does not pass it |
| Shadow vector / colour | derived at runtime (2026-10-19) | `build_distant_lights` :2354-2375 from light 0 with radiosity accuracy 1 (the grid keeps the radiosity normal unit length): no `(1 - accuracy) / 2` lift, the horizontal part unscaled. Drives the object shadows (section "Depth" below) |

## Depth: object lighting, fog, shadows (2026-10-19, dev image, boot pending)

The user's report: the a10 cryo bay looks right for a Dreamcast but flat. Screen-space ambient occlusion is out (the PVR has no depth
read-back, render to texture measured slower, `docs/plans/PERF_PLAN.md`), and Halo CE never had it: its occlusion is the baked radiosity
lightmap, which the BSP already carries per vertex. What was flat is three OpenCE depth cues the port did not draw. All three ride the PVR or
per-object set-up, never a new per-vertex pass on the SH4 (the CPU is the limit, the GPU idles).

### Object lighting (VIDEO MORE OBJECT LIGHTING, default LIGHTMAP)

| OpenCE | What it establishes |
|---|---|
| `object_lights.c build_distant_lights` :2323-2386 | ambient = lightmap x 0.4 + 0.03; light 0 = lightmap colour, direction -radiosity normal; light 1 = diffuse x brightness, direction the surface normal |
| `render_objects.c object_render_state_refresh` :897-1030 | the stored lighting moves toward the sample by 0.03 per refresh (shadow vector 0.012), refresh once per game tick |
| `rasterizer_xbox.c rasterizer_set_model_lighting` :2896 | ambient and the two distant lights go to the model vertex program as constants (the program is NV2A microcode) |

* `build_ctx` takes the placement's tracked lighting (`placement_lighting`) and rotates both directions into each node's space; `part_vertices`
  PV_LIT: `rgb = ambient + c0 x max(0, n . -dir0) + c1 x max(0, n . -dir1)`, one `shz_vec3_dot2` (two FIPRs) per vertex.
* Direction sign: the directions are the way the light travels. Checked on the built grids: the radiosity normal points up off lit floors on
  99.3 to 100 % of lit layers (a10a, a10b, a30_a), so light 0 travels down; the shadow vector OpenCE derives from light 0 falls away from the
  light only with that sign. The vertex program's exact formula is HYPOTHESIS (the standard fixed light model the constants feed).
* `OBJ_LIGHT_GAIN` 1.6 (Dreamcast adaptation): the BSP vertex colours are lightmap x LM_GAIN 1.6; OpenCE scales world and objects by the same
  raw lightmap, so objects take the same gain to keep OpenCE's ratio.
* The first person gun and arms take the sample at the camera. Space shots (a10_space has no lightmap) keep their lifted sun. SIMPLE keeps the
  old fixed grey sun (Performance preset).
* The visor / armour reflection tint now comes from the same tracked lighting (smoothed, as OpenCE).

### Atmospheric fog (no option: free)

| OpenCE | What it establishes |
|---|---|
| `scenario/sky_definitions.h` :25-41 | the sky tag's outdoor and indoor fog: colour, maximum density, start, opaque distance |
| `scenario.c scenario_get_atmospheric_fog` :1404-1570 | a cluster with a sky: its outdoor fog; without: sky 0's indoor fog. Camera moves under 15 wu blend (start / opaque by the distance moved, density / colour by 0.05 x it) |
| `rasterizer_xbox.c _rasterizer_window_set_fog` :873-997 | density <= 0 means 1; opaque 0 means no fog; fog = clamp((view depth - start) / (opaque - start)) x density |
| `rasterizer_xbox_models.c` ~1381-1460, `rasterizer_xbox_environment_fog.c` 573-738 | models: that linear term per object; BSP: a fog pass through a ramp bitmap (curve not in readable source: the port uses the linear term) |

* `src/atmofog.c` (host tested) builds the PVR fog table: entry i stands for view depth `opaque / (2^(i>>4) x ((i&15)+16) / 16)` (KOS
  `pvr_fog.c` notes), `pvr_fog_far_depth(opaque)`. Registers are written only when the fog changes.
* `prim_fogged` sets fog type TABLE on the BSP, model and card headers; additive headers, sky, backdrop, FX, decals, detail and reflection
  layers stay unfogged. Models get the per-pixel value instead of one value per object (finer than OpenCE, free).
* map.bin version 3 carries the fog (`export_map_info.py`). The values: a10 (both skies) outdoor opaque 0 (space: none), indoor black, density 1,
  1 to 120 wu; a30 (skydusk) outdoor (0.37, 0.40, 0.55) density 0.5, 0 to 160 wu, indoor (0.20, 0.17, 0.33) density 0.8, 1 to 120 wu.
* Not done: planar fog (BSP fog planes, `structures.c structure_get_planar_fog`), the indoor fog screen, the far clip clamp to the opaque
  distance when density is 1 (`render.c` :473-487; the draw distance option keeps the clip).

### Object shadows (VIDEO MORE OBJECT SHADOWS, default 8)

| OpenCE | What it establishes |
|---|---|
| `render.c render_window` :339-413 | shadows are drawn after the BSP lightmap pass, before the texture multiply: only the BSP receives them |
| `render_objects.c render_object` :1117-1157 | casters: not the first person camera object, not shadowless or invisible; intensity = clamp((lod px - 30)/15) x clamp((darkness - 0.19)/0.11), lod px the projected diameter (a cinematic movie star: infinite) |
| `render_objects.c render_object_shadow_begin` :759-803 | the shadow colour lerps toward white by 1 - intensity |
| `rasterizer_xbox_shadows.c` 208-334, 558-840 | 128 px orthographic silhouette along the shadow vector, onto BSP triangles from 0.5 r above to 4 r below, `dst *= 1 - src` |

Dreamcast adaptation (render to texture is out): `src/shadow.c` (host tested) projects the object's footprint (model box at its centre's height,
along its own axes) along the shadow vector onto the BSP plane one `coll_trace_vision` ray hits, and draws a 32 px soft disc there with the same
blend (src ZERO, dst inverse source colour) and colour `(1 - shadow colour) x intensity x fade`. Differences: a soft blob instead of the
silhouette; the receiver is one plane (stairs and edges float); full strength to 1.5 r along the vector, then linear to 0 at 4 r (OpenCE's fade
is a bitmap, HYPOTHESIS); casters are bodies (characters, actors, corpses, riders) and vehicles only, not scenery or machines; at most 4 / 8 / 16
nearest per frame (OpenCE: every rendered object); no shadows on a map without a light grid. The ray is kept while the object and vector stay
put. Cost: one ray per moved caster, 4 vertices each, 2 KB VRAM.

**Round shadows (CE fidelity plan A4, 2026-10-21, coded, host tested, SH4 compiled, not booted).** User report: the shadows were "gross oval blobs". Cause: the
footprint was the bind-pose model box on the model's own axes (wide across the arms, turning with the body), slid along a vector that leans up to 45 degrees
onto one plane. Now characters and bodies cast a round, feathered disc on world axes (radius the geometric mean of the box's half extents; smoothstep 0.2 to
1.0 of the radius); vehicles keep their box footprint. Direction: straight down for OBJECT SHADOWS 4 / 8 / 16 (the user's ruling, a departure from OpenCE's
shadow vector, `object_lights.c:2354-2368`), OpenCE's vector for the new value 16 CAST (Fidelity and Xtreme presets; HALOCFG v20 migrates a saved Fidelity /
Xtreme preset). The height fade along the ray is unchanged (a jumping character's shadow fades). The hardware shadow volume is plan phase H.

## Assets to build (nothing was built into `assets_build`)

* `python tools/assets/export_object_lights.py --map a10` (all a10 BSPs, about 75 s, writes `assets_build/a10/bsp/*.dcl` and `object_lights.json`), or the new `object-lights` step of `build_a10.py`
  (`--only object-lights`, after `bsp`; it needs only the map) and of `build_map.py` (`--map a30 --only object-lights`). Staging copies `.dcl` (`build_a10.py`, `build_map.py`); the
  `campaign_dependencies` floor counts it (`object_light_bytes`). Only the maps where the Chief's reflection is seen need it: a10 (cryo, bridge, hangar cutscenes) and a30 (Warthog driver).
* No pak, BSP or `.dcb` is touched; an old build without the file keeps the constant tint.

## Tests

`tests/test_object_lights.py` (32 tests): OpenCE decoders (`uncompress_int32_to_real_vector3d`, nearest texel with ties to even, `build_distant_lights` against a scalar port, brighten, the three documented tint values, direction signs, octahedral
round trip), a synthetic floor with a deck and a ramp (layers against the brute force ray, exact grid points, off grid error against the constant, the default block, step rule, budget ladder, header-only
`a10_space`, empty floor, Python parser damage, row overflow), the C against the Python twin (600 random point and object queries, flags; the C self checks; 3000 damaged files per run; the smoothing against a scalar
port), the build wiring, and on the real a10 tags (read only, temp output): the stored layers against the brute force ray at 150 random layers of a10a, a10b and x10hangar (worst difference under 0.03), the accuracy numbers, the C
against the twin on the real files, the damage run on a10a. `src/objlight.c` and `level.c` compile clean with `kos-cc -O2 -Wall -Wextra` (compile only). Not run: no emulator, no Dreamcast.

## Boot checklist (dev image only; the user boots; needs the `.dcl` files built and staged)

What changes: the reflection on the Chief's visor and armor brightens or dims with the room's lightmap under him, between about 0.06 x and 1.0 x the old constant 0.5 (mean 0.6 to 0.8), and takes a
slight colour from the floor texture only where the floor is dark.

1. The visor/armor reflection now differs from room to room, and from the old constant. Which room is dark and which bright was NOT checked against the cutscene positions (a guess would be unreliable);
   what the grid says at the player start of each a10 BSP (alpha x mean rgb of the five point tint, Chief centre 0.35 over the floor; the old constant was 0.50): a10a 0.90, a10c 0.56, a10d 0.44, a10e 0.98,
   a10f 0.69, a10g 1.00 (a10b and x10hangar: the scenario's start point lies off the lit floor, so default 0.50). Look at the x10 cryo shot, the bridge and the hangar: the three should not look equally
   bright; a dark room must dim the glint, a lit one brighten it up to 2x the old strength.
2. Walking the Chief from light into shadow (a cutscene walk, a third person body): the glint fades smoothly over about half a world unit (a grid cell), no popping at cell borders, no flicker.
3. x10 hangar (cell 1.0): the same, a little coarser; if it steps visibly rebuild it with `--cell 0.5` (602 KB).
4. A Chief standing on a deck above another floor, or on stairs: the tint follows the surface he stands on, not the floor below.
5. a10_space and any BSP without a `.dcl`: unchanged from the previous build (constant tint).
6. Report: too dim in lit rooms (the scale 1.6 `LM_GAIN` of the world is not part of this: OpenCE uses the raw lightmap), visible steps while walking (cell size: `--cell 0.5` for the hangar, 602 KB), the
   wrong room being lit (z / layer logic), anything dark that should be lit (lightmap-less floors fall back to the default 0.5).


## Cutscene camera angles (2026-10-19)

User boot of the dev image: the x10 cryo room camera was far too low (the Chief out of frame), the Chief's tube exit and the technicians' booth looked at the floor or ceiling, and close-ups ended inside faces. The hangar looked right.

Cause (CONFIRMED by source and by the shipped data): a cutscene camera point stores OpenCE's (yaw, pitch, roll). `camera/camera_scripting.c:288 scripted_camera_set` builds forward and up with `vectors3d_from_euler_angles3d` (`math/real_math.c:391`) -> `matrix4x3_rotation_from_angles` (`math/matrix_math.c:656-686`): forward = (cy cp, sy cr - cy sp sr, cy sp cr + sy sr), up = (-sp, -cp sr, cp cr). The port read the three numbers as a plain yaw / pitch / roll (`level.c set_camera`: forward (cp cy, cp sy, sp), roll about forward), which is another rotation: it differs by 56 degrees on average in the cryo BSP (hangar 12, bridge 15), 92 of the 292 points by over 20 degrees. At the cryo exit the port pointed 25 to 35 degrees too low.
Fix: `cinematic_camera_angles` (`src/cinematic.c`) converts once at load, for every `OP_CAMERA` event and every `cameras.bin` row (`level.c camera_points_load`), to the angles `set_camera` reads, giving the same forward and up. The files keep OpenCE's angles because the map editor reads them. Interpolation stays linear in the converted angles (OpenCE eases forward and up with a quintic: the documented departure).
Tests: `tests/camera_angles_test.c` + `tests/test_camera_angles.py` (20000 random poses and all 292 points, worst error 1.5e-5; the cryo, booth and tutorial exit shots frame their targets with OpenCE's reading and miss with the old one).
Open decisions, not done: the field of view (done 2026-10-19, see "x10 cutscene fixes" below); `camera_set_relative` for x30 (OpenCE: object bounding centre + point, no yaw rotation; `build_cinematics.py:424-428` rotates by the actor yaw). (`cinematic_set_near_clip_distance`: done, next section.)
Boot checklist: the cryo shots show the Chief in the tube, the technicians' booth shows both technicians, the tube exit shows the Chief, close-ups are over the shoulder and not inside heads.

## Cutscene near clip, screen fades, scene clock across a BSP load, Keyes' walks (2026-10-19)

User boot after the camera fix: three bugs left, plus Keyes standing still on the bridge. Coded and host tested, **not booted**.

**1. Near clip (Keyes, x10 `keyes_to_cortana_2`, camera point 50, ticks 3235-3315).** The eye is outside his head (face about 0.04 wu away) but the port's constant near plane 0.0625 cut away most of
the head and the back of the skull showed. OpenCE (CONFIRMED): hs `cinematic_set_near_clip_distance` -> `rasterizer_set_near_clip_distance` (`rasterizer/rasterizer_cinematics.c:474-482`) stores it,
`rasterizer_get_near_clip_distance` (:485-497) returns it when > 0, else the default 0.0625 (`rasterizer/rasterizer.c:568-570` `rasterizer_global_defaults`), read every frame by `rasterizer_xbox.c:2203`;
`cutscene/cinematics.c:257` `cinematic_stop` sets it back to 0 (= default); `cinematic_start` (:188-199) does not touch it. a10 data: the x10 `bridge` script sets 0.01 at tick 2496 and 0.0625 at the hangar
switch (3382), x10's `cinematic_stop` at its end (6774); x20 sets 0.01 at tick 389, and 0.0625 plus `cinematic_stop` at its end (4186); x30 never sets it.
Port: `OP_NEAR` (op 23, value[0] = distance, 0 = default, arg = aux = 0; `cinematic_stop` compiles to `OP_NEAR 0`) -> `cinematic_frame_t.near_clip` (0 after `cinematic_start`) -> `level.c play_campaign_scene`
sets `world_near_z` / `near_z` every frame and restores 0.0625 on exit; `draw_viewmodel` restores `near_z` to `world_near_z`. The clipper (`clip_emit`, the outcodes, the guard band) takes any positive near
distance (the first-person rig already draws at 0.0117); the floor is `NEAR_Z_CINEMATIC_MIN` 0.01, the smallest a10 asks for, so a10 runs exactly the source values. Dreamcast note: no depth precision issue (the PVR
compares 1/w as float).

**2. Screen fades (x20 `final_words`, tick 3968).** `fade_out 1 1 1 30` turns the screen white for the last 218 ticks; the port drew no fade, so the camera (on the back of the Chief's helmet, 0.005 wu)
showed the cut-open helmet for 188 ticks. OpenCE (CONFIRMED): hs `fade_in` / `fade_out` (`hs/hs.c:10108-10138`, :14563-14605) -> `player_effect_screen_fade_in` / `_out` (`effects/player_effects.c:432-460`:
colour, short ticks, direction, start = game time); `player_effect_get_screen_flash` (:755-771) draws it while `ticks != NONE` and (fading out, or within `ticks`) as a lighten flash of intensity = the cosine
transition (`math/periodic_functions.c:387`, (1 - cos(pi x)) / 2) of elapsed / ticks (1 when ticks is 0), 1 - that for a fade in; a finished fade in clears `ticks` (a fade out holds its colour until the
next fade). The lighten blend (`rasterizer_xbox_screen_effect.c:1259`: ONE, INVSRCALPHA, colour premultiplied by the intensity) equals a plain alpha blend at alpha = intensity. Drawn after the 3D view
(`render/render.c:425-426`), under the letterbox bars (`render.c:217` overlays window). Port: `OP_FADE` (op 24: arg 0 in / 1 out, aux ticks <= 32767, value[0..2] colour 0..1, clamped by the compiler) ->
`cinematic.c update_fade` -> `cinematic_frame_t.fade_argb` (0 none) -> one full screen `rect` before the bars in `level.c` render (cinema mode). a10 has 10 fades in x10 (the opening black fade in at tick 60 over
90 ticks, black dips at the bridge switch 1290-1340, the 0.8 0 1 magenta flash at the hangar switch 3367-3412, black at the cryo switch 5839-5869, white at the end 6759), 3 in x20 (white in at 30, white out at
3968 held to the end) and 5 in x30 (white in at 0, black cut at 483, white out at 2238). Omitted (counted in `cinematics_report.json`): `cinematic_screen_effect_*` (the convolution blur and the
desaturation filter of x10 / x20 / x30) and the rest of `cinematic_stop` (letterbox, input).

**3. Scene clock across a BSP load (x10 hangar baton marine, tick 3382).** Everything of the hangar happens on tick 3382 (bridge destroys, BSP 8, `hangar_marine_2` + batons, camera `baton_1` and `baton_2` over
120 ticks, attach, `X10GroundCrew`). The loop applied that tick, loaded x10hangar, and only the FIRST load restarted the clock, so the next `cinematic_update` jumped by the whole load time and the 120 tick baton
shot was gone. OpenCE: `switch_bsp` loads inside one game tick (`scenario_switch_structure_bsp`); game time does not run on during the load. The user asked: wait for the load before starting that frame.
Port: after EVERY BSP load (`first_frame`), once that tick's audio cues have started, `play_campaign_scene` sets `last` to now (the clock holds) and shifts `diag_cut_start_ms` by the held time (the VERBOSE SYNC
row stays meaningful); it prints `Cinematic BSP <name> load: <ms> ms, scene clock held at tick <n>` for the boot log. Audio: no a10 dialogue line crosses a switch (x10: cor01 ends 1202 < 1305, cor08 3352 < 3382,
sgt08 5839 < 5854; x30: the 349-396 line < 483; x20 has none), so dialogue stays in step; a music loop already playing (x10 bridge loop 1756, x30 1958) runs on through the load and is that much ahead after
it (accepted: background music); the switch tick's new music (x10 1786 at 3382, 1811 at 5854) starts with the pictures.

**4. Keyes' walks.** `build_cinematics.py biped_motion` and `recorded_paths.py simulate_biped clip_for` asked for the exact name `stand unarmed idle`; the captain's graph has only `stand unarmed idle%1` and
`alert unarmed idle%1` / `%2`, so his four recordings were not replayed. Now `recorded_paths.find_clip` uses the runtime's permutation rule (`bake_impostors.find_name_or_permutation` = `src/anim.c
find_name_or_permutation`: exact, else `%0`, else the first), and the path stores the real clip name (`anim_find` matches it). All four play: `keyes_look_1` (1305), `keyes_walk_1` (1706, 3.59 wu),
`keyes_walk_2` (2236, 2.445 wu), `keyes_x10_look_at_cortana` (3061, turns only). New with it: the script teleports Keyes (`object_teleport`, `MOVE`) at 2056, 2176, 2236, 2496 and 3061; a finished path held its last
sample over the flag, so `OP_MOVE` now ends a biped's path (not a seated unit's), like it ends a vehicle's; and at 2496 `keyes_walk_2` still has 35 ticks to run, so the compiler bakes those remaining controls from
the flag as a second PATH (the same rule as a teleported vehicle; counter `recorded_biped_teleported_mid_recording`; HYPOTHESIS: the clip state restarts at the idle). Host replay of the camera against his
head column (0.45-0.65 wu above his feet): the walk shots now show him (`keyes_x10_peer_walk_1` / `_2` all frames in the view cone, `_3` 53 of 190 as he walks out, `display_walk_1b` 200 of 200, was 45), and the
closest any camera comes is unchanged: `keyes_to_cortana_2` 0.097 wu (item 1) and `thats_it_then_1b` 0.139; every other shot stays above 0.18 wu.

Sizes: `cinematics.bin` 69,480 bytes (945 / 236 / 265 events, was 926 / 191 / 264), `cinematic_paths.bin` 92,164 bytes (DCRP, was 79,772: Keyes' five paths), `cinematic_vpaths.bin` unchanged 51,000.
Tests: `tests/test_cinematic.py` (compiler: near, fade, clamps, `cinematic_stop`; runtime `screen` fixture: near clip in the frame, black / white / magenta fade values and the cosine at half way and 0.6,
fade in end, fade out hold, restart; 9 damaged events refused; the real pack: x10 black at 30, near 0.01 at 3000 and 0.0625 at 3400, x20 near 0.01 at 500, white at 4100; the level.c clock hold and near
clip wiring), `tests/test_recorded_paths.py` (permutation lookup, Keyes' paths on the real pack). Editor: `tools/mapeditor/formats.py` `OP_NEAR` / `OP_FADE`, `timeline.py screen_events()` (no actor state).
Boot checklist (dev image):
- x10 opens black and fades in over 3 s (tick 60-150); the bridge and the cryo switches dip to black; the hangar opens with the magenta flash fading out.
- Keyes walks along the display (peer walk shots, display walk shots), then stands where the shot expects him; no jump at the 2496 cut.
- `keyes_to_cortana_2` (Keyes and Cortana, about tick 3235): his head is whole, no back of the skull.
- The hangar: the baton marine shot (`baton_1` to `baton_2`) plays its full 4 s after the load. Boot log: the `Cinematic BSP x10hangar load: <ms>` line; SYNC drift stays near 0 after the load.
- x20 end (`final_words`): the screen goes white over 1 s and stays white to the end, no inside of a helmet; the earlier x20 close-ups (near 0.01 from tick 389) show no cut-open heads.
- x30: white fade in at the start, black cut at the BSP switch, white out at the end.

## x10 cutscene fixes: Keyes' custom animation, crew salutes, the bridge display, space_display, field of view, camera seconds (2026-10-19)

User boot reports on x10. Coded and host tested, a10 cinematics rebuilt and staged (pinned dce-map-editor version "Saved 2026-10-19 20:56", id df630041, 64 actor
overrides: its 60 REPRESENTATION and 21 LOD events are the pin's, not these fixes), **not booted**.

**1. Keyes slides up the bridge ramp as a statue.** Actor 206 plays `how_did_they` (clip 0, 184 frames) from 1510; `keyes_walk_1` (RECORDING + PATH) starts at 1706. The port cleared
`animation_index` only on ANIMATION NONE or CREATE and `level.c cinematic_models` shows the path's clip only when `animation_index < 0`, so from 1694 he held frame 183 and slid along the path.
OpenCE (CONFIRMED): a user animation does not loop (`units/units.c:8038 unit_animation_state_loops`) and cannot be interrupted (`:8013`); the update on which its frame reaches frame_count - 1
(`models/model_animations.c:539`, result 2 `_animation_will_restart_on_next_frame`, enum `:174-181`) sets `apply_state` (`units.c:10441-10445`) and `:10491-10495 unit_animation_set_state(desired)`: the
recording's throttle state (move-front) takes over at start + frames - 1. Port: `cinematic_actor_t.animation_end` = tick + ANIMATION value[0] (frames, already bounded 1..65535 by `validate_event`) - 1;
`cinematic.c end_custom_animations` (each update, after `update_paths`) sets `animation_index = -1` for an actor with `path >= 0` once the tick reaches it. Dreamcast reduction (the remaining difference):
only actors with a baked path leave their clip; an actor without one keeps the last frame, because the port's fallback would be the stand idle where OpenCE's next state is seat aware (the bridge crew's
`pchair-driver idle`, x10_chief `CT-driver unarmed idle`, the x30 harness marines, the lifeboat takeoff). A seated actor with a seat clip path takes that seat clip, which is OpenCE's seat idle.
Editor: `timeline.py` keeps "has a path" (OP_PATH, cleared by CREATE, a free MOVE, recording_kill) and shows no clip once it ended for such an actor.

**1b. Crew salutes.** `x10_crew_salute_1` / `_2` call `custom_animation ... stand_salute` (128 frames) and then `unit_get_custom_animation_time` WITHOUT a sleep, so the recording starts at once; in OpenCE
the unit stays in the user animation (`units.c:8013`) while the recording's clock runs. `bipeds.c:4280-4296`: biped.state is unknown, so `biped_update_turning` neither turns (`:3428`) nor asks for a turn
(`:3511`), and the root motion is the current (user) clip's frame info (`:3643`). The compiler baked the walk as if idle: the PATH moved 127 ticks too early. Now `build_cinematics.simulate_recording` holds
`animation_end - tick` samples (`recorded_paths.simulate_biped held / user / user_frame`), then the throttle's state at frame 0 (`bipeds.c:3604-3636`); the first move of both salute paths is sample 128 (was 10
and 5). Counters `recorded_biped_held_by_custom_animation` 2 and `recorded_biped_custom_animation_without_root_motion` 2: `stand_salute` is not a clip of the crewman's own graph under that name, so the hold
has no root motion (the salute is in place). HYPOTHESIS (unverified): the crew biped has neither `_biped_turns_without_animating_bit` nor a throwing turn (`bipeds.c:3429-3430`), which would let it turn while
held. A re-created object drops its old user animation in the compiler (a new object has none).

**3a. The bridge command display is missing (a10b).** OpenCE draws machine 178 (unnamed, automatic, at (1.1237, -0.0019, 0.3610), a10b .pl row 144). `x10_display` (machine 224) and `x20_display` (244)
stand on the same spot, are not automatic and no script creates them (`objects/objects.c:3927-3931`), so they never exist. `level.c apply_scripted_objects` matched every .pl row to the FIRST objects.bin row of
its kind + model within 0.001 wu^2: rows 144, 146 and 151 all became x10_display and were hidden; `scripted_object_for_placement` (p->script_name) had the same many to one rule, and the device binding bound
all three rows to machine 178's device (the last row's absence won). Fix: `level.c assign_script_names`, once per .pl load over the static rows: every (distance, object, row) pair within the tolerance, nearest
first (exact first; a tie to the earlier object, then the earlier row), each object and each row once (OpenCE: one object per placement, `object_new_from_scenario`). `p->script_name` + new `p->script_manual`
(not automatic) are what `apply_scripted_objects` reads (absent = named and not alive); a row no object claimed is an unnamed placement, always present. The machine device binding now also binds one row per
device: a named row the device of its own name, then each unbound row the nearest free device. objcoll hiding (`objcoll_set_hidden_by_placement`) and `devices_set_absent` follow p->absent as before; the cryo
choreography reads p->script_name. Rows that change over all a10 .pl files (`tests/test_script_names.py`, the Python mirror and the level.c functions on the real rows agree): a10b 144 x10_display -> none
(the display, present), 151 x10_display -> x20_display (absent), 41 pipe_x10 -> pipe, 44 x10_cortana_effect -> cortana_effect; a10a 26-30 and a10f 9-13 looking_panel_* -> *_success; and, not in the
investigation, a10a 74 / a10f 59 cryotube_1 -> x10_tube: cryotube_1 keeps its own row 72 / 57, x10_tube's row (2.8 cm off, cutscene only: `cryo` creates and destroys it) was drawn in gameplay as a
second cryotube_1 that opened with it; now it is absent outside the cutscene, as in OpenCE. Controls (`control_bind_placement`) keep the first match (no co-located control is known).

**3b. a10_space opening, space_display (690-1305, cameras autumn_glory_2a-2e).** OpenCE `autumn_glory_2` creates space_display at 690 at (499.356, -146.372, -27.375). `build_cinematics.py KINDS` had the
keys `machine` / `control`, the inventory's object types are `device machine` (and `device control`), so every machine template was skipped (`object_without_renderable_model` 7). Now: CREATE space_display
690 (model 1704, kind 5, destroyed 1305), x10_light_1-4 at 2933 and x10_hangar_light_1/2 at 4262 (model 1731); the counter is gone; 1704 joins `models_by_bsp` of BSP 7, 1731 of BSPs 0, 1 and 8. No light
fixture table exists in the a10 inventory, so kind 7 is not compiled. Runtime: a cinematic machine is a placement with kind 5 and no device, drawn at its bind pose (`device_posed` needs a device), as a mesh
unless the profile asks for a card; `cinematic_models` hides a static row of the same model within 0.1 wu while the actor lives.

**4. Cutscene field of view (user approved).** OpenCE (CONFIRMED): `main/main.c:1163-1167 set_window_camera_values` gives the rasterizer the vertical field of view 2 atan(0.75 x
`render_camera_get_adjusted_field_of_view_tangent(fov)`), that tangent = tan(fov/2) x 0.85 (`render/render_cameras.c:298-302`); `render_camera_build_frustum` (`:1165-1170`) scales the horizontal by the
viewport's width / height, so at 4:3 the horizontal half tangent is 0.85 tan(fov/2). The port drew focal = 320 / tan(fov/2) (a picture 1.18 times wider). Now `level.c cutscene_focal(fov)` = 320 / (0.85
tan(fov/2)) (`OPENCE_FOV_TANGENT_SCALE`) for `play_campaign_scene` and for the in-level scripted camera (`render`, scam: its camera point fov goes through the same `set_window_camera_values`); `set_camera`
derives frustum_x / frustum_y from focal as before, so the 3D resolution scaler and xsq are unchanged. The player's own view (BASE_HALF_FOV, zoom), the dead camera and the seated chase camera are
unchanged (the user's scope). Editor: `camera.py apply_camera_state('port')` now shows 2 atan(0.85 tan(fov/2)) across (equal to 'opence' at 4:3), `docs/DCE_MAP_EDITOR.md` departures row updated.

**5. Camera transitions run in whole seconds.** OpenCE (CONFIRMED): `camera/camera_scripting.c:283 scripted_camera_set`: camera_time = (short)transition_time / TICKS_PER_SECOND (an integer enum,
`cseries/cseries.h:34`), the timer in seconds (`:297`); `scripted_camera_time` returns timer x 30 (`:370`). 200 ticks take 180, 375 take 360, under 30 jump. `build_cinematics.camera_transition_ticks`
truncates both the interpolation length and `camera_time`; `level.c script_camera_set` truncates the in-level scripted camera (camera_time follows through `campaign.camera_ticks`). x10 gets 20 to 70 ticks
shorter from 2476 on (the script sleeps on camera_time), 225.8 s -> 223.5 s; x20 / x30 unchanged; Keyes' teleport in `keyes_walk_2` is now at 2476 (56 ticks of the walk left, was 35 at 2496).

Sizes: `cinematics.bin` 72,216 bytes (1002 / 236 / 265 events, was 69,480, 945: +7 machine CREATEs, +50 profile events), `cinematic_paths.bin` 92,372 (was 92,164), `cinematic_vpaths.bin` 51,000 and
`cinematic_anims.pak` 1,222,628 unchanged. Runtime: `cinematic_actor_t` +4 bytes (128 actors: 512 bytes), `placement_t` unchanged in size (script_manual fills padding).
Tests: `tests/test_cinematic.py` (runtime `animpath` fixture, real pack Keyes at 1690 / 1800, camera seconds incl. every real CAMERA a multiple of 30, the x10 machine CREATEs), `tests/test_recorded_paths.py`
(the held recording; Keyes' PATH ticks 2476 / 3041), `tests/test_script_names.py` (new: mirror diff over the real .pl files, the level.c functions on synthetic and real rows, wiring),
`tests/test_camera_angles.py` (cutscene_focal frustum = OpenCE's, wiring; the shot checks use 0.85 tan(fov/2)), `tests/test_mapeditor_camera.py` (the 'port' fov).
Boot checklist (dev image):
- x10 bridge, Keyes from about 1700: he walks up the ramp with his walk clip (legs moving), not a gliding statue; around 1693 he finishes `how_did_they` first.
- The two saluting crewmen (1866 / 1916): they finish the salute in place, then walk off; no sliding while saluting.
- Bridge shots (a10b, x10 and x20): the command display (grid / trajectory) stands at the front of the bridge; the bridge pipe and the Cortana effect still look as before.
- a10_space opening (690-1305): the space display appears with `autumn_glory_2a`; the bridge lights (2933) and the hangar lights (4262) show as models.
- Every cutscene shot looks narrower than before (about 15 percent less across), framing like the Xbox; check the technicians' booth and keyboard close-ups near the end of x10 (the investigation's
  `booth_hi` / `keyboard_med` estimate: the assistant covers about 27 / 32 percent of the frame, was 30 / 37).
- Camera moves are slightly shorter (200 tick moves take 6 s); dialogue still matches the pictures after the hangar switch.
- a10 gameplay: the player's cryotube opens as before, and only one tube stands at the Chief's spot (the duplicate x10_tube is gone); the tutorial look panels still react.

# Self-lit glow tuning (2026-10-19, user ruling)

Not OpenCE (the retail shaders animate through their own functions and maps); vertex-colour scale only, no polygons or passes (`level.c update_glow_time`).
- The Autumn's engine exhaust (`poa engine exhaust`, BSP, `XF_ENGINE`): was a constant full-bright blue, now 0.58 x a slow pulse plus a shimmer that runs along the plume (phase from the vertex position).
- Cortana's chip stand and hologram effects (`scenery\cortana_chip\cortana_chip`, `cinematics\effects\cortana effects`, additive parts): about 0.42 of full white with a breath, a shimmer and an occasional quick dip.
- Not verified on screen. If the 'white glow on the stand' is a different object, `m->holo` (name test in `level.c`) is the one place to add it.
