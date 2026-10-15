# Campaign presentation handoff

Campaign scenes now render in-engine. No x10/x20/x30 movie capture required.
Source: owned Xbox scenario, extracted camera points, object flags, sound tags.

| Scene | Camera keys | Timeline events | Duration | Peak named actors |
|---|---:|---:|---:|---:|
| x10 opening | 65 | 498 | 212.0 s | 39 |
| x20 bridge | 59 | 151 | 129.1 s | 8 |
| x30 escape | 46 | 153 | 77.6 s | 22 |

These durations belong to reduced timeline. Not claim exact Xbox timing.
Normal difficulty speech branch baked for every gameplay difficulty.

## What works

- Original camera cuts/interpolation, BSP changes, object create/destroy, flag teleports, scale changes.
- Original dialogue and background sound references; incidental SFX kept separate.
- Shortest-angle camera interpolation. One cached reciprocal per camera key.
- Named actors use renderer's available idle loop, otherwise static pose.
- Skip/restart clears actors and queued cinematic events. Campaign caller owns watched/skipped handoff.
- Generic `video_play()` still available for title intro and other preconverted movies. Explicit missing/invalid/I/O/audio results; complete and skipped results separate.

## Approximation still visible

Compressed cinematic actor animations, recorded paths, marker attachments, async cosmetic threads and screen effects missing. Relative cameras use static actor transform. Unknown recording/animation waits use 30 source ticks. Ship flight, lip movement, seated poses and interactions therefore incomplete. `cinematics_report.json` lists each omitted operation and model dependencies by BSP.

No spoken subtitle transcript found in extracted a10 scenario/string tags. Scene labels are titles, not subtitles. HUD help strings exist; no invented spoken text added.

Only one voice stream plus one background stream. Concurrent music/foley replace each other. First loop track supported; alternate/multiple tracks not mixed. ADPCM clips restart decoder at loop boundaries; small scheduling gaps possible. Real hardware audio timing still needs checking.

## Asset and runtime contract

```text
python tools/assets/build_dialogue.py
python tools/assets/build_cinematics.py
```

Stage `audio/dialogue_index.bin` beside existing music/dialog/cutscene paks.
Stage `campaign/cinematics.bin` and `campaign/cinematics_report.json`.
No JSON parsing or full sound loading during gameplay.

Current audio index: 5,600 clips, 24 background loops, 135,000 bytes.
Current cinematic binary: 38,568 bytes.

Hard limits: 8,192 audio entries, 256 loops; two 16 KB/channel streams, 64 KB AICA reservation total. Main RAM includes 64 KB stream callback storage plus KOS stereo separation buffers and compact index. Optional `dialogue_enqueue()` FIFO holds 16 pending lines. Root campaign queue separately owns pause/resume policy.

Cinematics: 8,192 total events, 128 active named actors, 16 pending sound events. Malformed data rejected. Long frame delay capped at 0.25 s; renderer explicitly pauses clock around loading boundaries. Bounds include scene ranges, increasing event times, finite camera data and valid references.

Audio ownership: menu shutdown -> dialogue init -> SFX init. SFX shutdown before dialogue shutdown. Scene exits call `dialogue_stop()` and `dialogue_music_kill()`; ordinary music stop may play source stop tail.

## Validation

Host tests: `test_dialogue.py`, `test_cinematic.py`, `test_video.py`, `test_campaign_integration.py`.

- Real C audio loader/callback with fake KOS backend: short clip prefetch, completion clock, busy refusal, 16-line queue, start/loop/stop, repeated shutdown, malformed channel metadata.
- Real C cinematic runtime: shortest-angle interpolation, actor move/scale/destroy, skip/restart; malformed ranges/opcodes/NaN/truncation rejected. Complete extracted x10/x20/x30 event traversal. Observed 49/43/23 audio events.
- Video converter: path-like names rejected; missing source preserves all existing movie outputs.
- Actual `level.c` lifecycle helpers, linked with campaign/combat/device/weapon code: watched opening versus skipped opening yields identical handoff state. Checkpoint restores player, inventory/reload, RNG, doors and script state. Failed handlers retain pending event; successful effects acknowledge once. Graphics/sound output stubbed.

Dreamcast object compilation passed in integrated build. No emulator visual run or real Dreamcast performance measurement from these tests. Timeline traversal alone cannot prove camera composition, animated fidelity or full campaign playability.
