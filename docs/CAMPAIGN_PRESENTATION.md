# Campaign presentation handoff

Campaign scenes now render in-engine. No x10/x20/x30 movie capture required.
Source: owned Xbox scenario, extracted camera points, object flags, sound tags.

| Scene | Camera keys | Timeline events | Duration | Peak named actors |
|---|---:|---:|---:|---:|
| x10 opening | 65 | 748 | 225.8 s | 39 |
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
clip from its graph. 32 plays are replayed (every biped in x10); the cards of distant crew move along their path but keep their baked pose.

## Approximation still visible

Recorded unit control streams of **bipeds** are replayed (next section); those of vehicles (the fighter bombers' `fly_straight`, the pelicans'
`x10_pelican_*`, `scorpion_idle`: 23 of the 55 plays in x10) are not, because they need the vehicle simulation (ROADMAP M10-11 and M14-16): those actors
hold a pose. Relative cameras use a static actor transform. Some async cosmetic threads and screen effects remain omitted.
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
Current cinematic binary: 57,816 bytes.

Hard limits: 8,192 audio entries, 256 loops; two 16 KB/channel streams, 64 KB AICA reservation total. Main RAM includes 64 KB stream callback storage plus KOS stereo separation buffers and compact index. Optional `dialogue_enqueue()` FIFO holds 16 pending lines. Root campaign queue separately owns pause/resume policy.

Cinematics: 8,192 total events, 128 active named actors, 64 pending sound events. Malformed data rejected. Elapsed time is bounded by scene end; the oldest queued cue drops if one frame crosses more than 64 cues. The first scene load restarts the clock before audio; later BSP loads keep audio and visual time aligned. Bounds include scene ranges, increasing event times, finite camera data and valid references.

Audio ownership: menu shutdown -> dialogue init -> SFX init. SFX shutdown before dialogue shutdown. Scene exits call `dialogue_stop()` and `dialogue_music_kill()`; ordinary music stop may play source stop tail.

## Validation

Host tests: `test_dialogue.py`, `test_cinematic.py`, `test_video.py`, `test_campaign_integration.py`.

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
