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
and the P-C1 ground adapter hypothesis behind the Pelicans (see "Recorded vehicle movement"). Relative cameras use a static actor transform. The scripted camera shake and rumble (`player_effect_*`) are played since 2026-10-22 (docs/archive/campaign/CUTSCENE_CENSUS.md C4). Some async cosmetic threads and the cinematic screen effects (convolution blur, desaturation filter) remain omitted; the near clip distance and the screen fades are played (2026-10-19, see the section at the end).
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

Dialogue is converted at 11025 Hz (docs/archive/audio/AUDIO.md). Four pooled voice / loop streams (docs/archive/audio/AUDIO.md "Cutscene audio" item 1, 2026-10-22): lines and looping sounds overlap as in OpenCE; when all four are busy the lowest priority class goes. First loop track supported; alternate/multiple tracks not mixed. ADPCM clips restart decoder at loop boundaries; small scheduling gaps possible. Streamed versions now use the source played mask and skip fractions (DCDL v2); exact source pitch selection and random seed still differ. Real hardware audio timing still needs checking.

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

Hard limits: 8,192 audio entries, 256 loops; four 16 KB mono streams, 64 KB AICA reservation total. Main RAM includes 64 KB stream callback storage plus KOS stereo separation buffers and compact index. Optional `dialogue_enqueue()` FIFO holds 16 pending lines. Root campaign queue separately owns pause/resume policy.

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

**Cap 2026-12-07 (F-VISOR-4X-CAP, her order, perf):** the visor is never finer than the 4x alternative; the 16x is not drawn (cutscenes included) and not baked any more, so the levels above read "visor 4x" wherever they say 16x. The 16x row in the table below is kept as the measurement it was.

## What OpenCE does (CONFIRMED from source)

| Step | Source | What it establishes |
|---|---|---|
| soso branch, reflection fraction | `source/rasterizer/xbox/rasterizer_xbox_models.c:1736-1761` | `camera_distance` = (model centroid - camera) . camera forward; `reflection_cutoff_distance == 0` gives fraction 1 (the visor: cutoff and falloff are both 0) |
| tint constants | `rasterizer_xbox_models.c:2082-2127` | perpendicular rgb = shader tint x `lighting.reflection_tint.rgb`, alpha = fraction x brightness x `lighting.reflection_tint.alpha`; same for parallel; `c[-81]` = perpendicular - parallel, `c[-80]` = parallel. `rasterizer_model_ambient_reflection_tint` (hs `rasterizer_model_ambient_reflection_tint`) would replace both by a flat tint (:2155-2175); a10 and x10 scripts do not call it |
| vertex program | `rasterizer_xbox_vertex_shaders_data.inc`, program 9 at byte offset 0x918 (45 instructions; programs are one header dword `count << 16 \| 0x2078`, `count` x 4 dwords, one pad dword), decoded with `port/linux/src/nv2a_vsh.c` (a throwaway harness around `nv2a_vertex_shader_to_glsl`) | world position and world normal through the node matrices; `E = c[-92].xyz - position` (camera, w = 2.0, `rasterizer_xbox.c:2806-2810`); `oT3 = R = 2 (N.E) N - E` in WORLD space, not normalised; `cos = dot(N, E/|E|)`; `oD1 = cos * (perp - para) + para` (rgb and alpha), clamped by the rasteriser. Programs 10 (point lights) and 17 (planar fog), which `_rasterizer_model_draw` picks instead near point lights or in planar fog (:2030-2062), also write `oT3` and `oD1` (not traced further: HYPOTHESIS that they are the same maths) |
| pixel shader | `rasterizer_xbox_models.c:729-1064` `set_environment_shader_pixel_shader`, called for a soso at :2319 | texture modes 2D, 2D, 2D, CUBEMAP. Stage 0 dots the multipurpose map with `0x00FF0000` (red, the reflection mask) into R1 and with `0x0000FF00` (green, self illumination) into R0. Stage 2 alpha: `R1.a = R1.b * V1.alpha`. Stage 4: `T3 = cube(oT3) * V1.rgb`. Stage 7: `colour = base * detail * V0 + T3 * R1.a`. So the reflection added to the lit base is **cube(R) x V1.rgb x (RED x V1.alpha)**. (An earlier note guessed the weight also takes V1.alpha: confirmed.) |
| default lighting tint | `source/objects/object_lights.c:471-484`, :2347-2353 | `default_object_lighting.reflection_tint_color` = { alpha 0.5, 1, 1, 1 }; with lightmap samples alpha = clamp(1.5 x lightmap brightness + 0.25), rgb = clamp(3 x diffuse + 0.5) x clamp(2 x lightmap + 0.25) |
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
(`detail_entry` reason "mask", docs/archive/graphics/DETAIL_MAPS.md), so the armor's diffuse stays exactly as it was: the reflection is only the additive term (colour = base x detail x lit + cube x V1 x RED, of which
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
  has it), no z write, depth GEQUAL, nudged nearer by `ENV_Z_BIAS` (1.0006 since the model depth ladder, docs/archive/graphics/DETAIL_MAPS.md) so equal z survives the rasteriser's rounding. The header is built per draw (no per texture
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
| Lighting reflection tint = the default (0.5, 1, 1, 1) | SUPERSEDED by the object light grid (section "Object lighting grid" below: the tint now comes from the lightmap under the Chief when the BSP has a `.dcl`; this row is the no-file behaviour) | (earlier analysis, kept:) the port exports no lightmap sample for objects (`object_lights.c:2385-2391` would give alpha 0.7 to 1.0 in a lit room), so the reflection may differ from a lit Xbox object. Review 1 said 1.4 to 2 times dim; that counted only alpha (`1.5 b + 0.25`) and not the rgb factor (`clamp(3 diffuse + 0.5) x clamp(2 lightmap + 0.25)`, same lines): the reflection multiplies alpha x rgb, which for a grey lightmap brightness b and a diffuse of 0.1 (the object's diffuse is not known here, HYPOTHESIS) is about 0.3 at b 0.2, 0.5 at b 0.3, 0.8 from b 0.5, against the constant 0.5, so the default sits in the middle and is not changed. `_object_artificially_bright_bit` (`object_lights.c:2634`) would give alpha 1. The knob is `ENV_LIGHT_ALPHA` / `ENV_LIGHT_RGB` in `src/env_reflect.h` |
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
| Texture animation of the visor | none by data | the visor shader has no animation; an animated model shader gets one ("Texture animation" below) |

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

## What OpenCE does (CONFIRMED from source, `<OpenCE checkout>/source`)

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
* Not done: the indoor fog screen, the far clip clamp to the opaque distance when density is 1 (`render.c` :473-487; the draw distance option
  keeps the clip). Planar fog: see below.

### Planar fog (2026-10-21, a10 only; REMOVED 2026-10-25)

**Halo: DCE DEPARTURE, her ruling 2026-10-25 (a10 Autumn, every mode, campaign too): the planar fog is off.** The smoke in the deep corners where the Covenant appear is gone; `level.c PLANAR_FOG_ENABLED` is 0 (no fog pass, no model fog queue), `export_planar_fog.py ENABLED_MAPS` is empty (no .dcf is written), the OBJECT DETAIL gate below no longer matters. The dark area lighting (lightmap layer, lamps) is unchanged. OpenCE does draw this fog; the code below stays for a later return (set both back). What follows is how it worked.

OpenCE (CONFIRMED, citations in `src/planarfog.h`): one planar fog per window, the CAMERA cluster's (`render.c:468-475`, `structures.c:937-1104`:
designator NONE / bit 15 a fog plane / a region alone = fully fogged); world surfaces get a separate pass (`rasterizer_xbox_environment_fog.c:569-734`,
ZFUNC EQUAL, no Z write, ONE / INVSRCALPHA) with p = Pmax ((1 - Pe) g(u) g(v) + Pe g(u)), u = view depth / opaque distance, v = depth past the plane /
opaque depth, Pe the camera's own depth, g(t) = sin^2(pi t / 2) (the globals' 'planar fog density' bitmap, decoded); the colour Cp (1 - Ae a) with the
atmospheric fog a. Models fog in their own shader per vertex (`rasterizer_xbox_models.c:689-705`, program 17).

Port: `tools/assets/export_planar_fog.py` writes bsp/<name>.dcf (planes, regions, fog tags; the clusters' designators were already in the .dcb);
`level.c draw_planar_fog` re-draws the opaque chunks the base pass drew through `draw_chunk`'s detail path (the base pass's positions: equal z, GEQUAL)
with `pfog_fill`'s per vertex density as the vertex alpha (`pack_color`) and SRCALPHA / INVSRCALPHA, fog off (the base pass carried the table fog).
a10a: the 'smoke' fog (colour 0.35 0.36 0.25, at most 50%, opaque 6 wu away and 5 wu past the plane y = -23.35) in 15 of its 33 clusters.
Models: the opaque model pass queues each model drawn whole that the fog reaches (`pfog_model`, its pose, LOD and tier; skipped when the
camera and its whole sphere are on the clear side, as OpenCE's `render_objects.c:1227-1232`), and `draw_planar_fog` draws their opaque parts
again through `draw_part`'s detail path with `planarfog_density_view` (the plane in view space, `planarfog_view`; OpenCE evaluates the
models' fog per vertex too). Dreamcast departures: per vertex, not per pixel (the walls' fog follows their triangles); a second pass instead
of the model shader's own term (same colour); at most PFOG_MODEL_MAX 24 models (nearest first) and PFOG_SKIN_SLOTS 6 posed ones a frame;
translucent parts get no fog (OpenCE fades them by (1 - a)(1 - p)); only a10 is exported (`ENABLED_MAPS`: the other maps' fogs need their
own go and a boot of the pass's cost). Host tests: `tests/test_planarfog.py` (+ `planarfog_test.c`).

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
shadow vector, `object_lights.c:2392-2406`), OpenCE's vector for the new value 16 CAST (Fidelity and Xtreme presets; HALOCFG v20 migrates a saved Fidelity /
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


## Shadow volumes (CE fidelity plan Phase H, 2026-10-21, host tested, boot pending)

**Hero limbs, rim blob and the experimental head self-shadow (user requests 2026-10-21, after the second boot; dev image 16:48 had the limbs).**
- 4 / 8 VOLUME: each hero casts exactly four limb volumes, the head, the torso and both arms (bip01 head 12, spine1 6, l / r upperarm 13 / 14: the same
  node indices in the cyborg, captain and marine_armored tags), all straight DOWN (world -z), not along the light, so the head and arms always shade the
  hero's own body. 16 VOLUME keeps the 14 largest node spheres along OpenCE's shadow vector.
- Cutscenes only (user ruling 2026-10-21, later the same day): every VOLUME value draws hero limbs and caster prisms only in a baked cutscene (cinema_mode)
  or an in-level scripted one (cinematic_on); gameplay, seated heroes included, keeps the round shadows (`level.c shadow_in_cutscene`).
- A hero whose limbs drew also keeps a soft round blob under them, 1.3 x the radius at 0.55 of the darkness (`HERO_BLOB_SCALE`, `HERO_BLOB_INTENSITY`):
  the modifier volume itself cannot be feathered (each pixel is inside or out; one cheap-shadow scale for the frame), so the blob gives the floor a soft rim.
- EXPERIMENTAL soft head self-shadow (not OpenCE, objects never receive object shadows there): `level.c head_ss_part_vertices` darkens every hero vertex
  below the head along world down by a feathered column (core 0.7 x the head sphere radius, gone at 1.8 x, fading out over 1.4 wu, at most 45%), per
  vertex after the lighting, the head's own vertices excluded. A cutscene rule of its own (user 2026-10-21, later): the Chief, Keyes and Johnson in any cutscene on
  every OBJECT SHADOWS value but OFF, hard shadows or not (no VRAM: `level.c shadow_soft_hero`). Tune or drop on the user's boot.
- SOFT LIMBS (user 2026-10-21: "add it as an additional option for testing"; the question was whether planar fog could act as a soft volume: the fog pass is
  per vertex density plus a second blended pass, so the same per vertex softness with no resubmit is the column in the vertex colour). OBJECT SHADOWS
  value 8, "16 + SOFT LIMBS": the head column above from each of `sv_four_limbs` (head, neck, torso, both arms), the darkest one per vertex, a limb's own
  vertices excluded (the head's ramp in). Per vertex per limb: one `shz_vec3_dot2` (t and |p|^2), `shz_sqrtf` (fsrra), `shz_smoothstepf_safe`. VERBOSE
  "soft" ms on the ms AI row times `head_ss_part_vertices` (the head-only shadow too). Not OpenCE (a labelled departure, as the head shadow).
- Soft self-shadow rework 2026-10-21 (user: "cannot see the soft shadows barely"): every cutscene character on every OBJECT SHADOWS value but OFF, core x0.2, FULL LIMBS (9) and LIGHT LIMBS (10, along OpenCE's shadow vector), the floor blob wide and centred under the posed body. Trace, cost estimate and boot checks: docs/PERF_NOTES.md "Soft self-shadow rework".
- User boot 2026-10-21 (soft limbs: "really nice, but a weee bit hard to see and can sorta flicker. Keyes' shadow starts from his lower eye"): HEAD_SS_DARK
  0.45 -> 0.6; each column fades in over HEAD_SS_TOP 0.5 x its sphere radius below the limb centre (it started hard at the centre's height, and a vertex
  bobbing across that plane flickered); the head's own vertices from HEAD_SS_START 0.7 r (was 0.35 r: Keyes' lower eye), full over 0.3 r. Same boot: the
  volume hero's blob is straight down (centred under the limbs, not along the shadow vector) at HERO_BLOB_SCALE 1.7 (was 1.3); riders (seated, AI in a
  vehicle) cast no blob; vehicles a dark feathered box (`shadow_box_texture`, VEHICLE_SHADOW_SCALE 1.1 x the box, VEHICLE_SHADOW_DARKEN 0.45 x the
  shadow colour, straight down, never a volume prism).

**User boot 2026-10-21 (first boot of Phase H): the hero self-shadows were approved ("amazing"); changes the same day, HALOCFG v24.** Other characters' caster prisms
read as squares and vehicles lost their shadow (a prism that drew nothing still suppressed the disc). Now: every caster's round shadow is a disc on world axes, vehicles
included; the caster prism (16 VOLUME only, the user kept it there) is an octagon (`SV_CASTER_SIDES` 8, 28 triangles) so it reads round; a prism or a hero that
draws nothing falls back to the disc. OBJECT SHADOWS gains 4 VOLUME and 8 VOLUME: hero volumes for at most 4 / 8 heroes, cutscenes only (the user: Balanced and
Fidelity "cutscenes ONLY"), the other casters the disc (straight down at 4 VOLUME, leaning at 8); 16 VOLUME keeps up to 16 heroes, speaking characters, seated
heroes and the round prisms. Presets: Balanced 4 VOLUME, Fidelity 8 VOLUME, Xtreme 16 VOLUME. VRAM: Balanced now opens the modifier list too (262 KB at
640x480 AA 2X): check the VERBOSE TEX row on the Balanced default.

User ruling 2 (`docs/archive/graphics/CE_FIDELITY_PLAN.md`): PVR modifier volumes reopened for ground shadows and hero self-shadow (overrides `docs/archive/graphics/DC_VISUAL_WINS_PLAN.md` "shadow volumes deferred", recorded there). Code: `src/shadow_volume.c/.h` (portable), `src/level.c` `draw_shadow_volumes`, `sv_send`, `shadow_prepare`, `shadow_hero_of`, `shadow_hero_capture`, `level_pvr_start`, `prim_world`.

**OpenCE (CONFIRMED, `<OpenCE checkout>/source`).**
- `render/render_objects.c:847-920 render_object_shadow_end`: the shadow is applied inside a box along the shadow vector (`shadow_matrix.up`), from 0.5 r above the centre to 4 r below, r wide on the two other axes, handed to `structure_render_shadow` (`structures/structure_render.c:1085`): only the BSP receives. Objects never receive object shadows.
- `render/render_objects.c:666-679`: the shadow pass draws the model at 0.3 x its level-of-detail pixels (a lower LOD). The port has no silhouette pass; the limb prisms come from the node spheres (`model_bounds.h`), which need no LOD.
- `devices/devices.c:268`: devices are shadowless (`shadow_caster` already skips machines).
- Fade and colour as the disc (`shadow.h`: `render_objects.c:1145-1185`, `:759-803`).

**What the port does (DREAMCAST ADAPTATION).**
- OBJECT SHADOWS keeps one byte: value 4 `16 CAST` (Fidelity) now also opens the opaque modifier list for the heroes; new value 5 `16 VOLUME` (Xtreme, HALOCFG v23, `old_preset_values` migration). `menu.c video_shadow_volume` = 0 / 1 heroes / 2 everything.
- PVR: `level_pvr_start` sets `opb_sizes[PVR_LIST_OP_MOD] = PVR_BINSIZE_8` only for those two values. VRAM = 32 B x tiles x (1 + 6 overflow) x 2 (texture pool view): 320x240 AA 2X 70 KB, 640x480 131 KB, 640x480 AA 2X 262 KB (of a ~1.8 MB pool, `docs/PERF_NOTES.md`). Printed as `PVR: OP_MOD list on ... KB` and on the VERBOSE GPU row (`VOL <KB> <volumes> vol <tris> tri <heroes> hero sc <factor>`). A value changed in the pause menu applies at the next level load (the row says `VOL reload`).
- Cheap shadow mode: the 32 B vertex stays; `prim_world` ORs `PVR_TA_CMD_MODIFIER` (bit 6 clear = cheap shadow) into the opaque BSP headers (`draw_list` chunk walk) and, 7b, into a captured hero's opaque part headers. One `pvr_set_shadow_scale(true, f)` per frame: f = 1 - darkness(shadow colour) x intensity x fade of the nearest caster drawn (`sv_shadow_scale`, luminance form of the disc's per channel lerp), floored at 0.4 (`SV_SCALE_MIN`), stepped 15% per frame (`sv_scale_step`). One factor for all volumes is the hardware's limit (and SA2's method).
- Frame order: opaque list, `draw_shadow_volumes` (opaque modifier list), translucent list. Each volume: "other polygon" header, its triangles but the last, "inclusion, last polygon" header, the last triangle (KOS `examples/dreamcast/pvr/cheap_shadow`). A frame sends at most 1536 modifier triangles; each takes 64 B (2 vertex units) plus 2 headers per volume, charged off the translucent list's vertex budget (`mod_vertex_charge`: the lists share the 2 MiB TA buffer).
- 6 VOLUME: `sv_caster` = OpenCE's box with the disc's footprint (characters a 2 rho square on world axes, vehicles their box on their own axes) as cross-section, 12 triangles, from the caster centre along the shadow vector to the hit + 0.15 wu + footprint x tan(floor tilt). Hard edged, no fade along the projection: drawn while the disc's fade would be at least 0.5. No disc for any 16 VOLUME caster.
- 7a heroes (Sonic Adventure 2 method from sa2b-render-fix: small closed prims per limb, one global intensity): 16 CAST the Chief (`m->chief`), Keyes (`characters\captain\captain`) and Johnson (`characters\marine_armored\marine_armored` with placement variant 100, `build_cinematics.py` VARIANT); 16 VOLUME also every speaking cutscene character (`placement_t.non_speaking` 0). Cortana never; corpses never. Only where the hero is a placement: cutscenes and the seated Chief (the first person Chief never is one). `shadow_hero_capture` takes the 14 largest node spheres (`sv_pick_nodes`; Keyes' captain has 34 nodes) to view space through this frame's node matrices; `sv_limb` builds a 6-sided prism (20 triangles, half width 0.6 x the sphere radius, HYPOTHESIS to tune) from under the sphere along the shadow vector to past the plane the placement's shadow ray hit. A hero gets no disc. At most 4 heroes a frame.
- 7b self-shadow (labelled DEPARTURE from OpenCE, the user's ruling): the hero's opaque parts carry the modifier bit, so a limb under another limb's prism (the legs under the torso) darkens. A prism starts under its own sphere, so a limb never darkens itself.
- Near clip: `sv_clip_near` cuts each convex prism at the near plane and closes it with a cover fan on the plane (a camera inside a volume would otherwise invert it); off-screen volumes are skipped by an outcode test.

**HYPOTHESIS / not verified.** Demul's support for the cheap-shadow modifier list (VERBOSE VOL counts volumes but the floor does not darken = the emulator ignores it). The limb width (0.6 r), margin (0.15 wu) and floor of the factor (0.4) are guesses to tune at boot. Washout with armour reflections: the Chief's env / matcap passes are translucent passes over the darkened opaque base and are not darkened themselves (only opaque polygons take the bit), so an additive chrome highlight stays bright inside his self-shadow; whether that reads as washout needs a boot look (Fidelity cutscene, Chief close).

**Boot checks (dev image, the user boots).** (1) Xtreme preset, a10 cryo cutscene with VERBOSE: GPU row shows `VOL 70KB n vol m tri h hero`; hard shadows under the Chief / Keyes / crew, legs darker under the torso. (2) Xtreme gameplay: marines' and Covenant shadows hard and leaning, no soft disc. (3) Fidelity (640x480 AA 2X): VERBOSE TEX `free` / `shrunk` against a Balanced boot of the same spot (the 262 KB cost); if textures shrink visibly, report it (the plan's gate: 16 VOLUME at 640x480 only with room). (4) Camera inside a shadow (walk the first person view through a marine's prism): no inverted dark screen. (5) `UPFAIL` stays where it was.

## World Series shadows (OBJECT SHADOWS WORLD SERIES (LOW), value 11; user 2026-10-22, host tested, boot pending)

**CORRECTION (piece 5, 2026-10-22, the user's boot of batch 9: "World Series looks broken with holes ... triangle holes", Captain Keyes close-up).** The screen space sweep described below (Brooks' Ren_ShadowStrips) is NOT what ships: measured on Keyes (bind pose, the a10 models.pak far / near meshes, a level camera, `ws_holes.py` beside this repo's scratch notes; full figure 2 wu, close-up 0.55 wu) it shades 0.2 % of the floor (81 of 41,206 pixels) and 34 % of the near mesh's own pixels (16 % in the close-up), in the far mesh's big triangles: its columns have the constant depth of the triangle that casts them, so they reach only what lies at the body's depth: his baseball camera looks down on a field, a cutscene camera at head height does not. The hero's own parts were receivers (7b), which made the holes. Shipped now: the world space extrusion of the first version (lit triangles dropped along the light to the floor plane; the same Keyes figure gives a body-shaped floor shadow), no modifier bit on a mesh hero's own parts (the soft limb shade is the self shadow), his softer grey and colour kept. The text below describes the sweep and the first version's numbers; read it with this correction.

**Request.** The user asked for John Brooks' World Series Baseball 2K2 (Dreamcast) character shadows as an OBJECT SHADOWS value, then (after the first version, which built classic light-facing volumes) for "the World Series actual shadow method": its colour, its limbs (the body's outline, no octagonal limb blocks), its softer grey. Brooks' files are in `third_party/JBrooksBSI/` (NOTICE.md: used with permission). Credit: "Used with permission by John Brooks" in the menu help text of the WORLD SERIES values and the README row (pinned by `tests/test_shadow_names.py`), and the credits roll.

**What his code does (`Render.c`, read for this change).** `Ren_ShadowNonMorph` (:1066-1170) skins every segment of the player (the same transform as the drawn mesh, a lower LOD) and hands each segment's triangle strips to `Ren_ShadowStrips` (:379-990). Per strip, one modifier volume (`KMY_OBJ_NORMAL_MODIFIER` ... last triangle `KMY_OBJ_LAST_MODIFIER | KMY_VOLUME_INSIDE_LAST`, culling none): every strip triangle as it is, and for each new strip vertex a triangle from the new edge to ONE apex, `fShadowX` = the strip's first vertex x, `fShadowY` = 100000240 (1e8 px below the 240 line), `fShadowZ` = the object's reference vertex 1/w; every 1/w (triangles and apex) times `fShadowZScale` = 499 / 500. No lit test: every triangle casts. The volume is thus a column swept from each triangle straight down the screen at the triangle's own depth: it darkens what lies below it on screen AND at the body's depth (the body under an arm, the field at the feet), nothing behind. The receivers are two-volume polygons (`KMY_OBJ_SHADOW_POLYGON`, intensity mode): inside a volume the second intensity is the ambient alone (`Ren_fAmbient` 0.40, :1940), so a shadowed surface keeps 40-100% of its lit brightness and its texture colour (the "softer grey"), with the in-shadow face colour 0.41 / 0.41 / 0.45 (the colour).

**OpenCE (CONFIRMED).** `render/render_objects.c:666-679`: the shadow pass draws a lower LOD: the volumes come from the far mesh (the Chief's: 153 triangles), never the near tier. `render_objects.c:847-920`: the shadow follows the shadow vector (objlight `shadow_dir`). OpenCE objects never receive object shadows; the body self-shadow is the port's labelled departure (shadow_volume.h), as in every HEDGEHOG value.

**What the port does (`src/shadow_mesh.c/.h`, derived and labelled; `level.c ws_capture` / `ws_part` / `ws_send` / `sv_emit_screen`).**
- Capture: the opaque model pass walks the hero's far geometry (`draw_regions` with `ws_cur`), `ws_part` skins it to view space and welds by bind position (a texture seam is not an edge). Every triangle belongs to the one posed-body volume. OpenCE renders the shadow model as one draw; this also avoids splitting a blended skin at its first-corner bone, which made modifier-parity strips.
- Volumes (`sm_volumes`): EVERY lit triangle of the posed body is one closed volume. Its inner edges carry two identical sides to the same apex and cancel in the crossing count, so only boundary edges (used an odd number of times) get a side: fewer triangles, the same volume.
- Send (`ws_send`): vertices projected, 1/w times `SM_PUSH` (499 / 500); per node the apex `SM_APEX_REACH` (1e8) px from the node's first vertex along the light's SCREEN direction, at the hero's middle depth times `SM_PUSH` (`sm_apex`); emitted in screen space (`sv_emit_screen`; `sv_emit` projects then calls it). DREAMCAST / ENGINE ADAPTATION: his column runs straight down the screen (a broadcast camera under a high sun); Halo's cutscene cameras roll and look down, so the column follows OpenCE's shadow vector as projected at the hero (straight down when that is degenerate). No floor ray or plane is needed (his depth slab bounds the shade).
- Colour and grey (WORLD SERIES (LOW)): the cheap-shadow list has ONE grey factor, so it is floored at `WS_SHADE_MIN` 0.6 (his 40-100%, about 60% on a body: HYPOTHESIS, tune at boot), and the soft limb shade on the cutscene bodies darkens toward his 0.41 / 0.41 / 0.45 (`ws_tint`, CPU per vertex). The floor shade stays grey: the two-volume tint on every receiver is WORLD SERIES (HIGH) (piece 4).
- Limits: 192 welded vertices, 320 triangles, 512 boundary edges, 48 nodes, `WS_HEROES` 4 a frame; over a limit, a vertex behind the near plane (he returns from the object), or the frame's `SV_FRAME_TRIS` budget short: the hero keeps its HEDGEHOG limb prisms.
- Numbers (ESTIMATES, not measured): the Chief's far mesh 153 triangles + about 100 node boundary edges = about 250 modifier triangles a hero (the first version: about 230; the limb prisms: 280).

**WORLD SERIES (HIGH), value 12 (piece 4).** The colour on every receiver, his two-volume mode: `pvr_set_shadow_scale(false)` (normal modifier mode), each receiver header from `prim_world` (only while `prim_mod_cmd`: the opaque BSP, a hero's opaque parts) gets `PVR_TA_CMD_MODIFIERMODE` and `mode2_1 / mode3_1` = its own words (same texture, blend, fog inside), and every vertex after it is 64 B (`pvr_vertex_tpcm_t`): the first half as before, the second (`ta_vertex_inside`) the same uv, the colour times `ws_inside` (0.55 / 0.55 / 0.60: 0.41 / 0.41 / 0.45 relative to blue at the ~0.6 of his ambient-only light), the same offset colour. `ta_mod2` is the switch: set by `prim_world` for such a header, cleared by `level_prim` (the file's `pvr_prim`) for any other header, read by `ta_vertex`, `emit`, `mstrip_send` and the `chunk_strips_*_m2` copies (the 32 B loops stay as they were: the BSP stream with HIGH off is unchanged). Each 64 B vertex costs two units of the 32 B `LIST_VERTEX_BUDGET` (verts_left), so with HIGH on the floor gets about half the vertices (DREAMCAST COST, the user's informed choice; opt-in, in no preset). VERBOSE: `m2` on the VOL row (two-volume vertices a frame), the VTX row's peak KB for the TA buffer. Brooks' receivers are intensity mode (one float, colours in the header) and keep 32 B; ours carry per-vertex RGB (lightmap colour, lights, fog), which intensity mode cannot hold, hence the packed-colour 64 B type. Boot checks: (6) WORLD SERIES (HIGH): the shade on the floor and the armour is blue-grey, textures still visible; no garbage polygons (a 64 B vertex after a 32 B header shows as torn triangles: report the map and shot); `m2` and the VTX peak against WORLD SERIES (LOW) in the same shot; far floor chunks missing in big rooms is the expected cost.

**HYPOTHESIS / not verified.** The look of a column along a leaning light; `WS_SHADE_MIN`; that 1e8 px apex coordinates bin correctly on the PVR when they are not straight down (his are only ever +y); how far the depth slab reaches on a floor seen from above.

**Boot checks (dev image, the user boots).** (1) OBJECT SHADOWS WORLD SERIES (LOW), a10 cryo cutscene, VERBOSE GPU row `VOL ... hero n mesh m` (m = heroes on their mesh). (2) The Chief's head and arms shade his chest and sides; a dark patch at his feet with his outline; nothing on walls far behind him. (3) The shade reads as soft grey, the limb shade on the armour faintly blue. (4) A camera close to a hero: no dark screen (the limb prisms take over). (5) Frame time against FOGGY HILL in the same shot; `mesh` ms.

## Cutscene camera angles (2026-10-19)

User boot of the dev image: the x10 cryo room camera was far too low (the Chief out of frame), the Chief's tube exit and the technicians' booth looked at the floor or ceiling, and close-ups ended inside faces. The hangar looked right.

Cause (CONFIRMED by source and by the shipped data): a cutscene camera point stores OpenCE's (yaw, pitch, roll). `camera/camera_scripting.c:288 scripted_camera_set` builds forward and up with `vectors3d_from_euler_angles3d` (`math/real_math.c:391`) -> `matrix4x3_rotation_from_angles` (`math/matrix_math.c:656-686`): forward = (cy cp, sy cr - cy sp sr, cy sp cr + sy sr), up = (-sp, -cp sr, cp cr). The port read the three numbers as a plain yaw / pitch / roll (`level.c set_camera`: forward (cp cy, cp sy, sp), roll about forward), which is another rotation: it differs by 56 degrees on average in the cryo BSP (hangar 12, bridge 15), 92 of the 292 points by over 20 degrees. At the cryo exit the port pointed 25 to 35 degrees too low.
Fix: `cinematic_camera_angles` (`src/cinematic.c`) converts once at load, for every `OP_CAMERA` event and every `cameras.bin` row (`level.c camera_points_load`), to the angles `set_camera` reads, giving the same forward and up. The files keep OpenCE's angles because the map editor reads them. Interpolation stays linear in the converted angles (OpenCE eases forward and up with a quintic: the documented departure).
Tests: `tests/camera_angles_test.c` + `tests/test_camera_angles.py` (20000 random poses and all 292 points, worst error 1.5e-5; the cryo, booth and tutorial exit shots frame their targets with OpenCE's reading and miss with the old one).
Open decisions, not done: the field of view (done 2026-10-19, see "x10 cutscene fixes" below); `camera_set_relative` for x30: done 2026-10-21. OpenCE camera_scripting.c scripted_camera_update places the camera point relative to the object's bounding sphere centre (objects.c:3085, node 0's matrix applied to the tag's bounding offset) EVERY tick, world axes, the point's own orientation. The old bake rotated point and orientation by the actor's yaw once, at the call, and never moved: x30's shots of the flying lifepod and the Autumn (483, 1515-1635, 1907-2053) showed the planet. Now `build_cinematics.py` emits OP_FOCUS (27: the object, its bounding offset) before the CAMERA, `cinematic.c` carries it in the frame and `level.c cinematic_focus` resolves the centre on the posed actor each frame (one-frame pose lag none: after cinematic_models). The map editor's timeline still previews those points as absolute. (`cinematic_set_near_clip_distance`: done, next section.)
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
showed the cut-open helmet for 188 ticks. OpenCE (CONFIRMED): hs `fade_in` / `fade_out` (`hs/hs.c:10114-10144`, :14563-14605) -> `player_effect_screen_fade_in` / `_out` (`effects/player_effects.c:432-460`:
colour, short ticks, direction, start = game time); `player_effect_get_screen_flash` (:755-771) draws it while `ticks != NONE` and (fading out, or within `ticks`) as a lighten flash of intensity = the cosine
transition (`math/periodic_functions.c:391`, (1 - cos(pi x)) / 2) of elapsed / ticks (1 when ticks is 0), 1 - that for a fade in; a finished fade in clears `ticks` (a fade out holds its colour until the
next fade). The lighten blend (`rasterizer_xbox_screen_effect.c:1361`: ONE, INVSRCALPHA, colour premultiplied by the intensity) equals a plain alpha blend at alpha = intensity. Drawn after the 3D view
(`render/render.c:434-435`), under the letterbox bars (`render.c:220` overlays window). Port: `OP_FADE` (op 24: arg 0 in / 1 out, aux ticks <= 32767, value[0..2] colour 0..1, clamped by the compiler) ->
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
OpenCE (CONFIRMED): a user animation does not loop (`units/units.c:8079 unit_animation_state_loops`) and cannot be interrupted (`:8013`); the update on which its frame reaches frame_count - 1
(`models/model_animations.c:539`, result 2 `_animation_will_restart_on_next_frame`, enum `:174-181`) sets `apply_state` (`units.c:10488-10492`) and `:10491-10495 unit_animation_set_state(desired)`: the
recording's throttle state (move-front) takes over at start + frames - 1. Port: `cinematic_actor_t.animation_end` = tick + ANIMATION value[0] (frames, already bounded 1..65535 by `validate_event`) - 1;
`cinematic.c end_custom_animations` (each update, after `update_paths`) sets `animation_index = -1` for an actor with `path >= 0` once the tick reaches it. Dreamcast reduction (the remaining difference):
only actors with a baked path leave their clip; an actor without one keeps the last frame, because the port's fallback would be the stand idle where OpenCE's next state is seat aware (the bridge crew's
`pchair-driver idle`, x10_chief `CT-driver unarmed idle`, the x30 harness marines, the lifeboat takeoff). A seated actor with a seat clip path takes that seat clip, which is OpenCE's seat idle.
Editor: `timeline.py` keeps "has a path" (OP_PATH, cleared by CREATE, a free MOVE, recording_kill) and shows no clip once it ended for such an actor.

**1b. Crew salutes.** `x10_crew_salute_1` / `_2` call `custom_animation ... stand_salute` (128 frames) and then `unit_get_custom_animation_time` WITHOUT a sleep, so the recording starts at once; in OpenCE
the unit stays in the user animation (`units.c:8054`) while the recording's clock runs. `bipeds.c:4273-4289`: biped.state is unknown, so `biped_update_turning` neither turns (`:3428`) nor asks for a turn
(`:3511`), and the root motion is the current (user) clip's frame info (`:3643`). The compiler baked the walk as if idle: the PATH moved 127 ticks too early. Now `build_cinematics.simulate_recording` holds
`animation_end - tick` samples (`recorded_paths.simulate_biped held / user / user_frame`), then the throttle's state at frame 0 (`bipeds.c:3594-3626`); the first move of both salute paths is sample 128 (was 10
and 5). Counters `recorded_biped_held_by_custom_animation` 2 and `recorded_biped_custom_animation_without_root_motion` 2: `stand_salute` is not a clip of the crewman's own graph under that name, so the hold
has no root motion (the salute is in place). HYPOTHESIS (unverified): the crew biped has neither `_biped_turns_without_animating_bit` nor a throwing turn (`bipeds.c:3418-3420`), which would let it turn while
held. A re-created object drops its old user animation in the compiler (a new object has none).

**3a. The bridge command display is missing (a10b).** OpenCE draws machine 178 (unnamed, automatic, at (1.1237, -0.0019, 0.3610), a10b .pl row 144). `x10_display` (machine 224) and `x20_display` (244)
stand on the same spot, are not automatic and no script creates them (`objects/objects.c:4081-4085`), so they never exist. `level.c apply_scripted_objects` matched every .pl row to the FIRST objects.bin row of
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

**4. Cutscene field of view (user approved).** OpenCE (CONFIRMED): `main/main.c:1170-1174 set_window_camera_values` gives the rasterizer the vertical field of view 2 atan(0.75 x
`render_camera_get_adjusted_field_of_view_tangent(fov)`), that tangent = tan(fov/2) x 0.85 (`render/render_cameras.c:298-302`); `render_camera_build_frustum` (`:1165-1170`) scales the horizontal by the
viewport's width / height, so at 4:3 the horizontal half tangent is 0.85 tan(fov/2). The port drew focal = 320 / tan(fov/2) (a picture 1.18 times wider). Now `level.c cutscene_focal(fov)` = 320 / (0.85
tan(fov/2)) (`OPENCE_FOV_TANGENT_SCALE`) for `play_campaign_scene` and for the in-level scripted camera (`render`, scam: its camera point fov goes through the same `set_window_camera_values`); `set_camera`
derives frustum_x / frustum_y from focal as before, so the 3D resolution scaler and xsq are unchanged. The player's own view (BASE_HALF_FOV, zoom), the dead camera and the seated chase camera are
unchanged (the user's scope). Editor: `camera.py apply_camera_state('port')` now shows 2 atan(0.85 tan(fov/2)) across (equal to 'opence' at 4:3), `docs/archive/build/DCE_MAP_EDITOR.md` departures row updated.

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

# Material effects: splashes and tyre slip (CE fidelity plan D2, 2026-10-21, dev image not built, boot pending)

Halo CE's `material_effect_new` has two halves: a sound (ported in 2026-10, `src/footstep.c`, [docs/archive/audio/AUDIO.md](../audio/AUDIO.md) "Footsteps") and an
effect, which the port dropped. This adds the effect half: water spray under feet, and the dust / gravel / spray / grass / sparks of a
slipping vehicle's tyres. Code: `tools/assets/export_matfx.py` (data), `src/matfx.h/.c` (runtime), hooks in `src/footstep.c emit()` and
`src/vehicle.c slip_events()`, the level glue `level.c matfx_pvs` / `matfx_frame_update`.

## What the tags say (read with `halotags.py`, every map)

- CONFIRMED: the biped foot tags (`globals\cyborg`, `elite`, `grunt`, `hunter`) carry an effect only on material 28 (water):
  `effects\footsteps water` on events 0-5 (walk, run, sliding, shuffle, jump, land). Two particle rows: `water burst small` 10-15 and
  `water burst` 8-10, 0.4-1 wu/s up a 30 / 10 degree cone, self-lit, alpha blend, life 1.5-2 s, fade out 0.5 s. **No foot dust on dry
  ground: Halo CE has none, none is invented.**
- CONFIRMED: `vehicles\vehicle` (the `material effects` of the Warthog, Ghost, Banshee ...) has effects on events 9 and 10 for dirt
  (`slip dirt`: smoke puffs + gravel), sand, stone, snow, wood, metal (`slip tire metal` smoke; `slip metal` sparks, 20-40 `sparks trail`),
  rubber, glass, grass, water (`slip vehicle water`: one big spray each tick, event 0 skip 0.99), ice, and flesh / armour rows (weapon impacts).
- HYPOTHESIS: the names of events 9 / 10 ("tyre slip" / "metallic slip"); the code picks 10 when the mass point has the `metallic` flag
  (`vehicles.c:1866`, Invader `PhysicsMassPointFlags` bit 0).

## OpenCE trace (CONFIRMED, source/)

- `effects/material_effects.c material_effect_new :87-148`: the effect sits at the hit point + 0.01 x normal, forward = the normal
  (`effect_new_unattached_from_markers`, 1 marker, no names: every effect location binds to it, `effects.c :1436-1474`), scale_a = the
  caller's scale, scale_b 0. Feet: `bipeds.c biped_make_footstep :1984` scale 0, culled at 10 wu from the camera (`material_effect_visible`).
- `units/vehicles.c create_slipping_effects :1820-1871`: each mass point with the contact flag whose `velocity_relative_to_ground`
  (`physics.c :1829-1835` the tangential velocity, + the powered wheel speed `:1869-1871`) is over 0.03 wu/tick: event 9 / 10 on its
  ground material, at the point + (ground_depth - radius + 0.003) x normal (the contact point; radius = mass point def +0x68, Invader
  `radius`), forward = slip x 0.866 / speed + normal x 0.5, scale PIN((speed - 0.03) x 4.5454545). Called every tick the vehicle has a
  physics tag and is not at rest (`vehicles.c:2638-2669`). No distance cull for vehicles in OpenCE.
- `effects/effects.c`: `effect_allocate :1491` -> `effect_set_event(0)` (event 0 never rolls its skip fraction, `:2816-2845`);
  `effect_update :2182`: delay then duration per event, particle counts rolled when the event enters its duration (`:2432-2458`,
  `effect_real_random_range :2487` = lower x scale(bit) + random x (upper - lower) x scale(bit + 1)), the next event skipped while
  random < its skip fraction, 8 events per update at most; not looping and outside the camera's PVS = deleted (`:2297-2324`).
  `effect_generate_particles :1900`: the count delta of the distribution integral over the event (`:1913-1956`, `:2666` start / end /
  constant / buildup / falloff / quadratic), position = marker + random direction x distribution radius + offset, direction = the row's
  relative direction turned by random(0, cone) about a random axis (`:2012-2028`, `:2512`), speed random(velocity), radius / angular
  velocity random, random orientation flag, tint t = the scale when the tint bit is in a scale flag else random, rgb lerp or HSV
  (`flags >> 3 & 3`, `:2139`, `bitmap_utilities.c rgb_colors_interpolate :2683`), alpha lerp (`:2121-2145`); environment / disposition
  / camera mode filters (`:2595`, `:2633`, `:2153`).
- `effects/particles.c particle_new :810` (life random, radius animation x the particle radius, one sequence), the point physics of the
  part's pphy (`physics/point_physics.c :64-176`: gravity 0.0035651792 x 900 x air gravity scale, drag t = dt x air friction /
  ((mass scale + 0.0011 x 118613.34) x r)), fade in / out times (fx.c, phase B1).

## The file `sfx/matfx.bin` ('DCMX' v1, the `export_matfx.py` docstring has the layout)

Foot tables in `footsteps.bin` order (the exporter reads `footsteps.json feet`), then the vehicle foot table; vehi tag -> foot; recipes
(one per effect tag), events, emitter rows (OpenCE units), parts (bitmap tag, sprite list, life, fade, radius animation, gravity, drag),
sprite rectangles from `bitmaps.json`. Materials: those `export_footsteps.material_set` keeps (1 % of a BSP's floors), plus any material
the vehicle foot has an effect for that a floor uses at all (b30 sand is 0.66 % of b30a). 4-6 KB per map; built for all ten maps
(c20 has no water and no vehicle foot: an empty table). `export_footsteps.AI_MAPS` now also has a30 and b30 so their actors have foot
tables (sounds and splashes): footsteps + sfx rebuilt there (play blocks a30 1048 / 1032 KB of 1728 KB, b30 532 / 248 KB of 1792 KB).
Staged with the other `sfx/*.bin` (both staging paths copy `sfx/*.bin`).

## Who makes them: VIDEO PARTICLES (DREAMCAST ADAPTATION)

OpenCE spawns every effect in the PVS at full count; the Dreamcast pool is 32-128 sprites shared with gunfire. The PARTICLES index:

| Index | Feet | Tyres | Count |
|---|---|---|---|
| 0 (32) | the player | none | x 0.25 |
| 1 (64) | the player | the ridden vehicle | x 0.34 |
| 2 (128) | + actors (footsteps already cull at 10 wu) | + vehicles within 10 wu of the camera | x 0.5 |
| 3 (Xtreme, phase B1's index) | all | every awake vehicle | OpenCE |

The count is rounded at random (floor(c x k + random)) so the average holds. 24 live effects at most (the oldest is recycled, as
`effect_allocate :1515` deletes one).

## Departures (DREAMCAST ADAPTATION unless marked)

- Water media (2026-10-24, `src/water.h`, `bsp/<name>.dcw` from `tools/assets/export_water.py`; b30a, c10 exterior a / b, d20 exterior: the BSPs
  whose fog tag has `is water` AND a region or plane that uses it; b30b's water fog has none, so no file): OpenCE `scenario_location_underwater`
  (`scenario.c :646-693`, region from `scenario_get_fog_region_index :587-644`: the cluster's fog designator, a fog plane's region when
  `n . P - d + distance to water plane < 0`) is ported as is. A foot event's hit point under water uses material 28 whatever the floor
  (`material_effects.c :179-184`, also over a NONE floor; the sound uses the same material); an effect's `air only` rows are left out under water and
  its `water only` rows in air (`effects.c effect_allowed_by_environment :2595-2631`), `vacuum` never. Tested once at effect start (an unattached
  effect never moves; OpenCE tests per generation) and once per foot event: one cluster lookup + one plane test, none when the BSP has no .dcw
  (`water_at` returns at once). A vehicle's tyre material stays the floor surface's (`vehicles.c :1865`: no override there, as OpenCE); its effect rows
  are filtered by the same environment test. Projectiles: see the next item. Not ported: buoyancy and water friction
  (`physics.c :844-1047`, `vehicles.c :1996-2014`; the vehicle solver has no water, vehicle.c adaptation 5), the vehicle foot's sounds (`water_tires` plays, see docs/archive/audio/AUDIO.md "Vehicle foot sounds").
  VERBOSE row `WATER fx: under=N of M  mat28 override=N  rows air-skip / water-skip  tier  planes` tells a boot which case happened (under 0 of 0 = no
  .dcw or no events; tier < 1 = the PARTICLES setting leaves the ridden vehicle out; mat28 > 0 = a foot over a non-28 floor under water).
- Projectiles entering water (2026-10-24, `gameplay.c find_hit / collide / detonate`, `level.c world_media / projectile_water_fx`, `water.h water_media`,
  `export_matfx.py` projectile feet). CONFIRMED (OpenCE): `collisions.c :582-640` collision_test_vector's media test (the segment against the fog plane
  of the cluster it ends in, `collision_cluster_fog_plane :327-385`: bit 15 designator, the plane has a runtime material; plane.d -= fog->plane_distance;
  crossed when `(distance > 0) != (n . v > 0)` and `|distance| < |n . v|`; normal faces the start; material water from below, else the plane's) returns a
  media hit, as the nearest of structure / media / objects. `projectiles.c projectile_collision :1501-1829` takes the material's response row
  (`material_type` 28 = `_material_water`): its default or potential response (bullets and needles overpenetrate, plasma bolts and the pistol bullet
  disappear, the rocket detonates, grenades overpenetrate or reflect), `:1645-1657` overpenetrate through media flips `_object_wholly_under_media_bit`
  and moves the point 0.001 past the plane, `:1733-1744` effect scale (damage or angle), `:1759` the effect when `impact_velocity > 1/120`, `:1465`
  the detonation effect of the last struck material. The port now has the media hit (`gameplay_set_media`, one registered callback like the projectile
  tables; a cheap plane-sign pre-test before any cluster lookup, so a shot that stays on one side costs two dot products) and the response runs
  through the same `collide` as any other surface: **this changes gameplay on b30, c10 and d20 to what OpenCE does** (a plasma bolt dies on the
  water, a rocket explodes at the surface, a bullet goes through). The effect: `export_matfx.py` adds one foot table per projectile tag whose water
  response has an effect (event 0 default, 1 potential, 2 detonation, material 28), listed with the vehi rows (tag indexes are one space), so
  `matfx_vehicle_foot(tag)` finds it and the recipe starts at the hit through the vehicle tier gate (a player's shot counts as ridden). Sounds: the
  response's `default_sound` / `potential_sound` play as GP_EVENT_SOUND at the hit (a grenade's own branch already did). DCWT is version 2 (plane
  material). NOT ported: the water gravity scale and water damage range (`projectiles.c :872`, `:1174-1199`; weapons.bin has the air values only), the
  deceleration restart on entry (`:1653`), hitscan shots (the port's actor and player hitscan are not projectiles), the cinematic projectiles
  (`level.c cinematic_projectiles`). Hypothesis, unverified on a boot: the splash particles at the surface point face up; `air only` rows at the
  surface depend on the plane test of the point.
- Default tyre dust (Halo: DCE DEPARTURE, her ask 2026-10-27: "sometimes there is no PARTICLE for the Warthog ... just add the DEFAULT DUST one").
  OpenCE `material_effects.c material_effect_new :104-116` makes nothing when the material is NONE or the foot tag's row has no effect, and
  `vehicles.c create_slipping_effects :1865` passes the ground material whatever it is. The port now raises the slip event on a surface with no
  material too (`vehicle.c slip_events`: the flat FIREFIGHT floor, a machine panel), and `matfx.c matfx_vehicle` runs the vehicle foot's dirt row
  (`MATFX_MATERIAL_DUST`, material 0; else the sand row on a pak baked before this change) for any material without a row of its own, at the same
  speed scale and gating (PARTICLES tier, contact, speed > 0.03 wu/tick); never on water (28). `export_matfx.py` keeps the dirt row of the
  vehicle foot at any floor share (`DEFAULT_DUST`); b30 and a10 had no dirt row (b30 falls back to its sand row until `export_matfx.py --map b30`
  runs again; a10 has neither, so it needs the re-bake to get any default dust). The sound half is
  unchanged (no row = silent). Counter: `matfx_stats()->dust_default`.
- Sliding (event 2) is not raised: the port's player mover does not hand slipping to the feet (`bipeds.c :368`, `:2215-2216`). Landing in
  a cutscene is skipped as OpenCE (`bipeds.c :2189`; the port runs no feet in cinema mode at all).
- Biped cull: the port measures the 10 wu from the foot point, OpenCE from the biped's bounding sphere centre (`bipeds.c:1971`).
- PVS: one test per effect at its point (the camera cluster's PVS row, `level.c matfx_pvs`); OpenCE also tests each new particle
  (`particles.c :861-865`).
- Particles: one random sprite of the part's sequence (no sprite animation); drawn screen facing (`sparks trail`, `glass breakable` are
  `parallel to direction` in the tag); blends other than add / alpha-multiply-add draw as alpha blend; not relit (OpenCE `light_particle`
  for parts without `self illuminated`); no world collision (pphy `collides with structures`: gravel and sparks fall through the floor
  for the rest of their life); no wind; no screen-size fade; no death effect (`particles.c particle_die :453-460`: `water burst small`
  would spawn `blood collision elite large`, a second burst) and no collision effect.
- Effect parts (sound, light, decal blocks of an effect event) are not exported (the exporter reports any it meets).
- The vehicle foot's sounds (`material_effect_new :131` for vehicles): `water_tires` plays on b30a and c10 exterior a / b, `dirt_skid` on c10 exterior a / b (docs/archive/audio/AUDIO.md "Vehicle
  foot sounds"); `water_driving` (snow, ice) and `vehicle_impact` are not loaded.
- Random numbers: a module xorshift and a uniform sphere direction instead of OpenCE's seeds and geosphere table.

## Tests and boot checks

`python -m unittest tests.test_matfx` (exporter round trip, sprite and physics picks, the b30 sand rule, `tests/matfx_test.c` over
`src/matfx.c` + `src/fx.c`: integrals, HSV, tier gating, event skip / duration spread / scale, PVS delete, recycle; real-map checks:
no non-water foot effect). `tests.test_footsteps` (the hand-over in `emit()`).

Boot (dev image, user): b30 beach, walk into the sea (spray at each step; Balanced about 5 sprites a step); drive the Warthog on the
sand and into the water (64 and up: dust and spray from the tyres), scrape a metal floor (sparks); a30 river wade; c10 swamp water;
PARTICLES 32 shows only your own splashes, 128 enemies' too. Watch the frame rate on b30 at 128 with a Warthog in the water.

# Glass (CE fidelity plan Phase D1, 2026-10-21, dev image pending)

**Screen panes (user boot 2026-10-21: "the screens look washed out ... feather in from solid to 10% opacity about 7-10% from the edges ... flicker like Cortana's holo emitter / Autumn engines ... a random seed").** NOT OpenCE (a labelled departure). Cause of the wash: the a10 command display's glass (`sgla levels\a10\shaders\monitor huge`: tint 0.38 / 0.50 / 0.53, background tint, a pale tiled grid diffuse map) multiplied the display behind by about half, then laid the grid over it at 28%, then the chrome. A glass shader named monitor / screen / display (`load_model` -> `model_t.screen_glass`, `shader_screen_name`) is a screen pane: the tint pass multiplies toward white inside, the diffuse pass is ADDITIVE (the glass colour x `SCREEN_GLASS_GAIN` 0.8), the reflection pass as before, and every one is full at the pane's edge and `SCREEN_FEATHER_FLOOR` 10% inside over `SCREEN_FEATHER_BAND` 8.5% of each piece's uv extent (`screen_feather_part`: the pane is a few quads with corner vertices only, so each triangle is split along the band's four uv lines, at most 9 pieces, the level carried in the vertex colour). All of it x `screen_flicker(draw_seed)`: holo_flicker's shape (breath, shimmer, flutter, dips) around 1 with per placement phases and a 0.8-1.2 rate. Models only (BSP glass is not split). Test: `tests/test_screen_feather.py`.

Before: every glass surface was a flat 28% wash of one invented blue (`XF_GLASS`, `draw_part` kind 4), no view angle term, and every reflection path
skipped glass. Now glass gets OpenCE's tint and reflection passes. The user's ruling: glass reads everywhere and stays cheap; Performance / Balanced
get the frosted chrome (matcap), Fidelity / Xtreme the real reflection.

## What OpenCE does (CONFIRMED, `rasterizer/xbox/rasterizer_xbox_transparent_geometry.c`)

- `shader_transparent_glass` (struct :515-540) draws up to three passes per group (:2840-3290):
  - **tint** (:2868-2944): gated on a tint map or a non-black `tint_color`; `SRCBLEND ZERO / DESTBLEND SRCCOLOR`, pixel shader = `tint_color x tint_map`:
    the frame multiplied by the background tint.
  - **reflection** (:2958-3156): gated on `perpendicular.alpha > 0 || parallel.alpha > 0` and a reflection map (:2958-2962); `SRCALPHA / ONE` with alpha 1
    out of the final combiner, so an add. Combiners (decoded with `port/linux/src/nv2a_psh.c`): stage 0 `R0 = dot(expand T2, expand C0)` with
    `C0 = 0.5 - camera.forward / 2` (:3108-3118), `R1 = cube x cube`; stage 1 `R0 = max(R0, 0)^2`, stage 2 `R1 = R1^2`; stage 3 `R0 = lerp(parallel,
    perpendicular, R0)` rgb and alpha (`constant_0[3]` perpendicular, `constant_1[3]` parallel, :3142-3145); stage 4 `R0 = (1 - R0) cube^8 + R0 cube`;
    final `R0.rgb x R0.a x V0.a`.
  - **diffuse** (:3158-3290): diffuse x detail x lightmap, alpha blended.
- A `dynamic mirror` reflection type draws nothing (all three passes) unless the frame has a mirror (:2848-2853).
- The second glass family is `shader_transparent_generic` with a reflection cube first map (a10 `cryo glass`: cryotube lids, doors, airlocks, bridge
  windows): its stage 0 multiplies the cube (map 0) by a constant.

## Tag values read (halotags.py, read only)

| Shader | tint rgb | perpendicular rgb / alpha | parallel rgb / alpha | cube | notes |
|---|---|---|---|---|---|
| sgla 1452 `warthog windshield` | 1, 1, 1 (no pass) | 1, 1, 1 / 0.5 | 1, 1, 1 / 1.0 | 69 `cubemap dark gray` | two sided, diffuse `warthog reflection mask` |
| sgla `pelican_glass` | 0.227, 0.220, 0.314 | 0.24, 0.21, 0.35 / 0.5 | 1, 1, 1 / 1.0 | 69 | |
| sgla `lifepod_glass` (and burn, crashed) | 0.447, 0.471, 0.714 | 0.45, 0.43, 0.56 / 0.2 | 0.84, 0.83, 0.87 / 1.0 | 69 | |
| sgla `fb_glass` (Longsword) | 0.318, 0.427, 0.443 | 0.439, 0.455, 0.588 / 1.0 | 0.443, 0.455, 0.584 / 0.2 | 69 | bumped type, no bump map: flat |
| sgla 1720 `monitor huge` (a10 display) | 0.745, 0.820, 0.878 | 0.62, 0.73, 0.82 / 0.35 | 0.42, 0.59, 0.73 / 0.25 | 143 `cube map pillar controls` | diffuse `monitor huge` |
| sgla `glass floor` (a30, b30 BSP) | 0.451, 0.624, 0.675 | 0.37, 0.51, 0.62 / 0.75 | 0.61, 0.71, 0.79 / 0.65 | `cube map forerunner interiors` (r5g6b5) | bump map not drawn |
| sgla `glass floor mirror` (b30) | | | | | dynamic mirror: no record (drawn as before) |
| sotr 1679 `cryo glass` | none | 0.302, 0.302, 0.216 / 1 | same | 1681 `cube map glass` | stage 0 `constant color 1` |
| sotr `monitor glass`, `fb_monitor` | none | 0.5 grey / 1 | same | 143 | stage 0 `constant alpha 1` |

Also sgla with diffuse maps: `needler luminous`, `needler ammo crystal`, `sr ammo clear`, the active camo / over shield `powerup glass`.

## What the port does

- Converters: `env_reflect.py glass_env_source` (sgla minus dynamic mirror; sotr whose stage 0 multiplies map 0 by `constant color 1` /
  `constant alpha 1`, sky shaders excluded) and `glass_env_entry`; `env_cube_tags` bakes their cubes as sphere maps (r5g6b5 cubes readable, glass only).
  BSP: `convert_bsp.py glass_env_row` = a world_env row with `GLASS_ROW` (8), bit 0 when the cube bakes, `GLASS_TINT_ROW` (16) and the tint rgb888 in
  bits 8..31. Models: `convert_models.py` adds an ENV_ENTRY with min level `ENV_LEVEL_GLASS` (7), flags bit 1 `ENV_FLAG_GLASS_TINT`, tint rgb888 in
  ext bits 8..31. Converter kinds are unchanged (sgla with a diffuse map kind 1, without kind 4; sotr cube glass kind 4).
- Runtime (`level.c`), per glass chunk / part in this order: the **tint pass** (`glass_tint_header`, DESTCOLOR / ZERO, flat vertex colour = the tint),
  the **base pass** when the material has a map (sgla diffuse alpha blended; sotr frost wash as before), the **reflection pass** (`draw_glass_chunk`,
  `draw_glass_part`): additive, colour `glass_colour` (`src/env_reflect.h`: lerp(para, perp, max(N . -forward, 0)^2) x the lerped alpha, per vertex).
  - WALL REFLECTIONS (level glass, non-vehicle objects) or VEHICLE REFLECTIONS (a vehicle's glass) at **FULL**: the baked sphere map
    (`glass_sphere_uv`, `env_header`). **OFF / BASIC / MEDIUM**: the shared chrome picture (`matcap_glass_uv`, `matcap_hdr`) times the sphere map's
    mean x `MATCAP_GAIN`. `src/env_levels.h glass_refl_mode`.
  - No REFLECTION DISTANCE fade (glass reads at every distance); fog scales the unfogged layer per vertex; `GLASS_VERTEX_BUDGET` 3000 transformed
    vertices a frame (level and model glass), the list's FX reserve kept. Past the budget a pane keeps its tint / base pass.

## Departures and hypotheses

- DEPARTURE (PVR one texture per pass): the reflection is `tint x cube`; OpenCE's `(1 - tint) x cube^8` highlight term is dropped. Per vertex, not per
  pixel; the cube is the baked sphere map (as the visor).
- DEPARTURE (user ruling 2026-10-21, VRAM / CPU): below FULL the cube is the shared chrome matcap tinted by the map's mean; glass is never bare.
- DEPARTURE: no tint map (no a10 / a30 / b30 glass has one), no bump map (b30 `glass floor`).
- DEPARTURE: sotr cube glass keeps its old base (the frost map at 28% x the old wash colour); the reflection adds OpenCE's stage 0 `cube x constant`
  without its `(1 - frost)` factor.
- Output identical, skipped: the tint pass of a white tint (frame x 1: the Warthog windshield).
- HYPOTHESIS: T2 in the reflection combiner is the vertex normal (the glass reflection vertex program was not decoded); the port uses N . -forward.
- Order: OpenCE draws tint, reflection, diffuse; the port draws tint, diffuse, reflection (the add lands over the diffuse).

## Assets to rebuild

`models`, `bitmaps` (new sphere maps: a10 `cube map glass` 1681; a30 / b30 the forerunner cube, `diffuse gunmetal`, `reflection water` is not glass)
and `bsp` for a10, a30, b30. An old models.pak / bsp has no glass records: glass draws the old wash.

## Tests

`tests/test_glass_env.py`: sources and gates, record / row packing, the compiled `glass_colour` / `glass_sphere_uv` / `matcap_glass_uv` against the
numpy oracle `env_reflect.glass_reflection_colour` and `sphere_uv`, `load_model_env` glass records, wiring, real a10 tag values.

## Boot checklist (dev image; the user boots)

* G1 a10 cryo bay, Balanced: tube lids and the bay doors' windows show a faint chrome sheen that slides as you turn, stronger at grazing angles;
  the Chief inside stays visible. Fidelity: the sheen becomes the cube map's picture (dark, greenish). No frame drop past 1-2 fps.
* G2 a10 bridge windows and the command display (`monitor huge`): blue-white tint, readable at every distance, reflection on top.
* G3 Lifepods (a10 hangar, a30 opening): the glass reads blue (tint) with a pale sheen toward the edges; Performance too (chrome, not bare).
* G4 a30 Warthog windshield: chrome at Performance / Balanced, the real map at Fidelity; no colour change behind it (white tint: no pass).
* G5 VERBOSE: no new budget hits from glass in the cryo bay (TR vertex count against before).

# Texture animation (CE fidelity plan Phase C, item 4, 2026-10-21, dev image not built, boot pending)

Scrolling and turning textures: the Pelican and dropship jets, the Autumn's engine exhaust, Cortana's holo emitter, the dropship tractor beam,
shields, the Warthog's speedometer needle and velocity decal, marines' eyes, the Halo ring's clouds, sky stages. Code: `src/texanim.h` (portable,
`tests/texanim_test.c`), `tools/assets/texanim.py` (records; `python tools/assets/texanim.py census a10` lists them), hooks in `src/level.c`
(`draw_chunk`, `draw_part`, `gsky_draw`), periodic and object functions from `src/objfunc.c` (phase B2, shared).

## Device inputs (a30 bridge deck, 2026-10-26)

A machine's or control's `device a..d in` function inputs (`position`, `change in position`, `locked`, `delay`) read the live device
(`devices/devices.c:297-298 device_export_function_values`). The converter gave them the rest value 0, so the a30 torpedo bridge deck (schi `torpedo bridge`, additive,
fade source A out = `bridge power`: scale by `a in` = position, clip and normalize [0.5, 1]) drew at gain 0 and was invisible although its collision worked.
`tools/assets/texanim.py` now marks such inputs `IN_DEVICE` (5) with their `OBJFUNC_DEVICE_*` mode in header bytes 24..27; `level.c texanim_object` feeds
`objfunc_device_input` from `devices.dev[pl->device]` (the same `device_function_inputs` block as the dynamic lights) in the campaign's play and in a baked scene that runs
its machines (`cinema_devices`, a30 `cutscene_bridge`), else the rest value. Power inputs keep the rest value 1, so those blobs are byte identical. Census:
`python tools/assets/texanim.py census-device a30 ...`. Serial: `TEXANIM DEV: model N reads device inputs ...` at load, `TEXANIM DEV live: model N A out x` once per model
when the fade leaves 0. Remaining difference: one texture per shader, so the three sliding pulse layers of the deck (`bridge energy pulse`, bitm 1933 on maps 1..3 of
schi 1931: v slide 10 / 6 / -16 s at v scale 5 / 3 / 1, colour function add) are not drawn in the game. DEPARTURE (her ask 2026-10-27, no CE source):
the game deck takes her viewer values instead (level.c texanim_part / texanim_object through sh4der_knobs: ENERGY 2.30 x the device values, a
sine pulse of the gain, SPEED 1.20 cycles a second, AMOUNT 0.35, PHASE 0.35, and HUE 150 at TINT 1.00 over its colour). The real layers are
drawn too since her approval (2026-10-27): the converter writes the extra layer table (texanim.py layer_rows / extend_layers, DCMD v3 @104 / @108) for a
device-driven model, and level.c draw_regions draws each layer as its own added pass over its part (the layer's v slide, the shader's fade A out x ENERGY);
her PULSE / HUE / TINT stay on the base layer. Census (texanim.py census-device, all ten maps): only a30 model 1924 (torpedo_bridge) and c10 model 1483
(levels\c10\devices\bridge) carry layers, 3 each; a30 and c10 models.pak are rebaked for it. Cost: the a30 deck part is 16 vertices / 42 indices, c10's
12 / 30, so 3 more passes are at most 48 vertices a frame while it is on screen, and one 64 px VQ map (3.4 KB on a30); no OBJECT DETAIL rung. Maps rebaked: a30, c10 (the other models only changed header bytes).

## What OpenCE does (CONFIRMED, `<OpenCE checkout>/source`)

- `shaders/shaders.c:563-697 shader_texture_animation_evaluate`: per axis u, v, r: `periodic_function_evaluate(function, (phase + time) / period)`
  x scale x input (period 0 reads 1; input 1 without a render animation or for source 0, else the object's function value `values[source - 1]`).
  u = (u offset - r_center.x) + u value, v likewise, angle = r value + map rotation (degrees); rows `u' = (cos su, -sin sv, cos u - sin v + cx)`,
  `v' = (sin su, cos sv, cos v + sin u + cy)`.
- `:699-731 shader_environment_texture_animation_evaluate`: a senv's u / v offset (function, period, scale; no phase, no source, no rotation).
- Callers: `rasterizer_xbox_models.c:2129-2141` (soso: su = base map scale x map u scale), `rasterizer_xbox_transparent_geometry.c:2081-2104`
  (generic maps) and `:2606-2629` (chicago maps: map scale, map offset, map rotation; a first map in screen space has no surface uv).
- Fade: `rasterizer_xbox_transparent_geometry.c:2739-2747` (chicago) and `:2207-2217` (generic): the framebuffer fade source scales the output by the
  object's function value. That is what turns the Pelican's thrusters on and off: `hover thrusters` fade = A out (hover), `jet thrusters` = B out (thrust).
- Values: `render/render_objects.c:690-692` + `models/models.c:1252`: an object's render animation = its outgoing function values (A..D out,
  `objects.c:5456-5508 object_compute_function_values`); `rasterizer_xbox_environment.c:3184`: a BSP transparent has none (inputs 1, no fade);
  `render/render_sky.c:270`: the sky has none either.
- Time: `rasterizer_xbox.c:2204` game_time_sec from `render.c:622`; retail = game ticks / 30 (the linux port's render interpolation is not retail).
  `math/periodic_functions.c`: index = t x 25.6 into a 1024 entry table of 28 cycles, so a function repeats every period / 0.7 seconds (kept).
- Vehicles: `vehicles.c:754-759` exports hover (33) and thrust (34) into the incoming values (the enum is not authentic, comment `:558-560`);
  `recorded_animations.c:747 unit_set_actively_controlled` at playback start powers the seat, so a recording's ship has its jets on.
- Banshee shaders have no texture animation (by data).

## What the port does

- `texanim.py` writes one 80 B record per animated (or, on a model, fading) shader: DCMD **version 3** for such a model (header 128 B, `@96`
  offset, `@100` count; the model's object function records and incoming sources in front), DCBS **version 7** for such a BSP (header 160 B,
  `@128` offset, `@132` count). Everything else stays v2 / v6 byte for byte; custom models stay v1. Loaders read DCMD v1-v3 and DCBS v2-v7.
- Once per list (`texanim_clock`): the clock (below) and every BSP record's transform. `draw_chunk` puts the uv of an animated material's vertices
  through it, opaque and translucent lists alike (an animated senv is opaque). `draw_part` does the same for a model part after the base pass and
  multiplies the colour by the fade gain; the object detail layer follows the animated uv (OpenCE `oT1 = t x c[-84]`). `gsky_draw` moves a sky
  stage. Per placement `draw_models` computes the object's A..D out (`texanim_object`): a live vehicle's from its vehicle sound state
  (`vehsound_function_outputs`), otherwise `objfunc_compute` over the object's own function records with the rest inputs.
- Which map: the one `convert_bsp.base_map` draws. When that map is static and a later map of the same bitmap animates, the record takes that map
  (its scale, offset, rotation and animation): the Pelican jets, the Banshee afterburners, the Warthog velocity decal, the lifepod heat flame.
- The record carries the map's own scale, offset and rotation, so an animated map now also gets its static map transform (the PoA exhaust's 270
  degree map rotation, the afterburners' 0.5 u offset). Static shaders are untouched.
- Skipped on purpose: b30's surf (`surf_scroll`, its own two layer path) and the cloud composites (`sky_composite`, `gsky_load` drifts them).

## Departures (DREAMCAST ADAPTATION unless marked)

| What | Why / what remains |
|---|---|
| One map per shader | the PVR draws one texture; a sliding layer of another bitmap (Cortana's noise mask, the command display's static bands, a30's rivers and waterfalls and d20's coolant drain are the exception since 2026-10-22: their sliding picture is a detail layer scrolled by a `FLOW_ROW`, docs/archive/campaign/MAPS.md Water) gets no record and stays still |
| Clock | frame time without the pause menu, stepped to whole ticks (the sim does not tick in every port mode); OpenCE: game ticks / 30 |
| Rest inputs | HYPOTHESIS: device power 1, unit can blink 1, vitality / alive 1, random constant and compass 0.5, others 0; mouth aperture from the placement |
| Vehicles without a sound state | the incoming vehicle inputs read 0, or 1 while a recording / cutscene clip poses it (jets on during a recording). a10 has no vehicle sound table: its Pelicans use this |
| Fade angle | the gain is the function value only; OpenCE's "fade when parallel / perpendicular" view-angle term is not applied |
| Additive object functions | evaluated per frame from zero (no accumulation); none of the animated objects of a10 / a30 / a50 / b30 uses one |
| One object per model | the function records come from the first object tag drawing the model, vehicles first (a scenery Pelican and the vehicle share them; both read 0 at rest) |
| BSP detail layers | do not follow an animated base (no animated senv in a10 / a30 / a50 / b30 has detail maps) |
| Random periodic tables | `objfunc.c` HYPOTHESIS: OpenCE's formulas, the port's own seed (noise, spark, variable period: the sniper scope, marine eyes) |

## Invented glows kept (user ruling 2026-10-19) and what the tags say instead

Kept unchanged: `holo_flicker`, Cortana's breath (`cortana_level`), the `XF_ENGINE` shimmer. Only the uv animation was added. For the user to decide:

| Glow | Port (invented) | Tag's own colour function |
|---|---|---|
| Autumn engine exhaust (`scenery\vehicles\poa\shaders\poa engine exhaust`, `XF_ENGINE`) | 0.58 +- 0.07 slow pulse and a shimmer along the plume | none: stage colour constant white; its movement is the uv slide of its two `light fixture vol` layers (5 s and 6 s) and the band, which this phase now draws for map 0 (5 s, map rotation 270) |
| Cortana hair / body (`characters\cortana\shaders\cortana_hair`, `cortana_body`, `cortana_level`) | 0.72 x (0.93 +- 0.05 at 2.3 rad/s + 0.025 at 8.7 rad/s) | stage 0 colour alpha cosine between 1.0 and 0.85, period 0.1 s (repeats every 0.14 s: a fast flicker); her sliding maps are the noise mask and particle streams, not drawn |
| Chip stand and hologram effects (`cortana_chip_center`, `cortana vol`, `cortana vol plain`, `holo_flicker`) | about 0.42 with breath, shimmer and dips | none: constant stage colours; the movement is the uv slide (`cortana vol` map 0 u 5.8 s, `vol plain` map 0 u 3 s with map rotation 90), now drawn |

## Boot checks (dev image; the user boots)

- C1 a10: Pelican jets in the hangar / cutscenes scroll; their glow follows hover / thrust (a10: on while the cutscene poses the ship, else off).
- C2 x10 / a10 space shots: the Autumn's exhaust plume texture slides along it (the shimmer stays); no seam pops.
- C3 a10 bridge: Cortana's holo emitter (`cortana vol`) beam texture moves; marines' eyes blink now and then.
- C4 a30 / b30: dropship tractor beam swirls; Warthog speedometer needle and velocity decal move; a30 Pelican jets on in flight, off parked.
- C5 a50 / b30: holo controls, shields, grav lift move; b30 clouds still drift once, not twice (composite path untouched).
- C6 VERBOSE: no CPU change in rooms without animated shaders.

# Dynamic lights and screens (CE fidelity plan B2 + B3, 2026-10-21, dev image not built, boot pending)

Items 1 (red alert lights) and 3 (screen glow). OBJECT LIGHTING value 2 `LIGHTMAP + LIGHTS` (HALOCFG v22; Fidelity and Xtreme presets).
Files: `src/dynlight.c/.h` (portable, `tests/dynlight_test.c`), `src/objfunc.c/.h` (OpenCE object / periodic / transition functions, shared with phases B1
and C, `tests/objfunc_test.c`), `tools/assets/export_dynamic_lights.py` (build step `dynamic-lights`, after `placements`: `bsp/<name>.dyl` + `lights.json`),
`tools/assets/object_functions.py` (the 64 B object function record), `convert_bitmaps.py self_illum_entry` (data index 0xA0), `level.c` (`dyn_bind`,
`dyn_frame_update`, `dyn_object_prepare`, `dyn_part_vertices`, `dyn_chunk`, `shader_unlit_screen`, `draw_self_illum`). Tests: `tests/test_dynlight.py`.

## What OpenCE does (CONFIRMED, `<OpenCE checkout>/source`)

- `objects.c attachments_new :3300-3340`: every ligh attachment of an object makes a light (`light_new`, `object_lights.c:853-920`) with the attachment's
  primary scale function - 1 and change colour - 1; only a ligh with flags bit 0 (dynamic) lights anything (the others exist for a lens flare).
- `object_lights.c light_reconnect_to_map :1927`: the light's position / forward / up = the marker's matrix. A missing marker is NOT "no light":
  `objects.c object_get_marker_by_name :1952-1990` fills markers[0] with node 0's matrix, and the light sits there (d20's small end door carries b30's
  hologram light this way). Lights reconnect only for objects with `_object_dynamic_lighting_recompute_bit` (items, projectiles, units: `items.c:164`,
  `projectiles.c:539`, `units.c:2616`, tested at `objects.c:4020-4029`): scenery and devices keep the creation pose.
- `lights_preprocess_scene :961-1320`: intensity = `object_get_function_value` (NONE = 1, `objects.c:1676`); colour = `rgb_colors_interpolate_and_scale`
  (`bitmap_utilities.c:2753`: the bounds' alpha blends toward the change colour, else multiplies by it; no change colour = white); radius = (modifier
  lower x (1 - i) + upper x i) x radius; black or radius 0 submits nothing.
- `find_point_light_for_object :1994-2056`: reach distance < r_object + r_light, attenuation 1 - d^2 / r^2 (`:1669`), intensity = (0.299 r + 0.587 g +
  0.114 b) x attenuation, the 2 brightest kept (`render.h:22` MAXIMUM_RENDERED_POINT_LIGHTS), `dont_light_own_object` (flags bit 2) skips its own object.
- Model point light constants (`rasterizer_xbox.c:1092-1150`): position, 1 / r^2, forward, colour, cone falloff_scale = 1 / (cos falloff - cos cutoff),
  offset = -scale x cos cutoff; no gel on models. BSP diffuse light pass (`rasterizer_xbox_environment.c:1149-1240, :1340-1390`): additive into the
  lightmap light before the texture multiply, the gel cube map rotated by the yaw / pitch / roll periodic functions (`matrix4x3_rotation_from_angles`).
- Object functions: `objects.c object_compute_function_values :5154-5290` (phase (57 x index + game time) / 30), `periodic_functions.c` 1024 byte tables
  (`:227-268`, `:417-520`), device inputs `devices.c device_export_function_values :273-350`.
- Screens: `shaders.c shader_get_vertex_shader_permutation :250-345`: a sotr / schi is lit (permutation 5) only with the transparent-lit bit (shader flags
  bit 2); otherwise unlit. senv self-illumination (`rasterizer_xbox_environment.c :725-900`): the map's RED x primary colour + GREEN x secondary + the plasma
  channel added to the lightmap light, map uv = base uv x map scale, primary = off x (1 - v) + on x v, v = periodic(function, (t + phase) / period).

## Tag values (read with halotags.py from the user's xiso)

- `mach 1730 alert_light` (19 a10 / x10 rows): ligh 1737 `alert_light flare` (flags 0: lens flare only, marker `lens flare`, two instances on the spinning
  node), ligh 1739 `alert_light` (flags 3 dynamic + no specular, radius 2, modifiers 1 / 1, omni, colour lower 0, upper argb (0, 1, .169, .188), gel
  `cubemap alert_light` 64 px DXT1: two soft beams on the gel's +-Z faces, yaw / pitch / roll function `one` period 1), lsnd klaxon. Function a = `one`
  scaled by `a in` = device power. **The gel's yaw function is `one`: periodic `one` = 1, the angle 2 pi, no rotation. With the light fixed at the creation
  pose, OpenCE's red light on the walls does not sweep.** The sweep seen on Xbox is the lens flare at the moving `lens flare` markers (read every frame,
  `lights_preprocess_scene`), which the port does not draw. The plan's "spot cone rotated by the gel yaw" adaptation is not needed: the gel rotation runs
  generically and is the identity here.
- `mode 1704 command display` (machine, 3 rows): ligh 1722 flags 1, radius 1, no marker (node 0), colour (.34, .55, .66) -> (.19, .56, .34) by function a
  = `slide` period 2 (the number counter). 10 additive sotr + 1 alpha sotr + 1 sgla; none has the transparent-lit bit.
- Census (lights.json per map): a10 63 rows over its 9 BSPs (alert lights, burning_flame `fire glow` spark flicker r 1.25-1.5, command displays, the
  shield charger + ring with change colour b, batons), a30 8, a50 109 (small door light: function b = `locked`, change colour b by d out / darken c out,
  r 2.5-5), b30 8, b40 25, c10 76, c40 23, d20 229, d40 77 (rows per BSP; a placement seen by two BSPs counts twice). Lens flares, effect lights (`effects.c:1770 light_new_unattached`: muzzle flashes, explosions)
  and vehicle headlights (`export_vehicles.py` keeps the markers) are NOT done (lights.json `not_done`).

## The port

- `.dyl` per BSP (version 1): objects (model tag + .pl position: the runtime finds the placement by both; device incoming modes or a constant), object
  functions (64 B), change colours, lights (ligh fields + marker name), gels (16 x 16 per face, box filtered), the lit sotr / schi / scex tags, the senv
  self-illumination rows. Every map built (a10 `build_map.py --map a10 --only dynamic-lights`, the rest `build_map.py --only dynamic-lights`).
- Per frame (`dyn_frame_update`, OBJECT LIGHTING 2 only): device inputs from `devices.dev` (power, position, their velocities over the definition's maxima,
  the locked rule, delay), object functions at `gameplay.tick`, then the frame list: present (not absent), owner cluster visible, the nearest 16.
- Models (`dyn_object_prepare` after `build_ctx`, `dyn_part_vertices` after `part_vertices` on lit parts): the 2 brightest reaching lights, view space,
  per vertex colour x saturate(N.L) x saturate(1 - d^2 / r^2) x cone, x OBJ_LIGHT_GAIN (the lightmap's gain: OpenCE's light to world ratio).
- BSP (`dyn_chunk` after the lit `xform_chunk`): the lights whose sphere meets the chunk box, per vertex with the oct normal and the gel, added to the
  baked colour, DYN_WORLD_BUDGET 1500 vertices a frame at ROOM + LAMPS (3000 until 2026-10-21), no cap at ROOM + ALL LAMPS (HALOCFG v26).
- Screens (B3, every tier): a sotr / schi / scex part without the lit bit is drawn flat at SCREEN_GLOW 0.58 x brightness (the engine exhaust's tuned level
  of 2026-10-19) instead of room shading; Cortana and the holo stand keep their own levels. BSP self-illumination: `draw_self_illum` after the world
  reflections, one additive pass of the RED mask (bitmaps.pak entry 0xA0 of the senv map) at base uv x map scale, tinted by the animated primary colour,
  nearest chunks first, SI_VERTEX_BUDGET 1500. a10 has 18 senv rows (monitors, light panels, hazard / door lights, tech racks, vending machines, boarding
  ship, the Autumn hull glow); masks built for a10 only (`convert_bitmaps.py --only-tag` x 10); other maps show no BSP glow until their bitmaps step runs.

## DREAMCAST ADAPTATIONS and HYPOTHESES

- ADAPTATION: per vertex, not per pixel; gel 16 x 16 per face; 16 lights a frame (OpenCE 128) by camera distance; 3000 BSP vertices a frame; the cluster
  gate uses the owner's cluster (a light reaching into a visible room from a hidden one is dropped).
- ADAPTATION: screens at 0.58 (OpenCE: the texture at 1.0, unlit; the user's 2026-10-19 ruling against full-bright self-lit glows); the self-illumination
  adds over the textured surface (OpenCE: into the light, times the texture); the secondary (GREEN) and plasma channels are not drawn (tech rack jitter,
  monitor / vending plasma slide).
- HYPOTHESIS: the model / BSP vertex term (the NV2A vertex program is microcode; the formula is what its constants feed); the BSP attenuation (OpenCE reads
  a distance attenuation texture); the gel texcoord rows (-forward, -left, -up) and the D3D face table; a machine's creation pose = its bind pose; the
  random periodic tables (own generator); a change colour without scaled_by = white (OpenCE: the random permutation colour); in a cutscene (no live
  devices) device inputs read 0 (alert lights off); the object functions' phase index = the placement index; object-level incoming values at rest.
- Balanced stays LIGHTMAP (the lead's sketch had object-only lights on Balanced): the user's ruling lists three values and the walls are the point of item
  1; a fourth value would be needed. Fidelity and Xtreme share one BSP budget.

## Boot checks (dev image, the user boots)

1. a10, Fidelity, the alarm after the cryo wake (alert lights powered): red light on the walls and on marines / crew near the alert lights; it does not
   sweep (OpenCE), the gel's 2 beam spots stay still; OBJECT LIGHTING LIGHTMAP removes it. Serial: `Dynamic lights: N lights on M objects`.
2. Burning debris (a10 corridors, x10 hangar): orange flicker on walls and bodies within about 1.5 wu.
3. a10 bridge command display: faint blue light (1 wu), its screens flat (no room shading), not full white; BSP monitors glow (`Self-illumination: N of M
   materials`), fluorescent panels and red door lights glow. Too dim / bright: SCREEN_GLOW (level.c) and the self-illumination colour.
4. Frame time near many lights (a50 / d20 corridors of small doors, a10 alarm halls): FRAME ms and VTX against LIGHTMAP.
5. Performance / Balanced unchanged apart from the flat screens and the BSP glow (every tier).

# Attachment emitters (CE fidelity plan B1, items 2 and 11, 2026-10-21, dev image not built, boot pending)

Steam, fire, smoke, sparks and spray that Halo's own objects carry: the `pctl` (particle system) and `effe` (effect) rows of every
placed object's `attachments` block. Before this phase the port exported placements as model + transform only, so the emitter scenery
(burning_flame, steam jets, smoldering_debris, ...) was an invisible marker mesh and `fx.c` had one-shot particles only.

## What OpenCE does (CONFIRMED, `<OpenCE checkout>/source`)

- `objects/objects.c attachments_new :3272-3370`: per attachment row of the object tag, `ligh` -> `light_new`, `lsnd` -> `game_looping_sound_new`,
  `effe` -> `effect_new_looping` (primary and secondary scale function = reference - 1, change colour), `cont` -> `contrail_new`, `pctl` ->
  `particle_system_new_attached`.
- `objects/objects.c object_get_marker_by_name :1960-1996` + `models/models.c model_get_marker_by_name :832-905`: every instance of the name
  (case-insensitive) on the object's chosen permutation of its region; an empty name is node 0's origin; a name the model lacks gives no
  marker, so nothing is emitted there.
- `effects/particle_systems.c`: `particle_system_new_attached :441-517` (marker, lighting white :500, active = the function's active flag),
  `particle_system_initialize :546-610` (type state 0, initial particles, then one 0.001 s update), `particle_system_new_particles :659-826`
  (creation rate x dt with a fractional carry, at most 128 a call, a random marker of the name; below the minimum count the state time shrinks
  by 0.3 a tick), creation physics default / explosion / jet (`:637-647`, `:949-998`, `:1000-1047`: the jet constant is per tick), the type state
  machine (`:324-363`, `:1132-1226`: loop, forward-backward, the 10 type variables lerped by time left / length), the particle states
  (`:365-405`, `:1250-1395`: no loop -> the particle dies after its last state), render (`:1427-1713`: scale x bitmap pixels, rotational sprites
  pick the face-on sprite by rotation and blend the edge-on sequence by the view angle, transition cross-fade).
- `effects/effects.c`: `effect_new_looping :951-1016`, `effect_set_event :2816-2845` (delay first), `effect_update :2182-2468` (duration,
  particle counts rolled when the duration starts, events advanced with the skip rule `:2380-2389`: only events after the current one are
  rolled, so event 0 is never skipped; a looping effect stops at the end and restarts at event 0 while its function is active;
  `effect_stop :1255-1291` when inactive), `effect_generate_particles :1900-2180` (distribution function integrals `:2666-2715`, emission
  radius, relative offset and direction through the marker matrix, cone about a random axis, tint, every marker instance of the location),
  `effect_allowed_by_environment :2595-2631` (`space only` = vacuum never emits).
- `effects/particles.c`: `particle_new :810-1002` (life, frames per second, lit by `light_particle` unless self illuminated), radius
  `particle_get_radius :366-375` (lerp of the radius animation by age / life), sequences and frames `:467-629` (initial, looping while alive,
  final; past the last sequence the particle dies), attached particles `:731-759`; `render/render_particles.c` fade `:344-355`, lod cutoff
  `:321-341`; `physics/point_physics.c :106-176` (gravity x buoyancy, drag `t = dt friction r^2 / ((mass + air) r^3)` pinned 0..1).

## The port

- `tools/assets/export_attachments.py` (build step `attachments`, after placements / bitmaps, after `vehicles` on a vehicle map): one walk
  over every placement kind's palette tag `attachments` (as `export_vehicles.py sound_attachments`). `assets_build/<map>/attachments.json`
  (PC only) lists every row (ligh / pctl / effe / lsnd / cont, marker, marker points, scale functions, change colour) and the owner's object
  functions; `bsp/<name>.att` (DCAT, `src/fx.h`) holds the flattened pctl / effe of the map and this BSP's instances (one per static
  placement row of its .pl, plus one template per vehicles.bin type).
- Flattening: an effe event's particle block keeps its count, distribution, radius, velocity, cone, tint, offset / direction and its part
  tag (life, fade in / out, radius animation, frames per second, `fade end size` lod cutoff, sequences, point physics as `drag_k` and
  gravity, self illumination, mirroring). A pctl type keeps its type states and its particle states as a key track (t0 / t1 at the lower and
  upper duration bounds, size = state scale x half the mean sprite pixel extent, colours, rotation / animation rates, drag and gravity at the
  type radius, sequence, blend). Sheets of two sub-bitmaps (burning flame 6 + 3 sprites, steam cloud 36 + 28) are sprite rows with their
  bitmap data index.
- `src/fx.c` runs them: `fx_emitter_update` = particle_system_update / effect_update; particles are data-driven sprites in the ordinary pool
  (`fx_particle_t.tag`, `emitter_type`, `owner`); `fx_update` animates their frames / key track; the pctl live count follows deaths and ring
  recycling. `src/level.c` `att_load` / `att_bind` (owners matched by model tag and .pl position, light under the marker from the object light
  grid), `att_update` (FX_TIMED slot 4, VERBOSE `FXSPLIT ... emit`), `draw_fx` (one header pair per tag and sub-bitmap, OpenCE's additive rule:
  alpha = fade alone).
- PARTICLES picks how many run (index 3 XTREME is new, HALOCFG v21): Performance the 4 nearest in a visible cluster within 15 wu at 0.5 of the
  tag's rates and counts, Balanced 8 / 25 wu / 0.75, Fidelity 16 / 40 wu / 1.0, Xtreme every one in a visible cluster at the tag's rates (the
  pool is 256 there).
- Rebuilt: `bsp/*.att` + `attachments.json` for all ten maps. a10: 33 emitters in a10a (11 steam, 10 burning, 8 sparks spurt, 3 steam constant,
  the shield charge ring), a10f 20, a10_space 11 spewing debris (cinematic BSP), x10hangar 7. a30: a30_a 51 (36 smoldering_debris, lingering
  smoke, beam, spray) + the lifepod_entry templates (retro rockets, burning big debris), a30_b 27; the 54 smoldering_debris all present.

## DREAMCAST ADAPTATIONS and HYPOTHESES

- Emitter budget: OpenCE runs every system (and every effect in a visible cluster); the port runs the PARTICLES tier's nearest emitters and
  freezes the timers of the rest (an emitter out of view keeps its state until picked again). Rates and counts scaled below Fidelity.
- One random fraction per pctl particle picks inside every state's bounds (OpenCE draws per state); the type state's multipliers are taken at
  birth (OpenCE applies the current ones every frame); a transition switches sprite and blend at its middle (OpenCE draws both, weighted);
  rotational sprites draw the face-on sequence only, the sprite chosen by rotation as OpenCE (no edge-on blend by view angle).
- Every sprite is screen facing (`parallel to direction` sparks and `perpendicular` shield rings too); `can animate backwards` and
  `minimum size` are not followed; no point physics collision (dies at rest / on structure / in water never fire), no wind, no underwater
  test: `air only` always emits, `water only` never (none of the a10 / a30 emitters is water only).
- Effect parts (decals, damage, sounds, lights, objects, unattached particle systems) are not made by B1 (the burning flame's fire-glow decal
  and damage, the sparks' sound, the a10 space battle's ship explosions). Ligh rows are phase B2's (`.dyl`).
- Markers at rest pose, permutation 0 of every region; machines' markers do not follow the device's animation; a vehicle template follows
  the vehicle's pose (`vehicle_node_pose`), not its node animation.
- HYPOTHESIS: `light_particle` (lightmap texel under the point + 0.1) is approximated by the object light grid at the marker: ambient + both
  distant colours + 0.1, grey 0.5 without a floor within 10 wu. The function phase index of a random function is the placement index.
- A marker the model lacks: nothing is emitted there (OpenCE), listed in `attachments.json missing_markers`; a build error on a10 / a30
  (`STRICT_MAPS`), a warning elsewhere (retail c20 `lightning*`, d20 `reflection` are missing in the tags themselves).
- `play_campaign_scene` cutscenes (cinema_mode) draw no particles, as before; the a10 cryo opening is gameplay, so its steam runs.

## Boot checks (dev image, the user boots)

1. a10a cryo bay at the start: steam from the cryo tubes and the burst pipe after the explosion, sparks spurting at intervals, burning
   flames along the corridor (orange, additive, rising, gone in about half a second each).
2. a30 opening crash site: smoke from the smoldering debris around the pod (dark, slow, about 3-4 s each), the crashed lifepod's lingering
   smoke, the waterfall spray near the river.
3. PARTICLES row: 32 / 64 / 128 / XTREME; Xtreme shows every emitter in view; the VERBOSE `FXSPLIT` row's `emit` ms.
4. Stepping out of a room and back: emitters resume (no burst), no stuck particles after a BSP switch or a checkpoint revert.

# Cutscene effects (effect_new, effect parts, cutscene actors' attachments; 2026-10-21, boot pending)

User report: x30 has none of the Autumn's explosions, the Covenant fire or the launch blasts. Causes: `build_cinematics.py` compiled no `effect_new`,
the scripts that fire them run in parallel (`autumn_ext` wakes `heavy_fire_1` / `_2` and `pass_pyro`, `minimum_safe_distance` `safe_pyro`) and only
x10's woken scripts were played inline, the B1 emitters made no effect PARTS (an explosion's fireball is a pctl part), and baked cutscenes
(`cinema_mode`) ran no emitter and drew no particle at all.

OpenCE: `effects.c effect_new_from_point_vector` at the cutscene flag; `effect_update` makes each event's particle blocks and, when its delay ends,
`effect_generate_parts :1293-1898` (particle systems, sounds, lights, decals, damage, objects); an object part (`:1662-1704`) is `object_new` with the
part's velocity along the location's forward plus a projectile's initial velocity (`projectiles.c :584-592`); `objects.c attachments_new` runs the
attachments of every object, the ones a cutscene creates too.

Port:
- `export_attachments.py` DCAT v2: every event lists its parts (`fx_part_t`: particle system, sound, light, projectile, other); owner_kind 2 = an
  effe a scenario script fires (all `effect_new` tags of `campaign/scripts.json`), 3 = a particle system a part makes, 4 = an object tag's
  attachment for its cutscene actors (keyed by model tag). Every map's `.att` is v2.
- `fx.c`: `fx_emitters_t.part_fn` gets each part when the event's delay ends; `fx_emitter_done` tells a finished one-shot emitter.
- `level.c`: `att_effect_start` (CINEMATIC_EFFECT) runs the scripted instance at the flag, `att_part` starts the part's particle system and plays
  its sound from there, `att_cinematic` runs the cutscene actors' attachments (x30's `poa_fire_emitter` debris), `draw_fx` and `att_update` run in
  `cinema_mode` too.
- `build_cinematics.py`: `WAKE_INLINE` adds `heavy_fire_`, `pass_pyro`, `safe_pyro`, `approach_setup`; `effect_new` -> OP_EFFECT (28: effe tag,
  flag position and facing) plus volume 0 SFX rows (the effect's sounds go into the scene preload); a projectile part -> CREATE of an object
  `PART_OBJECT_BASE + n` (0x7000) with its model (x30: the covenant blast bolt) and OP_VELOCITY (29, wu/s, integrated by `cinematic.c`), DESTROY at its
  maximum range.

Not made yet (listed in the tables): light parts and light attachments of cutscene actors (the explosions' and fires' flashes, the bolt's light),
decals, damage, debris objects (`garb`). Gameplay `effect_new` (CAMP_EFFECT) still draws the old fireball approximation.
Boot checks: x30 lifepod launch blast, the Autumn's explosions and sparks (`autumn_ext`, `minimum_safe_distance`), the blue bolts at 1575-1755,
Cortana's on/off effect in x10 / x20, the FX ms of the VERBOSE rows in x10's hangar.

# Camera motion: OpenCE's observer (2026-10-21, boot pending)

User report: the camera jitters between keyframes (the lifepod landing, the title screen's ring). Cause: every camera path restarted its ease from
rest at each new camera_set (baked cutscenes: a straight lerp; in-level scripted cameras: a quintic from rest; the title: a smoothstep per step), so
the camera stalled and re-accelerated at every keyframe. OpenCE (`camera/observer.c`) re-plans a quintic every update from the camera's current
displacement, velocity and acceleration (`observer_update_polynomial`), turns the orientation about one axis (`observer_rotational_displacement`),
caps each parameter's acceleration (over it the parameter jumps), and a scripted camera's command is force-timed (a cut jumps and ends at rest).
`src/cam_observer.c` ports that (focus position, focus offset, distance, field of view, orientation); `level.c` drives it for the baked cutscenes
(`cine_obs`, from the frame's `camera_serial` / `camera_target` / `camera_seconds`, on the scene clock; a relative point follows its object's
centre on a position timer of 0) and for `camera_set` (`scam_obs`; after a relative / first person / dead camera it starts from that pose);
`scene.c` for the title's `ring_loop` (whole-second transitions, as `camera_scripting.c :283`). The angle conversions use libm (SH4ZAM's fast
trig is off by up to 0.01 rad, which would leave a camera at rest off its point). Departures: no `observer_check_penetration` on the baked
cutscenes' relative points, no water skin nudge, the focus velocity term (0 for scripted cameras) not kept. Host test: `tests/cam_observer_test.c`.
Boot checks: the a30 lifepod landing, the title ring, x10's moving shots (bridge, hangar), x30's relative shots.

**Scope cut (user ruling 2026-10-21, departure).** With the observer on every camera, the user saw every shot rubber-band; the source audit found no
port divergence (the carry-over of speed into the next `camera_set` is OpenCE's own), so this is a departure made on the user's word, with no Dreamcast
reason. The observer now runs only on: the title's `ring_loop` (`scene.c`), the a30 intro's `camera_set` points (`intro_*`, the lifepod landing;
`level.c script_camera_set`, `scam_obs_on`), and x10's opening flyby (scene 0 while the BSP is `a10_space`; `level.c play_campaign_scene`). Every
other camera, including x10 from the Autumn's interior on, is the pre-observer motion again: a cutscene follows `cinematic.c`'s frame eye / angles,
and an in-level `camera_set` eases from rest with smootherstep. Cuts (0 ticks, or under 30) stay cuts on both paths.

**c10 on the observer (user ruling 2026-10-29).** Her b10 boot: c10's cutscene camera moved on a straight path with no easing. Asked which easing c10 gets, she chose OpenCE's observer for c10 only: every baked c10 scene (x50, the extraction) runs `cine_obs` like x10's flyby (`level.c play_campaign_scene`, `cine_observer_on`); every other map keeps the 2026-10-21 scope. No data change, no rebake. First person shots (Jenkins' helmet, op 35) still override the eye after the observer, as before. Boot check: c10 x50, the camera eases into and out of each moving shot, cuts stay cuts; watch for the rubber-band of 2026-10-21. Test: tests/test_cam_observer.py (scope pin, quarter-way quintic value, velocity carried across a new command).
**c10 in-level camera on the observer (2026-10-30, her b2 boot of the opening ride: "lerp those camera keyframes").** `level.c script_camera_set`: on c10 every absolute `camera_set` (the `insertion` shots 13:1 and 13:2, 400 ticks = 390 each) runs on OpenCE's observer like the a30 intro points, so the speed carries across the keyframe instead of the smootherstep stopping at every key. Cuts (0 ticks) stay cuts; `camera_control false` returns to the player's view at once, as OpenCE's director_script_camera(FALSE) forces it (no smoothing). The other maps keep the 2026-10-21 scope (her ruling): lifting it for all maps is hers to decide. Host sampler: tests/scam_continuity_test.c (per tick: no step over 0.4 wu, 0.02 rad, 0.01 fov; the step carries over the key). Boot check: the c10 opening ride's camera glides through both keys without stopping.
Boot checks: a30 intro smooth; x10 flyby smooth, then hard keyframes inside the Autumn; a10 cryo, x20, x30 and the a30 bridge cutscene as before 0d5df5d.

# x30 last shots: the planet planes and the Covenant bolts (2026-10-22, boot pending)

User report (build of 2026-10-21): in x30's last shots the pod is right but "the flat plane that is a cross section of the Halo landscape does not appear below it", and the
Covenant fire "should stop on the Autumn when it gets hit, not go through it".

**The plane.** `cinematics\scenery\planets\halo_closeup` (tag 1896) is a 26.8 wu quad (4 vertices, normal +Y in model space, texture `blastoff1` 512x512). x30 creates it twice:
`halo_closeup` at tick 2053 at (610.75, -503, -50), scale 8.25, rotation (yaw -1.57, pitch 1.57, roll 0), and `halo_closeup_2` at tick 2178 at (499, -510, 0), rotation (0, 1.57, 0).
CONFIRMED: `objects/objects.c:4101 object_new_from_scenario` takes forward and up from `vectors3d_from_euler_angles3d` -> `math/matrix_math.c:656-686 matrix4x3_rotation_from_angles`
(the same function the cutscene camera uses, see "Camera angles" above). The port posed cutscene actors with `level.c rotation()` = Rz(yaw) Ry(pitch) Rx(roll), pitch down positive,
which is another rotation whenever two angles are not zero. For the first plane the model's normal comes out as +X (a vertical wall 12 wu to the side of the camera, seen from behind and
culled) with `rotation()` and as +Z (a flat plane lying under the pod) with OpenCE's matrix, 120 degrees apart. The second plane's normal is +Y both ways, but its picture was turned 180 degrees.
Fix: `src/euler_ce.h euler_ce_rotation` (SH4ZAM XMTRX: Rz(world yaw) Rx(roll) Ry(-pitch) Rz(yaw); host test `tests/euler_ce_test.c` against the written-out OpenCE matrix) used by
`level.c cinematic_models` for the models flagged `euler_ce` (path `cinematics\scenery\planets\`), and only for actors with no baked path or vehicle path.
**Not changed, to decide:** every other scenery actor still uses `rotation()`. Measured on the x10 / x20 / x30 CREATE events with a pitch or roll: the Halo ring object differs by
61 degrees (x10, tick 60), 5 (x20), 27 and 16 (x30 ticks 840 and 1066), the lifepod `intro_pod` at x30 846 by 21, the x10 Warthog created at 3902 (pitch 0.91) by 72; the effect
bolts' orientation is a different function (`vectors3d_from_euler_angles2d`). The right fix for all of them is the same call; it is left for the user because it changes the ring shots of x10 / x20 / x30 that were judged on a dev image.

**The bolts.** The blast bolts are projectiles (`proj` part of the effect `space beam large`, `effects.c:1662-1704`). OpenCE `items/projectiles.c projectile_update :849-1089` sweeps each
move with `collision_test_line` (`projectile_collision_test_line :1274`, collision radius 0 for the covenant blast bolt: the thin line) and `projectile_collision :1501-1640` answers per
struck material type from the projectile's `projectile material response` block: for the covenant blast bolt every one of the 31 materials is `detonate`; materials 5, 6, 7 (metal hollow,
thin, thick, i.e. the hull) carry the detonation effect `cinematics\effects\lights\covenant blast bolt\effects\explosion` (tag 2002). `projectile_detonate` deletes the projectile and starts
the effect at the hit. The port flew them to their DESTROY tick through everything. Probed on the host with the real `a10_space.dcc`: all ten x30 bolts hit material 7 after 47 to 90 wu
(1.0 to 1.9 s after their launch).
Now: `build_cinematics.py` writes the three detonation effe tags into value[3..5] of each OP_VELOCITY row (and their sounds as volume 0 SFX rows for the scene preload),
`export_attachments.py` adds those effects as scripted instances (owner_kind 2) to every map's `.att`, `cinematic.c` keeps them as `detonate[3]` and offers
`cinematic_projectile_stop`, and `level.c cinematic_projectiles` (once per frame, before the events are drained) traces each bolt's straight flight against the scene BSP's
collision once, caches the hit time by (object, start, BSP), and at that time hides the bolt at the hit point and queues the detonation effect for the struck material facing out of the surface.
Not made: bolts striking objects (the lifepod; OpenCE tests those too), the bolt's light, damage. Tests: `tests/test_cutscene_x30.py`, `tests/cinematic_test.c velocity`.

**Cutscene Chief tier (user ruling 2026-10-22).** At Balanced the cutscene Chief is Halo's medium (1134), high (1605) is Fidelity's and super high (1767) Xtreme's; the OpenCE pick (movie star
highest, others by the `detail_cutoff_pixels` ladder) is capped at the OBJECT DETAIL setting (`model_tier.h model_tier_cinematic`). A Dreamcast vertex budget decision, not OpenCE: the Xbox draws
the star at super high at any setting.

Boot checks: x30 from tick 2053: the flat landscape plane lies under the pod and the second plane stands behind the last shots; the bolts of 1575-1755 end on the Autumn's hull in an
explosion instead of crossing it; Balanced cutscenes show the medium Chief.
Restage before the next dev image (`python tools/assets/build_map.py --map a10 --stage-only`; done at 23:41 in this tree): cinematics.bin, bsp/*.att and the sfx index changed.

## Keyes handover merged into x20 (DEPARTURE: loading cost, coded and host tested, boot pending)

**OpenCE** (a10 scenario script `cinematic_x20`, `hs/hs.c` `cinematic_skip_start`): `(x20)` runs inside the skip window; the statements after `(cinematic_skip_stop)` (white fade, Keyes and the pistol, `give_weapon`, his line `a10_flavor_290_captkeyes`) run in the same script tick-to-tick with no load: the bridge BSP stays loaded. Source: `docs/cutscenes/a10_x20_handover.md`.

**Port before:** the handover was scene 3 and `level.c play_campaign_scene` ran a full load for it (BSP, actor models, textures, sound index) right after x20 ended, then `level_view` loaded the gameplay BSP again. The player reported a stall of about 3 s at that point. No serial `Cinematic BSP a10b load` row of it was kept, so the number is hers, not measured.

**Port now:** `campaign_maps/a10.py` gives the x20 row the option `"merge": "x20_handover"`. `build_cinematics.py compile_scene` bakes the handover's statements onto the end of x20's timeline (tick 4186, the movie's last tick): one scene of 4372 ticks, one BSP (a10b), 10 models resident where x20 alone has 9 (the pistol is the extra one; Keyes' captain model and the Chief's unit camera are already there). The DCCI scene word carries the merged scene's index + 1 (bits 12..15) and the tick from which START does nothing (bits 16..31, 4186): the handover is outside `cinematic_skip_start`, so START still skips the movie before it and not Keyes. Readers mask the word with `0xFF` already (`CINEMATIC_SCENE_BSP`).

**Campaign flow:** when x20 plays to its end, `level.c` acknowledges the following `movie 3` event without playing it (`scene_merged_done`); the teleport, input and equipment events between are unchanged. When the player skips x20 with START (before tick 4186), the separate scene 3 still plays, as OpenCE does, with its own load: only the watched path loses the stall.

**Remaining difference:** a skipped x20 still pays the load; the handover's AI actors (pilot, Keyes) are left out of the baked scene as before.

**Rebake:** `python tools/assets/build_cinematics.py --map a10`, then restage a10 (`tools/assets/build_map.py --map a10 --stage-only`). Only `campaign/cinematics.bin` and `cinematic_anims.pak` change (x20's captain graph gains the `give_weapon` clip).

