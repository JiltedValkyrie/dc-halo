# Campaign presentation handoff

Campaign scenes now render in-engine. No x10/x20/x30 movie capture required.
Source: owned Xbox scenario, extracted camera points, object flags, sound tags.

| Scene | Camera keys | Timeline events | Duration | Peak named actors |
|---|---:|---:|---:|---:|
| x10 opening | 65 | 498 | 212.0 s | 39 |
| x20 bridge | 59 | 151 | 129.1 s | 8 |
| x30 escape | 46 | 153 | 77.6 s | 22 |

These figures describe the previously generated reduced timeline. The recording
and sound timing changes below require an asset rebuild after all phase edits;
the table will then need refreshing. They do not claim exact Xbox timing.
Normal difficulty speech branch baked for every gameplay difficulty.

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

## Approximation still visible

Recorded unit control streams are not replayed; doing that would require the
source unit and vehicle simulation. Their actors therefore hold a pose instead
of following a flight or walk path. Relative cameras use a static actor
transform. Some async cosmetic threads and screen effects remain omitted.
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

Only one voice stream plus one background stream. Concurrent music/foley replace each other. First loop track supported; alternate/multiple tracks not mixed. ADPCM clips restart decoder at loop boundaries; small scheduling gaps possible. Streamed versions now use the source played mask and skip fractions (DCDL v2); exact source pitch selection and random seed still differ. Real hardware audio timing still needs checking.

## Asset and runtime contract

```text
python tools/assets/build_dialogue.py
python tools/assets/build_cinematics.py
```

Stage `audio/dialogue_index.bin` beside existing music/dialog/cutscene paks.
Stage `campaign/cinematics.bin` and `campaign/cinematics_report.json`.
No JSON parsing or full sound loading during gameplay.

Current audio index: 5,600 clips, 24 background loops, 135,000 bytes.
Previous generated cinematic binary: 38,568 bytes (before pending asset rebuild).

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
