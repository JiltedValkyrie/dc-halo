# Campaign presentation handoff

Campaign scenes now render in-engine. No x10/x20/x30 movie capture required.
Source: owned Xbox scenario, extracted camera points, object flags, sound tags.

| Scene | Camera keys | Timeline events | Duration | Peak named actors |
|---|---:|---:|---:|---:|
| x10 opening | 65 | 926 | 225.8 s | 40 |
| x20 bridge | 59 | 191 | 139.5 s | 8 |
| x30 escape | 46 | 264 | 83.6 s | 22 |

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

Differences and hypotheses, none of them hidden: the clip family uses the weapon label the cutscene's idle already uses (`pistol`; the units' real labels
are not known in the cutscene), a unit that is not in its seat's idle at the start of a recording is taken to be; OpenCE blends the pose over 6 ticks at a state
change (`unit_animation_compute_interpolation_frame_count` :10027), the cutscene does not; the height stays (no ground following, no collision, no physics
pill); aiming and looking vectors (the head and torso follow them) are not applied. The path is baked relative to the unit's pose when the recording
starts and chained when a unit has two recordings in a row (`x10_crew_walk_2_start` / `_finish`). It reaches the cutscene as an `OP_PATH` event (op 19)
after the `OP_RECORDING` mark; `cinematic.c update_paths` interpolates the baked samples and hands the clip name and frame to `level.c`, which draws the unit's own
clip from its graph. 43 plays are replayed (every biped in x10 except Keyes' four recordings on the bridge; WP6 added 11: the hangar marines `hangar_marine_1` / `_3`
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
Not replayed any more than before (`recordings_not_replayed`): `keyes_x10` (four bridge walks, a biped without the clips) and `x10_scorpion_1` / `_2` (idle, never teleported).
What a boot has to judge (nothing here was booted): the Pelicans' approach and departure over the hangar floor (the ground adapter), the Warthog runs passing the lined-up dressing (no object collision), the Scorpion reaching the Pelican, the seated riders' pose, the 43 peak actors of the host playback (the report's static count says 40) in the hangar shots.

## Approximation still visible

Recorded unit control streams of **bipeds** and (WP6) of **vehicles** are replayed (the two sections above): 64 of the 70 plays in x10 (43 biped plays; 21 vehicle plays that share 18 paths baked offline
through the vehicles' own physics). Only `keyes_x10`'s four bridge walks and the two idle `scorpion_idle` Scorpions (never teleported, so on their scenario placement) hold a pose.
What stays different for the vehicles: no wheel, steering or suspension animation, no engine sound or dust, riders in their idle clip, no collision with the placed hangar scenery,
and the P-C1 ground adapter hypothesis behind the Pelicans (see "Recorded vehicle movement"). Relative cameras use a static actor transform. Some async cosmetic threads and screen effects remain omitted.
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
Current cinematic binary: 67,944 bytes (`cinematics.bin`), plus the sidecars `cinematic_paths.bin` (DCRP, 79,772 bytes) and `cinematic_vpaths.bin` (DCCV, 51,000 bytes).

Hard limits: 8,192 audio entries, 256 loops; two 16 KB/channel streams, 64 KB AICA reservation total. Main RAM includes 64 KB stream callback storage plus KOS stereo separation buffers and compact index. Optional `dialogue_enqueue()` FIFO holds 16 pending lines. Root campaign queue separately owns pause/resume policy.

Cinematics: 8,192 total events, 128 active named actors, 64 pending sound events. Malformed data rejected. Elapsed time is bounded by scene end; the oldest queued cue drops if one frame crosses more than 64 cues. The first scene load restarts the clock before audio; later BSP loads keep audio and visual time aligned. Bounds include scene ranges, increasing event times, finite camera data and valid references.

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
remain an acknowledged one-pass approximation.


# Chief visor reflection

Status 2026-10-19: coded and host tested, **not booted**. The user asked for a "visor bump map with correct lighting". There is no bump map: the
visor (`characters\cyborg\shaders\visor`, tag 1392) is a `soso` shader_model with a near black base map (the Chief's `cyborg` diffuse, shared with the
armor), a multipurpose map and a gold cube map reflection, and OpenCE bump maps only level shaders (`senv`). The user chose to implement the OpenCE
reflection (not a PVR bump pass). Only the visor PART of the Chief mesh is exempt from the 1200 triangle budget (`FULL_DETAIL_MODELS` and `convert_models.py` `full_visor`: visor 104 triangles / 69 vertices at super high instead
of its 60 share; it is one part on node 12 `bip01 head` and absent from the far mesh, so the far mesh draws no reflection). The armor stays in the budget: converting the whole Chief
undecimated first (2176 triangles instead of 1379 in a30) would have spent about 2023 of the seated Chief's triangles in the a30 Warthog driving scene and broken the
`test_vehicle_draw` triangle gate (3000 triangles, 75% of the object vertices). With the visor exemption the Chief is 1423 triangles (measured on the real tags, budget 1200 as `main()` sets it),
so the gate reads 558 + 1423 + 816 = 2797 (8391 of 12000 object vertices, 70%) once a30 is rebuilt. Review follow-up 2026-10-19.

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

The `soso` armor shader has the same recipe with cube 43 and a detail map masked by the reflection mask; its weight is the RED mask per pixel over a ~2000 triangle
torso, which one extra PVR pass cannot do, so **armor reflection is out of scope** (only `ENV_SHADERS` in `tools/assets/env_reflect.py` get the pass).

## What the port does

* `tools/assets/env_reflect.py` (numpy, host only; `python tools/assets/env_reflect.py report` prints every number below from the real tags, read only).
  * Bakes the 6 cube faces into ONE 2D **sphere map of the world direction**, 128 x 128 RGB565, twiddled, no mips, no VQ (32 KB), written by `convert_bitmaps.py`
    as bitmaps.pak entry (tag 222, data index 0) in place of the old "first face only" conversion, for the cube maps named by `ENV_SHADERS` only
    (`ENV_CUBES`; every other cube map converts as before).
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
  budget are the base pass's. The polygon is a TR list poly: additive (ONE, ONE), MODULATE with the vertex colour, bilinear, uv clamped, no mips, no fog (the base pass
  has it), no z write, depth GEQUAL, nudged nearer by `ENV_Z_BIAS` (1.0003) so equal z survives the rasteriser's rounding. The header is built per draw (no per texture
  header kept). Never drawn for a fading body, in the far mesh, in the detail pass or for a part flagged cinematic only outside cutscenes.
* Residency: the sphere map is a pak entry like any texture, uploaded on demand (`texture_for`, scope none: never texcap'd), kept by `trim_scene_textures`, preloaded
  with the model's other textures in cutscenes (`preload_model_textures` now has a third slot per shader), freed with the others.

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

## Departures and hypotheses (everything not CONFIRMED)

| Item | Kind | Detail |
|---|---|---|
| Sphere map instead of a cube map | Dreamcast departure | the PVR has no cube maps; one 128 px sphere map of the world direction, per vertex uv (linear across a triangle, OpenCE interpolates `R` and looks up per pixel); pole -Z has a singular uv for a triangle that spans straight down (fixed by the pole fade, next row) |
| Pole fade (port) | Dreamcast departure | `env_vertex` multiplies the weight by `saturate((R.z/L + 0.97) / 0.17)`: 0 at R.z/L = -0.97, 1 from -0.80, so the cap around the -Z pole (the cube's dark -Z face, mean 0.21 against about 0.6) is dropped. Without it the linear uv of two vertices on opposite sides of the rim runs through the bright +Z centre: on the real 104 triangle visor, 288 cameras (4 distances 0.6-4, 6 elevations -60 to 80, 12 azimuths), cameras with a uv error above 0.1: 0 of 48 at elevation <= 30, 16 of 48 at 60, 48 of 48 at 80 (worst 0.51, 0.64). With the fade none, largest weighted error 0.044 (`test_pole_fade_removes_the_sphere_map_streaks`). OpenCE has no such fade (it looks the cube up per pixel); review 1 of 2026-10-19 found it |
| Mask per vertex instead of per pixel | Dreamcast departure | no second texture on the PVR; numbers above |
| Lighting reflection tint = the default (0.5, 1, 1, 1) | HYPOTHESIS / departure | the port exports no lightmap sample for objects (`object_lights.c:2347-2353` would give alpha 0.7 to 1.0 in a lit room), so the reflection may differ from a lit Xbox object. Review 1 said 1.4 to 2 times dim; that counted only alpha (`1.5 b + 0.25`) and not the rgb factor (`clamp(3 diffuse + 0.5) x clamp(2 lightmap + 0.25)`, same lines): the reflection multiplies alpha x rgb, which for a grey lightmap brightness b and a diffuse of 0.1 (the object's diffuse is not known here, HYPOTHESIS) is about 0.3 at b 0.2, 0.5 at b 0.3, 0.8 from b 0.5, against the constant 0.5, so the default sits in the middle and is not changed. `_object_artificially_bright_bit` (`object_lights.c:2596`) would give alpha 1. The knob is `ENV_LIGHT_ALPHA` / `ENV_LIGHT_RGB` in `src/env_reflect.h` |
| Sphere map without mips | Dreamcast departure, accepted | OpenCE's cube has 6 mips; a far visor (about 7 px at 3 m) minifies the 128 px map about 10:1 with bilinear only, so a small shimmer is possible (amplitude: alpha 0.5 x mask). A mip chain would cost 43 KB instead of 32 KB per map; not done until the boot shows shimmer (boot item 6) |
| Stale bitmaps.pak against a new models.pak | guarded | `load_model_env` accepts the sphere map entry only if it is 128 x 128, RGB565, not VQ and not mipped (`ENV_SPHERE_*` in `env_reflect.h`); an old pak holds the cube's 64 px first face under the same tag and would be sampled as a sphere map. Otherwise the model draws without a reflection |
| Reflection fraction uses the placement origin | approximation | OpenCE uses the object's centroid; the visor's cutoff is 0 so the fraction is always 1 |
| Armor reflection | out of scope | per pixel RED weight (above) |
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
| 52 | reserved u32 |

Vertex pad byte (byte 15 of the 24 byte vertex, unused before) = the reflection mask of vertices of an eligible part (0 for all others). The loader (`load_model_env`)
rechecks: version >= 2, count = shaders, offset >= 96 and 4 aligned and inside the blob, eligible bit, mapping 1, kind 0 (opaque pass), a base texture, mask scale in 0..4, and a
sphere map in the pak; otherwise the model draws as before. `refresh_materials.py` rewrites shader rows in place and keeps the tail; a shader turning non opaque is refused by
the loader's check, not by that tool.

## Assets to rebuild (nothing was rebuilt: `assets_build/a10/models.pak` was locked by the open map editor)

* `bitmaps.pak` and `models.pak` of every map that carries the Chief model (`characters\cyborg\cyborg`; all ten maps' paks hold every `mode` tag, `player_body.py` note):
  `python tools/assets/convert_bitmaps.py --map X` and `python tools/assets/convert_models.py --map X` (with the flags `build_map.py` / `build_a10.py` pass), or the usual
  build scripts. The `--only-model 1386` path also works for the models pak (the env table is part of `convert()`), but the bitmaps pak must be rebuilt for the sphere map.
* Costs: +32 KB VRAM when the Chief mesh is resident (one texture), +224 B in the model blob, +32 KB bitmaps.pak per map. Old paks keep working (no reflection).

## Tests

`tests/test_env_reflect.py` (24 tests, 22 plus the pole fade sweep and the budgeted Chief on the real tags; the loader test also has the stale and wrong format sphere map blobs; `env_reflect_test.c` checks the fade ends: the cube table and its inverse, the face stride, the seam test on a synthetic continuous cube, sphere map round trip and bake error, vertex program
9 formulas, OpenCE's tint multiplications, the C maths against the numpy oracle on 3000 random vertices (colour 2e-4, uv 5e-4 outside the pole cap), level.c's own `env_vertices`, `placement_matrix` and the view matrix lines of `set_camera` compiled on the host against the oracle for 400 random placements and cameras (checks the matrix layouts; a swapped view axis is caught), the model record round trip
including the vertex mask bytes and byte compatibility of models without a reflection, the `load_model_env` parser on 13 good and damaged blobs compiled from `level.c`, the
`level.c` wiring, and a read only class on the real a10 tags: the evidence numbers, the bitmap entry, the Chief's record, mask fit), `tests/env_reflect_test.c`. Not run: no emulator
and no Dreamcast. `level.c` compiles clean with `kos-cc -O2 -Wall -Wextra` (compile only).

## Boot checklist (dev image only; the user boots)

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
