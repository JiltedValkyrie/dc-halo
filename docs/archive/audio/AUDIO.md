# Audio conversion (all maps)

`python tools/audio/convert_audio.py [--map a10]` reads **your own** disc image (`HALO_XISO`) and writes
Dreamcast-ready audio to `assets_build/audio/` for a10 and `assets_build/<map>/audio/` for every other map (git-ignored,
private). Needs ffmpeg on PATH (or `FFMPEG`)
and built KallistiOS (`KOS_BASE`, uses `utils/wav2adpcm`).

## Pipeline
1. `tools/audio/xiso.py`: read the Xbox disc (XDVDFS).
2. `tools/audio/halomap.py`: a `.map` file (`a10.map`, `a30.map`, ...) is a zlib payload after a 0x800 header. Parse tag index, every `snd!` tag
   (pitch ranges, permutations) and `lsnd` looping sounds. Layouts follow OpenCE `sound_definitions.h`.
3. Samples are Xbox ADPCM (36 byte blocks, 64 samples) or PCM16. ffmpeg decodes (`adpcm_ima_xbox`) and resamples
   (max 22050 Hz; sound effects 11025 Hz, `--sfx-rate`; dialogue 11025 Hz, `--dialog-rate`: a Dreamcast departure for disc
   capacity, two discs hold the ten maps (docs/archive/campaign/MAPS.md); a10's dialog.bin goes from 67.6 to 33.8 MB. Each dialogue index entry
   carries its own rate, so the runtime needs no change). Output: assets_build/audio for a10, assets_build/<map>/audio for every
   other map (`halotags.audio_dir`); `--categories sfx` converts only the sound effects an Alpha map uses.
4. KOS `wav2adpcm` encodes AICA ADPCM, headerless, stereo interleaved.

## Output
| File | Contents | Use at runtime |
| --- | --- | --- |
| `sfx.bin` | impacts, weapons, vehicles, ambience, UI, foley | split by `tools/assets/sfx_areas.py` into `sfx/sfx_{common,script,<bsp>,play}.bin` + `sfx_index.bin`, which replace it on the disc (docs/archive/reference/ASSETS.md) |
| `music.bin` | `sound\music\*` | stream from CD |
| `dialog.bin` | `sound\dialog\*` except sound class 19 (scripted dialogue, classes 44 46 47) | stream from CD |
| `aivox.bin` | sound class 19 "unit dialog": every vocalization of every enemy and ally (844 tags on a10), 11025 Hz | PC only, never staged: `tools/assets/aivox.py` copies the few clips the engine can use into the play group (Vocals, below) |
| `cutscene.bin` | `sound\sinomatixx*` (cutscene music/foley) | stream from CD |
| `audio_manifest.json` | one entry per permutation: `sound`, `perm`, `pak`, `offset`, `size`, `rate`, `channels`, `samples`, `gain`, `skip`, `rms`, `peak`; plus source `source_sound_duration_ms` by tag and `loops` (lsnd tracks: start/loop/stop sound tag index) | index, PC only (never staged) |

Stereo data is interleaved per sample: each byte holds one left and one right sample (left = high nibble).
Mono: low nibble first. Round trip verified against an independent ffmpeg decode of the Xbox source
(correlation 0.999+ mono, 1.0 stereo). `python tools/audio/preview.py <name-part>` writes listenable WAVs.

Every entry offset is 32-byte aligned. `rate` is the AICA playback frequency. `samples` is PCM frames.

## Source behavior used by campaign audio

OpenCE `source/sound/sound_definitions.c::sound_definition_next_permutation`, called by
`source/sound/sound_manager.c::sound_set_definition_end`, chooses from a pitch
range's actual permutations, tracks a played mask, avoids repeating the last
choice when that mask resets, and applies each permutation's skip fraction. The
Dreamcast `dialogue_index.bin` v2 keeps each converted permutation's source skip
fraction. Its bounded selector uses the same mask and skip rule for up to 32
versions per streamed sound. Source random seed and exact pitch-range selection
are not preserved; a10 streamed dialogue has one pitch range per tag. Older v1
indexes still load with zero skip fractions.

OpenCE `source/sound/game_sound.c::scripted_sound_new`, reached through
`source/hs/hs.c::scripted_sound_new_evaluate`, stops an earlier instance of the
same sound and sets `scripting_time` from the **source tag's**
`longest_permutation_length` (milliseconds). Its `scripted_sound_time` returns
the remaining 30 Hz ticks. Converted ADPCM playback duration is different: for
a10 line 2878 it is about 4191 ms while the source script timer is 4715 ms.
`convert_campaign.py` uses the source field with OpenCE's integer truncation.
New manifests carry that field; older manifests require the original map for
offline lookup. The four pooled streamed channels (2026-10-22; two until 2026-10-21 for the voice and one music) reserve 64 KB AICA RAM in this KOS
build (`snd_stream_alloc` reserves `bufsize * max_channels` per handle).

## Skull fanfare (Halo: DCE DEPARTURE addition, F-GRUNT-BIRTHDAY)

The Halo 2 Grunt Birthday Party sound (2.64 s, untrimmed, mono, 11025 Hz, 14553 B AICA ADPCM, 14560 B aligned) is no retail tag. `tools/audio/data/grunt_birthday_party.json` holds it (base64 + sha256; the build decodes it, the recording is not needed). `tools/assets/fanfare_audio.py` (the `audio` step of the ten campaign maps incl. a10; convert_audio.py untouched) appends it to `sfx.bin`, adds a manifest entry without `cls` / `src_*` (sfx_areas keeps the size) and a `tagindex.bin` row `sound\sfx\ui\grunt_birthday_party`, found by name on a re-run. `sfx_areas.py` PICKUP_SOUNDS pins it and stores it in `common` (no retail tag reaches it). Cost: +14.2 KB sfx RAM per map (c40 floor 1050 -> 1064 KB of 1788 KB, tightest), +14.6 KB disc. Stale step: STEP_SOURCES `audio`.

## Limits
AICA RAM is 2 MB, so the whole `sfx.bin` cannot be resident. `src/sfx.c` keeps only an explicit list of clips resident
(the level preloads weapon, HUD and dialogue-fallback tags; the feature blocks below add footsteps, ambient loops and
vocals), within the runtime budget `sfx_budget_bytes()` (Sound core, below; 1728 KB on a10 and a30, 1792 KB on an Alpha map).
Music and dialog stay on the disc. Re-encoding Xbox ADPCM into AICA ADPCM loses some quality (both 4 bit).

## Sound core (`src/sfx.c`, `tools/assets/sfx_areas.py`)

Steps 1 and 2 of the audio plan (footsteps, ambient, AI vocals). They add the plumbing the three features share; none of the
features used it when this layer landed (ambient does now: see Ambient below). Host tests: `tests/sfx_test.c` (runtime, driven by `tests/test_sfx.py`), `tests/test_sfx.py` (builder),
`SfxIndexTests` in `tests/test_assets.py`. The KOS side of `sfx.c` compiles with `sh-elf-gcc -O2 -Wall -Wextra` without warnings.

### Runtime budget

`sfx_budget_bytes()` = `SFX_AICA_POOL_BYTES` (2048 KB sound RAM minus the 192 KB KOS driver image, `AICA_RAM_START 0x30000`:
1856 KB) minus `dialogue_aica_reserved_bytes()` (64 KB while the campaign's four KOS streams exist
`dialogue_init` never runs) minus `SFX_MARGIN_BYTES` (64 KB). That is 1728 KB on a10 and a30 (the maps with dialogue) and 1792 KB on every other map. The old fixed
`SFX_BUDGET_BYTES` of 1800 KB was above what the pool holds once the streams are in. The value is computed at every load, so it
follows the dialogue state; `sfx_init` must still run after `dialogue_init` (dialogue.h). The builder uses the same numbers
(`runtime_budget_bytes`, `CAMPAIGN_MAPS = {a10, a30}`); a test pins the constants against `sfx.h`. There is no LRU cache at play time:
`sfx_play` never reads the disc, and `ensure_loaded` / `sfx_preload_block` evict only unpinned clips (everything an area
preloads is pinned until the next `sfx_enter_area`).

### Index version 2 (`DCSX`)

Version 1 layout plus a trailing block table; the loader accepts 1 and 2 (`build_a10.py` validates both).

| Change | Detail |
| --- | --- |
| Group cap | 16 to 24 (`SFX_MAX_GROUPS`; b40 and c40 already use 15 groups). common + script + one per BSP + `play` |
| Entry flag bit1 | loop entry (`SFX_ENTRY_LOOP`). bit0 stays "unplayable" (stereo or over 65534 samples) |
| Block table | after the preload array: `u32 block_count`, then `{name char[16], first_entry u32, count u32, area_mask u32, flags u32}`. The entries `first..first+count-1` are back to back in one pak. `area_mask` bit i = area i in the index's area order (all ones = every area); flags bit0 = loop block |
| One group per tag | `write_index` fails when a tag is in two groups or its entries are not adjacent: `tags[tag] = (first, count)` only describes a contiguous run. Before, `sfx_areas.py` stored a tag in every area group that needed it (measured a10 10 tags, a30 52, b40 9), so `sfx_play` saw a partial set |

### The 'play' group and its side files

`sfx_areas.py` now splits tags so each lives in exactly one group: a tag two or more areas need goes to `common` (the old rule
was three or more, which could never fire on the two-BSP maps a30 and b30). The feature exporters (steps 3-8) hand over their
sounds through two optional JSON files in `assets_build/<map>/sfx/` (PC only: staging copies `*.bin`, never json). With neither
file the output is the previous layout; a10 dry run: common 6347 KB, script 519 KB, area groups empty (the old run had four
duplicated area groups, 52 to 264 KB each), `sfx_play.bin` absent.

* `play_tags.json`: `{"exclude": {"footsteps": [tag...], ...}, "resident": [tag...]}`. `exclude` removes tags from
  common/script/area although no block carries them; a tag a block carries is removed automatically, and an excluded tag with
  sounds in the pak that no block carries fails the build. `resident` lists the tags the runtime pins at level load (weapons,
  HUD...): they count towards the per-BSP budget.
* `play_blocks.json`: `{"blocks": [{"name", "bsps": null | [...], "entries": [...]}]}` with two entry forms: `{"tag", "max_perms"}`
  takes the tag's entries from the sfx pak, `{"tag", "file", "offset", "size", "rate", "channels", "samples", "loop"}` reads raw AICA
  ADPCM from a file under `assets_build/<map>` (anything outside it is refused).
* In process: `PlayGroup.add_block(name, entries, bsps=None)`. Entries are 32-byte aligned and the block's entries follow each
  other in `sfx_play.bin`; a tag lives in one block, its permutations adjacent; a loop block holds only mono loops of at most 65534
  samples. Names are `[a-z0-9_]{1,15}`.
* Budget gate: per BSP, bytes of the BSP's blocks plus the `resident` tags, against the runtime budget; the build fails (after the
  report is written to `sfx_areas.json` under `report.runtime`) when a BSP is over. This is not the pak total: residency is the
  explicit list, never "what is in the pak". The gate only knows what the side files declare; weapons and HUD tags reach it when
  `play_tags.json` lists them as `resident` (step 10, `audio_budget.py`).
* `--out DIR` writes everything elsewhere for a dry run; `--budget KB` overrides the budget.

### API (`sfx.h`)

* `sfx_preload_block(first, count)`: validates one contiguous, 32-byte-aligned run in one pak, evicts unpinned clips for it (all or
  nothing on the budget), reads the span with ONE `loading_read`, uploads each playable clip from RAM and pins it. Replaces
  hundreds of per-permutation seeks per level load (estimate only, the disc was not timed). `sfx_block_find/get/in_area` expose the
  block table; `sfx_enter_area` records the area index.
* `sfx_play`: volume and pan clamped to 0..255, plus the no-repeat pick below. There is no `sfx_play_vol_pan`: `sfx_play` already
  takes volume and pan and the features compute both (distance, side) themselves.
* Loops: `sfx_loop_start(entry, vol, pan)` needs a resident entry with the loop flag, takes a channel with `snd_sfx_chn_alloc`
  (outside the one-shot round robin, which steps by 2 and never checks a channel is still playing, snd_sfxmgr.c:744), and plays with
  `snd_sfx_play_ex(loop=1, loopstart=0, loopend=exact samples, freq=rate)`. `sfx_loop_set` stores targets; `sfx_loop_update()`, once per
  30 Hz tick, quantises volume to steps of 4 and pan to steps of 8 and sends one `AICA_CH_CMD_UPDATE` (`SET_VOL|SET_PAN`, handled in
  sound/arm/main.c) per changed loop through `snd_sh4_to_aica`, at most `SFX_LOOP_PACKETS_PER_TICK` (8) per call, start rotated for
  fairness. `sfx_loop_stop` ramps volume down 64 per update and keys off on the update after that; `sfx_loop_kill` is immediate.
  `SFX_MAX_LOOPS` is 8.
* Teardown: `snd_sfx_stop_all` skips channels taken with `snd_sfx_chn_alloc`, so `sfx_shutdown` releases the loops (key off, free)
  BEFORE stopping the rest and BEFORE any clip is unloaded, and `evict` releases a loop that plays the evicted clip. Callers
  that run loops (ambient) must still call `sfx_loop_update` while playing and stop their loops before `sfx_shutdown` only when they
  want the ramp.

### OpenCE trace and departures

* Permutation choice: OpenCE `source/sound/sound_definitions.c:227-348` `sound_definition_next_permutation` (random start,
  walk forward to the first permutation not in `played_permutation_mask`, set its bit) with `try_to_reset_permutations` (:161,
  when all are played the mask resets to the previous pick's bit, only when there is more than one permutation). `sfx_play` keeps
  a mask and the last pick per tag (`pick_permutation`) with the same walk. Departures: only resident permutations take part; the
  permutation's `skip_fraction` is not applied (the non-streamed path has no skip data); the random source is the file's LCG, not
  OpenCE's seed; a tag with more than 32 permutations shares mask bits (the last-pick rule still holds). Before this the pick
  was uniform with replacement, so a two-permutation vocal tag repeated a line about half the time.
* KOS: `snd_sfxmgr.c:752-800` `snd_sfx_play_ex` (explicit channel, loop, loopstart, loopend, freq; the length is clamped to 65534),
  `aica_comm.h:128-149` `AICA_CH_CMD_UPDATE` with `SET_FREQ 0x1000`, `SET_VOL 0x2000`, `SET_PAN 0x4000`, `arm/main.c:88-107`,
  `arm/aica.c:148-149` (loop registers are 16 bit, hence 65534 samples). Verified against the sources under
  `<KallistiOS>`; the packet build copies `snd_sfx_stop`'s with the update bits. Not verified on
  hardware: whether a volume update to 0 followed by key off is silent on every sample (a listening test on the dev image).
* Dreamcast adaptations in this layer (none changes a gameplay rule): one volume/pan update per tick instead of OpenCE's
  per-tick retarget of every sound (`sound_manager.c`), quantised and packet-capped for the AICA queue; the budget and group
  numbers above (concrete limit: 1856 KB pool, 64 channels); no SH4ZAM call because the layer does no float math.
* Not changed: no per-clip volume/pan update exists for one-shots (`sfxmgr` has none), so a one-shot keeps its start values.
* `sfx_init` adds the table sizes up in 64 bits before it walks them (review fix): the row counts are file data, and a count such as
  2^29 entries wraps the 32 bit `size_t` of the SH4 to a table of 0 bytes that passes the exact size test (`tests/sfx_test.c`, fixture `bad3`).
* **Block preload and a fragmented heap (a30 boot report, 2026-10-26).** `sfx_preload_block` reads a block in runs into ONE buffer as large as the longest run
  (at most `SFX_BLOCK_READ_MAX`: 128 KB on a stock console). After a baked scene's unload / reload the heap can have the free bytes but no such hole (a30_a, the
  99.9 percent heap map), and the block (footsteps, ambience, vehicle loops) used to return -1 with no message: silent feet and a silent bed for the whole BSP.
  Now the run cap halves down to the longest single clip and the block loads in more reads (same bytes resident, a smaller transient buffer, no static RAM
  added), and every failure prints one line: `SFX block <name> (<n> clips) NOT loaded: no AICA room for <KB> KB | no RAM (<KB> KB buffer) | read failed at <offset>
  | clips are not one contiguous aligned range`, `SFX block <name>: no <KB> KB hole for the read buffer, trying runs of <KB> KB` for each halving. The footsteps lines
  in `level.c` point at it instead of always blaming the AICA budget. Unchanged behaviour: `make_room` evicts unpinned clips before the RAM allocation can fail, and the block's already
  resident clips are pinned before a -1, so a failed block can still cost other resident clips. A block whose clips all fail the AICA upload prints `0 of N clips uploaded (AICA alloc)`. Host test: `tests/sfx_test.c` (an allocator with a hole limit). UPFAIL is unrelated: it counts
  PVR texture uploads (`Texture upload failed: <name> ...` lines). Departure kept: OpenCE restores every running scripted looping sound on a revert
  (`game_sound.c:237`, game state); the port restores the latest music track only (`checkpoint.music`).

## Ambient (`src/ambient.c`, `tools/assets/ambient_bank.py`)

Step 5 (data) and step 6 (runtime) of the audio plan. The background sound of the camera's cluster, the loops of sound scenery
(`ssce`) objects and the detail one-shots of both. Works on all ten maps (the Alpha maps have no dialogue streams and no AI, but
they have the same sbsp palettes and `ssce` placements). Host tests: `tests/ambient_test.c` (the runtime on top of the real
`sfx.c`, hardware seam faked), `tests/test_ambient.py` (builder, bank format, census of the built maps). `src/ambient.c` (`sh-elf-gcc -O2 -m4-single-only`) and
`src/level.c` (`kos-cc -O2 -Wall -Wextra`) compile for the SH4 without warnings. Not in an image, not booted, not heard.

### Data (`ambient_bank.py`, build step `ambient`, before `sfx`)

* Order: `audio` and `bsp` first (`audio_manifest.json`, `sfx.bin`, `bsp_index.json`, the `.dcb` files), then `ambient`, then `sfx`.
  `build_map.py` (Alpha maps) and `build_a10.py` (a10) both run it. It reads the user's Xbox disc (`HALO_XISO`), ffmpeg
  and KOS `wav2adpcm` as `convert_audio.py` does; `--plan` prints the census without converting.
* Output: `sfx/ambient.bin` (`DCAB` v1, staged with the other `sfx/*.bin`), loop clips in `ambient/loops.bin` and detail clips in
  `ambient/details.bin` (PC only; `sfx_areas.py` copies them into `sfx_play.bin`), blocks merged into `sfx/play_blocks.json`
  (only the exporter's own `ambl<n>` / `ambd<n>` blocks are replaced, other exporters' blocks are kept), `ambient/ambient_report.json`
  (PC only). No json goes on the disc (`build_map.disc_file`, tested).
* Blocks: one loop block `ambl<n>` and one detail block `ambd<n>` per distinct SET of BSPs that need a clip, so a loop is stored once
  (a tag lives in one block) and a BSP loads exactly the blocks that name it (`bsps` = area names, the area mask of the index). Loop
  and detail tags leave `common`/`script`/`area` automatically (a30 dry run: common 4575 to 3430 KB, a30_a 2560 to 1836 KB), except a tag the globals or
  the scenario's scripts also reach: it stays where it was and the ambient track or detail is dropped (the report lists them; none on
  the ten maps).
* `DCAB`: header 84 bytes, then loops 16 B, lsnds 32 B, tracks 24 B, details 32 B, BSPs 40 B, palette entries u16, ssce 16 B, block
  names, per-BSP block ids, raw OpenCE `sound_cluster_data` per BSP. The row layouts are in the module docstring and in the C structs
  (`_Static_assert` on the sizes); `read_bank` is the Python reader the tests use.
* The clip of a loop: the first pitch range with data; of its versions (`actual` permutations, each followed through
  `next_permutation_index`, `tools/audio/halomap.py version_chain`) the longest one up to 8 s, else the shortest; the chunks are
  decoded together with ffmpeg (Xbox IMA, concatenated block-aligned), mixed down to mono and resampled to `min(11025, 65534 / seconds)`
  (never below 7350 Hz); a longer one is cut to 65534 samples. The seam is cross faded (100 ms, equal power: the head blends with the
  samples that follow the loop end, so the wrap continues the source) and the length is a multiple of 8. Then `wav2adpcm -n -t`.
* Detail clips: the playable (mono, up to 65534 samples) permutations of the detail `snd!`, spread evenly, at most 8 and 20 KB per
  sound, copied from `sfx.bin` unchanged (a10: 43 KB).

Measured with the built maps (`ambient_report.json`; KB of AICA ADPCM; "cut" = loops whose chosen version is longer than the 65534 samples
at 7350 Hz, 8.9 s):

| map | BSPs | loops | loop KB | detail KB | ssce rows | lsnd | ambient.bin KB | cut | min rate Hz | worst BSP resident (loops + details, KB) |
|---|---|---|---|---|---|---|---|---|---|---|
| a10 | 9 | 7 | 214 | 43 | 85 | 8 | 9.1 | 5 | 7350 | x10hangar 257 |
| a30 | 2 | 11 | 301 | 37 | 124 | 20 | 5.1 | 4 | 8374 | a30_a 338 |
| a50 | 4 | 6 | 189 | 32 | 16 | 7 | 9.0 | 4 | 7350 | a50_exterior 190 |
| b30 | 2 | 8 | 226 | 39 | 22 | 14 | 3.6 | 4 | 8193 | b30a 265 |
| b40 | 13 | 15 | 423 | 12 | 21 | 17 | 7.5 | 8 | 7350 | b40_c 304 |
| c10 | 6 | 11 | 287 | 15 | 47 | 12 | 19.2 | 3 | 7350 | c10_interiora 180 |
| c20 | 4 | 7 | 206 | 0 | 250 | 6 | 12.8 | 3 | 8216 | c20_1 206 |
| c40 | 13 | 15 | 423 | 12 | 19 | 16 | 7.8 | 8 | 7350 | c40_c 304 |
| d20 | 5 | 11 | 343 | 0 | 51 | 10 | 12.2 | 6 | 7350 | d20_exterior 189 |
| d40 | 9 | 16 | 500 | 28 | 74 | 17 | 12.2 | 12 | 7350 | d40c 258 |

The ssce rows count a placement in every BSP whose cluster boxes contain it (a placement near a border appears twice; the runtime
asks `cluster_at` and ignores the row where the BSP does not contain it). 3.3 MB of play blocks over the ten maps, minus the
loop sounds that leave `common` and the stereo originals (a10: bg and ssce loops were in `common` and unplayable as stereo). The
largest BSP, 338 KB, is under the 1728 KB budget with the 471 KB worst weapon set and the 66 KB HUD tags; `sfx_areas.py` fails the
build when a BSP is over (`tests.test_ambient` asserts under 400 KB per BSP).

### Runtime (`ambient.c`, hooks in `level.c`)

* `ambient_init(bsp_name, "<map>/sfx/ambient.bin", cluster_at)` runs after `sfx_enter_area` and the weapon, HUD, dialogue and footstep
  preloads (so a map that overfills the sound budget loses ambience first): reads the file, finds the BSP, `sfx_block_find` +
  `sfx_block_in_area` + `sfx_preload_block` for each block of the BSP (one sequential read each), and resolves the cluster of every
  sound scenery row with `cluster_at`. No bank, no BSP row or a bad file returns -1: silence, every other call is a no-op.
* `ambient_update(dt, view)` once per frame (`ambient_frame` in `level.c`, in the FP_AUDIO job slot): it runs the 30 Hz logic for the
  time that passed (at most 4 ticks, so a long frame cannot burst), then `sfx_loop_update()` (quantised, packet capped).
* `ambient_set_paused`: `resident_pause`, `resident_help_screen` and a missing controller silence every loop at once with its phase
  kept (volume 0, no stop); the resume ramps the volume back in 8 ticks. While paused `ambient_update` does nothing, so the clock and
  the detail timers stand still.
  Loops this module already told to stop are still ramping (the ramp belongs to `sfx_loop_update`): the pause runs that ramp out
  (`sfx_loop_update` until it sends nothing, 6 calls at most) so none hangs at its last volume over the menu. The bank loader rejects a
  section offset that is not 4 byte aligned (float rows fault on the SH4).
* `ambient_shutdown()` kills the loops at once and frees the bank; `level.c` calls it before `sfx_shutdown()` at every site (level
  cleanup, the cinematic scene sound sessions, `level_set_map`). It is idempotent.
* Bed (`bed_update`): cluster -> `bg_sound` palette entry -> lsnd; the bed changes only when the lsnd index changes. Each track of the
  lsnd is a loop voice (4 bed voices): gain = track gain (baked: track gain x the snd's gain modifier at scale 1 x permutation gain),
  faded in over the track's fade-in time when it has the fade-in-at-start flag, else at once; a track that leaves fades out over its
  fade-out time (minimum 3 ticks). A loop the new lsnd shares keeps its voice and its gain ramps (no second copy).
* Sound scenery (`ssce_update`): a row is serviced while its cluster is potentially audible from the camera cluster (PAS). Per
  placement and track: audible while the distance is within the loop snd's maximum distance, gain = track gain x (1 inside the
  minimum distance, min / d outside); the best 2 loops by gain (one voice per clip; a sounding loop counts 30% more so two similar
  ones do not trade places) get a voice, the rest fade out over 2.0 s and a returning one fades in over 0.5 s. Pan: 0.75 x the
  horizontal direction against the camera's right vector, shrunk by d / minimum distance inside the minimum distance (review fix,
  `dsound_sdl.c` spatialize :380: close sources stay centred).
* Details (`details_update`): the bed lsnd's details fire one random period (scaled) after the lsnd starts, then every period + the
  sound's longest permutation, centred on the listener, volume = detail gain; a scenery's details are timed while its cluster is
  serviced (a return starts a new period), played at the placement's distance law and pan, only within the detail snd's maximum
  distance. At most 3 details sound at once.
* Ducking: while `dialogue_busy()` the loops and details are scaled by 0.7 (down 0.03 per tick, up 0.007 per tick).
* Math: SH4ZAM everywhere it has the function (`shz_vec3_distance`, `shz_vec2_dot`, `shz_vec2_magnitude_sqr`, `shz_inv_sqrtf_fsrra`,
  `shz_invf`, `shz_clampf`), each in a small `noinline` helper (the SH4 compiler has an internal error on long `shz_vec3` chains). Only
  `approach` (a step toward a goal) and the gain to 0..255 conversion are hand-written scalar one-liners: SH4ZAM has no equivalent.

### OpenCE trace

| What | Source (<OpenCE checkout>/source) | Established |
|---|---|---|
| Cluster, palette, environment | `structures/structure_bsp_definitions.h` (cluster +0x04 bg index, +0x06 env index; palette entries) and `convert_bsp.py:811` | the DCBS cluster record already carries `bg_sound` / `sound_env`; `level.c` passes them to `ambient_update` |
| Bed selection | `sound/game_sound.c` `game_sound_update` :820-927 (called per tick, `game/game.c:974`) | bg lsnd NONE stops the loop; a different lsnd (compared by definition, not palette index) stops the old and starts the new at scale 1.0; the same does nothing |
| Environment gate | `scenario/scenario.c` `scenario_get_sound_environment` :1273-1337 | the bed counts only while the cluster also has a valid sound environment (every cluster with a bed has one on the ten maps) |
| Loop lifecycle | `sound/sound_manager.c` `sound_refresh_looping` :2601-2880 | start: fade in over the track's fade-in if the track has fade-in-at-start (bit0), else full gain; stop: fade out over fade-out, or a stop sound |
| Loop gain | `sound_manager.c` `update_channel_for_looping_sound` :2882-3080, `sound_scale_value` :1049 | track gain x ((one - zero) x scale + zero) x snd gain modifier x permutation gain x fade; scale is 1.0 for the bed and for an ssce with no function |
| Next version | `sound_manager.c` :3003-3070, `sound/sound_definitions.c` :227-354 | a loop plays its chunk chain, then a RANDOM next version (departure below) |
| Sound scenery | `objects/objects.c` `attachments_new` :3272-3370, `objects/object_types.c` :375, `sound/sound_scenery.c` :36-47 | an ssce is an object whose whole behaviour is its lsnd attachment; placements with the not-automatic flag are only created by scripts (skipped) |
| PAS gate | `game_sound.c` `compute_combined_pas` :1054-1086 (`MAXIMUM_CLUSTER_SOUND_DISTANCE` 256 at :121), `location_potentially_audible` :1088-1113, `structures/structure_bsp_definitions.c` :210-268 | an object loop is serviced only when `(encoded & 0x7F) * 256/127 < 256` for the pair of clusters; the table is the strict upper triangle, n(n-1)/2 bytes (tested) |
| Distance | `sound_manager.c` :3263-3330 `source_audible`, :3335-3380 (2.0 s fade out / 0.5 s fade back in, :722), :3560-3640, `sound_definitions.c` :59-81, `sound/sound_classes.c` :145-190 | cut beyond the snd's maximum distance, faded as above; the positioned gain is min/d (DirectSound 3D rolloff for a mono sound, the port's stereo path uses the same law); minimum/maximum 0 in the snd falls back to the class table (ambient nature 0.9/5, computers 0.5/3 ...: `CLASS_DISTANCES`) |
| Pan | `sound_manager.c` :3616-3640, `port/linux/src/dsound_sdl.c` spatialize :344-400 | 0.75 x (-y / horizontal) in listener space = the horizontal direction against the right vector; the mono 3D path (every ambient loop here) also scales it by d / minimum distance inside the minimum distance |
| Ducking | `sound_manager.c` :729 (`sound_gain_under_dialog` 0.7), :3429-3445 | non-dialogue sounds duck to 0.7, down 0.03 per tick, up 0.007 |
| Details | `sound_manager.c` `looping_sound_new` :1440-1500 (first time = one random period after the start), `process_looping_sounds` :3103-3262, `detail_sound_random_offset` :3930-3955 | next = scale x random period + the snd's longest permutation; all details on the ten maps have a 0/0 offset distance (the builder prints a note otherwise) |

Where the research notes and the code disagree the code wins: the notes said the 2D path fades linearly from the minimum to the maximum
distance. `sound_manager.c` :3606-3611 replaces the linear fade by min/d for stereo channels and a mono sound goes through DirectSound 3D
(minimum distance, maximum FLT_MAX), so the runtime uses min/d inside the maximum distance and cuts past it with the 2.0 s fade. The
notes also had the first detail firing at once; it fires one period after the loop starts.

### Departures (Dreamcast constraint, smallest adaptation, what stays different)

1. **One clip per loop, mono, resampled, seam cross faded.** The AICA loop registers are 16 bit (KOS `arm/aica.c:148-149`), so a loop
   is at most 65534 samples, and a clip is one version, not OpenCE's random chain of interlocking versions: the AICA cannot chain
   samples seamlessly. Mono because the sound RAM is 1856 KB and a stereo bed would take twice the RAM (stereo
   kept would be up to 610 KB per BSP). 4.2-11 kHz was measured before the 7350 Hz floor; the floor and the truncation of the 8-15 s
   versions (a10's computer hums, d40's) keep the pitch right at the price of a shorter loop. Remaining difference: no variety between
   versions, less bandwidth, no stereo width.
2. **4 bed + 2 scenery voices.** OpenCE has no global cap (4 per definition, 1 per object, `sound_classes.c`); 64 AICA channels, 4 for the
   dialogue streams on a10, a one-shot round robin that steps by 2 (about 27 slots) and the sound RAM do not allow more. The nearest by
   gain wins; the a30 rivers have up to 16 audible placements. A loop clip sounds once even if several placements carry it (two copies would start in phase).
3. **A shared loop keeps its voice.** OpenCE runs two copies at different phases during a palette change; here the gain ramps.
4. **No occlusion, obstruction, reverb or environment smoothing** (`compute_sound_obstruction`, the snde parameters): the AICA driver has
   no per-channel filter and the DSP is not driven. Only the cluster PAS gates a scenery.
5. **Not covered:** start / stop / alternate sounds of an lsnd tracks (the lsnd row's flag bit0 marks an lsnd that lost a track or a
   detail), the fog (underwater) background sound (b30 water, d20 coolant, d40 water_dirty: no
   fog-region state in the port), a music-class lsnd (c10 `spooky3`: the stream path `dialogue_music_start` handles it on a campaign
   map only), the loops of object attachments (doors, machines, flames: 1575 placed objects carry an lsnd, none is an
   ambient bed; the vehicles' are "Vehicle sound" below) and ssce placed by scripts.
6. **Details are one-shots with fixed volume and pan** (`sfxmgr` has no per-clip update; OpenCE retargets every tick). At most 3
   live, at most 8 permutations of 20 KB per detail sound. A detail sound the globals or scripts also play stays where it was.
7. **Placement to BSP by the cluster boxes** of the converted `.dcb` (the same test `sfx_areas.py` uses for objects), exact membership
   by `cluster_at` at load.
8. **Leaving and re-entering the PAS** (review; the fade is a click guard, the AICA key off of a loop would pop). A scenery whose
   cluster leaves the PAS is not refreshed, `process_looping_sounds` (:3115) deletes the unrefreshed loop and `refresh_sound` (:1179) fails
   for its sounds, so `sound_stop` (:1998) cuts them at once; the port fades them out over 2.0 s like a scenery past its maximum
   distance. Coming back, OpenCE creates the loop afresh with a non-start refresh (`game_sound.c` :1190 and :1242, `serviced_last_frame` false),
   which fades in over `sound_inaudible_fade_out_time` = 2.0 s (`sound_manager.c` :2779) and ignores the track's own fade-in; the port starts a
   voice at once (no fade-in flag) or fades it 0..1 over 0.5 s (flag), which is OpenCE's value only for a scenery that stayed in the
   PAS but was out of earshot (:3367-3392, a kept sound at zero gain: 2.0 s out at :3374, 0.5 s back in at :3387). The first service at level start matches (START refresh: track
   fade-in only when the flag is set).
9. **Ducking only here** (review): `nondialog_gain` ducks every non-scripted-dialogue class (see Footsteps departure 11); the port
   ducks the ambient loops and details only.
10. **Pan frame** (review): OpenCE's `horizontal` is `sqrt(side^2 + ahead^2)` in the listener frame (front pitches with the view), the
    port divides by the world horizontal distance: equal for a level view, a pitched view pans a close source slightly less.

### Not verified by ear or on hardware (needs the dev image)

* The AICA ADPCM loop wrap (predictor state at the loop start) may click even with the cross fade; the cross fade assumes the
  versions are not self-seamless. If a loop clicks, the fix is a PCM16 clip for the short ones.
* The 7350-11025 Hz resampling quality and the 100 ms equal-power cross fade (a dip in level at the seam on correlated material).
* The pan sign convention against the listener's right vector (derived from OpenCE's `-y / horizontal`, +y left) and the
  0.75 factor on a mono AICA channel.
* Whether the 2.0 s / 0.5 s fades and the 30% hysteresis feel like the original near a border between two scenery loops.
* Cost: the per-frame work is one cluster lookup, the PAS refresh when the cluster changes (at most 360 lookups) and one distance
  per serviced scenery row (up to 250 on c20); not profiled.

## Vehicle sound (`src/vehsound.c`, `tools/assets/vehicle_audio.py`, vehicles spec F7)

**Coded 2026-10-19, host tested, not in an image, not booted, not heard.** Until now nothing played the `lsnd` attachments of an object, so the Warthog, the
Pelican, both dropships, the Banshees and the lifepods of a30 were silent. Host tests: `tests/vehsound_test.c` (the runtime on top of the real `sfx.c` and
`vehicle.c`, hardware seam faked), `tests/test_vehicle_audio.py` (format, census, the built a30 bank), `tests/sfx_test.c` (loop pitch).

### OpenCE trace (<OpenCE checkout>/source; read from the functions, the numbers from the a30 tags)

| What | Source | Established |
|---|---|---|
| Which sounds | `objects/objects.c` `attachments_new` :3272-3370 | each `lsnd` attachment of the object tag becomes a `game_looping_sound` with the attachment's marker and `primary_scale_function_reference - 1` as its function (NONE = -1) |
| Marker | `game_sound.c` `game_looping_sound_new` :357-395; `objects.c` `object_get_marker_by_name` :1979-1996 | the position is `node_matrix * marker`; an EMPTY marker name is node 0 at its origin (marker count 1). All 8 vehicle attachments of a30 have an empty name: the sound sits at the model origin |
| Audible | `game_sound.c` `update_potentially_audible_looping_sound` :1183-1300; `objects.c` `object_get_function_value` :1548-1580 | serviced only while the function is ACTIVE; function NONE = scale 1.0 and always audible (the lifepod); scale = the function's output |
| Function chain | `objects.c` `object_compute_function_values` :5144-5290 | per tick, in order: periodic (one / zero), x scale-by (incoming 1-4, outgoing 5-8), invert, + add, x scale result, transition curve, x scale-by constant, bounds (clip / clip and normalize / scale to fit; inactive at or below the lower bound unless flag 4), turn off with, additive accumulation. `_real_epsilon` 0.0001 |
| Incoming values | `units/vehicles.c` `vehicle_export_function_values` :608-790, `units/units.c` `unit_export_function_values` :1130-1215 | a..d in = the unit mode (`driver seat power` = seat_power[0]) and the vehicle mode (`speed absolute`, `jump`, `hover`, `thrust`, `engine hack` = the speed blend, `wingtip contrail new` = boost). The OpenCE enum is "not recovered"; the names are the tag enum (Invader order) and the OpenCE cases agree index for index (33 hover, 34 thrust, 35 speed blend, 36 boost) |
| Hover and thrust | `vehicles.c` `update_human_plane_physics` :1480-1560, `update_alien_fighter_physics_new` :934-1040, `compute_airborne_ticks` :895-925 | plane: throttle = (speed / max)^2, hover seeks 0.75 x (1 - throttle) x seat power by 0.05 per tick (0.25 crouched, 1.0 on the jump bit), thrust = throttle x seat power; fighter: thrust follows the spin (angular velocity / the tag's turn rate). Flag 1 (hover hold, `vehicle_hover`) skips the whole block: both keep their last value |
| Gain and pitch | `sound/sound_manager.c` `update_channel_for_looping_sound` :2882-3080, `sound_scale_value` :1049, `limit_pitch` :1648 | gain = track gain x ((one - zero) x scale + zero) x the snd's gain modifier x permutation gain x fade; pitch = (one - zero) x scale + zero, limited per update by `maximum_bend` (ratio against the last pitch), played by the pitch range whose bend bounds hold it at `pitch x playback_rate` (playback rate = 1 / natural pitch) |
| Distance, pan, fades, ducking | `sound_manager.c` :3263-3330, :3335-3380, :3429-3445, :3606-3640 | as for the ambient loops (table above): min/d beyond the snd's minimum distance, cut past its maximum with the 2.0 s / 0.5 s fades, pan 0.75 x the horizontal direction, ducking 0.7 under dialogue |
| Recordings drive the controls | `cutscene/recorded_animations.c` :280-340 | a vehicle recording is a stream of UNIT CONTROL data (`unit_control(thread->unit_index, ...)`), so the ship is flown by the flight physics; the port bakes the resulting path (`vehpaths.bin`) and has no solver for it, hence the derived values in departure 3 |

What the a30 tags say (all `vehicle engine` class, mono clips except the wind):

| Vehicle | Attachments (function) | Reads |
|---|---|---|
| Warthog | `warthog_7_engine` (c out) | `c in` = engine hack, turns off with the headlights = `a in` = driver seat power: silent without a driver |
| Pelican | `pelican_engine` (c out), `pel_wind` (a out), `jetsweet` (b out) | engine hack (always active), hover, thrust; wind and jet gain 0.01 .. 1.0 with their value |
| c_dropship | `covydrop` (c out) | thrust (always active), pitch 1 .. 2 |
| Banshee | `banshee_engine` (d out), `banshee_contrail` (c out) | engine hack and boost, both turn off with the cockpit function = driver seat power |
| lifepod_entry | `lifeboat` (no function) | always audible at scale 1, minimum distance 50, maximum 200 |

### Data (`vehicle_audio.py`, build step `vehicle-audio`, after `audio` and `ambient`, before `sfx`; a map with `VEHICLES = True` only)

* `export_vehicles.py` `sound_attachments` reads the attachments (tag, path, marker, DCMD marker index, function) for the review report `vehicles.json`; `vehicle_audio.py` reads
  them again with the function blocks and the three incoming-mode tables of each palette type, bakes the loops and writes `sfx/vehsfx.bin` (`DCVF` v1, staged with the other
  `sfx/*.bin`; layout in the module docstring), the play blocks `vehl<n>` (loops, one block per set of BSPs that have the vehicle, so each area loads only its own: a30_a 198 KB,
  a30_b 166 KB of 1792 KB) and `vehs0` (scripted one-shots the sound pak could not play) in `sfx/play_blocks_vehsfx.json`, and `vehicle_audio/loops.bin` and the report (PC only).
* A function chain the runtime does not evaluate (a periodic function other than one / zero, period input, wobble, square wave, steps, sawtooth) or an incoming mode it does not compute
  fails the build; nothing is guessed.
* **Scripted one-shots.** `lifeboat_crash` (`sound_impulse_start` in `cutscene_intro`) is a stereo clip, which the sound pak marks `SFX_ENTRY_UNPLAYABLE`, so the opening never played it. Every
  snd! of `sound\sfx\vehicles\` that a script or the globals play and that the pak cannot play is mixed down to mono (at most 65534 samples) into `vehs0` for every area; the existing
  scripted-sound path (`sfx_preload` at level load, `sfx_play` from the voice queue) plays it. `lifeboat_crash` is the only one on a30.
* **Scripted `sound_looping_start`.** Checked for work item D: a30 has 23 scripted looping start / stop events, 14 on music loops and 9 on cutscene foley streams; none names a sound-effect
  loop, so there is nothing to implement (the dialogue stream path plays them). The one scripted sfx loop that is omitted is a10's plasma rifle charging hum
  (`convert_campaign.py` ~:943, unchanged, a10 byte-identical).

### Runtime (`vehsound.c`, hooks in `level.c`)

* `vehsound_load` after `ambient_init`: the table (validated: sizes, alignment, every index in range), then the BSP's `vehl<n>` blocks by name (`sfx_block_in_area`, `sfx_preload_block`).
  No table, a refused table or no resident block = silence and every other call is a no-op.
* `vehicle_sound_frame` (level.c, after `ambient_frame`): per created vehicle the pose (`vehicle_node_pose`) and `vehsound_sample`; the listener is the scripted camera while a cutscene
  holds it, else the player's view. `vehsound_update` runs the 30 Hz state (at most 4 ticks per frame), picks the voices and sends the loop updates. The pause menu silences the voices
  (`vehsound_set_paused`); a BSP change, a destroyed or erased vehicle (its state goes with it) and level exit stop them (`vehsound_shutdown` before `sfx_shutdown`).
* Per (vehicle, attachment): function chain -> scale and active flag; `act` fades with the track's fade in / out, `range` with the 0.5 s / 2.0 s hearing fades; the voice volume is
  `to_volume(gain x law x act x range x duck x mute)`; pitch ratio = `limit_pitch(pitch) / natural pitch`, sent as `sfx_loop_set_pitch` (new in `sfx.c`: an AICA
  `AICA_CH_UPDATE_SET_FREQ` packet, 1/256 steps quantised to 4/256, a quarter to four times the baked rate, sent only when it moved).
* The shared maths (distance law, pan, volume) is `src/sndmath.h`, one copy for `ambient.c` and `vehsound.c`.

### Departures (Dreamcast constraint, smallest adaptation, what stays different)

1. **Two loop voices for all ships.** `SFX_MAX_LOOPS` is 8 and the ambient module keeps 6 (4 bed + 2 scenery), so `VEHSND_VOICES` is 2. The loudest (vehicle, attachment) pairs win, a pair that
   already sounds counts 30% more, an unpicked voice ramps out in four updates. A Pelican alone wants three voices (engine, wind, jet): the quietest is dropped. OpenCE has no global cap.
   Remaining difference: with several ships in earshot only the two loudest are heard.
2. **One track, one version, one pitch range, mono, no start / end sound** (the AICA loop counter is 16 bit, sound RAM is 1856 KB). The first track with audio is baked: the Warthog's second
   engine layer (`warthog_engine5`) and the dropship's second loop (`covydrop2`) are left out. The clip is the longest version up to 8 s of the pitch range whose natural pitch is nearest the
   middle of the sweep (Warthog: `porsche_low`, 1.25), played at pitch / natural pitch, so OpenCE's switch between ranges (:2960-2990) is gone: at the far end of the sweep the tone is
   the low range stretched, not the next range. `pelican_wind` is a stereo pair in the tag and is mixed to mono. `covydrop` (10.6 s, 116,448 samples) and `lifeboat_entry` (15.2 s) are
   cut to 65,528 samples at 7,350 Hz (8.9 s), the same floor and cut as the ambient loops.
3. **Path ships have no solver, so their inputs are derived** (HYPOTHESIS: the values OpenCE's flight physics would reach under the recorded controls were not traced): speed = the forward
   part of the path's velocity per tick, airborne for good (`airborne_ticks` 255: the speed blend is then the commanded speed), seat power 1 while a recording plays, the ship holds
   (`VEH_F_HOVER`) or the player drives (a Banshee: only with its pilot), hover and thrust by the OpenCE plane formulas above, a fighter's spin from the change of its pose axes
   (|omega|^2 = sum |d axis|^2 / 2) divided by its turn rate as the tag stores it (the exporter reads that tag number as degrees; for a fighter it is a rate per tick, so the baker's
   `turn_rate` is converted back: HYPOTHESIS). The Warthog (a solver vehicle) uses its own speed, flags, seat power and airborne ticks.
4. **No cluster PAS gate, no occlusion or obstruction**: a ship behind a wall inside its maximum distance is audible. The gate needs the object's cluster; vehicles have none in the port.
5. **Transition curves are analytic** (OpenCE samples 8 bit tables: a difference below 1/255).
6. **Pitch limit per 30 Hz tick**: `limit_pitch` runs once per sound update in OpenCE; the port assumes the update is the game tick. Only the Banshee (1.0016, 1.006) has a bend limit.
7. **Not covered:** the start / end / alternate sounds of the tracks, the effects of the vehicles (Banshee wingtip contrail, the lifepod's retro rockets and burning debris are `cont`, `effe`
   and `pctl` attachments, not `lsnd`), machine and control attachments (`a30_bridge`, `b30computer`: doors F3 / controls F1 have no attachment player; the same limit as the device effects),
   the Warthog's chaingun and collision sounds, other maps' vehicles (a30, a50 (item 9) and b30 have their own bank since the vehicle work items, `vehsfx.bin` 1,036, 744 and 1,088 B; b40 and the c / d maps would need `VEHICLES` and their own bake).
8. **Why a10 and the Alpha maps are unaffected.** Their vehicles are cutscene cards or absent: `VEHICLES` is False for them, so they get no `vehicles.bin`, no `vehicle-audio` step (`build_map.py`
   adds it only for `has_vehicles`), no `vehsfx.bin`, and `level.c` calls `vehsound_load` only when `vehicle_ready`. a10 stays byte-identical (`tests/test_campaign_split.py`); its ships
   in the cutscenes remain silent until the cinematic player plays attachments (`docs/archive/campaign/CAMPAIGN_PRESENTATION.md` vehicles, unchanged).

9. **a50 (work item J2b).** The same step bakes a50's bank (`sfx/vehsfx.bin` 744 B, five loops: the dropship roar, the gun turret hum `c_turret2`, the Pelican engine, wind and jet; the clips are 104 KB). A turret is a fixed vehicle (no solver, hover 0): its hum function (`flags 4`, scaled by hover) is always active at scale 0, so a quiet loop (gain 0.1) plays within 8 wu of any turret; HYPOTHESIS, OpenCE's turret has no hover value to feed it. The Pelican also exists in the hangar BSP (`a50.py SHIP_EXTRA_BSPS`, the hangar scripts fly it there), so its three loops are resident in `a50_hangar` as well (`vehl1` 95 KB in the exterior and the hangar, `vehl0` 7 KB in the exterior): `vehicle_audio.py` reads the same table as `export_vehicles.py`. `tests/test_a50_ships.py` pins the bank. Nothing heard.

### Vehicle sound: the horn (Halo: DCE DEPARTURE, no CE source)

Neither CE nor OpenCE has a Warthog horn, so this is a departure: the horn is Halo 2's. The lsnd `sound\vehicles\warthog\warthog_horn\warthog_horn` (CONFIRMED: parsed from the user's own `shared.map` with `tools/assets/h2map.py` on 2026-10-29) refs `horn_loop\in` then `horn_loop\loop` and no out sound. `in` is snd! `horn_loop\in`: 44100 Hz mono Xbox ADPCM, 6048 B, 0.24 s; `loop` is snd! `horn_loop\loop`: the same format, 50760 B, 2.05 s. The lsnd's gain and distance words are not decoded here: the gain (0.9), minimum distance (5 wu) and maximum distance (30 wu) in `vehsound.c` are HYPOTHESES.

Bake (`tools/assets/vehicle_audio.py` `horn_clips`, from the Halo 2 `shared.map` that `HALO2_XISO` extracts; `h2snd.read_leaf` and `convert_clip`): both clips to AICA ADPCM at 11025 Hz. Measured on the scratch map: the "in" clip 1344 B (2688 samples, 0.24 s), the loop 11280 B (22560 samples, 2.05 s), 12.6 KB together. They are the play blocks `vehh1` ("in", one-shot) and `vehh0` (the loop; a block holds loops or one-shots only, `sfx_areas.py` refuses a mix), with no area (`bsps []`); `sfx/vehsfx.bin` is unchanged. Without a Halo 2 `shared.map` the bake logs one line and writes no horn: the game runs with no horn.

Runtime (`vehsound.c` `vehsound_horn`, called once per frame from `level.c` `vehicle_sound_frame`): the driver of a Warthog, seated (not while entering or leaving), alive, not in a cutscene, holds ZOOM with FIRE up (`controls_vehicle_map`, `horn`). The press plays "in" once, through `sfx_play` on the bake's tag `0x4F570000` (the first audible frame of a press). The count runs only while the horn is audible (in range): walking out of range holds it, and walking back in while still held restarts the loop. After 8 audible ticks (0.27 s) the loop becomes one more voice candidate with tier 5 (a vehicle engine is 3), positioned at the Warthog's bounding centre with the same distance law and pan as the vehicle loops (`distance_law`, `pan_toward`), and it stops on release. Pause stops the loop (a ramp out, the voice freed); the "in" clip (0.24 s) is not stopped and finishes through the pause. The driver's ZOOM press with fire up is the horn, not a script zoom (`level.c` `vehicle_horn_driver_seated` in `campaign_note_actions`). The horn takes one of the two vehicle voices while held, so an engine loses its voice then. Nothing else: no gameplay sound event and no dialogue trigger, so no AI hears the horn.

Departures: the campaign loads the horn with the vehicle tables; a FIREFIGHT load (a mask, or the actor loops) loads none, because the 1.3 KB of "in" would take the one clip the AICA budget leaves for a sentinel hum (`vehsound_preload_actors` runs after the load). That is a choice to revisit with the lead.

Not verified: it has not been heard or booted; the gain and the distances are hypotheses; the seam of the loop and the level against the engines are for the by-ear check.

### Not verified by ear or on hardware (needs the dev image)

* Whether the loops are audible and do not click at the ADPCM seam, whether the pitch glide (a packet every few ticks) is smooth, whether two voices are enough in the Pelican / dropship scenes.
* The derived flight values (departure 3): how loud the wind and the jet are on the real recordings, the Banshee contrail on a real turn.
* The AICA frequency packet (`AICA_CH_UPDATE_SET_FREQ`) is the KOS ARM driver's own (`arm/main.c` :90-93) but nothing here ran on the console.
* Sound RAM at a30 start: the vehicle blocks load last (after the weapons, footsteps and ambience), 198 KB in a30_a and 166 KB in a30_b on top of the footsteps and ambience (477 KB and 356 KB); a block that does not fit
  fails whole and the ships stay silent. The total resident bytes were not measured (the HUD stats overlay shows `audio`).
* `level.c` (the hooks and `vehicle_sound_frame`) cannot be compiled on the host; with the KOS toolchain `kos-cc -O2 -Wall -Wextra` compiled `vehsound.c`, `sfx.c`, `ambient.c` and `level.c` to objects without a
  warning (2026-10-19, `tools/build-game.ps1 -MakeArgs build/<file>.o`; no link, no image). `vehsound.c`, `sfx.c`, `ambient.c` also compile with `-O2 -Wall -Wextra` on the host and are exercised by the tests.

## Footsteps (`src/footstep.c`, `tools/assets/export_footsteps.py`)

Steps 3 (data) and 4 (runtime) of the audio plan. Coded 2026-10-16, host tested, **not booted**: every sound level, the cadence and the
material choice need the user's ears on the dev image. The player's footsteps work on all ten maps, AI actors' on a10 (the only map
with AI actors, docs/archive/campaign/MAPS.md). Tests: `tests/test_footsteps.py` (builder, DCCB v4, DCN2 bytes, `tests/footstep_test.c` over
`src/footstep.c`, `tests/collision_test.c` material cases).

### OpenCE trace (confirmed from source, `<OpenCE checkout>/source`)

| Where | What it establishes |
| --- | --- |
| `units/bipeds.c` `biped_try_to_make_footsteps` :2021-2108, called every tick from `biped_update` :4415 | A footstep is an animation event. `moving` = the unit animation state is `move_front/back/left/right` and `\|throttle\|^2 > 0.25` (:2043). When the current animation has `left_foot_frame_index \|\| right_foot_frame_index` non-zero (:2066) and `state.frame_index` equals the left (contact 0) or else the right (contact 1) index, `biped_make_footstep` runs with event `base_seat_index == _unit_base_seat_stand` (:2081): stand seat = 1 run, every other seat = 0 walk. A turn state raises the shuffle on both feet at frame 0 (:2054). In the idle biped state `stop_ticks > 0` counts up and the shuffle sounds on both feet when it passes 3 (:2089); the moving state sets it to 1 (:4280-4300 maps the unit states) |
| `units/bipeds.c` `biped_make_footstep` :1984-2019 | Needs the contact point (`left foot` / `right foot` markers, present on every biped that has a foot tag), the biped tag's `footsteps` (material_effects, class `foot`) tag and `material_effect_visible`; plays `material_effect_new_from_point(foot tag, event, marker position, 0)` |
| `effects/material_effects.c` `material_effect_visible` :58-85 | Hard cull: no footstep unless a local player's camera is within sqrt(100) = 10 world units of the biped (`distance_squared3d < 100`) |
| `effects/material_effects.c` `material_effect_new_from_point` :153-205 | A vector test (structure and objects) from the foot + 0.15 up, 0.3 down; the material is the hit surface's `collision.material_type` (underwater: type 28). `material_effect_new` :84-150 indexes `effects[event].materials[material]`; NONE plays nothing. The sound sits at the hit point + 0.01 * normal and is `unattached_impulse_sound_new(sound, location, scale 0)` (`sound/game_sound.c` :461) |
| `physics/collisions.c` `collision_structure_material_type` :293-318 | The structure surface's material = `structure_bsp->collision_materials[surface.material_index].runtime_physics_material_type`; an index out of range or a type outside 0..31 is NONE |
| `units/bipeds.c` `biped_jump` :1864, footsteps at :1933-1934 | The jump event (4) on both feet when the jump starts |
| `units/bipeds.c` `biped_start_landing` :893-942, `biped_update_landing` :2178-2200 | A touch down below `minimum_soft_landing_velocity` (cyborg 1.5 world units per second) lands nothing; a soft landing scales its recovery time (cyborg 0.6 s, 18 ticks) by `(v - soft) / (hard - soft)` (hard 5.0), a hard one (1.0 s) by `v / (max hard 8.0 - hard)`, pinned to 0..1; a zero range sets no landing. The land event (5) sounds on both feet when `landing_recovery_counter == 2`, or on the first update when the recovery time is under 2 ticks, and never in a cinematic (:2189) |
| `models/model_animations.c` :525-540 | The animation frame advances once per 30 Hz tick whatever the ground speed, then wraps to `loop_frame_index` (0 without one): the step cadence is a function of the clip |
| `sound/sound_classes.c` :164 (row 18 `unit_footsteps`) | At most 4 instances per sound definition, 1 per object, preemption 200 ms, priority 3, cache miss mode 0 (a sound that is not cached is skipped), wet gain 0.5, minimum distance 0.9, maximum 10 |
| `sound/sound_manager.c` :2359, :1049 `sound_scale_value`, :3490-3540 | gain = permutation gain * definition `gain_modifier` ("random gain modifier": 0.5 on the 50 cyborg tags, 1.0 on the rest) * `sound_scale_value(zero/one modifier, scale 0)` (both 1.0 on every footstep tag); a mono sound takes the 3D path: DirectSound inverse distance, `port/linux/src/dsound_sdl.c` :330-339 `min / (min + rolloff * (d - min))`, rolloff 1, i.e. `min / d` beyond 0.9; pan :344-400 = side over horizontal distance in the listener frame, times `d / min` inside the minimum distance, times 0.75, equal power |

The material numbers are `global_material_type_strings` (`game_globals.c` :100): 0 dirt, 1 sand, 2 stone, 3 snow, 4 wood, 5 metal
hollow, 6 metal thin, 7 metal thick, 9 glass, 28 water, 31 ice (the other types are skins and shields no floor has). The foot tags (`globals\cyborg`,
`elite`, `grunt` (also the jackal), `hunter`, `flood`) map the 6 events to a sound per material; marine, crewman and the player are
`globals\cyborg`.

### Data

* **`bsp/<name>.dcc` DCCB v4** (`convert_collision.py`): after the sheets, `plane_material` u8 per plane (padded to 4); a sheet's last
  float is now its material as a u32. The material of a plane is the type of the surfaces covering most of its area, counting only
  floor-facing surfaces (normal z > 0.5 after the surface's flip bit) when the plane has any, so a plane shared by a ceiling and a floor
  patch reads the floor. 255 = NONE (no material, or a plane no surface uses). Door and scenery models keep DCCB v3 (`convert_bsp`
  without `types`). `bsp/<name>.materials.json` (PC only) holds the walkable area per material, the exporter's census. Loader accepts
  v2, v3, v4 (`coll_load`); `coll_trace_t.material` is `COLL_MATERIAL_NONE` for v2/v3, coll models, the extra hook (placed scenery) and a miss.
* **DCN2 foot bytes** (`anim_lib.py`, `convert_anims.py`): the 4 pad bytes of every animation row are `left_foot, right_foot, 0, 0`
  (the antr `left/right foot frame index`); `anim_foot_frames()` reads them. A graph baked before decodes as 0 0 (no footstep), so old
  `anims.pak` files stay valid; rerun `convert_anims.py` to get steps for the actors.
* **`sfx/footsteps.bin` DCFS v1** (`export_footsteps.py`, layout in its docstring): per foot tag `u16 sound[6][32]`, biped *model*
  tag -> foot (an actor carries its model tag; a model shared by a biped with a foot tag and one without keeps the foot), the player's
  landing numbers, and the player's 16 move clips (`stand|crouch` x `unarmed|armed` x front/back/left/right: frames, loop frame, left,
  right) read straight from the cyborg antr, because a10 bakes no cyborg graph (the first-person port animates no third person player).
  The pistol, rifle and missile classes share their frames except `crouch pistol move-left` (right foot 16 instead of 15, one tick); the
  rifle row is used and the exporter reports it.
* **`footsteps` block of the `play` group** (`assets_build/<map>/sfx/play_blocks.json`, merged with the other exporters' blocks): the
  sounds the tables name, at most 3 permutations each, loaded with ONE `sfx_preload_block` read after the weapon sounds. Per map
  (3 permutations): a10 13 sounds 91 KB (cyborg, elite, grunt), a30 142 KB, a50 113 KB, b30 67 KB, b40 and c40 176 KB, c10 205 KB, c20
  34 KB, d20 149 KB, d40 182 KB; the sfx builder's per-BSP gate counts them.
* Kept materials: a floor material is exported when it is at least 1% of some BSP's walkable (non NONE) area and 4 square world units,
  and a material is added for free when its sound is already exported (hollow and thin metal share the grating, ice shares
  marble ...). Per map: a10 5 6 7, a30 0 2 7 28, a50 0 6 7, b30 7 28, b40/c40 2 3 5 6 7 9 31, c10 0 4 5 6 7 9 28, c20 7, d20 0 2 6 7,
  d40 1 2 5 6 7 28. A floor of another material is silent, as a NONE one is in OpenCE. Events: the player has walk, run, shuffle, jump,
  land; actors only run.

### Runtime (`footstep.c`, hooks in `level.c`)

* `level_view`: `footstep_load(sfx/footsteps.bin)` + `footstep_preload()` after the weapon, HUD and dialogue preloads (a map that
  overfills the sound budget loses its footsteps, not its gunfire); `footstep_free()` before `sfx_shutdown()`.
* **Player**: a hidden 30 Hz foot clock (`footstep_player_update`, replays up to 4 ticks per render frame). Move state = grounded and
  throttle magnitude squared >= 0.01 (OpenCE zeroes a throttle under 0.1); the clip is chosen as `unit_update` does (front/back when
  `|forward| >= |left|`, else left/right) from seat (crouch) and armed (`campaign_armed`); a clip change restarts at frame 0; a step needs
  magnitude squared > 0.25 and frame == left (else right); event run for the stand seat, walk for the crouch seat; the clip's frame
  advances every tick wrapping to its loop frame. Stop scuff after 3 idle ticks (shuffle both feet), jump event at the jump
  (`level.c`), landing from the fall speed at touch down with OpenCE's soft/hard numbers, 2 ticks later (1 tick when the recovery
  is under 2). While the landing recovery lasts (`max(recovery, 1)` ticks) the unit is in the land state, not a move state
  (`biped_update_landing` :2186 sets `land_soft` / `land_hard`, so `biped_try_to_make_footsteps` sees neither `moving` nor the idle
  state): no run/walk step and no stopping scuff, the clip restarts at its first frame afterwards (review fix, `tests/footstep_test.c`).
  Dead or airborne: nothing, and the counters reset. None in a cutscene (`cinema_mode`), and the hook sits in
  `level_view`, which never runs a cutscene; a scene's recorded bipeds step through `cinematic_footsteps` (Cutscene audio item 3).
* **Actors** (`actor_footsteps` in `level.c`, a10): for each living `GP_MOVE` actor with a foot tag, the foot frames of the move clip
  `sync_actor_models` poses (`stance_move`, else `move`) are replayed per gameplay tick as `frame = tick % frames` (the pose it
  draws), so a render frame that spans ticks never skips a step (cap 4).
* **A foot event**: cull at 10 world units from the camera BEFORE any probe; `coll_trace` point from the foot + 0.15 to - 0.15; the
  hit plane's material indexes the table; sound at the hit point + 0.01 * normal; volume = `gain_q8` * min(1, 0.9 / d) (d to the camera;
  cyborg 128, others 255), pan = 128 + 127 * 0.75 * side / horizontal (listener frame), `d / 0.9` shrunk inside 0.9. Four live clips per
  sound; a fifth replaces the oldest only when that one started 200 ms or more ago, else it is dropped. Dreamcast cap: 6 footstep
  clips live. The live ring tracks each clip's estimated end (`sfx_duration_ms` of the tag's first permutation).
* `footstep_stats()` counts events, culled, no floor, silent, played, dropped, preempted (for a future verbose page).

### Vehicle foot sounds (2026-10-24, `footstep_vehicle`, boot pending)

OpenCE (CONFIRMED, source/): `units/vehicles.c create_slipping_effects :1820-1875` calls `material_effect_new(vehicle.material_effects, event 9 (10
with the mass point's `metallic` flag), ground_material_type, ...)` every tick for every slipping mass point (ground speed over 0.03), the effect
scale `PIN((speed - 0.03) * 4.545, 0, 1)`; no underwater override there (that is only `material_effect_new_from_point`, the biped foot).
`effects/material_effects.c material_effect_new :95-150` starts the row's effect AND, when the row has a sound, `unattached_impulse_sound_new(sound,
location, scale)`. The `vehicles\vehicle` foot tag has four sounds, all `sound\sfx\impulse\impacts\`: `dirt_skid` (events 9 and 10 on dirt 0
and sand 1; class vehicle collision; 24 permutations, 90 KB), `water_driving` (event 9 on snow 3 and ice 31; 20 permutations, 75 KB), `water_tires`
(event 9 on water 28; class slow particle impacts; 4 permutations, 28 KB) and `vehicle_impact` (event 10 on stone, wood and the metals; 10
permutations, 34 KB). `water_tires` and `dirt_skid`: minimum distance 2.0, maximum 8.0, gain modifier zero 0.0 and one 1.0 (the sound's gain rises
linearly with the effect scale, i.e. the wheel's slip speed), random gain 1.0 / 0.5. The class (`sound_classes.c`, row 15 `slow_particle_impacts`)
allows 4 per definition, 1 per object, 1000 ms preemption: a slipping wheel keeps a few clips alive at all times.

Port: `export_footsteps.py` appends the vehicle foot to `footsteps.bin` (header byte 13 `vehicle_foot`, a byte that was padding: an older file
reads as none; the table's rows 0 and 1 are events 9 and 10; the sound rows carry the gain at scale 0 and at scale 1 and the tag's minimum and
maximum distance in their old padding). It is NOT in `footsteps.json feet` (`export_matfx.py` appends the same foot to its own table). Only the
materials in `VEHICLE_MATERIALS` (water, 28) and only where that BSP's floors use one (the exporter's own 1 % / 4 sq wu rule, per BSP): the sounds
are the block `vehfoot`, every permutation, loaded in those BSPs only (b30a, c10 exterior a and b today; d20 has no water floor, so no block and no
vehicle foot). `footstep_vehicle` (called from `level.c matfx_frame_update` next to `matfx_vehicle`, for every slip event, not tied to VIDEO
PARTICLES) picks the permutation as the footsteps do, gain = the sound's gain at the event scale x the distance fade (`spatial_gains`, minimum 2.0),
nothing beyond 8 wu, at most 3 clips alive (the lead's cap), a 4th is dropped unless the oldest is 1000 ms old (then it is cut). A `vehfoot` block that
does not fit leaves the vehicle sounds off and the footsteps untouched. VERBOSE row `TYRE snd: block resident | no block  slip events  played
dropped  culled  silent`.

`dirt_skid` (events 9 and 10 on dirt 0 and sand 1, 90 336 B) is the block `vehdirt`, on c10 only (`VEHICLE_DIRT_MAPS`; the lead's yes), in the BSPs
whose floors use dirt or sand by the same rule: c10 exterior a and b (d20's exterior also has dirt floors but is left out, b30a's sand is 0.7 %, under the
rule). The two blocks are separate BSP sets, so `footstep_vehicle` plays a row only when its own block is resident (water 28: `vehfoot`; dirt, sand:
`vehdirt`), never a sound that is not loaded.

Why not `water_driving`: it is the snow and ice row (no map has such a floor, so it would be 75 KB of RAM that never plays). Sound RAM per BSP (`sfx_areas.json report.runtime`, with `vehfoot` in; the budget is 1 769 472 B on b30 and 1 835 008 B
on c10 and d20): slack b30a 468 840 B (1 300 632 used), b30b 895 652; c10 exterior a 999 272, b 1 027 296, interior a 977 188, b 1 051 184, c
1 020 884, d 1 009 452; d20 control 1 062 844, exterior 992 348, hangar 1 061 844, muster 1 033 164, start 1 030 620. With `dirt_skid` (90 336 B, every
permutation) in c10 exterior a and b the slack there is 908 936 B (exterior a, 926 072 used) and 936 960 B (exterior b, 898 048 used); every other BSP
is unchanged. Not ported: the per-tick retarget of the clip's volume and pan (`sfxmgr` has none: fixed when the
clip starts, like the footsteps), the per-object limit (no object), `vehicle_impact` (event 10 on the hard materials, not loaded).

### Departures (Dreamcast)

1. **Foot position**, not the `left foot` / `right foot` marker transform: 32 actors x 2 feet per tick is not worth the CPU. The
   actor's feet position (the player's floor point under the camera) is used; error at most about 0.12 wu, inside the 0.9 minimum
   distance, so volume and pan are the same. Both feet of a pair share one point.
2. **Player foot clock**: the first-person port animates no third person player. A counter driven by the cyborg antr's own foot frames
   reproduces the cadence (one frame per 30 Hz tick, independent of ground speed). The three armed weapon classes share one row.
3. **Material per plane** (a u8 per collision plane, dominant by floor-facing area) instead of per surface. Measured on the real
   maps: 0.2-1.5% of walkable planes mix materials (a10 14 of 811 on a10a, d40h 74 of 3186), mostly metal types with the same sound.
   Scenery, machine and vehicle floors (objcoll, devices) have no material: a step on them is silent.
4. **Under water**: OpenCE overrides the material with 28 when `scenario_location_underwater`; the port now has that test (`src/water.h`,
   `bsp/<name>.dcw`, 2026-10-24: b30a, c10 exterior a / b, d20 exterior; footstep.c `matfx_foot_material`), so a foot under a water fog plane sounds as
   water over any floor. Other maps have no .dcw and keep the floor's material (a30, d40 shallow water are BSP surfaces of type 28); swimming does not
   exist.
5. **AICA RAM**: 3 permutations per sound (OpenCE keeps ~6), only the materials listed above, actors play `run` only (the port keeps
   every actor in the stand seat), the player walk/run/shuffle/jump/land. Concrete limit: a 1856 KB pool; c40's full set is 690 KB,
   the capped one 176 KB.
6. **Volume and pan are fixed when the clip starts** (`sfxmgr` has no per-clip update), OpenCE retargets every tick. No obstruction,
   occlusion or underwater filter.
7. **Channel cap 6** live footsteps, and "4 per sound" tracked from estimated clip ends (first permutation's length), not from the
   mixer. `sfx_stop` of a clip whose estimate was too long can cut an unrelated clip that reused the channel (the one-shot round robin
   steps by 2 over 64 channels, so it takes ~27 starts to wrap).
8. **Preemption is simpler** (review, no Dreamcast constraint, only the live ring is tracked): `sound_find_like_channel`
   (`sound_manager.c` :2297) takes the FIRST live clip of the sound that started 200 ms ago or more AND whose source is not nearer to
   the listener than the newcomer by more than 1 square world unit; the port takes the oldest one and ignores the distance. A far
   old step can therefore be cut by a nearer new one in the port where OpenCE would drop the new one (and the reverse).
9. **Cull centre** (review): `material_effect_visible` (:58) measures from the biped's bounding sphere centre, the port from the foot
   (actors) or the floor under the camera (player): about half a unit, only visible at the 10 wu edge.
10. **Animation state lag** (review): OpenCE derives `moving` and `biped.state` from the unit animation state, which follows the
    throttle one tick later (`unit_update_animation` at the end of `biped_update`). The port reads the throttle at once, so a step
    starts, and the stopping scuff sounds, one 30 Hz tick (33 ms) earlier than OpenCE.
11. **No dialogue ducking** (review): `sound_manager_master_gain` (:1146) multiplies every sound that is not scripted dialogue by
    `nondialog_gain`, which falls to 0.7 (0.03 per tick) while a scripted line plays and recovers at 0.007 per tick (:3429). Only the
    ambient loops are ducked in the port (`ambient.c`); footsteps, vocals and weapons keep full volume while a campaign line plays.
    No platform constraint: `sfx_play` has no per-clip update, but a volume factor at start would do; left as an open item.

### Not modelled, unknown or open

* **Turn shuffle** (the `turn_left/right` animation states raise the shuffle at frame 0) is not modelled for the player or actors.
  Whether the first-person player biped enters the turn states when the camera turns on the spot was not traced (unverified).
* **Sliding** (event 2): the cyborg's table is empty outside water; not wired.
* **AI turn, jump and landing** events: the actors have no turn/jump/land states in the port. **Flood** feet (one `mud\walk` sound
  for every material) wait for flood spawns (M14-16). **Hunter** feet are exported when a map with AI has a hunter bipd.
* **A flat jump never lands**: the port jumps at -1.4 wu/s, below OpenCE's own soft landing threshold 1.5, so the land sound only
  fires after a ledge fall. OpenCE's jump is about 2.1 wu/s. Raising it is a gameplay change and was **not** made; it needs the user's call.
* Floor planes whose surfaces are all NONE (a10 98% (the space BSP), a30 67%, a50 93%, d20 91%, d40 65% of the walkable area by size,
  mostly terrain and boundary geometry) are silent, as in OpenCE. The census only guarantees that the kept materials cover the floors that have one;
  confirm by ear that real walkable ground is not NONE.
* The unused footstep sounds stay in `sfx_common.bin` (disc size only, not residency): `play_tags.json` cannot exclude a tag that
  no block carries without failing the builder's "sounds would vanish" check, so no `play_tags.json` is written.
* Re-run `convert_collision.py` and `convert_anims.py` for a map (`build_map.py --only collision,anims,footsteps,sfx`; a10:
  `build_map.py --map a10 --only collision,anims,footsteps,sfx`) before the first dev image with footsteps.

## Vocals (`src/aivox.c`, `tools/assets/aivox.py`)

Steps 7 (data) and 8 (runtime) of the audio plan: the pain, death, scream, sighted and idle speech of the AI units, played from
resident AICA clips. a10 and a30 (the two maps with AI, docs/archive/campaign/MAPS.md; a30 since F4, "Dialogue and music on a30" below); the Alpha maps have no `aivox.bin` and the runtime is
silent without it (`aivox_load` fails, every call is a no-op). Step 9 (sounds the animations play: creature growls, flood, carrier,
infection forms) is **not implemented** (it needs an `antr` sound event in the DCN2 rows and persistent actor animators, and flood
cannot spawn, `gameplay_spawn` takes kinds up to `GP_HUNTER`). Host tests: `tests/aivox_test.c` (the runtime, sfx seam faked),
`tests/test_aivox.py` (exporter, split, index integration, the C test fed with a table the exporter wrote), the voice events in
`tests/gameplay_test.c`. `aivox.c`, `gameplay.c` and `level.c` compile for the SH4 (`sh-elf-gcc -O2 -Wall -Wextra`) without warnings.
Not in an image, not booted, not heard.

### Data (`aivox.py`, build step `aivox`, after `campaign-runtime` and `cinematics` (it needs `runtime_audit.json` and `cinematics.bin`), before `sfx`)

1. **Class 19 leaves `dialog.bin`.** `convert_audio.py category(name, sound_class)`: sound class 19 ("unit dialog", OpenCE
   `sound/sound_classes.c:165`) goes to its own `aivox.bin` pak (11025 Hz, PC only), scripted dialogue (classes 44, 46, 47) stays in
   `dialog.bin`. a10 had converted all 844 class 19 tags (4465 permutations, 30.1 MB) into `dialog.bin`, where nothing ever played
   them. `split_dialog()` moved them out of the existing files without re-encoding: `dialog.bin` 33.8 to 3.7 MB, `dialogue_index.bin`
   (rebuilt by `build_dialogue.py` in the same call) 114 KB to 7 KB (265 clips). The tool refuses to move anything unless it has the
   scripted-sound proof below; a sound a script plays stays in `dialog.bin` as well.
2. **Proof that no scripted line uses a class 19 sound (a10).** The campaign compiler emits every dialogue line a script, an AI
   conversation (variant 1, the only one it compiles) or `sound_impulse_start` plays as a `CAMP_DIALOGUE` event; the cinematics
   builder lists the cutscene sounds. `runtime_audit.json` holds 49 sound tags and 7 music tags and, with the sounds, music and effects
   of `cinematics.bin`, 162 scripted references in total: none is class 19 (`python tools/assets/aivox.py --audit`; the 844 class 19 tags are all under
   `sound\dialog\<character>\...`, the 190 class 44 tags there are the scripted lines). `build_a10.audio_dependencies` fails the build
   (message names `aivox.py --audit`) if a campaign sound is neither streamed nor an effect, so a later script that does play a class 19
   sound cannot ship silently. The scenario's own `references` block (every tag the scenario names, the units among them) reaches 711
   class 19 tags through the unit's dialogue variants: that is the actor-variant to unit to `udlg` link, not a use.
3. **What is exported** (`aivox_plan.json`, a LEAN plan; only vocalizations the port can raise): idle 0/1, pain 6/7/8, scream 10/11 and
   hurt-by-grenade 39, death 14/15/18/19, friend died 96 and friend killed by player 101 (optional, see "Friend died" below), new enemy 108, recent-combat enemy 109, old enemy 110. Versions per sound: the shortest 1 or
   2 (pain minor, death violent, 108, 110: 2). `resolve_slot()` bakes `dialogue_vocalization_lookup`
   (`units/dialogue_definitions.c:830`, embedded as `LOOKUP`, a test compares it with the OpenCE file) so the runtime never walks the
   table; a voice that lacks pain major plays pain minor, and the self references (93, 94, 95, 108, 109) end the walk instead of
   looping as the OpenCE `do/while` would. Not exported, because nothing can raise them yet: 111 unexpected enemy (needs the surprise
   distance, shooting and flank state of an actor's panic block), 115 grenade throw, 178 berserk, 179 melee, 182 leap, 9/16/17 (falling, burning), flee, search, post combat. The marines' sargeant (100) and `sarge2` (101) are scripted variants
   (`unit_dialogue_determine_variant` :402 skips variants of 100 and up).
4. **Voices.** actor variant (`actv` in the scenario's actor palette) to `bipd` to its `dialogue_variants` to `udlg`
   (`unit_find_dialogue_variant` :1120). a10: grunt, elite, crewman and four marine voices (aussie, bisenti, fitzgerald, mendoza; the
   marine tags share them as variant 0). Residency follows `convert_campaign.py`: the actor types of each encounter's spawned squad
   locations, in the encounter's `precomputed bsp index` (checked equal to `runtime_audit.json` spawn counts per BSP and unit). Marines:
   2 of the 4 voices per BSP, rotating over the BSP order so each voice is heard somewhere. Each voice is one block of the sfx 'play'
   group (`v_<name>`, BSP area mask from the exporter's list), loaded by `sfx_preload_block` in one sequential read. a10 result: 7
   voices, 84 slots, 11 actor variants, 411 KB of clips (`aivox/clips.dat`, PC only). Resident per BSP: a10a 172 KB, a10b 279, a10c
   283, a10d 311 (the worst), a10e 260, a10f 155, a10g 283. With footsteps and ambience the `sfx_areas.py` gate reports at most 595 KB
   (a10b) against the 1728 KB budget. The export fails above `bank_cap_kb` (416) per BSP.
5. **Files.** `assets_build/a10/aivox/clips.dat` and `sfx/play_blocks_aivox.json` (PC only; `sfx_areas.py` now reads every
   `play_blocks_<exporter>.json` / `play_tags_<exporter>.json` next to the plain ones, so the footsteps, ambient and vocal exporters
   each own a file and never overwrite each other), `sfx/aivox.bin` (DCAV, staged with the other `sfx/*.bin`). DCAV layout is in the
   docstring of `aivox.py`: 20 byte header, 24 byte voices, 8 byte slots {snd tag, `sound_timer` ticks, vocalization, exact flag}, 12
   byte variants {actv tag, voice or marine pool, idle bounds in 0.1 s from the actor definition's `noncombat idle speech time` and
   `combat idle speech time`}. 84 slots, 11 variants: 992 bytes. The per-BSP voice list is the sfx index's block `area_mask`, not repeated
   in DCAV. `build_a10.py` reports `vocal_kb_per_bsp` in `disc_report/a10_index.json` (PC only).

### Runtime (`aivox.c`, hooks in `gameplay.c` and `level.c`)

State is value only (`aivox_t`, under 10 KB, not part of the `gameplay_t` snapshot: a restored checkpoint restarts the unit timers).
Events from `gameplay.c` reach `combat_event` -> `voice_event` -> `aivox_hurt/_die/_scream/_sighted`, which queue (48 entries); the next
`aivox_update` (once per frame in the campaign branch, driven by `gameplay.tick`, at most 4 ticks per call) runs them, then, per 30 Hz
tick and per actor, `unit_dialogue_update` and the idle chatter.

| Port | OpenCE | What is the same |
| --- | --- | --- |
| `aivox_test_speech` | `units/unit_dialogue.c unit_test_speech` :229 | the override table (:195: pain and talk override idle, communicate and shout override pain, scripted and involuntary override shout, exclaim and scream override involuntary), queue times (:210: talk 1.5 s, communicate 3, shout 4, scripted forever, involuntary/exclaim/scream/death 3, idle and pain 0), a dead unit speaks only at death priority, a pain/involuntary/death line may cut one whose sound ended (:296) |
| `speak` | `unit_speak` :607 | current/queued items, `sound_timer` = the sound's longest permutation in ticks (:351, baked per slot), `post_delay` = pause time, a dead unit only speaks death |
| `dialogue_tick` | `unit_dialogue_update` :975 | the minor pain timer counts down twice per tick and the major one never (kept quirk), the decay timer (22 ticks), pre delay, sound timer, post delay, back to none, the queued item starts when the current one is over |
| `run_hurt`, `run_die` | `unit_make_damage_sound` :733 | pain major at recent body damage >= 0.6 (involuntary, once: major timer 60), pain minor/shield needs the minor timer 0, fewer than 3 minor sounds, and when already speaking a 40 % roll; pause 7 |
| `run_scream` | `unit_scream` :895, called from `ai/action_flee.c:707/712` | hurt-by-grenade (39) or scream pain (11) at 50 %, only when the voice owns the slot (no fallback, :640), scream priority |
| `run_sighted` | `ai_communication_event` :5770, usage table :1180, `actor_stimulus_prop_sighted` `actor_stimulus.c:1041` | usage 108/109 (sighted_enemy) and 110 (found_enemy), exact slot required (usage lookup flag clear), required enemy status, weight = speech weight x player rating x usage weight x repeat rating, weighted pick, per-usage per-team repeat delay (10 s / 25 s from the end of the line minus 45 ticks, +30 ticks when the player rating is low), team shout/talk/chatter clocks and `communication_timer_tolerances` (:1030), `ai_communication_update_speech_timers` :3122 right after the line is spoken |
| `idle_tick` | `actor_communication_update` :3033, `actor_reset_idle_vocalization_timer` :2637 | timer in the actor definition's idle speech bounds (+ the line playing), vocalization 0 or 1 by combat state, idle priority, no queue; bounds 0/0 never speak (a10: marines, crewmen, the captain) |
| `aivox_player_rating` | `ai_communication_get_player_rating` :2834 | 30 wu absolute range (0 beyond), 2.0 inside 3 wu, 1 + (15 - d)/12 to 15 wu, +0.5 clear line of sight (`world_trace` through `aivox_world_t`), +0.7 - ... facing term inside 45 degrees |

`gameplay.c` raises three new events (`gameplay.h`): `GP_EVENT_ACTOR_HURT` (every surviving damage that is not silent, with the actor's
recent body damage and the hit's share; this is `unit_make_damage_sound`'s alive branch), `GP_EVENT_ACTOR_SIGHTED` (`track_sight`: the
tick an actor starts perceiving an enemy, `GP_SIGHT_FIRST` the first ever, `GP_SIGHT_AGAIN` after `GP_SIGHT_LOST_TICKS` = 180 ticks
out of sight; two small fields on the actor remember it) and `GP_EVENT_ACTOR_SCREAM` (every tick a projectile is attached to a
living actor). The death needs no new event: `GP_EVENT_ACTOR_DEAD` already has the death record on the actor (`death_kind`,
`death_part`, `death_flags`), and `voice_event` reads it. Scripted kills (`GP_HIT_SCRIPTED`) and silent damage make no sound.

`level.c`: `aivox_load` + `aivox_prepare` after the weapon, HUD and dialogue preloads and before footsteps and ambience (it reads the
CD only there; entries stay pinned until the next `sfx_enter_area`), `voice_frame` after `campaign_voice_poll` (scripted gate:
`voice_started || voice_read != voice_write || dialogue_busy()` = `sound_scripted_dialog_is_playing`, `ai_communication.c:6269`: usages
below the yell priority, which includes every sighted line, are dropped while a campaign line plays; pain, death and scream are not
(`unit_make_damage_sound` never checks it)), `aivox_silence` in `resident_pause`, `aivox_shutdown` before `sfx_shutdown`.

Playback: `object_impulse_sound_new` at the head (:1040) becomes `sfx_play(tag, volume, pan)` at the start. The clips are mono, so
OpenCE plays them on a 3D channel (`update_channels` :3474 `_sound_channel_3d_bit`; `aivox.py` exports mono only): DirectSound inverse
distance with the `unit_dialog` class distances 3 and 20 wu (`sound_classes.c:165`; the a10 `snd!` tags carry 0/0, so they inherit
them), i.e. volume = 255 x `min(1, 3 / d)` and the sound is cut past 20 wu (`source_audible` :3263-3316; a unit more than 20 wu away does not
play but its speech state runs). Pan = `dsound_sdl.c` spatialize: side over `sqrt(side^2 + ahead^2)` in the listener frame (right and
forward axes), times d / 3 inside 3 wu, times 0.75, 128 + 127 x that. (Review fix: the first version used the linear
`1 - (d - 3) / 17` ramp of the 2D stereo path :3597, which is 0.59 at 10 wu where OpenCE has 0.30, and `128 + 90 x side`.) A unit's new
line takes over the channel of its earlier speech sound (`sound_find_channel` :2240 for a speech class sound with a source, then
`sound_stop` on the old one :3719), so the port calls `sfx_stop` on the unit's own clip while it still plays (death over pain cuts the
pain). At most `AIVOX_MAX_LIVE` = 3 voices; a new line takes the voice of a
lower priority line (so death and scream always find one, an idle remark never does) and calls `sfx_stop` only on a channel whose clip
has not ended yet (the KOS round robin reuses channels). The per-tag no-repeat mask of `sfx_play` (Sound core) keeps a two-version
sound from repeating.

### Where the research and the code disagree (the code wins)

* "Not visible >= 3 s" is 180 ticks = **6 s** (30 Hz).
* The team clocks do not refuse a shout: `ai_communication.c:6173` compares a delay it has not stored yet, so every priority with a
  positive minimum tolerance (3 to 6, which includes shout 5) is re-enabled; the remaining time only delays the speech
  (`candidate_delay` added to the play delay). Ported as written, with the comment.
* At the first sighting 108 (never had a target) and 109 (no target visible for 180 ticks or ever) are both eligible, so the pick is
  random by weight; 109 is not "recently in combat". 110 is `found_enemy`, raised for a re-sight.
* The research planned a player rating of "30 wu, no fov/LOS"; the rating is ported in full (it is cheap) with the line of sight
  optional.
* `gameplay.c` already carries the death record (kind, part, flags): no death cause field was added.
* No per-BSP voice mask in DCAV: the sfx index block's `area_mask` is the single source. No `sfx_play_voice`: `sfx_play` already
  returns the channel and has the no-repeat mask.

### Departures (Dreamcast constraint, smallest adaptation, what stays different)

* **Residency: 2 of the 4 marine voices per BSP, shortest versions, a LEAN slot list.** AICA RAM: a whole voice is 0.3 to 4 MB
  (grunt 3.9, each marine 2.9 to 4.0), the pool after weapons, footsteps and ambience is far smaller. Different: a marine has one of
  2 voices, a sound has 1 to 2 versions (OpenCE up to 24), slots that nothing raises are absent. Marines pick their voice by actor id
  (a stable pick among the resident ones), OpenCE by a global counter at creation (`unit_dialogue_determine_variant`).
* **Fixed volume and pan** from the start of the line (one-shots have no per-clip update in `sfxmgr`; OpenCE follows the head every
  tick). A fast mover pans wrong for a second or two. No occlusion, obstruction or underwater filter.
* **3 live voices** (OpenCE 4 per sound definition, 1 per object). 64 channels, about 27 one-shot slots on the KOS round robin shared
  with weapons, footsteps and ambience.
* Same as OpenCE, worth knowing: idle, pain, death and scream speech has no player rating gate (only the sound's distance fade); the
  rating gates the `ai_communication_event` lines (sighted), as ported.
* **Proxies for facts the port does not track**: `combat_status >= definite` (death quiet or violent) = the actor saw an enemy in the
  last 2 s (`last_seen > 0`); `instantaneous_acceleration >= 2` (death flying) = an explosion kill or `GP_HITF_INSTANT` (`weapons.bin`
  carries no damage flags yet); `killed_instantly` (death instant) = a bullet kill in the head band (`gameplay.c` heads are a height
  band, not a collision region); sighted FIRST/AGAIN stand for new and known prop (the port has no prop memory); falling and burning
  deaths and pain are never produced.
* **Attached projectile scream**: OpenCE screams while the actor flees from it (`action_flee.c:707`), the port has no flee, so it
  screams every tick it is attached; the speech rules drop the repeats.
* **Not ported**: `ai_handle_unit_effect` (the death scream that alerts neighbours), replies and conversations between units
  (`ai_communication_notify`), the other 24 death rows (killed by sentinel / flood / covenant ..., vocalizations 49-75, 97-105), `ai_dialogue_triggers` (the script op is not
  compiled), the sargeant and `sarge2` voices, permutation gain (`sfx_play` takes none; the a10 vocal permutations are 1.0), and every
  usage other than the three sighted ones. Idle chatter runs for every non-braindead actor in the 32 nearest the player, as
  `actor_communication_update` does for every active actor.
* The sound is not a 3D object sound that follows the unit; a unit that dies keeps its death line only as long as the slot lives.
* **Review additions (OpenCE behaviour the port does not have, none forced by the Dreamcast; each is a port approximation)**:
  * *Enemy status of the usages.* For an actor in an encounter (every a10 AI spawn) `ai_communication_event` reads the status from the
    ENCOUNTER, not the actor (`ai_communication.c` :6074-6096): 109 and 110 (status 2, "lost") need `encounter->enemy_visible_timer`
    NONE or >= 180 ticks AND `encounter->enemy_alive`; only status 0 (108, "never") is the actor's own `any_target_ever`. The port
    uses the actor's own unseen counter for status 2, so a squad mate who sees the player right after another one raised 108 can still
    raise 109/110 where OpenCE's encounter timer would refuse. The note above about 108 and 109 both being eligible at a first
    sighting was read from the no-encounter branch (:6054-6068) and holds only for an actor without an encounter.
  * *No PVS test in the player rating.* `ai_communication_get_player_rating` (:2898-2902) skips the player (rating 0, no
    line) when the two units' clusters are not in each other's PVS; the port has the ray (`aivox_world_t`, +0.5 when clear) but no PVS,
    so a sighting shout through a wall within 30 wu still plays, without the clear-sight bonus. The ray in OpenCE sees the structure
    only (:2922); `world_trace` also sees placed objects.
  * *Idle chatter gate and combat flag.* OpenCE speaks idle only for an actor whose mode is alert or combat and that is not dormant
    (`actor_communication_update` :3040, `actors.c` :4227 `!actor->meta.dormant`); the port uses "not braindead" and every occupied
    actor. `in_combat` is `mode == combat && combat_status > artificial_combat_status` (`actors.c` :907); the port uses "has a
    target and saw it" (`last_seen > 0`). Both choose between the vocalization 0 and 1 and the 2 idle time bounds.
  * *Animation weight.* A possibility whose `unit_test_animation_impulse` passes weighs x2 (:6924); the port has no speech animations,
    so every weight is x1. The usages raised here (108 and 109 in one event) share the animation type, so the relative pick is unchanged.
  * *Ducking.* Not ducked while a scripted line plays (Footsteps departure 11).

### Not verified by ear or on hardware (needs the dev image)

Whether the lines are audible at the right moments (first contact shout, pain on hits, death), how often grunts chatter, whether the
two-version pools repeat too much, clip quality at 11025 Hz, whether 3 live voices are enough in a firefight, how the load time of the
voice blocks feels (seven blocks, one read each). The OpenCE rules are covered by the host tests; the mix is not.

## "Not a loop" looping sounds (2026-10-19)

An `lsnd` with flag bit 1 (the tag editor's "not a loop"; OpenCE `_looping_sound_fake_impulse_sound_bit`, `sound/sound_definitions.h:51`) plays
its start sound and then its loop sound **once**: `sound/sound_manager.c:3056` ends the track (`_sound_stop_track`) when the permutations run out
instead of picking the next one. The port looped every looping sound, so the a10 cryo exit foley (`a10_cryoexit_foley`, 5.9 s), the combat
stinger `a10_02` (`cstrng1`) and the cutscene foley and music (`x10_*`, `x20_*`, `x30_*`) repeated until the next zone change, and a
checkpoint reload started them again from `campaign_music`.

Fix: `convert_audio.py` writes the lsnd `flags` into the manifest; `build_dialogue.py` stores bit 1 in the DCDL loop record's `reserved`
(`once`); `dialogue.c` ends the music track after the loop sound has played and `dialogue_music_take_finished` tells `level.c`, which
clears `campaign_music` so a checkpoint or zone change does not start it again. 18 of the 24 streamed looping sounds are "once".
Not changed: sfx-pak looping sounds (`ambient.c`, the Alpha maps have no streamed music).

## Device controls (2026-10-19)

`control_toggle` itself plays only the tag's `on` / `off` / `deny` effects (`device_effect_new`); a30's `holo control` names none. Its device `open` and `close` references are `effect\sound\impulse\panel\activate_panel`,
which `devices.c device_update` (:507-527) plays as the positive / negative start effect when the control's position starts to move, so OpenCE clicks when the bridge control is used and the port is SILENT (device
effects are doors F3; no `effe` player exists yet). The control's two looping sounds (`b30computer_no_detail`, `b30computer_detail`, `lsnd` attachments) and the bridge machine's effects are not played either:
the machine and control side of the attachment player that "Vehicle sound" built for vehicles only (a vehicle's `lsnd` plays since 2026-10-19; a device's is still missing: it needs the device's function state and a marker position). See [docs/archive/campaign/CAMPAIGN_RUNTIME.md](../campaign/CAMPAIGN_RUNTIME.md) "Controls (F1)".


## Marines boarding (work item E, 2026-10-19)

No sound was added. A marine that walks to a vehicle seat makes the sounds every walking actor makes (`actor_footsteps` in `level.c`), and the unit that takes the seat is silent. OpenCE has communication types for it
(`ai/ai_communication.c` names `vehicle_entry`, `vehicle_exit`, `vehicle_woohoo`, `vehicle_scared`, `vehicle_falling`, :152-160): the marines call out when they get in, and the port's `aivox.c` has no vehicle event, so
nothing is said (not traced further: which marine variants carry those lines in a30's dialogue, and when `ai_communication` triggers `vehicle_entry`, is open). The scripted lines of the extraction (`sound_impulse_start`
in `mission_extraction_*`) are unchanged. Details: [docs/archive/feature/VEHICLES.md](../feature/VEHICLES.md) "Marines boarding".


## Dialogue and music on a30 (vehicles spec follow-up F4, 2026-10-19)

**Coded and host tested, not in an image, not booted, not heard.** a30 now streams its scripted dialogue and music through the same `dialogue.c` path as a10 and has unit vocals. Before, `map_has_dialogue` was a10 only
(`src/map.c`), a30 had no `dialogue_index.bin`, every scripted line was dropped by the voice queue (duration 0), music never started and `aivox.py` listed a30 in `NO_VOCALS_YET`. Not changed: a30 still has no in-engine
cinematics (`map_has_cinematics`, F3: the `cutscene_*` scripts run on the script camera and play their sounds through the dialogue path).

### Data

* `build_map.py` (`DIALOGUE_MAPS = {"a30"}`): the `audio` step converts every category (the Alpha maps stay `--categories sfx`), then `stitch-music` and `dialogue` follow it, then `aivox` (before `footsteps`, `ambient`, `sfx`).
  `python tools/assets/build_map.py --map a30 --only audio,stitch-music,dialogue,aivox,sfx` rebuilds it. `tools/audio/stitch_music.py` takes `--map` now (a10 stays the default).
* **Music is stitched.** The a30 tags hold ~1.3 s Xbox chunks like a10's: `sound\music\spooky1\loops` is 179 permutations, 9 real versions (`actual permutation count`) of 17-22 chunks each, reached through
  `next permutation index` (OpenCE `sound/sound_manager.c` `update_channel_for_looping_sound` :3003-3070 plays the chain, then picks the next version at random; `halomap.version_chain`). The stream index holds one entry per
  permutation and the runtime picks a random entry per tag, so unstitched it would play a random 1.3 s chunk and restart (and `build_dialogue.py` refuses a tag with more than 32 entries, which is how this showed). `stitch_music.py`
  re-encodes each version's chain as one stream (28 sound tags, 3 to 42 s per stream; the unit test pins that every music and cutscene entry is `stitched` and at most 32 per tag). a10 has the same chains and always went through this step.
* **Disc size.** a30's old conversion (22050 Hz, class 19 in `dialog.bin`) was 70.8 MB dialog + 15.9 MB music + 4.6 MB cutscene (97 MB staged audio, vehicles spec adaptation 11 and the Disc row). The new `convert_audio.py`
  run puts the unit dialog (class 19, OpenCE `sound/sound_classes.c`) in the PC-only `aivox.bin` (32.5 MB, never staged) and dialogue at 11025 Hz (the existing Dreamcast departure, docs/archive/campaign/MAPS.md 7): `dialog.bin` 2.9 MB,
  `music.bin` 15.9 MB (22050 Hz, as a10), `cutscene.bin` 4.6 MB, `dialogue_index.bin` 5 KB (187 clips, 16 music loops, DCDL v3): **22.3 MB staged** (the whole a30 folder is 55.9 MB). The dev image grows by about that much
  (the CDI uses 2352 byte sectors, so roughly 25.6 MB: 741 to about 767 MB; my arithmetic, the image was not rebuilt). Disc 1 (a10 103 MB, a30 56 MB, a50, b30, b40 about 175 MB with their sound effects only) stays well
  below one CD-R; a50 would add its own audio the same way when it becomes a compiled campaign. Staging (`build_map.stage_map`) copies `audio/{dialogue_index,music,dialog,cutscene}.bin` when the index exists; the manifest and
  `aivox.bin` stay on the PC.
* The old a30 conversion's `sfx.bin` and `music.bin` are byte identical to the new ones (compared before the swap), so the other a30 exports (ambient, footsteps, vehicle audio) stayed valid; `audio_manifest.json` gained the
  lsnd `flags` (the "not a loop" bit, section above). `a30.dccp` is unchanged (its dialogue durations come from `source_sound_duration_ms`, the same in both manifests).
* **Coverage proof.** `runtime_audit.json` lists 110 scripted sound tags and 15 music tags: 109 sounds are streamed, 1 is a sound effect (`sfx_duration_ms` fallback), all 15 music tags are loops of the index, none is class 19.
  `tests/test_a30_audio.py` runs `build_a10.audio_dependencies` on the staged a30 and fails if one is missing.
* **Runtime validation.** The real a30 index was loaded through the real `dialogue_init` validator and every one of its 16 music loops started on a host fake of the KOS stream layer (a scratch harness, not a repo test:
  `dialogue_init`, `dialogue_music_start`, one `dialogue_poll`, 132 clips with a duration). This proves the file format and bounds, not the console.
* **Sound RAM.** `sfx_areas.CAMPAIGN_MAPS` and `ambient_bank.CAMPAIGN_MAPS` are {a10, a30}: a30 reserves the two stream buffers (`dialogue_aica_reserved_bytes`, 64 KB), so its runtime budget is 1728 KB like a10's (it was 1792 KB).

### Unit vocals (`aivox.py`)

`NO_VOCALS_YET` is empty. a30's vocals are built with the shared plan (`aivox_plan.json`) except `maps.a30.bank_cap_kb` 500 (default 416): 9 voices (grunt, jackal, elite, crewman, sargeant, four marines; marines 2 of 4 per BSP),
111 slots, 10 actor variants, 537 KB of clips. Resident vocals per BSP: a30_a 341 KB, a30_b 482 KB (the a10 cap of 416 KB failed a30_b: v_aussie 50, v_mendoza 78, v_sargeant 68, v_grunt 112, v_jackal 58, v_elite 43,
v_fitzgerald 51, v_crewman 23). The `sfx_areas.py` gate (footsteps + ambience + vehicles + vocals) reads a30_a 1016 KB and a30_b 1000 KB of 1728 KB. The gate does not know the weapons (`play_tags.json` declares no resident tags on
a30); with the 471 KB worst weapon set of the ambient measurement and the 66 KB HUD tags the worst case is 1553 KB, 175 KB under the budget (an estimate, not measured on a30: its own weapon set counts about 206 KB in
`weapons.json`). Load order protects the vocals: weapons, HUD, dialogue fallbacks, vocals, footsteps, ambience, vehicles; the vehicle blocks fail first (a block that does not fit fails whole and is silent).
No code changed in `aivox.c` / `gameplay.c`: both are map independent (the DCAV table names actor variant tags). What the voices are: unchanged from "Vocals" above.

### OpenCE citations used for the stream behaviour (all already implemented for a10; nothing new was invented for a30)

| What | Source (<OpenCE checkout>/source) | Established |
|---|---|---|
| Scripted line | `sound/game_sound.c` `scripted_sound_new`, `hs/hs.c` `scripted_sound_new_evaluate`; this file, "Source behavior" | the script waits the tag's `longest_permutation_length`; the port plays the line on the voice channel |
| Music loop | `sound/sound_manager.c` :3003-3070, :3037; this file, "Not a loop" | chain then a random version; lsnd flag 2 plays once (a30: `a30_06` and the eight cutscene foley / music loops) |
| Alternate loop | `sound/game_sound.c` :688, `sound_manager.c` :2711 | `sound_looping_set_alternate` (a30 `battle1\alt_loops`, `spooky1\alt_loops`) |
| Class 19 | `sound/sound_classes.c` :165 | unit dialog is not scripted dialogue and never streamed |

### Departures and what stays different

1. **Dialogue 11025 Hz, one stream per version** (disc capacity, docs/archive/campaign/MAPS.md 7); the music keeps 22050 Hz. A version is one stitched stream, as for a10: the AICA stream cannot chain chunks.
2. **Two stream channels** (voice, music): OpenCE crossfades music and mixes any number of sounds; a music change is a cut (`dialogue_music_set_alternate`, a10 behaviour).
3. **Vocals: lean slots, 2 of 4 marine voices per BSP, 1 to 2 versions per sound** (the Vocals departures above), and a larger bank cap (500 KB) than a10's 416 KB for a30_b.
4. **Cutscenes are not in the engine** (F3): the cutscene music and foley that `cutscene_intro` and `mission_extraction_*_skip` start play under the script camera where the scripts call them. `cutscene_bridge` is skipped
   (its `a30_bridge_music` is in the index but nothing starts it). Since C3 (2026-10-22) `cutscene_bridge` is a baked scene and a30's cutscene audio is audited: "In-level cutscenes: a30" below.

### Not verified (needs the dev image and the user's ears)

* Whether the stitched streams loop without a click, how 22050 Hz music mixes with 11025 Hz dialogue, the load time of a pak open per sound (`start_channel` opens the pak for every stream).
* Which music plays where on a30 (the seven `music_a30_0N` scripts decide; only the host compiler tests cover the events), whether any cutscene line overlaps another, the balance against the effects.
* Vocals: whether the lines are audible at the right moments, the a30_b voice load time, the true resident total (weapons + HUD + vocals + footsteps + ambience + vehicles) against the 1728 KB pool.
* `level.c` was not recompiled for the SH4 (the only change is two comments); `map.c` changes one expression.

## CE fidelity plan, phase A (2026-10-21, coded, host tested, SH4 compiled, dev image NOT built, not heard)

Plan: [plans/CE_FIDELITY_PLAN.md](../graphics/CE_FIDELITY_PLAN.md) items 9 and 10.

**Silent guns (item 10).** Cause, read in the built reports: `sfx_areas.py` packed a sound only when the per-BSP walk reached its tag (placed objects inside a chunk box, encounter squads' `actor type`). The a30 / b30 needler, the c10 / d20 rocket launcher and the d20 shotgun and flamethrower were reached by nothing, so their clips were `unassigned`, in no pak, and `sfx_preload` / `sfx_play` found nothing. Fix: every `weap` tag of the map is a root of the common group (OpenCE plays every weapon, projectile and impact sound it reaches: `weapons.c weapon_trigger_fire`, `projectiles.c projectile_effect_new`); the build now fails when a sound weapons.json names is packed in no group. Residency stays the runtime's explicit preload list, so this costs disc, not sound RAM. All ten maps' sfx rebuilt: no weapon sound left unassigned (c20's `shield fx` clips are not weapon tags).
Runtime preload (`level.c`, the sound preload loop): the actors' own weapons (`wpn_variant_t.ai_trigger`), every projectile's detonation and detonation-started sounds, every material response's bounce / detonation sounds, and the grenades' explosion, throw and pickup sounds are pinned at level load (gameplay emits them as `GP_EVENT_SOUND`; `sfx_play` plays resident clips only, so they were silent). An actor's shot plays its variant's own trigger sound first (the hunter's fuel rod used to fall back to the pistol). Not done: the plasma charging effect and the needler super-combine detonation are not exported yet (`export_weapons.py` takes `effect` / `detonation started` only). Sound RAM: the extra pins are not counted by the `sfx_areas.py` budget gate (it counts play blocks and `resident` tags): check VERBOSE on a30 / b30.

**Warthog crash and suspension (item 9).** OpenCE `units/vehicles.c`: `update_suspension` :1729 plays the vehi `suspension sound` when a suspension rises more than 0.3 in a tick (scale `PIN((shift - 0.3) / 0.6)`), and only when it did not, `create_crashing_effects` :1744 plays the `crash sound` when the velocity changed by more than 0.02 wu/tick with a mass point in contact (scale `PIN((|dv| - 0.02) x 45.45)`), both through `object_impulse_sound_new`. a30 / b30 Warthog and Banshee: tags 1407 `warthog_suspension` and 1408 `jeep_hit_solid` (read from the tags, `vehicle_audio_report.json` `shots`); the a50 turret and the b30 Ghost carry the same pair. Port: `vehicle.c` keeps both tests (the coast branch too) and queues cosmetic events (`vehicle_pop_sound_event`, never checkpointed); `vehsfx.bin` DCVF version 2 adds a shot table (two rows per type: tag, base gain, zero / one gain, min / max distance; version 1 files still load); `vehsound.c` pins the tags at load and `vehsound_play_shot` plays them with the loops' gain and pan law at the vehicle's bounding centre. Departures: the contact test reads the port's `ground` flag for OpenCE's mass point flag bit 1 (its name is not recovered: HYPOTHESIS); the `vehicle hit environment` damage of the same function is not applied (no vehicle damage yet, plan phase G); no skid or slip sounds (plan D2). Host: `tests/vehicle_test.c test_sound_events` (a parked Warthog is silent, a 1.9 wu drop gives 2 suspension + 1 crash events), `tests/test_vehicle_audio.py` (v2 round trip, v1 still reads). Rebuilt: a30, a50, b30 `vehicle-audio,sfx`.

## Two looping sounds at once (cutscene music under its foley, 2026-10-21; pooled in four streams 2026-10-22)

User report: in every cutscene the music drops. Cause: a cutscene starts its foley as a second looping sound while its music plays
(x10: `x10_music01` at 0, `x10_foley1` at 2176; x30: `x30_music` at 249, `x30_foley2` at 645, ...), and `dialogue.c` had ONE music stream:
every `sound_looping_start` replaced the playing one. OpenCE (`sound/game_sound.c`) keeps every looping sound independent until its own
`sound_looping_stop`. Then: three KOS streams (voice, two looping slots); since 2026-10-22 four pooled streams (below); a start takes the slot already playing that tag, else a free one,
else the oldest (now: the lowest priority sound it outranks); `dialogue_music_stop_tag` (cutscene MUSIC_STOP, gameplay `sound_looping_stop`) ends only that sound, with its tail.
`snd_stream_init_ex` is called with 1 channel PER STREAM (it was 2: each stream held a stereo AICA buffer and a second voice that the mono
playback never used), so three mono streams took 48 KB, inside the 64 KB the sfx build budgets (`sfx_areas.DIALOGUE_STREAMS`): no map's
preload lists change. Not mixed: an lsnd's second and later tracks.

**Level music under a10 x20 / x30 (2026-10-22).** User report: the level music does not stop when the cutscene music starts. Not an eviction: both sounds had a slot. OpenCE: `game_sound.c scripted_looping_sound_start` :758 stops other music only for an lsnd with `_looping_sound_stops_music_bit` (`sound_definitions.h:53`, via `scripted_music_stop_all` :1311) and no a10 lsnd carries it; `cutscene/` has no sound code, `cinematic_start` stops nothing, and `hs_runtime.c` keeps running every thread during a cinematic. The level music ends when its script clears the flag: `music_a10_0N` is `sleep_until (not $play_music_a10_0N)` then `sound_looping_stop`. Two port causes. (1) x20: the real `mission_bridge` sets `$play_music_a10_01` 0 right after the `bridge_trigger_1` wait (before `game_save` and `cinematic_x20`); the hand-built `dc_bridge` track in `campaign_maps/a10.py` left it set. Now it clears it at the same point. (2) x20 and x30: `mission_final` clears `$play_music_a10_07` just before `x30`, and the campaign VM (`campaign_update`) stops at the first pending event, the movie, before the music thread (later in the track list) polls the flag; the scene blocks the VM, so the stop came after the scene. Departure (single pending event, scene blocks the VM): `convert_campaign.py movie_settle` puts a 12 tick delay before the x20 and x30 movies (not x10, the first thing of the map), after their save, so the music threads answer first; 0.4 s of play before an a10 scene is the remaining difference. Host: `tests/test_campaign_conversion.py test_real_a10_level_music_ends_before_the_bridge_and_end_scenes`. Unbooted: listen at a10 x20 (bridge) and x30 (end); a10 campaign must be rebuilt (`campaign-runtime` step).

## Dialogue, music and unit vocals on a50, b30, b40 (2026-10-22, built, host tested, not in an image, not booted, not heard)

Work package "sound" (project lead). The a30 pipeline (section "Dialogue and music on a30") now also runs for a50, b30 and b40: `build_map.py DIALOGUE_MAPS = {a30, a50, b30, b40}`, `src/map.c map_has_dialogue` (map ids 1 to 4),
`sfx_areas.CAMPAIGN_MAPS` and `ambient_bank.CAMPAIGN_MAPS` (the 64 KB dialogue stream reserve, runtime budget 1728 KB), `aivox.NO_VOCALS_YET` without the three. Rebuild:
`python tools/assets/build_map.py --map a50 --only audio,stitch-music,dialogue,aivox,footsteps,ambient,sfx` (and `campaign,campaign-runtime`: the `.dccp` of all three came out byte identical, the audit has no `silent_sound_tags` left).
OpenCE behaviour is the same as a30's (nothing new invented): `hs` `sound_impulse_start` / `sound_looping_start` / `sound_looping_stop` in the mission scripts (`sound/game_sound.c` :758, :719), the `music_*` threads on `$play_music_*`
flags, class 19 unit dialog played by the AI (`ai/ai_vocals`, aivox). The compiled campaigns already carried those script events; they were silent because no index existed.

| | a50 | b30 | b40 |
|---|---|---|---|
| index (DCDL v4) | 220 clips, 24 music loops | 141 clips, 14 loops | 187 clips, 17 loops |
| staged audio | 33.0 MB (music 22.4, cutscene 7.4, dialog 3.2) | 25.9 MB | 28.2 MB |
| unit vocals | 9 voices, 108 slots, 18 variants, 472 KB; worst BSP 366 KB resident (default cap 416 KB) | 6 voices, 75 slots, 329 KB; worst 329 KB | 7 voices, 88 slots, 407 KB; worst 407 KB |
| sfx gate (play blocks + footsteps + ambience + vehicles + vocals) | worst 742 KB (a50_exterior) of 1728 KB | worst 874 KB (b30a) | worst 743 KB (b40_b) |
| scripted sounds / music tags in the audit | 87 / 17 | 66 / 14 | 64 / 16 |

The gate does not count weapons (471 KB worst set) or the HUD tags (66 KB): the worst bank is b30a 874 + 471 + 66 = 1411 KB of 1728 KB (estimate, same method as a30). Load cost: one pak open per stream start, as on a30 (not measured on a50, b30, b40).
`tests/test_campaign_audio.py` (build table, vocals enabled, budget reserve, index = paks, every scripted tag playable, staged files, vocals under the bank cap, `silent_sound_tags` empty).

**Disc: the staged audio is 87 MB for the three maps (a30 added 22.3 MB the same way).** The dev image is 741.6 MB (2352 byte sectors) before this; a 80 minute CD-R holds about 806 MB of such sectors. 87 MB of data is about 100 MB of image,
so disc 1 goes over by about 35 MB. The size is the music: `music.bin` keeps every stitched version of a looping sound (a50 22.4 MB in 65 versions; the biggest tag is 9 versions, 4.8 MB). The runtime plays one random version per start, so the
disc pays for variety only. Measured savings (manifest sizes): two versions per tag a50 8.6 MB, b30 9.5, b40 10.2 (a30 8.6); one version a50 11.4, b30 12.5, b40 13.5 (a30 10.6). This is a Dreamcast departure (disc capacity) that is NOT applied: the lead / user decide.

## Machine and control sounds: device effects (2026-10-22, coded, host tested, SH4 compiled, not booted, not heard)

Gap: doors, platforms and controls were silent (docs/archive/audio/AUDIO.md "Device controls": "the port is SILENT"). OpenCE traced:

| What | Source (OpenCE/source) | Established |
|---|---|---|
| Effect plumbing | `devices/devices.c device_effect_new` :929-970 | a `snd!` reference is an object impulse sound at the device (gain 1.0); an `effe` is `effect_new_from_object` (sounds, particles, decals) |
| Delay | `device_update` :485 | `delay_effect` once, when `delay_ticks` becomes 1 (a device at position 0 waiting to start) |
| Start / stop | `device_update` :509-524 | `accelerate_to_position` arrived: `positive_stop` (moving forward at the tick's start) else `negative_stop`; else when the velocity leaves 0 or changes sign: `positive_start` (velocity rose) else `negative_start`. Tag names: open, close, opened, closed |
| Power | `devices.c` :775-795 (`device_group_set_desired_value`) | every device whose power group is that group plays `repowered` (value > 0) or `depowered` |
| Controls | `devices/device_controls.c` :205-216 | the group changed: `on` (desired > 0.5) or `off`; not changed: `denied` (tag field `deny`) |

Port: `convert_campaign.py device_fx_row` writes `campaign/devfx.bin` ('DCDX', 44 byte rows: object name, 7 device effects, on / off / deny; the first `snd!` of an `effe`, as `export_weapons.effect_sound` does for weapons); `devices.c device_fx_load` keeps
the table in a static (outside `devices_t`, which a checkpoint copies), `device_tick`, `group_change` and `device_control_toggle` queue events exactly where OpenCE calls `device_effect_new`, `devices_pop_sound` hands the level the events of
bound devices (another BSP's are out of earshot). The staged copies: `build_map.stage_map` and `build_a10` list `devfx.bin`. Sounds (distinct snd! tags): a10 8 (3.3 KB table), a30 1 (5 KB), a50 7 (55 KB), b30 4 (28 KB), b40 6 (52 KB); the level preloads them all (`sfx_play` plays resident clips only).
They are not in the `sfx_areas.py` gate (the table is written by the campaign step, which runs after sfx): at most 55 KB a map, inside the 175 KB margin of the worst bank estimate.
Departures: only the first `snd!` of an effect (an `effe` can hold more sounds, particles and decals); the sound is at the bounding sphere centre (`object_impulse_sound_new` uses the object origin), with the port's one distance law (`world_sound`); a
device not in the loaded BSP is silent. The machines' looping sounds (`lsnd` attachments: a10 klaxon, airlock, blast_door, a10_shield_generator; a30 beam_emitter, a30_bridge, b30computer; a50_holo, a50_prison_door) are the next section. Level (`level.c`): `devfx_load` next to `controls_load`, the preload of `device_fx_tags` in the campaign sound preload, and after `devices_update` the drain `devices_pop_sound` -> `world_sound` (volume 200). Host: `tests/devices_test.c` (delay once, start, stop, power group, control on / off / denied, other BSP silent), `tests/test_campaign_conversion.py test_real_devfx_rows_name_machine_sounds`.

## Machine and control loops: the lsnd attachments of devices (2026-10-22, coded, host tested, not booted, not heard)

Gap after "Machine and control sounds: device effects": the looping sounds OpenCE attaches to machines, controls and light fixtures (airlock and blast doors, klaxons, the shield generator, a30's bridge and beam emitters, the holo displays and controls) are silent.
The vehicle player already does the same for vehicles (`vehsound.c`, section "Vehicle sound"), so this is that player extended to a second kind of source, not a new player.

### OpenCE (<OpenCE checkout>/source)

| What | Source | Established |
|---|---|---|
| Which sounds | `objects/objects.c attachments_new` :3272-3370, `sound/game_sound.c game_looping_sound_new` :357-395 | every `lsnd` attachment of a machine, control or light fixture tag is a looping sound with the attachment's marker and `primary scale` function (function - 1; NONE = always audible at scale 1) |
| Function inputs | `devices/devices.c device_export_function_values` :273-345 | per incoming value a..d the tag's device mode: power, position, change in power (`abs(power velocity) / maximum power velocity`), change in position (`abs(position velocity) / maximum powered position velocity`), locked, delay (`delay ticks / delay`); then the object function chain (`object_compute_function_values`, the same evaluator the vehicles use) |
| Gain, pitch, fades, distance | `sound/sound_manager.c update_channel_for_looping_sound` :2882-3080, :3263-3445 | as for vehicles and ambience (table "Vehicle sound") |
| Voices | `sound/sound_manager.c sound_find_best_channel` :2169-2214, `sound_preempts_sound` :2138-2166 | a free channel, else the channel of a sound the new one PREEMPTS: higher sound CLASS priority, or equal priority and nearer to the listener |
| Class priority | `sound/sound_classes.c` table (class number, name: priority, min / max distance) | weapon_charge 4; vehicle_engine 3; device_door, device_force_field, music 2; device_machinery, device_nature, device_computers, ambient_nature, ambient_machinery, ambient_computers 1. Per class `maximum_number_per_definition` 4 and `maximum_number_per_object` 1 (vehicle_engine 2) |

### What the maps have (census: every machine, control and light fixture placed, with an `lsnd` attachment; tools/assets/vehicle_audio.py)

| Map | Types (placements) | Loops, class, distance min-max wu, function |
|---|---|---|
| a10 | door airlock (20), door blast (73) | `airlock`, `blast_door`: device door, 0.9-5, function 1 = b in = change in position, turned off with function 2 (the door's motion; fade out 0.1 s) |
| | shield charge (1) | `a10_shield_generator`: device door, 0.9-5, gain 0.5, function 2 = c in = power, marker `shield charge light` |
| | alert_light (19) | `klaxon`: device machinery, 0.9-5, gain 0.2, function 1 = b in = power |
| a30 | beam emitter (3) | `beam_emitter`: device machinery, 30-100, always on, marker `beam flare` |
| | torpedo_bridge (1) | `a30_bridge` (25-50, change in position), `a30_bridge_light` (15-35, gain 0.1, position >= 0.5) |
| | holo control (1) | `b30computer_no_detail` (device computers, 0.5-1.5, position), `b30computer_detail` (always on) |
| a50 | holo control sphere (34), holo control dual (5 + 8 controls), holo command control (5), holo map (1) | `a50_holo`: device door, 0.9-5, gain 0.1, always on, fade 1.0 s |
| | prison door (32) | `a50_prison_door`: device door, 0.9-5, gain 0.25, function 1 = power, turned off with function 2 |
| b30 | holo display tall / wide / square (68), room display (1), holo control (2) | `b30computer` (device computers, 0.5-1.5, gain 0.25, always on or power), `b30computer_no_detail` / `_detail` on the control |
| b40 | giantdoor (4), garagedoor (3), lift1600 / lift4800 (4) | `c20_largedoor`, `b40_garage` (3-10 and 2-10, door motion), `c10lift` (distance 100, change in position); holo state control (22) the b30 computer loops |

### The rule (port), and its departures

* **Voice budget.** The AICA has `SFX_MAX_LOOPS` 9 loop voices: ambient 6, the held weapon's charge 1, vehicles 2 (`VEHSND_VOICES`). The machines take NO voice of their own: they share the vehicles' 2 (the vehicle player's pool grows a second kind of source). A map with no moving vehicle in earshot gives both to the machines; the total never passes 9.
* **Who wins a voice** (`sound_preempts_sound`): the sound CLASS priority first (vehicle engine 3 beats a door 2 beats machinery and computers 1: the new `tier` of the attachment row), then within a tier the port ranks by effective gain (track gain x function scale x distance law, hysteresis 30% for a pair already sounding). OpenCE ranks by distance; the two agree for sounds of one definition, the doors' and holo loops. Weapon charge (4) and ambience keep their own reserved voices.
* **When the voices run out**: the pairs that lose are not started, a sounding pair that loses is stopped with the loop ramp (`sfx_loop_stop`) and its fades and function state keep running, so it returns at the right gain. No machine ever takes a voice from the weapon, ambience or (by tier) a vehicle. a50: 34 holo spheres lie in one room, up to 2 are heard (the 2 nearest), OpenCE would play up to `maximum_number_per_definition` 4.
* **Sources.** `vehicle_sound_frame` (level.c) walks the rows of `campaign/devfx.bin` (version 2 rows carry the machine or control TAG index), takes the machines of this BSP that `devices_bind` bound and whose type has a loop that can reach the listener (`vehsound_machine_reach`: the loops' maximum distance + 8 wu), and hands each as a source: its placement frame (`devices_frame`, kept outside `devices_t`) and the device datum (`devices_function_inputs`: power, change in power, position, change in position, delay; `locked` is refused by the baker: no chain of a shipped tag reads it). The state per machine (function chain, fades, pitch, hearing range fade) is the vehicle player's; up to `VEHSND_MAX_MACHINE_SRC` 48 at once (the 34 holo spheres of a50 are never all within 13 wu).
* **Departures:** the marker position is not applied (a machine's loops sit at its model origin; the markers of the census are named `shield charge light`, `beam flare`, `holo light`: offsets under 1 wu against hearing ranges of 5 wu and more) EXCEPT a30's beam emitter (#194): its `beam flare` sits on node 1, which climbs 0 -> 1089 wu each 15 s cycle, so `vehicle_sound_frame` places that loop on the posed marker every tick (level.c `beam_sound_origin`, OpenCE game_sound.c:1215-1222) and the loop leaves its 100 wu reach about 1.3 s after each wrap; `maximum_number_per_definition` 4 / per object 1 are not applied (2 voices bound it harder); one track, one pitch range, mono per lsnd (as vehicles); no obstruction; the always-on a50 holo loops are 0.1 gain at 5 wu: only the nearest are heard.
* **Residency.** The loop clips are baked as the vehicle loops are (mono AICA ADPCM) into play blocks `vehl<n>` per set of BSPs that hold a placement (`sfx_areas.py` counts them: `vehicle-audio` runs before `sfx`); a map with machine loops but no gameplay vehicle (a10) now runs the step too.
* **Data.** DCVF version 3 (`vehsfx.bin`): the type rows after the vehicle palette rows are the machine types (`vehicle_type` 0xFF, the DeviceIn mode of input i in `modes[i][2]`; only the functions a sound reads are evaluable, a holo display's noise, jitter and cosine functions are inert rows), the attachment row's pad becomes `tier`, a new table maps the machine TAG to its type row; version 1 and 2 files still read (tier 3). `campaign/devfx.bin` ('DCDX') rows are now 48 bytes: the tag index last, and a device whose tag has an lsnd gets a row although it plays no effect sound.
* **Cost** (resident loop clips of the map, `tools/assets/vehicle_audio.py`; the `sfx_areas.py` gate counts them: `vehicle-audio` runs before `sfx`, for every campaign map, a10 through `build_a10.py`): a10 4 loops 43 KB (airlock 4, klaxon 4, blast door 30, shield generator 5; no gameplay vehicles), a30 +98 KB (bridge 22 + 23, beam emitter 28, computers 22; a30_a gate 1159 KB), a50 +59 KB (holo 27, prison door 31; a50_exterior 801 KB), b30 +23 KB (computers 22; b30a 897 KB), b40 61 to 75 KB a BSP (computers 22, lifts 29, garage 10 in b40_a and b40_b, large door 22 in b40_c; the computers and lifts have no placement inside a chunk box, so every area loads them). All under the 1728 KB budget; with the weapons (a30's own about 206 KB) and the HUD tags (66 KB) the worst bank is a30_a at about 1431 KB.
* **Host.** `tests/vehsound_test.c test_machines` (a door at rest is silent, moving it plays its clip at gain x distance law, depowered it fades out, a machine out of reach keeps no state, two vehicle sounds (tier 3) keep both voices against a louder door (tier 2), two doors keep them against a louder klaxon (tier 1), a machine row naming a vehicle type is refused), `tests/devices_test.c` (frame, function inputs), `tests/test_vehicle_audio.py` (version 3 round trip, census rules, the built a10 and a50 banks, the build steps).

## Cutscene audio (2026-10-22): the sound events of the baked a10 scenes against OpenCE

Audit, not a fix: nothing in the runtime changed. The user's rule is 1:1 OpenCE in script, audio, visual and fx for every cutscene; this is the audio column for a10 `x10`, `x20`, `x30` and the x20 handover
(a30 and disc 2 follow). The other columns of the same scenes are in [docs/archive/campaign/CUTSCENE_CENSUS.md](../campaign/CUTSCENE_CENSUS.md); the **per-event tables** (every row of the four scenes, with the script that makes it, the OpenCE call, the
length OpenCE waits for, the tag's sound class and gain, the port's event and what differs) are generated into [CUTSCENE_AUDIO.md](../../CUTSCENE_AUDIO.md) by `python tools/assets/cutscene_audio_audit.py --map a10 --write docs/CUTSCENE_AUDIO.md`.

**Method.** The tool runs the compiler of `build_cinematics.py` (same inventory, scripts, audio manifest, profile; nothing is written) with hooks on its evaluator, so each audio row carries the script chain and the call node that made it,
and its tick is the one the compiler reached from the script's own sleeps (`hs_runtime.c hs_evaluate_sleep`), `camera_time` and the animation / sound lengths of the tags. `tests/test_cutscene_audio_audit.py` pins that the audit's rows are
exactly the audio rows of the shipped `campaign/cinematics.bin` (one extra: x20's last foley ends 46 ticks after the scene and the scene's end drops its stop row). Ticks are **CONFIRMED by construction** as far as the compiler follows the
script; they are **HYPOTHESIS** where the script waits on something the compiler approximates (`cinematics_report.json` `approximations`: x10 29, x20 15, x30 12, mostly async cosmetic threads) and nobody has timed a running OpenCE against them.

### What OpenCE does (read from the functions; <OpenCE checkout>/source)

| # | Rule | Source | Established |
|---|---|---|---|
| R1 | `sound_impulse_start <snd> <object or none> <scale>` | `hs/hs.c` :10518 -> `scripted_sound_new_evaluate` :14615 -> `sound/game_sound.c scripted_sound_new` :525-583 | stops the previous scripted impulse of the SAME definition only; `scripting_time` = now + longest permutation (ms) x 30 / 1000 truncated; scale pinned 0..1; a source object plays the sound spatialized at the object's `head` marker (node 0 without one), `none` plays it unspatialized (`unspatialized_impulse_sound_new` :491-521) |
| R2 | `sound_impulse_time` | `scripted_sound_time` :585-603 | the remaining `scripting_time`: why every `(sleep (sound_impulse_time x))` waits the tag's own length |
| R3 | gain of an impulse | `sound/sound_manager.c update_channel_for_impulse_sound` :2332-2392 | `permutation gain x snd! gain modifier x sound_scale_value(fade x source gain x class gain, zero gain modifier, one gain modifier, scale)`; a scale 0 impulse is not started at all only when its zero gain modifier is 0 (:2474) |
| R4 | dialogue classes | `sound_new_impulse` :2415-2460, `refresh_sounds` :3322-3445 | classes `scripted_dialog_to_player` (44), `_to_other` (46), `_force_unspatialized` (47) count as dialogue; `loud_dialog_hack` (default FALSE, `hs_globals_external.c` :1352, no a10 script sets it) would make them unspatialized |
| R5 | ducking | `sound_manager_master_gain` :1146-1160, `refresh_sounds` :3355-3366 and :3429-3443, `sound_gain_under_dialog` :729 | while any dialogue-class sound plays, every other class (music, foley, ambience, effects) is scaled toward 0.7 (down 0.03 a tick, back up 0.007) |
| R6 | distance and spatialization | `source_audible` :3263-3330, `sound_classes.c` (class 44: minimum 3, maximum 20 wu) | a source object's sound falls off beyond the minimum distance and is dropped past the maximum, from the listener (the cutscene camera) |
| R7 | channels | `sound_find_best_channel` :2166-2214, `sound_preempts_sound` :2139-2165 | a free channel, else the channel of a sound this one preempts (higher class priority, or equal and nearer); no per-definition mixing limit besides `maximum_number_per_definition` 4 |
| R8 | looping sounds | `scripted_looping_sound_start` :758-794, `_stop_internal` :719-746 | start restarts the same lsnd; stop is `unattached_looping_sound_stop` (fade out); the lsnd stops music only with its stops-music bit (none in a10); `cinematic_start` / `cinematic_stop` stop nothing |
| R9 | effect sounds | `effects/effects.c effect_generate_parts` :1629-1662 | an `effect_new` at a flag plays each sound part as `unattached_impulse_sound_new` at the flag with the snd!'s own gain, distances and class |
| R10 | animation sounds | `models/model_animations.c animation_update_internal` :481-520, `units/units.c unit_animation_update` :10137-10158, `units/bipeds.c` :2060-2090 | a unit animation's sound reference plays at its sound frame; a moving biped plays `biped_make_footstep` at its clip's left / right foot frame (material effect sounds) |
| R11 | no cutscene gate | `grep -ri "cinematic\|cutscene" sound/` finds nothing | ambience (background sounds, sound scenery loops) and every game sound keep running while a scene plays; the listener is the scene camera |

### What the port does (`src/level.c play_campaign_scene`, `src/dialogue.c`)

* `SOUND` row (a streamed `sound_impulse_start`): `dialogue_play_at(tag, scale x 255, source object, minimum, maximum)` since 2026-10-22 (the same sound again stops itself, as scripted_sound_new :537-540; a different sound plays beside it on a free one of the four pooled streams, else on the lowest priority sound it outranks, else it is not played), heard from the camera at its source object's head node (item 5), unspatialized without a source; scale 0 rows are skipped; `SOUND_STOP` at the compiler's end tick is `dialogue_stop_tag`.
* `MUSIC` / `MUSIC_STOP`: `dialogue_music_start` / `_stop_tag` on the same four streams (a start takes the stream already playing that tag, else a free one, else the lowest priority sound it outranks: a dialogue line (6) takes a loop (music 2), another loop does not); the scene's end is `dialogue_stop()` and `dialogue_music_kill()`.
* `SFX` row (a non-streamed impulse): `sfx_play(tag, volume, 128)` (centred); the volume 0 rows `effect_new` adds are preload only. `effect_new` is a `CINEMATIC_EFFECT`: the effect's scripted instance of the BSP's `.att` plays its sound parts through `att_part` (`sfx_play`, 120/255 x (1 - d / 40, .2-1), pan from the camera).
* Not in a scene: vehicle and machine loops (a10 has none in its scenes). Ambience (`ambient_frame`) and footsteps (`cinematic_footsteps`) since 2026-10-22 (differences 4 and 3). Ducking: `dialogue.c update_duck` since 2026-10-22 (difference 2). The index entry's gain is the permutation gain x the snd!'s gain modifier since 2026-10-22 (`build_dialogue.py`, difference 6); the zero / one modifiers, skip fraction and pitch bounds are not baked.

### Result for a10 (generated tables: CUTSCENE_AUDIO.md)

| scene | ticks | impulses | looping starts / stops | effect_new (with a sound) | cut (4 pooled streams; was one voice) | loops evicted (was 2 slots) | past the scene end |
|---|---|---|---|---|---|---|---|
| x10 | 6704 | 42 | 7 / 0 | 1 (1) | 0 (was 3 rows, 80 ticks) | 0 (was 3, 182 ticks lost) | `x10_music04` 261 ticks |
| x20 | 4186 | 38 (+1 effect clip) | 4 / 0 | 5 (5) | 0 (was 5 rows, 710 ticks) | 0 | `x20_music_4` 369 ticks, `x20_unique3` 46 ticks |
| x30 | 2508 | 16 (+1 clip) | 5 / 1 | 30 (20) | 0 | 0 (was 1, 3 ticks) | none |
| x20 handover | 186 | 1 | 0 / 0 | 0 | 0 | 0 | none |

CONFIRMED: every sound call the compiled scenes play is the OpenCE call of the script named in the table (tag, source object, scale), in OpenCE's order, at the tick the compiler's sleeps give; the lengths the scripts wait for are R2's (`source_sound_duration_ms`);
the rows whose source is `none` (Cortana's off-screen lines, the doors, the foley) are unspatialized in both; the 62 custom animations the four scenes play have no sound reference and no foot frame (CONFIRMED from the antr tags, `tools/assets/cutscene_audio_audit.py animation_sound_census`).

### Differences (DEPARTURE unless marked), most audible first

1. **One voice stream cut overlapping sounds** (R1: OpenCE lets different definitions overlap). **FIXED (2026-10-22, piece E):** `dialogue.c` pools four mono KOS streams (`STREAMS 4` = SND_STREAM_MAX, 4 x 16 KB = the 64 KB `DIALOGUE_STREAMS` reserve, no sfx budget change): a voice sound or a looping sound takes a free stream (voice from stream 0 up, loops from 3 down, so gameplay keeps its layout), else the lowest priority sound it outranks (sound_manager.c `sound_find_best_channel` :2169-2214, `sound_preempts_sound` :2139-2165; priority = the sound class's, sound_classes.c: scripted dialog player / force unspatialized 6, other 5, scripted effect 3, music 2, ambient 1; equal priority never preempts because every scene and dialogue sound is unspatialized, distance 0), else it is not played (OpenCE drops it too, but its mixer has more channels). The index entry carries the priority (pak bits 4-6, `build_dialogue.py` `CLASS_PRIORITY`); an index without it falls back to dialogue 6, loop 2, other 1. The scene's `SOUND` row is `dialogue_play_over` (the previous instance of the same sound stops, nothing else), the mouth follows the newest line and shuts when it ends, gameplay `dialogue_play` still refuses while a voice sound plays. Before: x20 `bigboom` (354 ticks) was cut after 60 by the next line, the three `x20_unique` foley impulses lost 162, 5 and 234 ticks, one Cortana line 15; x10 lost 80 ticks of three lines. Peaks from the tags with the same sound replacing itself: voice sounds 2 / 3 / 1, loops 3 / 2 / 3, all together 4 / 4 / 4 in x10 / x20 / x30; the simulation of the audit (`simulate_pool`) finds no cut, no eviction and no refusal in any scene. Hardware: each stream holds one of the AICA's 64 channels from `snd_stream_alloc` on (`snd_sfx_chn_alloc`), so 4 instead of 3; with ambience 6, vehicles and machines 2 and the held weapon charge 1 (`SFX_MAX_LOOPS` 9, also chn_alloc'd) 13 are reserved and 51 remain for one-shots; a baked scene runs none of the 9 loops. Host: `tests/dialogue_test.c` (pooled allocation, priority eviction, the same sound replacing itself, mouth, skip, teardown), `tests/test_dialogue.py`, `tests/test_cutscene_audio_audit.py`. Rebuild the five dialogue indexes (`build_dialogue.py`) and restage; an index without the priority bits still plays (fallback priorities). Not booted, not heard.
2. **Ducking** (R5). **FIXED (2026-10-22):** `dialogue.c` keeps OpenCE's `nondialog_gain`: 1.0, moving toward 0.7 by 0.03 a game tick while a dialogue-class stream plays and back by 0.007 (`update_duck` in `dialogue_poll`, ticks from the millisecond clock), and scales the volume of every stream that is not itself a dialogue class: the loop slots and the voice stream's non-dialogue sounds (x20's `x20_unique` foley and `bigboom`). Which streams are dialogue: the index entry's `pak` bit 7, set by `build_dialogue.py` for snd!s of the classes `scripted dialog player / other / force unspatialized` (44, 46, 47; 190 of a10's 265 entries). The scene's effect clips (`CINEMATIC_SFX`, `att_part`) multiply `dialogue_duck_gain()` into their volume at start (an `sfx_play` clip cannot change gain while it plays; OpenCE updates each tick). Before: 3643 / 3172 / 1045 ticks of other streamed sound played at full gain under the dialogue of x10 / x20 / x30; the audit's `unducked_ticks` is now 0 (it checks that the shipped index flags every dialogue-class row). Host: `tests/dialogue_test.c` (1.02 ticks give 0.969, sustained dialogue holds 0.7, 20 ticks of silence give 0.84, a dialogue-class stream is never ducked, a non-dialogue voice sound is). Rebuild the five dialogue indexes (`build_dialogue.py`) and restage. Not done: ambience and vehicle / machine loops duck by their own copy of the same rule (`view.dialogue` = voice busy, ambient.c / vehsound.c), which keys on the voice stream rather than the class.
3. **Footsteps of recorded bipeds** (R10). **FIXED (2026-10-22):** `level.c cinematic_footsteps` (called every scene frame before `render`) replays the clip and frame of every baked path sample (`cinematic_path_sample`, the rows `update_paths` poses: 8 bytes a tick, clip index and frame) for the ticks since the last frame (cap `FOOT_MAX_TICKS` 4, as the actor replay) and calls `footstep_scene_step` when the frame is the clip's left or right foot frame (`anim_foot_frames` of the actor's own graph): the run event (stand seat, bipeds.c :2081), the 10 wu camera cull, the floor probe at the drawn (floor snapped) position, the material table and the 4 live per sound rule of `footstep.c`, the listener is the scene camera (`footstep_frame`). The scene loads the `footsteps.bin` table and the `footsteps` block (all areas, one sequential read) after its own sounds (`sfx_init` also runs for a scene with a path and no effect sound: `cinematic_scene_has_paths`); a block that does not fit the AICA budget leaves the feet silent. Before: 55 recorded-biped paths in x10 hit a foot frame 568 times (johnson 60, the grunts 24 to 3, the bridge crew 31 to 20, the hangar marines and the run clips 16 to 19, keyes 13) and the port played none. Now 541 are made (555 before `unit_set_seat` put Johnson's walk in the alert clips: 60 -> 46 feet; the crewman and marine_armored feet of the table); the 13 of `keyes_x10` are silent in OpenCE too (the captain biped has no `footsteps` tag, `biped_make_footstep` :1983 needs `material_effects.index != NONE`); the audit's `silent_foot_events` is 0 (`tests/test_cutscene_audio_audit.py`). HYPOTHESES / departures that remain: a path clip with foot frames counts as moving (the recording's throttle is not baked, `moving` needs |throttle|^2 > 0.25, :2043); the contact is the actor's floor position, not the foot marker (the gameplay actors' own departure); the turn-state shuffle (both feet at frame 0, :2054: 13 turn clip starts in x10's paths) and the stopping scuff (:2089) are not played, the AI table holds the run event only; the foot's dust and splash effect (`matfx`) is not loaded in a scene. Host: `tests/footstep_test.c` (`footstep_scene_step`), `tests/cinematic_test.c` (`cinematic_path_sample`). Not booted, not heard.
4. **Ambience is silent in every scene** (R11). **FIXED (2026-10-22, piece D2):** the BSPs of the scenes have background sound palettes and sound scenery loops (a10b 16, a10a 15, x10hangar 31 `ssce`, one palette each; a10g 0 loops and one palette; `a10_space` none). OpenCE runs `game_sound_update` (game_sound.c :820-927) in a cinematic too: nothing in sound/ is gated on one, and the listener is the observer camera (`refresh_listener` :3818). Now `play_campaign_scene` runs `ambient_frame` every frame with the shot's camera (its cluster's background sound, the two nearest sound scenery loops, ducked under dialogue as in play) and, at each BSP the scene shows, `cinematic_ambience_enter`: `ambient_shutdown`, `sfx_enter_area(bsp)` (unpins every clip), the scene's own sounds and the footsteps pinned again (resident: no read), then `ambient_init` reads the BSP's loop and detail blocks. The scene's sound index is now loaded whenever the map has an ambient bank. Cost per BSP (a10, `ambient_report.json` resident bytes): a10a 161 KB, a10b 225 KB, x10hangar 257 KB, a10g 62 KB, a10_space 0, read once at the BSP switch inside the scene's load (sequential, about 0.1-0.2 s of GD-ROM at 1.2-2 MB/s, HYPOTHESIS, not timed); x10 shows a10_space, a10b, x10hangar, a10a in turn (the largest resident at once is 257 KB + the footsteps' 93 KB + the scene's effect clips, far inside the 1728 KB budget), x20 and its handover a10b, x30 a10g then a10_space. Voices: ambience takes at most 6 loop channels (SFX_MAX_LOOPS 9: ambient 6, vehicles and machines 2, weapon 1; a10 scenes run no machines), the dialogue streams 4: 10 of the AICA's 64 channels reserved, footsteps (at most 6) and effect clips on top. Departures that remain are the ambient bank's own (docs/archive/audio/AUDIO.md "Ambient": one version per loop, mono, no start / stop / alternate sounds, no fog background). Not booted, not heard.
5. **Spatialization** (R1, R6). **FIXED (2026-10-22, piece D):** 70 rows name a source object (x10 28, x20 32, x30 9, handover 1). OpenCE (`game_sound.c scripted_sound_new` :546-565) places the sound at the object's `head` marker's NODE (`object_get_marker_by_name`: `marker.node_matrix.position`; no marker: node 0's origin) and hears it from the observer's camera (`refresh_listener` :3818): DirectSound 3D inverse distance `min / d` beyond the snd!'s minimum distance (`properties.maximum_distance = FLT_MAX`, `update_channel_for_impulse_sound` :2361-2363), pan of the listener frame (`dsound_sdl.c spatialize` :345-399), and nothing at all beyond the maximum distance (`source_audible` :3263-3314). The class `scripted dialog player` has 3 and 20 wu (every one of the 70 rows). Now: `build_cinematics.py` bakes the snd!'s minimum and maximum (its own, else its class's: `sound_definition_get_minimum_distance` :71-81) into values 1 and 2 of each SOUND row with a source; `dialogue_play_at` plays the line, `level.c cinematic_dialogue_space` gives `dialogue_spatial_update` the camera and the posed head node of the speaker (`cinematic_head`: the placement's `head` marker node, skinned) every frame before `dialogue_poll`: volume x `min / d` (full inside the minimum), `snd_stream_pan` from `spatial.c` (the law `footstep.c` used, now shared), muted beyond the maximum with one log line (`Dialogue: tag N from object M is X wu from the camera, beyond its 20 wu maximum`). An object that is not in the scene (the off-screen Cortana of x20 tick 389) plays unspatialized: HYPOTHESIS (OpenCE's object exists somewhere). Departures that remain: the AICA pan law keeps the centre at full gain where DirectSound's equal power has it 3 dB down; no BSP obstruction or occlusion (`compute_sound_obstruction`); no cone (`inner / outer cone angle` of the snd!); a speaker the camera cannot see inside 20 wu is only as audible as the port's actor position is right (mounted actors use the posed placement). How often a row is silent in OpenCE terms is on the next boot's log. Host: `tests/dialogue_test.c` (gain, pan, mute, unknown object), `tests/cinematic_test.c` (the event carries the distances), `tests/test_cutscene_audio_audit.py`. Rebuild the campaign data (`cinematics.bin` of every map with scenes) for the distances; an old file plays centred.
6. **The snd!'s gain modifier** (R3, and the same product in `update_channel_for_looping_sound`): the dialogue snd!s have 0.85 (66 of them; `a10_flavor_340_cortana` 1.0), `bigboom` and the `x20_unique` foley 0.85, the foley loops `x10_foley1-3` and `x30_foley1-4` 0.5, the music loops 1.0. **FIXED (data only, 2026-10-22):** `build_dialogue.py build_index` multiplies each entry's permutation gain by its snd!'s `random gain modifier` (`source_gain_modifiers`, read from the retail tag; 0..1 on every map: 0.85 on 189 of a10's 231 streamed sounds, 0.5 on 8), so `dialogue.c` (entry gain x loop track gain) plays them as OpenCE does; the loop's start / loop / stop segments carry their own snd!'s modifier. Before, the port played the dialogue 1.18 times and the foley twice as loud against the music. The audit's `G` column (45 / 37 / 20 / 1 rows in x10 / x20 / x30 / handover) is now empty: it compares the shipped `dialogue_index.bin` entry gains with permutation gain x modifier. Rebuild: `build_dialogue.py` for a10 (`--audio assets_build/audio`), a30, a50, b30, b40 and restage. Not baked still: the zero / one gain modifiers (0 / 1 on every scene sound that a scale reaches, so a scale s gives gain s: equal; the effects' 1 / 1 are preload rows), the skip fraction (0 on every a10 scene sound) and the random pitch bounds. The unit vocals and the sound effects (`sfx.bin`, `aivox.bin` banks) are not in the index: whether their snd! gain modifiers are applied is a separate check.
7. **The scene end stops sounds OpenCE keeps playing** (R8). **DOCUMENTED DEPARTURE (decided with the lead 2026-10-22, not implemented):** OpenCE's `cinematic_stop` (cutscene/cinematics.c :241-262) has no sound call and nothing in sound/ is gated on a cinematic, so `x10_music04` (261 ticks = 8.7 s past the scene end), `x20_music_4` (369 ticks = 12.3 s) and `x20_unique3` (46 ticks = 1.5 s) play on into the level; the port ends them with the scene (`dialogue_stop` / `dialogue_music_kill`). Reasons: OpenCE has no load gap between the scene and the level (the same game ticks), the port's level load takes seconds of wall time, and an ADPCM clip cannot be resumed at an offset without the decoder state (a block restart begins with predictor 0: a pop). The level's own `campaign_music` starts as usual. The three tails are DEPARTURE rows in CUTSCENE_AUDIO.md.
8. **Effect sounds use the port's own law** (R9): 36 effect_new calls, 26 with a sound part; OpenCE plays each at the flag with the snd!'s own gain and distances (the explosions: class projectile detonation, 8-120 wu), the port at 120/255 x (1 - d / 40). Proposal: use the tag's min / max distance and gain in `att_part`.
9. **Two loops evicted** (R7, 2 slots). **FIXED (2026-10-22, piece E, see item 1):** the loops share four pooled streams; x10 lost the last 67, 19 and 96 ticks of `x10_music01`, `x10_foley1`, `x10_music03`, x30 3 ticks of `x30_foley1`; none is evicted now.
10. **x10's hangar_2 branches on the difficulty** (`game_difficulty_get_real` 0 to 3): the port compiles the normal branch for every difficulty (a10's `CINEMATIC_SCENES` row has no `difficulty` option), so Easy, Heroic and Legendary hear the normal `sgt05` / `sgt05b` pair; OpenCE plays `sgt05g` + `sgt05h` (0), `sgt05c` + `sgt05d` (2) or `sgt05e` + `sgt05f` (3), and the scene's timing follows the lines' lengths. The six calls are listed under x10 as not played. Proposal: one x10 scene per difficulty as d40's x70 has (66 owns the scene table).

Open (HYPOTHESIS, not decidable offline): the ticks of async threads; the camera-to-speaker distances (item 5); which permutation OpenCE picks for tags with several against the port's random entry; the real loudness balance of the baked clips (rms / peak are in the manifest, the OpenCE class gains and the master volumes are not compared). a30's cutscenes are audited below; disc 2's are not yet.

## In-level cutscenes: a30 (2026-10-22): the sound and effect statements against OpenCE

Audit plus one fix. a30 has one baked scene (`cutscene_bridge`, C3: tables in [cutscenes/a30_bridge.md](../../cutscenes/a30_bridge.md), audio rows in [CUTSCENE_AUDIO_a30.md](../../CUTSCENE_AUDIO_a30.md)) and ten scripts (seven cutscenes; each extraction has a gameplay script and a `_skip` body) that stay in the level and run in the campaign VM: the opening `cutscene_intro`, the three extractions (`mission_extraction_cliff / rubble / river`, their `_skip` bodies hold the cutscene) and the three voice scripts `cutscene_one_rescued_cliff / rubble / river`. [cutscenes/a30_in_level_audio.md](../../cutscenes/a30_in_level_audio.md) is generated by `tools/assets/campaign_cutscene_audio.py --map a30`: every sound, effect and screen-effect statement of those scripts, its tick (the compiler of `build_cinematics.py` over a synthetic scene of the script: the same sleeps, `camera_time` and `sound_impulse_time` as the baked tables; a wait for the player, `sleep_until` of a seat test or a recording's end, is the compiler's model of it), the OpenCE function (hs.c line and the C function it calls), the sound's class, gain modifier, distances and length, and the port's handling. Cameras, fades and animations are not rows (docs/archive/campaign/CUTSCENE_CENSUS.md).

**What the port does** (`convert_campaign.py` events, `level.c`): `sound_impulse_start` of a streamed sound is CAMP_DIALOGUE: the voice queue (`campaign_voice_poll`) plays ONE line at a time through `dialogue_play`, centred, at the scale; a sound without a stream is `sfx_play` centred; `sound_looping_start` is CAMP_MUSIC / `dialogue_music_start` (one of the four pooled streams; `campaign_music` names the latest start for a checkpoint or zone change restore); `sound_impulse_time` is the script's own timer (OpenCE `scripted_sound_time` :585-603). The source object argument is dropped by the converter, so a line with a source object would be centred (the baked scenes spatialize since D1); the voice queue serializes lines that OpenCE would overlap.

**Result (a30, 10 scripts, 65 statements; the table has each one):**

| script | sound statements | what the table shows |
|---|---|---|
| `cutscene_intro` | foley and music loops at tick 0, three lines (180, 280, 410), `lifeboat_crash` (575, an sfx clip) | every line has source `none`, starts after the one before it ended (66, 107 and 115 ticks; no queue delay), the loops are two of the four pooled streams, the sfx clip's gain product is 1; two screen filters (`cinematic_screen_effect_start`, `_set_convolution`, tick 695) are MISSING (owned by b1) |
| `mission_extraction_cliff / rubble / river` | six dialogue lines each (`a30_extract_010` ... `050`, `a30_1141_cortana`) | `none` sources, sleeps on `sound_impulse_time`: no overlap, no queue delay; the lines after a wait on the Pelican's recording or a seat test have the compiler's model ticks |
| `mission_extraction_*_skip` | foley and music loops (tick 0 and 2 / 8), `a30_extract_060_cortana` (115 / 75 / 215) | as above |
| `cutscene_one_rescued_cliff / rubble / river` | eight lines each, one after another on `sound_impulse_time` | `none`, no overlap, no delay |

Nothing in these scripts is a DEPARTURE of the sound itself: every a30 cutscene line is unspatialized in OpenCE too, and the one voice queue never holds one because the scripts sleep for each line's longest permutation. The loops carry flag 2 (not a loop: they play once and end by themselves, `dialogue.c LOOP_ONCE`) and no a30 lsnd has the stops-music bit, so none stops the level's music. The player effects (`player_effect_set_max_rumble` / `_rotation`, `_start`, `_stop`: 5 in the opening) are HYPOTHESIS: played as CAMP_SHAKE / CAMP_RUMBLE events, the ramp not compared with `player_effects.c` here. Checked and not found: no overlapping statements, no spatialized statements, no scripted sfx whose gain differs from 1 in a10 or a30 (11 and 1 non-streamed `sound_impulse_start` calls). A skip of the opening or an extraction reverts to the checkpoint (`level_view` 5): the sounds end with the level cleanup.

**The baked bridge** (`CUTSCENE_AUDIO_a30.md`): `a30_bridge_music` at tick 135, 761-800 ticks long, runs 191-230 ticks (6.4-7.7 s) past the scene end: the documented departure of finding 7. Ambience: BSP `a30_a` has 12 background sound palettes and 53 sound scenery loops (338 KB resident), played since D2. **Fixed here (D3):** the machines' looping sounds. The scene runs the campaign's machines (`cinema_devices`) but `vehicle_sound_frame` ran only in play, so the `torpedo_bridge` loops (`a30_bridge` 25-50 wu on its change in position, `a30_bridge_light` 15-35 wu), the three `beam emitter` loops (30-100 wu, always on) and the holo control's `b30computer` loops were silent in the scene while the bridge slides out (tick 135). `cinematic_ambience_enter` now loads `sfx/vehsfx.bin` for the BSP (`vehsound_load`, after `sfx_enter_area`) and the scene loop calls `vehicle_sound_frame(dt)` (camera as the listener, the machines of the BSP the scene's `devices` bound), `vehsound_shutdown` at the scene end; the loops take the 2 voices the machines share with vehicles (the ambience's 6 stay: 4 streams + 8 loops = 12 of 64 channels reserved). a10's scenes draw the machines at the bind pose (`cinema_devices` is off): its klaxons, airlocks and blast doors stay silent there (OpenCE runs them): open, not changed.

**Open, not decided** (needs the lead): the generic `sfx_play` path has no gain: the sfx index entry holds no permutation gain and no snd! gain modifier (`sfx_areas.py` write_index), so a clip whose gain product is not 1 plays at full level wherever a caller does not scale it itself (footsteps do: `footsteps.bin` gain u8). 525 of 1385 a10 and 557 of 1412 a30 sfx permutations are not 1 (0.5 on 399 / 431 of them: impacts, dirt hits, steam 0.02). No scripted sound statement of a10 or a30 is affected; weapon, impact, device and effect sounds may be. Proposal: a gain u8 in the index entry (version 3) applied in `sfx_play_entry`, measured against each caller first. Also open: the machines' voice priority against 6 ambient voices when more than 2 machines are in earshot.

Departures that remain for the a30 cutscenes: the `cutscene_intro` pilot clips (`custom_animation` / `objects_attach`, listed MISSING in runtime_audit.json: no sound); the two screen filters; the ambience and machine loops are the banks' own approximations (docs/archive/audio/AUDIO.md "Ambient", "Machine and control loops"). Host: `tests/test_campaign_cutscene_audio.py` (the queue rule, the sfx gain rule, the a30 rows and ticks, no delayed line, no source object, the missing statements), `tests/test_cutscene_audio_audit.py` (the a10 rows). Not booted, not heard.

## Audio quality: dialogue 22050 Hz, cutscene 44100 Hz mono, title music 44100 Hz (2026-10-22, tools and runtime changed, data rebuilt in dc-halo 2026-10-22, not booted, not heard)

User request: raise the quality of dialogue, cutscene sound and the title music now that the maps are split over two discs. Source rates (retail maps, `tools/assets/dialogue_census.py`): scripted dialogue 22050 Hz mono (the port stored 11025), the cutscene sounds (sinomatixx foley and music) 44100 Hz stereo (stored 22050 stereo), the title music 44100 Hz stereo PCM (stored 22050 stereo PCM16).

* **Dialogue 22050 Hz** (`convert_audio.py --dialog-rate` default 11025 -> 22050): the retail rate. a30 dialog pak 2.8 -> 5.5 MB; disc 1 dialog + cutscene + music 138.4 -> 151.5 MB (+13.1), disc 2 151.0 -> 158.6 MB (+7.6) (DIALOGUE_CENSUS.md, estimate calibrated to the byte against the a30 paks). The unit vocalizations (aivox pak, PC only, AICA RAM) keep 11025 Hz: `--aivox-rate` defaults to 11025 now (it followed --dialog-rate when 0), `aivox.py SOURCE_RATE_MAX` stays right.
* **Cutscene pak 44100 Hz MONO** (`--cutscene-rate 44100`, `--cutscene-stereo` to keep both channels): a L+R downmix by ffmpeg (`-ac 1`). DEPARTURE, stated honestly: OpenCE's cutscene audio is 44100 Hz stereo; `dialogue.c fill()` has always played only the left nibbles of a stereo stream (the Demul stereo-start stall workaround), so the port played ONE channel at 22050 Hz. Mono at 44100 Hz stores the same bytes as 22050 Hz stereo (a30 cutscene pak 4.4 MB both ways) and plays twice the bandwidth, a mix of both channels instead of the left one. The stereo image stays lost. `stitch_music.py` (music and cutscene chains) re-encodes with the same settings: `convert_audio.py` writes them into `audio_manifest.json` (`"encoding"`); a manifest without them is stitched with the old rates (`LEGACY_ENCODING`). Music is untouched (22050 Hz stereo).
* **Title music 44100 Hz** (the file is DCM2 since "Music streaming for the model viewer" below) (`tools/extract-menu-audio.py MUSIC_RATE`): menu/music.dat is 16 bit stereo PCM, not ADPCM, so only its rate costs quality: 11.9 -> 23.8 MB (intro 33.3 s + theme 108.3 s). The DCM1 header's rate field now says 44100 and `src/audio.c` reads it (22050, 32000 and 44100 are accepted, so a file from before still plays at 22050); the three menu sounds stay 22050 Hz mono. `BUFFER_BYTES` needs no change (it is bytes per channel, 64 KB = 0.37 s of 176 KB/s stereo PCM16, refilled by `audio_update` every menu frame; the title stream is shut down before a level loads, `main.c` audio_shutdown). The staging code copies the menu files once (build_a10.py staging, `assets_build/disc` root); no separate disc 2 copy exists in the staging code: whether the disc 2 image carries music.dat is the image builder's question (+11.9 MB where it does).
* **Stream rates against the 16 KB stream buffers** (`dialogue.c CHANNEL_BYTES`; KOS refills one half when it is polled): dialogue 22050 Hz ADPCM = 11 KB/s (the cutscene stream of a stereo pak was the same: 22050 Hz left nibbles), buffer 1.49 s, half 0.74 s: no change in risk. Cutscene 44100 Hz mono ADPCM = 22 KB/s: buffer 0.74 s, half 0.37 s between required refills. The only long gaps are loads: `loading_read` polled the audio only when it redrew the loading screen (every 200 ms, plus the draw), so a worst gap near 0.3 s left about 70 ms; `src/loading.c` now calls the loading tick after every 64 KB chunk (tens of ms of GD-ROM; the poll reads from the disc only when a half buffer is due, so no extra reads). Not measured: the GD-ROM seek between the stream file and a load's file at each refill (a few hundred ms on a bad seek); if the boot log shows `Dialogue: voice stream stopped early` during a BSP switch of a baked scene, the fallback is `--cutscene-rate 32000` (16 KB/s, 0.5 s half buffer).
* **Sound effects:** see "Sound effect quality: per-class rates" below (the +50% asked for after this change).
* **Data to rebuild** (after the baseline image): the audio of a10, a30, a50, b30, b40 (`convert_audio.py` and `stitch_music.py` via build_a10 / build_map; `build_dialogue.py` rebuilds the indexes: entries get 22050 Hz and the cutscene entries one channel), the menu audio (`extract-menu-audio.py`: its fingerprint includes the script, so it re-extracts), then restage. `dialogue.c` needs no change (the rate and channel count come from each index entry, 4000 to 48000 Hz, mono or stereo). Host: `tests/test_audio_quality.py` (convert_one command lines, defaults), `tests/test_dialogue_census.py` (encoding rules, legacy and new estimates, a30 calibration when built).

## Sound effect quality: per-class rates (2026-10-22, tools and gate coded, host tested, data NOT rebuilt, not booted, not heard)

User request: raise the quality of the in-game sound effects by 50%. Retail effects are 22050 Hz (a30: 398 of 412 sfx tags; the other 6 are 44100 Hz stereo and already unplayable); the port stored every sfx permutation at 11025 Hz (`convert_audio.py --sfx-rate`) because the clips live in AICA sound RAM. OpenCE plays a sound at the rate of its tag (`sound_classes.c sound_class_names` gives the class of a tag; the rate is the tag's), so retail is 22050 and the 11025 was a Dreamcast RAM departure that this change takes back where the RAM allows.

* **What the runtime needs: nothing.** Each index entry carries its own rate (`sfx.c hw_load(buf, padded, e->rate)`, DCSX entry `rate u16`), pitch users scale by the entry's rate, and `entry_flags` already marks a clip over 65534 samples (the AICA 16 bit counter) as unplayable.
* **Tiers (`tools/audio/sfx_tiers.json`, data):** A = 16538 Hz (1.5 x 11025, the +50% asked for), S = 22050 Hz (retail), B = 11025 Hz (the old flat rate). A sound class not named in `steps` is B: every loop, vehicle, machine, ambient and unit-vocal class (their bakers, `ambient_bank.py`, `vehicle_audio.py`, `aivox.py`, keep their own rates), dialogue, music and scripted effects. `steps` is the upgrade order, most valuable first: weapon fire A, unit footsteps A, first person damage A, projectile detonation A, the other weapon sounds (reload, ready, overheat, charge, empty, idle) A, the impact classes A (projectile, particle, slow particle, object), game event A, device door A, then the S steps (weapon fire, projectile detonation, first person damage, game event, device door, unit footsteps). Class ids and names follow OpenCE `sound/sound_classes.c sound_class_names` (checked: 0 projectile impact, 4 weapon fire, 13 object impacts, 18 unit footsteps, 26 device door, 39 first person damage, 50 game event).
* **The AICA counter (`sfx_quality.clip_rate`):** rate = min(source rate, class rate); when that makes the clip longer than 65534 samples (minus 16 for the resampler's rounding) the rate drops to the highest one that fits, never below the old 11025 (or the source rate when lower). A clip that was playable stays playable; one that was too long stays as it was (tests prove it for every source rate and length, `tests/test_sfx_quality.py`). Counted from the retail tags: 24 (a10) and 39 (a30) sfx permutations lie between 3.96 s and 5.94 s; they get a rate between 11025 and 16538 instead of going silent. A stereo clip stays at the old rate (the engine cannot play it).
* **What fits (`sfx_areas.py`, the gate):** AICA sound RAM is 1728 KB per campaign BSP (pool 1856 minus the 64 KB of dialogue streams minus 64 KB margin, `sfx_budget_bytes`). The gate used to count only the play blocks (footsteps, ambient and vehicle loops, vocals; `pinned tags 0 KB`). It now also counts what `level.c` pins without an exporter saying so: every sound `weapons.json` names (the loops over `weapon_def`, `wpn_variant`, the projectile and response tables, the grenades, the vehicle guns, the melee sounds in the load of `level.c`) and the five HUD warning sounds (`hud_sound.c`, `export_map_info.HUD_SOUNDS`), at the clip's size at that class rate (`rates_sizer`: ADPCM is 4 bits a sample, bytes follow the rate). Flat 11025, resident per worst BSP (KB; the old gate showed only the play column): a10 895, a30 1533 (play 1159 + weapons 306 + HUD 68), a50 1162, b30 1243, b40 1273; the line is 1728 - 96 = 1632 KB (`margin_kb`, the lead's number: it stands for what the gate does not see, the machines' and controls' effect sounds, the scripted dialogue lines that are sound effects, the materials' melee sounds, and for the LRU cache that the on-demand clips (impacts, ambient details) cycle through).
* **The plan (`sfx_quality.plan_quality`):** the steps are taken in order and each one is kept only when every BSP of the map still fits under the line; one that does not fit is skipped and a cheaper later one may still go in. `sfx_areas.py` writes the result to `assets_build/<map>/sfx/sfx_quality.json` (PC only: class rates, every step with its cost in bytes and the worst BSP after it, the skipped steps, the worst BSP, the tier table's digest) and prints it. Dry run on the live (flat) data of the five maps, planned: a10 22 of 22 steps (worst BSP 895 -> 1164 KB), a50 22 of 22 (1162 -> 1530), b30 22 of 22 (1243 -> 1598), b40 20 of 22 (1273 -> 1626; weapon fire S and footsteps S skipped), a30 13 of 22 (1533 -> 1626: weapon fire A, projectile detonation A, weapon charge / empty / idle A, the particle, slow particle and object impact classes A, game event and device door A and S; unit footsteps, first person damage, weapon reload / ready / overheat, projectile impact and the S steps of weapon fire, first person damage and footsteps skipped, because a30_a has only 99 KB of room). The real numbers are in each map's `sfx_quality.json` after the rebuild.
* **Two passes, by design:** the plan needs the audio's sizes and the audio needs the plan. `convert_audio.py` reads `sfx_quality.json` (`--sfx-quality record`, the default: every step when there is none; `max`: every step; `off`: flat 11025) and writes the class rates it used into the manifest (`encoding.sfx_classes`, `sfx_tiers`) and the class, source rate and source samples into each sfx entry; `sfx_areas.py` plans from those (the estimate at the rates the audio already has is exact) and, when the audio was converted at other class rates, writes the record and stops with exit code 2: run `convert_audio.py --map X` again (about 6 minutes a map, `--jobs 1`), then the steps after it up to `sfx`. The second run finds the same plan and passes. When the exact total of the converted audio exceeds the line (the weapons + HUD list is a model of what `level.c` pins), the overflow is recorded as `penalty_bytes` and the next plan keeps that much clear. When even the flat rates exceed the line the build fails (`over`), as the old gate did above the budget. A manifest from before the tiers (an Alpha map not rebuilt yet) passes the gate on its exact totals and says so.
* **Departures, stated honestly:** (1) retail plays every sfx at its tag rate (22050); the port keeps 11025 for every class not in the table and for every step that does not fit (AICA RAM, 2 MB with 192 KB driver and 64 KB dialogue streams). (2) The gate's model of the pinned set is weapons.json + HUD only; the unlisted pinned sounds are covered by the 96 KB margin, not measured: a boot with VERBOSE audio rows on a30 and b40 (the two maps within 5 KB of the line) is the check. (3) On those two maps the LRU cache for on-demand clips can shrink to the 96 KB margin (a30: from about 195 KB at flat rates), and the on-demand clips (impacts) are 50% bigger: more reloads from the disc in a long fight, a clip larger than the free room fails to play. NOT measured, no hardware here. (4) Load time: the preloaded sets grow by the step costs (a30 about +93 KB, b40 +353 KB over flat); GD-ROM time not measured.
* **Not changed:** the aivox vocals, loops, ambient and vehicle baker rates, the dialogue and cutscene encodings of "Audio quality" above, `src/` (no runtime change).

## DISCOGRAPHY player (2026-10-24, coded, host tested, not booted, not heard)

DEPARTURE, not OpenCE (OpenCE has no music player); menu level only. The player plays one DCM file (`src/musicstream.h`) at a time on the title music's own stream: no second stream, no new
AICA RAM, the 256 KB read-ahead ring reused. `audio.c audio_player_open` swaps the file like `audio_music_cycle` does; `music_t.once` makes the file play once and then silence (the end is
read from `audio_player_ended`, so the 0.37 s of the AICA buffer never repeats the start of the track); LOOP 1 leaves `once` off and the stream wraps by itself. Pause stops the stream and keeps the
payload byte (`music_position`: bytes handed to the AICA minus about 48 KB it still holds, good to about 0.2 s); resuming `music_seek`s to that byte and starts the stream again. Leaving the page
calls `audio_player_close`, which opens the title theme again from its start. (2026-10-27: Svet Sinteze and AnniH8tion are gone and the arena copies below moved to `/cd/ffmusic`:
see "OUTPOST songs and FIREFIGHT's fight music".) Format of the songs: `tools/import-discography.py`, DCM2 PCM16 stereo 32000 Hz (79.8 MB per disc for the three),
chosen by the lead 2026-10-24 (44100 Hz would be 110.0 MB, 22050 Hz 55.0 MB). The track list, the albums and FIREFIGHT's (arena, wave) music table are `src/discography.h`. The arena copies
for FIREFIGHT: the campaign's own sound path (`dialogue.c`) plays AICA ADPCM clips from the map's index, not these files, and its four mono streams cannot coexist with the title stream. So
`tools/assets/discography_pack.py` (build step `discography-arena` of the FIREFIGHT host maps d40 and b30, after `dialogue` or `audio`) makes each song once more as a mono 32000 Hz ADPCM sound (the L + R
downmix, wav2adpcm as `convert_audio.py`) appended to the host's `audio/music.bin`, with a looping sound row that `dialogue_music_start(tag)` plays (tags `DISCOG_TAG_*` 0xFFF1 to 0xFFF3 in
`src/discography.h`; sound rows 0xFFE1 to 0xFFE3; the index needs tags below 65536 and sorted by tag, so they come last). A map with an index (b30: the stitched campaign music) gets the rows merged in
and the streams appended; a map with none (d40, whose campaign has no dialogue yet) gets an arena-only index and a `music.bin` of just these streams, and `build_map.stage_map` stages only those two
files for it (no stale `dialog.bin` / `cutscene.bin`). Running it again first removes its own rows and cuts `music.bin` back, so it is idempotent; a map whose pak was rebuilt underneath is refused. About
3.1 + 3.1 + 3.7 MB on the host's disc (b30 disc 1, d40 disc 2). A track change in the arena is `dialogue_music_stop()` then `dialogue_music_start(next tag)`: a cut, no fade. Whether the arena calls
`dialogue_init` on d40 (`map_has_dialogue` is false for it) is FIREFIGHT's side (`level.c level_firefight`). Not booted, not heard.

## OUTPOST songs and FIREFIGHT's fight music (2026-10-27, coded, host tested, not booted, not heard)

Her ruling 2026-10-27: her four songs (`import/music`, or the folder `OUTPOST_MUSIC_DIR` names) replace the fight music; Svet Sinteze and AnniH8tion leave the fights, the DISCOGRAPHY
and the discs; No God Amongst Men stays for TERMINUS. DEPARTURE, not OpenCE (OpenCE has no OUTPOST, no FIREFIGHT and no music player). `tools/assets/outpost_music.py` makes:

* **The stream files** (DISCOGRAPHY album DC EVOLVED, artist Jilted Valkyrie on each track; and the story reader): DCM2 PCM16 stereo **22050 Hz**, loop byte 0, in `assets_build/menu`.
  | song | file | length | bytes | sectors | discs |
  |---|---|---|---|---|---|
  | A ROOM WITH A DOOR | `dce_outpost_opening.dcm` | 198.00 s | 17,465,648 | 8,529 | both |
  | HOLD THE DOOR | `dce_outpost_covenant.dcm` | 148.45 s | 13,095,692 | 6,395 | 2 |
  | THE WELD GIVES WAY | `dce_outpost_flood.dcm` | 153.00 s | 13,496,648 | 6,591 | 2 |
  | THE LONG WATCH | `dce_outpost_endtheme.dcm` | 228.00 s | 20,111,648 | 9,821 | both |

  Why 22050 Hz: the DCM reader (`src/musicstream.h`) takes PCM16 only, at 22050, 32000 or 44100 Hz. At 32000 Hz the four are 93.1 MB, and disc 2 had about 72 MB of room
  after Svet Sinteze (12,266 sectors) and AnniH8tion (14,538) left and the host copies moved (below). 22050 Hz fits with 4,600 sectors to spare. A smaller stereo form
  would need an AICA ADPCM codec in the DCM reader (KOS `snd_stream_start_adpcm` exists): not done, a separate change.
* **FIREFIGHT's fight music**, `assets_build/menu/ffmusic/` (`dialogue_index.bin` + `music.bin`, 7,909,384 bytes, 3,863 sectors), staged whole into the root of BOTH discs
  (`build_a10.py` copies `build_map.MENU_DIRS`, `stage_discs.py ROOT_DIRS`). A DCDL v4 index of its own: mono AICA ADPCM at 32000 Hz encoded from her WAVs (No God Amongst
  Men from its DISCOGRAPHY DCM), the digital silence at each song's end cut to 0.1 s. Sound rows 0xFFE2 No God Amongst Men (194.61 s), 0xFFE4 HOLD THE DOOR (147.95 s),
  0xFFE5 THE WELD GIVES WAY (151.78 s); loop rows 0xFFF2, 0xFFF4 COVENANT, 0xFFF5 FLOOD, 0xFFF6 QUARANTINE (`src/discography.h DISCOG_TAG_*`). Every FIREFIGHT run, contract
  and range opens it first (`level.c dialogue_init("/cd/" FF_MUSIC_DIR)`, the map's own index when it is missing), so every contract map plays the side's song with no copy
  of its own. Before, each host map (b30, c40, d40, and disc 1's ffc40) carried 9,975,072 bytes of arena copies; `discography_pack.py` (the build step still named
  `discography-arena`) now takes them back out, and `build_map.stage_map` leaves an index the strip emptied (c40, d40) off the disc.
* **Gapless loops** (`src/dialogue.c`): the loop row bit LOOP_GAPLESS (2) makes `fill` read the next pass straight on into the running AICA stream (`chain_next`): no
  `snd_stream_stop`, no `fopen`, no prefill, no 0x08 padding, no gap. LOOP_PLAYLIST (4) swaps to the row's alternate loop sound after every pass: QUARANTINE plays HOLD THE DOOR,
  THE WELD GIVES WAY, HOLD THE DOOR ... from ONE copy of each. The ADPCM decoder carries its predictor across a join (this file's old reason to restart every loop), so the
  clips are cut to end in digital silence, where the decoder is at the state a fresh clip starts from: a model of the decoder (wav2adpcm's `ymz_step`) over each join
  gives at most 22 LSB (-63 dBFS) against a fresh start. `build_dialogue.py` never writes these bits: every campaign loop restarts as OpenCE's tags were ported.
  `tests/dialogue_gapless_test.c` records every byte handed to the AICA (both read paths). On the serial line each join prints `Dialogue: gapless loop <tag> goes on with sound <tag>`.
* **The story reader** (`src/outpost_reader_music.h`, `outpost_intro_play.c`): one song per document; the opening plays A ROOM WITH A DOOR looped under the 343 s scene (the
  timeline stays the one it was made for; `OI_INTRO_ROOM_ONCE`), THE LONG WATCH (document 29) plays once. A song the inserted disc lacks falls back to the reader's default
  theme (`OI_MUSIC_PATH`), then to the page's own menu song.

Not booted, not heard: the joins on the AICA, the stream margins of a 22050 Hz DCM, the ffmusic open on every contract map.

## Music streaming for the model viewer (2026-10-22, coded, host tested, not booted, not heard)

**2026-11-04, F-MUSIC-STDIO (CODED; timing/ear check open):** `audio.c::music_fopen`
sets `_IONBF` immediately after opening, before the probe seeks or reads. KOS
`fs_iso9660.c::iso_stat` reports a 512-byte stdio block; its `iso_read` direct
multi-sector path needs a sector boundary, at least 2048 bytes and a 32-byte
aligned destination. Installed newlib 4.6.0 `fread` uses the caller's buffer for
an unbuffered stream. This preserves the existing 64 KiB aligned ring requests
instead of dividing them through stdio's small buffer. No shared disc bounce
buffer, new thread, resident state or VRAM/AICA allocation. DCM1, DCM2,
`MUSIC_READAHEAD=0`, PCM bytes, rates, loop points and stream timing stay intact.
Failed buffer configuration closes the file and reports the existing open
failure. `test_music_stdio` checks setup before reads, cleanup, both formats,
both read-ahead modes and aligned 64 KiB caller requests; existing music tests
check loops, fades and accounting. These host tests do not measure CD commands
or fix acceptance. OpenCE `port/linux/src/dsound_sdl.c` keeps music in real-rate
DirectSound PCM packets and completes packets through `DirectSoundDoWork`;
this Dreamcast I/O fix changes neither submitted sound nor playback policy.

User request: the title music keeps looping through the DREAMCAST MAGIC loads ("Don't clear it while loading between models. Let it loop."), later a second song, "Under Cover of Night", at full fidelity. Findings and the census behind it: `<scratch>/gallery_music/FINDINGS.md` (scratch, not in the repo). Departure: OpenCE has no model viewer and no music change on request; the stream is a port construct (the title music was never an OpenCE sound).

**What changed (`src/musicstream.[ch]` new, `src/audio.[ch]`, `src/credits_play.c`, `src/assets.c`, `src/loading.c`, `src/main.c`).**

* **File format DCM2** (`tools/assets/dcmfile.py`, `src/musicstream.h`): `DCM2 | rate | loop byte | payload bytes | data offset (2048)` zero padded to 2048, then stereo PCM16 on a disc sector. A DCM1 file (16 byte header) still plays. `tools/extract-menu-audio.py` writes `menu/music.dat` as DCM2 now (the script's bytes are in its fingerprint, so the next run rebuilds the file; the data in `assets_build/menu` is NOT rebuilt by this change, the old DCM1 plays the same). Play order: byte 0 to the end, then from the loop byte for ever (title: intro once then the theme; a song: loop byte 0, the whole file).
* **Read-ahead** (`music_t`): 4 slots x 64 KB = 256 KB of main RAM (`memalign`, only while the music runs; `audio_shutdown` frees it, so a campaign does not carry it). `samples[]`, the AICA transfer buffer, shrank from 128 KB (an `int16_t[64 KB]` array of which only 64 KB was ever asked for) to 64 KB: net +192 KB while the music runs. Every disc read is one slot (64 KB, 32 sectors) and ends on a sector, so after the first read each starts on one (a DCM1 payload at byte 16, and the restart at the loop byte, start off a sector once; counted in the row). The AICA buffer is unchanged (64 KB per channel, `MUSIC_BUFFER_KB`; KOS allows 128 KB for stereo PCM16 at +64 KB main and +128 KB AICA RAM, not proven on Demul, so not the default). No memory for the ring: reads go straight to the buffer as before. Kill switch `-DMUSIC_READAHEAD=0`.
* **Why the margin got bigger.** KOS refills a half buffer when it is free (`snd_stream_poll`): 32 KB per channel = **371 ms** of 44100 Hz stereo PCM16 (176.4 KB/s). Before, every refill was a 64 KB disc read from inside the poll: a seek to the music and back (the model reads are unbuffered sequential reads that rely on "the CD stream goes on", `src/discio.h`) took about the whole 371 ms in the worst case. Now the poll only copies from RAM (the AICA took 64 KB: a `memcpy`) and the disc is read afterwards: a steady poll tops up one 64 KB slot (the pattern the title music always had), a load tick (`audio_music_loading_tick`) waits for two free slots and reads 128 KB at once, so the model pak reads are interrupted every 0.73 s instead of every 0.37 s, and the ring (1.49 s) rides out a worst-case read plus seeks (about 0.45 s, my estimate, not measured) with the AICA buffer still full behind it.
* **What the ring does NOT protect:** a gap between two pumps with no disc read in it (decode, texture upload, a frame draw) longer than half the AICA buffer (371 ms; certainly dry at 742 ms). `music_stats_poll` measures exactly that: the row `MUSIC poll gap max N ms (half 371 full 742) late L dry D | ring miss M | reads R (U off sector) gulps G max T ms` (`audio_music_stats_line`), and the serial line `<label> music underrun: poll gap N ms ...` (first 24 per reset). `late` = gap over the half (the ear may hear a hole), `dry` = over the whole buffer (certain), `ring miss` = the AICA asked for bytes the ring did not hold (a read the poll waited for).
* **Tagindex read** (`asset_tagindex_open`, `src/assets.c`): one 200 to 220 KB fread (0.3 to 0.4 s with the seek, the length of the half buffer) is 64 KB chunks now with the loading tick after each; `loading_set_tick` installs the tick for it too (`asset_set_read_tick`), so every map change that has a tick (the campaign's `dialogue_poll`, the viewer's music) is fed during it. Bytes identical to the single fread (`tests/assets_tagindex_test.c`).
* **Credits** (`src/credits_play.c`): reads any DCM header (the rate from the file; it was 22050 only). `tools/assets/export_credits_audio.py --rate 44100` and `build_map.py CREDITS_RATE` are the quality option; `credits.dcm` is staged to the disc ROOT (disc 1 and disc 2, and the dev image once), not to d40/audio; the roll plays `/cd/credits.dcm`, **on since 2026-10-23** (the user: "credits go"; `CREDITS_RATE = 44100`, the tool's own default stays 22050). At 44100 (the movie's own rate) credits.dcm goes from 15,444,496 to 30,888,976 bytes: **+15.44 MB on each disc** (the file sits in the root of both: `build_map.stage_credits`; the menu's CREDITS item plays it on either disc). The credits stream has no other disc reads; its half buffer is 371 ms (743 ms at 22050). Boot check: the music half buffer is now 371 ms, so a credits-art chunk read near 300 ms (docs/archive/campaign/CAMPAIGN_RUNTIME.md "CREDITS ART") is closer to a dropout than before; watch `CREDITS: music R refills, worst read M ms` on the first roll.

**Tracks and the API for the viewer** (`src/audio.h`; the viewer is `level.c level_gallery`, owned by 40):

| Call | Use |
| --- | --- |
| `audio_poll()` | every viewer frame and around plain reads (as `gallery_music_tick` does now) |
| `loading_set_tick(audio_music_loading_tick)` | instead of `gallery_music_tick` for the loading reads: 128 KB top-ups. The tagindex chunks tick it too |
| `audio_music_stats_reset("GALLERY")` | at viewer entry: counters to 0, the label of the serial lines |
| `audio_music_stats_line(buf, n)` | the VERBOSE row (replaces the `gallery_poll_ms` row) |
| `audio_music_track_count()`, `audio_music_track()`, `audio_music_track_name(i)` | 0 TITLE THEME (`/cd/music.dat`), 1 UNDER COVER OF NIGHT (`/cd/gallery_night.dcm`); the count is the tracks the disc has (1 until the song file is on the disc) |
| `audio_music_cycle()` | one action: next track on the same stream (no stop, no restart; the old track's last 0.37 s plays out; the new file is prefilled in about 4 reads), returns the new index or -1 (no other track). A file of another rate (a 22050 Hz DCM1 title music next to a 44100 Hz song) restarts the stream at that rate |
| `audio_music_set_volume(0..255)`, `audio_music_menu_volume(menu)` | the menu volume is applied by `audio_update`; the viewer keeps it (the volume lives in `audio.c`, untouched by the gallery) |

`main.c` keeps 40's guard (`action != 6`: no `audio_shutdown` / `audio_init` around the viewer) and starts the music again after the viewer if the stream died in it (a read error).

**The viewer's song.** `tools/extract-gallery-music.py night --pieces 1|2` writes `gallery_night.dcm` (DCM2, PCM16 stereo 44100, loop byte 0) into `assets_build/menu` (staged to the disc root with the other menu files). `--pieces` has no default: the user decides after listening whether the song is `night_trvl` alone (117.71 s, 20.77 MB per disc) or `night_trvl` + `night_trvl_lite` (223.10 s, 39.36 MB per disc). Source: retail `sound/music/misc/night_trvl` (a50 and c40, identical) and `night_trvl_lite` (c40), 44100 Hz stereo Xbox ADPCM decoded by ffmpeg, no resampling. Run once into a scratch folder to prove the format (2 pieces: 39,357,184 bytes, parsed by both readers); NOT built into `assets_build`, NOT on a disc.

**Not verified.** Nothing booted or heard. The ring's effect on a real GD-ROM or Demul; the longest gap between two pumps in the largest gallery load (the new row will say); free main RAM in the viewer (+192 KB while the music runs; a failed `memalign` falls back to the old direct reads); that 64 KB per channel is enough once the ring is in (the 128 KB option exists for that); the OST song really being the two tags (never heard).

## Real hardware: stream margins (2026-10-23, the tester's build 97 / 281ba47; coded, host tested, not booted)

The real-hardware tester (v0.3.0 build 97, commit 281ba47) reports crackly dialogue and music that jumps in level, worse with more actors on screen. No emulator shows it.
Read from the code, not heard. What a Dreamcast does that an emulator does not: the disc takes tens of milliseconds a command, a frame takes as long as the CPU needs, and
the G2 DMA into the AICA takes real time. Hypotheses, most likely first, with the evidence in the code and what the new rows will say:

1. **A stream ring runs dry (the main suspect).** Every music loop, cutscene sound and dialogue line is a KOS `snd_stream` ADPCM long stream (`AICA_SM_ADPCM_LS`, `snd_stream.c:602`):
   a 16 KB ring in AICA RAM (`CHANNEL_BYTES`) that `dialogue_poll` refills once per frame from the render loop (`level.c campaign_voice_poll`). KOS refills when half the ring has been
   played (`snd_stream_poll`, `snd_stream.c:788-845`: "reduce data requests"), so a poll may be late by half the ring: 22050 Hz ADPCM 743 ms, 44100 Hz 371 ms, 11025 Hz 1486 ms. The refill
   is a blocking `fread` from the GD-ROM inside the callback (`dialogue.c fill`). KOS iso9660 reports st_blksize 512 (`discio.h`), so each 8 KB refill is 4 single-sector GD-ROM
   commands, 8 for a stereo source (`fill` reads twice the bytes and keeps the left nibbles), and each command that misses the sector cache first aborts the disc's one CD stream
   (`fs_iso9660.c bread_cache`, `iso_abort_stream`). With four streams and the loaders on one drive a refill can be late by more than the ring: the AICA then loops the stale ring, and in
   long-stream ADPCM the decoder carries its predictor across the wrap, so the old data decodes with the wrong state: a burst of noise or a jump in level. Nothing in the engine noticed.
   Emulators read the disc instantly, so they never run dry. **e194d43 halved the margin** of the dialogue (11025 to 22050 Hz) and of the cutscene sounds (22050 stereo to 44100 mono).
2. **The prefill DMA race.** `snd_stream_start_type` fills both halves back to back (`snd_stream.c:544-545`) and `snd_stream_fill` calls the callback BEFORE it waits for the previous
   DMA (`:717` against `:727`), so the second `fill` writes into the one `c->buffer` the first G2 DMA is still reading: the first few hundred bytes (tens of ms) of every line and
   every music loop restart can be replaced by the next block's. An emulator finishes the DMA at once. Fixed by ping-pong output buffers (07_audio_pingpong).
3. **A bogus play position.** The ARM firmware reads each channel's position through the shared monitor register after a 20 nop wait (`arm/aica.c:238-250`) and `snd_stream_poll` trusts it
   to decide what to overwrite. A stale value makes KOS refill too early (it overwrites audio that has not played) or too late. Only hardware can say; the rows count refills asked for
   "too early".
4. **Voices cut off.** KOS plays a one-shot on the next channel of a round robin over the 64 AICA channels that nothing holds, without asking whether it is still sounding
   (`snd_sfxmgr.c find_free_channel`); four streams and every loop take channels away. More actors: more footsteps, vocals and shots, more cut-off sounds (a click) and, at full
   level, a hard-clipped mix. Emulators clip softly.
5. **Volume registers.** The ARM firmware takes the volume as a `uint8` (`arm/aica.c:84`, `:160`): 256 wraps to 0 and -1 to 255 (the loudest). Every caller clamps today (`sfx.c`
   `sfx_play_entry`, `quant_vol`, `dialogue.c apply_volume` at most 255), so this is not the cause; the volume writes per second are counted in case a second writer (the ducking of
   6c65f10) disagrees.

**The rows** (VERBOSE, two rows `AUDIO` and one `SFX`; the same counts print on the serial port once per underrun):
`AUDIO n live  margin min M ms  dry D (R runs)  late L  early E  tight T` and `AUDIO gap max G  fill max F  poll max P  frame max W ms  vol V/s (pk)  steals S`.
- **margin** is the audio still buffered in the AICA ring, from a wall-clock model (`audio_diag.h`): samples handed to KOS divided by the rate, minus the time since the key-on. It is
  exact whatever made the refill late. A fresh ring is 1486 ms (22050 Hz) and the lowest healthy value is about half of that. **dry D** polls found it below zero: a real underrun, **R runs**.
  **late L**: polls more than half a ring after the previous. **early E**: a refill KOS asked for with more than three quarters of the ring unplayed (hypothesis 3). **tight T**: a refill
  that arrived with under an eighth left.
- **gap max** the longest time between two polls of a live stream; **fill max** the longest `fread` inside one refill (the disc); **poll max** one whole `snd_stream_poll`
  (fill and DMA wait); **frame max** one `dialogue_poll` (every stream); **vol V/s** `snd_stream_volume` calls in the last second (duplicates are skipped, counted as `skip`);
  **steals S** sounds that replaced a stream still playing.
- `SFX n plays P/s (pk)  voices pk V of F free  steals S  loops L  pkts K/s`: one-shot plays per second, the most voices at once (from each clip's own duration) against the channels the
  round robin has left, plays that found no free voice (a sound cut off), looping voices and the AICA packets their updates cost.

Reading a boot: `dry > 0` with a large `gap max` or `fill max` is hypothesis 1 (then the disc: `fill max` tens of ms per refill); `dry > 0` with small ones, or `early > 0`, is 3; `dry 0` and
`steals` or `voices pk` above `free` is 4; all quiet while it crackles points at the data or the mix, not the refill. Not verified: any of it on hardware.

**07_audio_pingpong (hypothesis 2).** `dialogue.c fill` writes alternate halves of the channel's 32 KB buffer (`flip`), each a whole KOS request of half the ring (a stereo source reads twice that
into it and keeps the left nibbles in place). The G2 DMA of block n reads one half while block n + 1 is written into the other; block n - 1's DMA has ended before block n's began (`stream_sem`).
No memory is added. The host test's fake KOS now prefills as KOS does (two requests of 8192) and checks that the second block does not touch the first.

**07_audio_pollmid (the early refill before a long frame).** KOS refills a ring only when half of it has been played (`snd_stream_poll`, "reduce data requests"), so there is no earlier refill to ask for
through `snd_stream`: the lever is how often the poll comes. `dialogue_poll` ran once per frame after the update; a frame is the update plus the draw, 100 ms or more with many actors. It now also runs
right after `render()` in the gameplay loop and in the in-level cutscene loop (two lines in `level.c`), so the longest stretch a ring goes unchecked is the update or the draw, not both. A poll that
has nothing due is one position read and a compare per live stream. The `gap max` row says what the stretch was.

**07_audio_readahead (hypothesis 1, the disc).** A refill read its 8 KB (16 KB for a stereo source) with `fread` on a plain `fopen` file: KOS reports st_blksize 512, so stdio reads 512 bytes at a
time and each 2 KB sector is its own GD-ROM command, each cache miss aborting the drive's CD stream first (`fs_iso9660.c bread_cache`, `iso_read`). `src/streamread.h` reads whole sectors, from a sector
boundary, into a 32 byte aligned 16 KB STAGE (the half of the channel's 32 KB buffer that the output halves do not use) with one `fread` of an unbuffered file (`setvbuf _IONBF`, as `discio.c` does for
the loaders; only that read shape takes KOS's multi-sector path, `iso_read` `read_loop` / the CD stream). A refill then copies out of the stage (a stereo clip keeps its left nibbles there), and the
stage is read again only when a refill runs past its end: one command per 16 KB, half a command per refill for a mono clip, one for a stereo, against 4 and 8. The reads end at the end of the clip's last
sector. Memory: none added (the stage is the buffer's second half; the output halves are 8 KB, KOS's largest request). `-DDIALOGUE_READAHEAD=0` is the kill switch (the old plain fread, into the same
stage). Host tested byte for byte against the pak, for stereo and mono clips at offsets that are not on a sector, in both modes (`tests/streamread_test.c`, `tests/dialogue_test.c`).
**Not verified on hardware:** that an unbuffered `fread` of an aligned stage really reaches `iso_read` as one multi-sector request on the toolchain's newlib (it is the shape `discio.c` relies on for the
loaders, boot pending there too), and how much a refill's time falls; the `AUDIO disc` row counts the reads and KB, and `fill max` is the time. An image with the kill switch compiled in is the A/B.

**Ring margin: what it costs to buy more** (the dialogue ring halved by e194d43: 11025 Hz 1486 ms to refill, 22050 Hz 743 ms, 44100 Hz 371 ms; the ring is 16 KB of ADPCM, 32768 samples, refilled at half).
- *Larger ring.* KOS allows 32,704 bytes for ADPCM (`SND_STREAM_BUFFER_MAX_ADPCM`): double the margin (1486 / 743 ms at 22050 / 44100 Hz). AICA RAM +16,320 bytes a stream, +65,280 for the four, taken from every
  map's sfx budget (`sfx_budget_bytes`, `tools/assets/sfx_areas.py` DIALOGUE_STREAMS: a30 had 99 KB of room), so sound-effect quality steps are lost on the tight maps. Main RAM: KOS then asks for 16 KB a
  refill, so the output halves are 16 KB each and the stage 16 KB more: 48 KB a channel, +64 KB for four, which c40_b (1,326 B of headroom in the 11.0 MiB floor) does not have. Not done; needs the
  space phase.
- *Lower the rate where a refill can be late.* The cutscene pak at 44100 Hz mono has the thinnest ring (371 ms); at 22050 Hz it is 743 ms for half the bytes. No memory; a quality step the user chose (e194d43).
- *Fewer, bigger disc reads* (this patch) takes the disc out of the lateness; the frame still bounds it.
- *Poll twice a frame* (07_audio_pollmid) halves the longest unchecked stretch.
- *An earlier refill* than KOS's half-ring rule cannot be asked of `snd_stream`; it would mean our own stream poll (read the AICA position, refill at a quarter), a replacement of `snd_stream_poll` for the four
  streams. Worth it only if the rows show `dry` with small `gap max` and `fill max`.

**07_audio_startcost (a stall the rows did not see).** Every dialogue line and every music loop restart (the loop is a stop and a new start of the same clip, `dialogue_poll`) runs `start_channel` in
the frame: `fopen` of the pak (the iso9660 path walk reads directory sectors the 2 KB cache may have lost), the sizes, the KOS prefill of both ring halves (16 KB, 32 KB of raw bytes for a stereo clip: with the
read-ahead one stage read or two), the queue. `start max` on the third AUDIO row is the longest whole start. If it is tens of ms or more on hardware, the next step is to keep each pak open once instead of
opening it per sound (the streams would share a file position the stage reader already tracks) and to start a loop's next pass before the old one ends; not done, the number first.


## OUTPOST voices (2026-10-25, coded, host tested, SH4 syntax checked, not in an image, not booted, not heard)

**Halo: DCE DEPARTURE, not OpenCE.** OpenCE has no Halo 2 and no OUTPOST (docs/archive/outpost/OUTPOST.md section 2). The characters' combat lines are the Halo 2 campaign's own marine and sergeant dialogue, imported at build time from the user's disc.
No OpenCE function is replaced: the campaign's unit vocals (`aivox.c`) are untouched, and nothing here runs outside a FIREFIGHT run that sets a cast.

### Data (`tools/assets/h2snd.py`, build step `outpost-voices` on c40 / d40 / b30, before `sfx`)
- 8 voices, one per Halo 2 bank (`sound\dialog\combat\<bank>`): male `marine_perez`, `marine_aussie`, `marine_timid`, `marine_cross`, `sgt_gruff`, `sgt_cautious`; female `marine_tough`, `marine_sassy` (found by the `hlmt` references of the male and female marine models, the Halo 2 notes
  `h2_voices_and_marines`). Never a named character (`miranda`, `cortana`, `masterchief`, `sgt_johnson`, `specops_com`).
- Format of the source, read off the data: every leaf is 32000 Hz mono Xbox ADPCM (`snd!` rate index 2, encoding 0, compression 1). The tool joins a permutation's gestalt chunks, decodes with `convert_audio.ima_wav` + FFmpeg, resamples to **8000 Hz** and encodes with KOS `wav2adpcm`
  (4 bit AICA ADPCM, 4,000 B/s). `--rate` changes a host; the departure from the plan's 11 kHz is the measured fit (docs/archive/outpost/OUTPOST.md section 2.3).
- 11 events (`EVENTS`, the twin of `src/outpost_voice.h`): hurt (`20_cry` pain, pain_mdm, pain_mjr), death (`dth*`), surprise (`21_yelp`), sighted (`01_alert`), danger (`02_danger` warn*), kill (`07_exclaim` chr_kllfoe*), taunt (`16_taunt` tnt*), thanks, ok (`12_respond`),
  vehicle (`14_vehicle` entervcl*), ally down (`07_exclaim` lmnt_deadally). Per event the shortest permutations of at least 0.2 s (`choose_clips`: the shortest of each leaf first, a second clip of a leaf only after every leaf gave one), a few per event in the **full** form (16 clips a
  voice) and one of each of hurt / death / surprise / sighted in the **trimmed** form. A bank with no leaf of an event has no voice for it (tag 0). **Not mapped on purpose:** jump and reload (Halo 2 has no leaf for them) and the orders (the chat text speaks).
- Output (`assets_build/<map>/`): `outpost/clips.dat`, `sfx/play_blocks_outpost.json` (read by `sfx_areas.py` with the other exporters' side files), `sfx/outpost_voice.bin` (DCOV: 20 B header, 148 B a voice, two forms of block name, aligned bytes, 11 tags), `outpost/voices.json` (the report). Staged with
  the other `sfx/*.bin` (`disc_sfx_files`), so `ffmaw` / `ffc40` carry it too.
- **Two blocks per voice, `bsps: []`.** A block is whole or absent (`sfx_preload_block` fails whole), so the trimmed form is its own block with its own tags. An empty area list keeps the 16 blocks out of `sfx_areas.py`'s per-BSP residency report, which counts a `bsps: null` block in every area and would add
  about 430 KB to each BSP of the host's campaign (a failed build or a lower sound quality step) for sounds only a FIREFIGHT run loads. The runtime does not ask `sfx_block_in_area`: a FIREFIGHT run's area matches no index area.
- No Halo 2 map (the `h2map.require_maps` rule), or `--census` run read-only: the exporter prints the extract command, removes its stale outputs, and the characters are silent; nothing else changes.

### Size (8000 Hz, `outpost/voices.json`)
| voice | full block | trimmed block |
|---|---|---|
| marine_perez / aussie / timid / cross | 44,928 / 39,200 / 50,592 / 52,896 B | 7,968 / 6,688 / 7,520 / 6,656 B |
| sgt_gruff / sgt_cautious | 55,904 / 50,912 B | 6,784 / 7,872 B |
| marine_tough / sassy (female) | 48,160 / 45,952 B | 6,688 / 6,688 B |
Disc: `sfx_play.bin` grows by about 433 KB a host (both forms of all 8 voices). AICA: a run holds at most four voices.

### Runtime (`src/outpost_voice.c`, hooks in `level.c`)
- `ov_load` reads the DCOV table, `ov_set_cast` (called by the OUTPOST roster / profile code, not by `level.c`) names the voice of each of the four characters (0 the player, 1..3 the bots), `ov_prepare` loads them. **No table or no cast = nothing loads and nothing speaks.**
- **The voices give way to the vehicle** (the 1:1 rule): `ov_prepare` runs at the END of the FIREFIGHT sound load, after the weapons, the vehicle loops (which load first in FIREFIGHT), the footsteps and the vehicle sound. Per character in order (player first, then slots 1, 2, 3) it loads the full block when
  `sfx_budget_bytes() - sfx_resident_bytes() >= bytes + 16 KB`, else the trimmed block under the same rule, else the voice stays silent; a block that `sfx_preload_block` refuses falls through the same way. Two characters with one voice share it. So the highest slot's voice is dropped first, a voice loses its
  taunts, cheers and answers before its pain, death, yelp and alert, and the player's own voice is the last to be touched. The serial line `OUTPOST voices: N of M loaded, X KB free` reports it.
- Measured against the free AICA RAM after the engine loops and the footsteps (host replay of the FIREFIGHT preload, docs/archive/firefight/FIREFIGHT.md "Sound budget"): c40 47,842 B: four trimmed voices (about 28 KB, 19 KB left); d40 / `ffmaw` 248,889 B: all 70 possible four voice casts load four full voices; b30 305,039 B (stone) and 229,957 B
  (the beach arena's water footsteps): the same, 19.6 KB left in the worst cast. The real number is the VERBOSE audio row of one boot.
- Speaking: `ov_say(character, event, tick)` returns the sfx tag or 0 and keeps the rules in one place: a per-event cooldown (hurt 45 ticks, sighted 150, taunt 300, ...), and a character that is still speaking is cut off only by a more important event (death over pain over the rest). `level.c ff_say` plays it
  (`sfx_play` for the player, `world_sound` at the bot's position for a bot).
- Events wired (FIREFIGHT only): a bot hurt / sighting / scream and the player hurt (`combat_event`), and the allies' events (`firefight_ally_event`: a downed bot or player cries out and a living mate calls it down, death, revived = thanks, a bot's kill = a cheer). Not wired yet (no event exists to hang them on):
  taunt, ok, vehicle entry, danger; the table and clips are there.

### Not verified (needs the dev image, the user's ears)
Nothing here was heard or booted. The by-ear check that the two female banks sound female and the six male banks male is hers: `python tools/assets/h2snd.py --census --listen <folder>` writes one WAV per sampled leaf at the source rate. The 8 kHz clips' quality is unheard. The resident cost per host is
predicted from a replay, not read from a boot.

## Sentinel sounds (2026-10-25, coded, host tested, not booted, not heard)

A sentinel's weapon trigger has no firing effect in OpenCE (`weap characters\sentinel\sentinel`), so its shots make no muzzle sound: the port used to play the pistol's gunshot on every beam shot (30 a second) and now plays none. What a player hears of the beam is the impact sound of the response effects (`sound\sfx\vehicles\sent_laser_impact`, already emitted by the hitscan, rate limited by `impact_sound_ok`). The two hum loops on the sentinel's biped (`sent_laser`, `sent_engine`, within 8 wu) are the next section.

## Sentinel hum (2026-10-25, coded, host tested, SH-4 syntax checked, banks baked in a scratch copy, NOT in an image, not booted, not heard)

**What OpenCE has** (the tags of c10, c20, c40 and d40, the same on every sentinel bipd; `tests/test_sentinel_hum.py` reads them): `bipd characters\sentinel\sentinel` has two `lsnd` attachments and four functions.

| attachment | loop (`snd!`) | function | reads | gain, pitch, distance |
| --- | --- | --- | --- | --- |
| `sound\sfx\vehicles\sent_laser` | `sent_laser_loop` (c40 142: 3 permutations, 22,050 Hz) | 1 (`b out`): linear, turned off with function 3, deactivates at 0 | `b in` = unit function `aiming change` | gain 0.2, pitch 1.0 -> 1.5, 1.4 .. 8 wu, 1 s fades, class `vehicle engine` |
| `sound\sfx\vehicles\sent_engine` | `sent_engine` (c40 144) | 2 (`c out`): linear, turned off with function 3, `does not deactivate below lower bound` | `c in` = biped function `flying velocity` | gain 0.2, pitch 1.0 -> 1.3, 1.4 .. 8 wu, 1 s fades, class `vehicle engine` |
| (function 3) | | 3 (`d out`) | `d in` = object function `alive` | turns both off when the sentinel is dead |

So a hovering sentinel hums its engine (always audible while alive; its pitch follows its speed) and its laser hums only while it turns (aiming change above 0, pitch up with the turn rate).
OpenCE source of the inputs: `objects/objects.c` :2362 `object_export_function_values` (alive = 0 when the dead bit is set), `units/units.c` :5883 (aiming change = the angle between this tick's and last tick's aiming vector / (`aiming_velocity_maximum` / 30), pinned 0..1) and :1154 (the function reads it), `units/bipeds.c` :982 (flying speed = |translational velocity| / (`flying_velocity` / 30), pinned 0..1). Constants: `flying_velocity` 2.25 wu/s (the tag editor's `max velocity` of a flying biped), `aiming_velocity_maximum` 2 pi rad/s.

**What the port does.**
* `tools/assets/vehicle_audio.py actor_census`: a bipd tag under `\sentinel\` that an encounter's squad or a free biped places and that has `lsnd` attachments becomes a type row of `vehicle_type` 0xFE (after the machine types), `modes[i]` = [object, unit, biped] enum indices of incoming value i, its machine-table row keyed by the biped's MODEL tag (the spawn rows' `model_tag`: one row serves sentinel, defensive, shielded and major). The baker refuses a sound chain that reads any other mode (the monitor's `monitor_amb` / `monitor_move` read periodic functions the runtime does not evaluate: not baked). The loops are the vehicles' loop blocks (`vehl<n>`, one clip each: mono AICA ADPCM at 11,025 Hz, the longest permutation, as every vehicle loop) for the BSPs of the placements (the encounter's `manual` or `precomputed bsp index`). DCVF stays version 3 (a new row type; the runtime refuses a machine row that names a vehicle type).
* `src/vehsound.c`: `vehsound_actor_type` / `vehsound_actor_count` / `vehsound_actor_mode_value`; the same function chain, fades, `limit_pitch`, class tier, distance law and voice choice as every vehicle loop; `vehsound_machine_reach` culls a sentinel past the loops' 8 wu + 8 wu margin (no state at all); a loop that leaves the 8 wu range fades out over 2 s (OpenCE's `sound_inaudible_fade_out_time`, as every vehicle loop).
* `level.c vehicle_sound_frame`: the `SH_MAX_SOURCES` (4) nearest sentinels whose loops can reach the listener are handed over each frame (`src/sentinel_hum.h`): alive = not `GP_DEAD`, aiming change = the actor's yaw change per tick against 2 pi rad/s over 30 (`sh_track`), flying speed = |`vel`| against 2.25 wu/s over 30; not in cutscenes (their actors are scripted elsewhere). A dead sentinel turns both loops off and they fade out (1 s).
* FIREFIGHT (FORERUNNER runs, the only side with sentinels; hosts c40 and d40): the hum clips are NOT part of `vehsound_load` (the area "ff" has no block); `vehsound_preload_actors` reads them after the weapons, the vehicle clips and the one-shots, each clip only when the AICA budget still has room (same rule as `vehsound_preload_shots`: a hum that does not fit is silent, and no weapon, vehicle or tyre sound is lost). OUTPOST's bot voices (`ov_load`, FORERUNNER is an OUTPOST side) are loaded after it and drop when they no longer fit, as the plan says voices come last: the 34,096 B can cost a voice, never gameplay sound. The serial line `FIREFIGHT vehicle sound: ... + N B of sentinel hum` reads N: 34,096 when both fit. The campaign uses the area rule (the block loads with the BSP's other loops).

**Budget.**
* **Voices: none added.** The hums share the vehicle path's `VEHSND_VOICES` (2) with the Warthog / Ghost / machines (`SFX_MAX_LOOPS` 9 = ambient 6 + weapon charge 1 + vehicles 2; FIREFIGHT has no ambient loops, so its 6 stay idle). All of them are class `vehicle engine` (tier 3), so the loudest pairs win: a sentinel at 2 wu beats one at 6 wu (host test: 4 loops, 2 voices, only the nearer sentinel's laser and engine play; when it dies the farther one is heard); a louder vehicle or machine loop takes a voice from a hum by gain (not tested against a real Warthog). At most 2 hums sound at once (one sentinel's two, or one of each of two); the 8 wu cull and the 4-source cap bound the state (4 sources x 2 attachments = 8 candidates a frame, no new allocation).
* **Sound RAM: 34,096 B per BSP that has a sentinel** (`sent_laser` 20,792 B + `sent_engine` 13,304 B, from the real bake). Per map (`vehicle_audio_report.json`, before -> after, worst loop area): c10 `c10_exteriorb` 53,296 -> 87,392; c20 all four BSPs 72,536 -> 106,632; c40 `c40_a` 159,304 -> 193,400, `c40_a3`, `c40_b1`, `c40_c`, `c40_c2` +34,096 each (worst area 169,888 -> 193,400); d40 `d40_terrain` 203,388 -> 237,484, `d40a`, `d40b`, `d40c`, `d40e` +34,096 each. Disc: +34 KB of `loops.bin` and +300 B of `vehsfx.bin` per map (c10 1,460 -> 1,776 B, c20 964 -> 1,264, c40 2,964 -> 3,280, d40 3,568 -> 3,868). Main RAM: the 300 B bank; the state tables are the existing static ones (`MAX_STATES`). In the campaign the loops load with the vehicle loops after ambience (a map that overfills the sound budget loses vehicle sound first, as before); in FIREFIGHT after the weapons.
* **A FORERUNNER wave with any number of sentinels alive** (or two in a mixed wave): the 4 nearest are handed over, at most 2 voices sound, 0 B extra RAM beyond the two clips; with 2 sentinels alive their 4 loops compete for the 2 voices (nearest first).

**Departures (Halo: DCE DEPARTURE) and what is not proven.**
* 2 voices for all vehicle, machine and sentinel loops (the AICA has 9 loop voices and ambient.c keeps 6): OpenCE has no cap.
* The aiming change is the YAW change of the tick: the port keeps a yaw, not an aiming vector, so a sentinel that only pitches its aim (the campaign sentinels hover and aim in place) does not hum its laser. HYPOTHESIS: the numbers OpenCE's AI would produce are not traced. The flying speed is the actor's velocity: FIREFIGHT's sentinels fly (`firefight_sentinels_tick`), the campaign's hover (speed 0: the engine hums at its lowest pitch, as OpenCE's hovering sentinel's would).
* One clip per loop (the longest of the 3 permutations, 11,025 Hz mono ADPCM, as every vehicle loop): OpenCE chooses among the permutations and plays 22,050 Hz.
* Nothing was booted: the loudness against the weapons, the Warthog and the music is unheard; the ARAM fit on c40 / d40 FIREFIGHT is read from the serial line on the first boot (best effort: a clip that does not fit is silent).

## Zoom sounds (2026-10-29)

- OpenCE: `units/units.c:5814-5851` (unit_update) plays the weapon tag's `zoom in sound` (level on) or `zoom out sound` (level none) for the local player when current_zoom_level changes, `unspatialized_impulse_sound_new(sound, scale)`, scale = level / (zoom_level_count - 1) when there is more than one level (so the first zoom of the two level sniper is scale 0, silent; the source), else 1; `unit_unzoom` (`units.c:6336-6376`) plays the zoom out sound at scale 1. Tag fields `items/weapon_definitions.h:216-217`.
- Port: weapons.bin v10 (`wpn_def_t` 200 -> 208 bytes: `zoom_in_sound`, `zoom_out_sound`, export_weapons.py), `level.c zoom_sound_frame` (one compare of zoom_level a frame, campaign and OUTPOST), sounds preloaded for the weapons that zoom. The shipped pistol and sniper tags both name `sniper_2x_zoom` (zoom in) and `sniper_10x_zoom` (zoom out).
- AICA: 2017 + 3361 bytes ADPCM (both already in every map's common sfx group), about 5.4 KB of the 1728 KB budget; a map that cannot fit them loses them first (preload_sound fails quietly), nothing else gives way.
- Not booted. Needs the weapons.bin rebuild of every map.

## Squad lines at their speaker; per-permutation gain (2026-10-30, coded, baked, not booted)

- **Conversation lines** (`ai_conversation`, OpenCE `ai/ai_communication.c` ~5360-5445, `units/unit_dialogue.c:1032`): the compiled `dialogue` event now carries `aux = 0x10000 | conversation << 8 | participant`. `level.c campaign_voice_poll` resolves the participant (an encounter of `ai.bin`) to the nearest living unit of it, plays the line with `dialogue_play_at` from that unit's head with the class `scripted_dialog_other` distances (3 wu to 20 wu, `sound_classes.c`), feeds the camera to `dialogue_spatial_update` every frame, and cuts the line when the unit dies or is gone ("unit died, aborting", :5150). A line with no participant, a disembodied voice or no resident unit plays as before (centred). Not done: the wait for nearby listeners (`wait_until_everyone_nearby`), `trigger_distance`, the run to the player, and pain/death speech pre-empting the line.
- **Permutation gain** (`sound_manager.c :2332-2392`): `sfx_index.bin` is DCSX version 3: after the block table a gain table `{entry u32, gain x1000 u16, pad u16}` for the entries whose manifest gain is not 1 (a10 after the gain-modifier fix: 452 of 1346). `sfx_play_entry` multiplies the volume by it. The class live-count / gap table is done (class byte in the entry flags bits 8-15, see "Audio parity pass 2").
- **Music fades** (lsnd `fade in duration` / `fade out duration`; a10's gameplay music has fade outs of 8 s) are NOT done. Design: pack the fades into `loop_t.reserved` bits 4 to 15 in half seconds (the loader's mask must accept them), read from the lsnd tracks (offsets 8 and 12 of the track block) by `build_dialogue.py`, ramp `channel.fade` in `dialogue_poll` and delay the stop until the ramp ends. It needs the audio manifest to carry the fades, so the audio steps run again.

## Audio parity pass 2 (2026-10-30, coded, baked, not booted)

- **The gain discrepancy (525 vs 22) is fixed.** The converter kept only the permutation `gain` (23 of 6139 manifest rows are not 1) and dropped the snd!'s `gain modifier` (halotags `random gain modifier`, sound_definitions.h `gain_modifier`: 0.85 on 995 of a10's 1468 sounds, 0.5 on 104). OpenCE plays a permutation at `permutation gain x gain modifier` (sound_manager.c :2332-2392); `tools/assets/sfx_areas.py` now multiplies both into the sfx gain table (a10: 452 of 1346 entries; dialogue already applied the modifier in `build_dialogue.py`). Loop entries are not in the table.
- **Class limits** (sound_classes.c): the entry flags bits 8 to 15 carry the snd! sound class; `sfx.c class_admit` holds at most `maximum per definition` (4 for most classes, 6 projectile impacts) live instances of one definition and lets a newer one take the oldest only after the class's `preemption_time` (60 ms to 1 s). `sfx_play_entry` also ducks every non-dialogue class by `dialogue_duck_factor` while a dialogue class plays (sound_manager.c :3429-3445). The live instances sit in one static pool of 96 records (12 B each, 1.1 KB, no heap; a per-tag ring would have cost 40 B x 691 tags = 27.6 KB heap on c40). Not done: `maximum per object`.
- **Music fades**: the lsnd's `fade in duration` and `fade out duration` are packed into `loop_t.reserved` (half seconds, bits 10-15 and 4-9), read from the source lsnd tags by `build_dialogue.py` (and written to the manifest by `convert_audio.py` on its next run); a start fades in, a stop fades out and then plays its tail. a10_01 and a10_06 fade out over 8 s. The alternate swap is still a cut.
- **`stops_music`** (lsnd flag bit 2, game_sound.c:758): `reserved` bit 3; starting such a loop (a50 1, b40 2, c40 1, d20 3, d40 5) stops the other scripted music first (with its fade). `sound_looping_set_scale` is used by no script.
- **Underwater**: the camera entering or leaving water plays the matg `enter_water` / `exit_water` one-shot (sound_manager.c :3840-3905). The muffle is a DirectSound filter, not a volume, so nothing else is done.
- **Checkpoint sound** plays at full volume; its level is the sound's own gain.

### Friend died (vocalizations 96 and 101), 2026-10-30, coded, baked, not booted

OpenCE: `ai_handle_death` (ai/ai.c :940) raises `ai_communication_event(_ai_communication_death, unit, killer, hostility, damage)`. Two rows of `global_dialogue_table` (ai_communication.c :1131-1137) have the protagonist type FRIEND, so a witness speaks, not the dead unit: 96 (any hostility) and 101 (hostility enemy and cause race player, i.e. the player killed it). The witness is `ai_communication_find_global_actor_to_talk` (:2379, maximum distance 10 wu, mode friend = not an enemy of the dead unit's team, near-player rating 0 refuses, weight 10 + 5 x rating, the unit must be able to speak the line, the dead unit itself never), then the same possibility loop as the sighted lines (team clocks, repeat, scripted-dialogue gate, weight x rating) with the 0.8 s `communication_play_delays` for the friend protagonist. Port: `src/aivox.c run_friend_died` + `choose_line`, queued from `level.c voice_event` with the killer (`death_source`) and hostility.

Departures: (1) OpenCE requires the witness to know the dead unit through its props; the port has no prop memory, so it is a distance test (10 wu from the dead unit or its killer). (2) Only the hostilities none, self, friend, enemy exist (the allegiance-betrayal rewrite to "traitor" is not ported, `ai_communication_event` :5900-6010). (3) The usage `groups` (close friends / area friends) are not tracked. (4) The witness is picked once for the first row that passes, by the 96 line (OpenCE finds the friend once per event, :6420), so a friend without 101 can win and row 101 is then silent for that death. (5) The other 24 death rows (49-75: the dying unit's own remarks by killer race and damage; 97-105) and `ai_handle_unit_effect` (the death scream that alerts neighbours: AI perception, with docs/archive/feature/PERCEPTION.md) are not ported.

**AICA budget (hardware limit, every PLAY_MODE) and the rule "existing sounds must not get worse".** 96 and 101 are `optional_slots` in `aivox_plan.json`: one shortest clip each. (1) Under the vocal bank cap (`bank_cap_kb` 416, a30 500) the export drops 96 first, then 101, from the largest voice of an over-cap BSP, one voice per step (a voice is one block shared by every BSP that loads it); a BSP still over with none left fails the export. (2) The sfx step fits the sound-effect quality ladder (22 steps of `tools/audio/sfx_tiers.json`) into 1728 KB per BSP minus margin after the vocals, so the lines can cost effect quality. Measured per map by baking the vocals without 96/101 and with them and comparing the steps that fit (`sfx_areas.py`, read as a plan; the greedy fit is not monotonic, so the sets are compared, not only the count):

| map | steps fit without the lines | steps fit with them | what the lines changed | decision |
|---|---|---|---|---|
| a10 | 22 | 22 | nothing | lines on |
| a50 | 22 | 22 | nothing | lines on |
| c20 | 22 | 22 | nothing | lines on |
| d20 | 22 | 22 | nothing | lines on |
| d40 | 21 | 21 | nothing | lines on |
| a30 | 12 | 14 | loses weapon fire (class A rate) for three smaller steps | lines OFF |
| b30 | 21 | 20 | loses first person damage (S) | lines OFF |
| b40 | 13 | 14 | loses weapon ready (A) for two smaller steps | lines OFF |
| c10 | 19 | 16 | loses projectile impact, slow particle impacts (A), projectile detonation (S) | lines OFF |
| c40 | 15 | 12 | loses first person damage, weapon charge, weapon idle (A), projectile detonation (S) for weapon ready (A) | lines OFF |

"OFF" is `maps.<name>.exclude_slots` in `aivox_plan.json`; those maps were re-baked (aivox, then the sfx step) and fit exactly the steps of the "without" column. Where the lines stay on, the resident vocal clips per BSP grow by the figures in this table (KB, worst BSP before to after): a10 a10d 311 to 365; a50 a50_hangar 366 to 414 (cap 416); c20 c20_1 26 to 32; d20 d20_exterior 185 to 209; d40 d40e 187 to 217. Giving the budget to the lines on another map later means removing its `exclude_slots` and checking the same two columns.

### Machine effect sounds are pinned in the quality plan (2026-10-30)

The machines' and controls' effect sounds (`campaign/devfx.bin`) and the five HUD warning sounds are loaded at every campaign level load (`level.c`: `device_fx_tags` / `hud_game_sound_tags`, `sfx_play` plays resident clips only), but the sound-effect quality plan used to leave the device sounds to the 96 KB margin. b40's doors were silent when the AICA budget was spent before those loads. `sfx_areas.py resident_sound_tags` now counts the device tags (`device_sound_tags`) and the HUD tags as pinned; the margin is kept. A device tag keeps its first `DEVICE_SOUND_PERMS` (2) permutations resident (`level.c` `preload_sound_n`, the planner counts the same): the lifts of c10 and c40 have 8 or 9 permutations of 21-31 KB, 645 KB for c40 all in, which could not fit at any step. Departure (hardware: AICA RAM): a lift plays one of 2 sounds instead of one of 8 or 9.

Steps that fit, before (the lines-off table above) and after the pinning: a10 22 / 22, c20 22 / 22, a50 22 / 21, d20 22 / 21, b30 21 / 19, d40 21 / 18, c10 19 / 11, a30 12 / 9, b40 13 / 9, c40 15 / 9 (of 22). The planner now counts what the engine really loads, so the lost steps were never free: the old plan was over budget at run time by the device sounds (5 KB a30, 105 a50, 42 b30, 52 b40, 95 c10, 229 c40, 94 d20, 81 d40 at 2 permutations).

### Footsteps split per BSP: coded, OFF (2026-10-30)

`export_footsteps.py SPLIT_BLOCKS` (False): one footsteps block per distinct sound set of the BSPs, each BSP loading only the sounds of the floor materials that have any walkable area in it (lossless: every sound that
can play there stays; `footstep.c footstep_preload` reads "footsteps_2" .. "footsteps_16" as well). Measured: it frees AICA in the BSPs that are not the binding one (b40 313 -> 182 KB in 9 of 13 BSPs, c10 interiors 331 -> 163,
d20 exterior 307 -> 255, a50 236 -> 153-170, d40 terrain 391 -> 337) but the worst BSP of every tight map (a30_b, b40_a/b/c, c40_a/b/c, a10) holds every material, so no quality step of any map is recovered. Kept for a
later reason to need the room in those BSPs; all ten maps are baked in the single-block state. The vehicle loop blocks (`vehl*`, only the BSPs that place the vehicle) and the ambient loops (`ambl*`, only the BSP's sound scenery) are already per BSP.

### Rarely heard permutations cut on a30, b40, c40 (her ruling 2026-10-30, AICA RAM)

`tools/assets/sfx_areas.py cut_permutations`: on the maps of `PERM_CUT_MAPS` a sound of the impact / detonation / weapon fire classes keeps its first 3 permutations and drops the rest; every distinct sound stays (OpenCE plays a random permutation of all of them, sound_definitions.c sound_definition_next_permutation: the dropped ones are variants of the same sound). Never dialogue, music, HUD, device or ambience. Every PLAY_MODE (AICA is a hardware limit). The full list (map, class, sound, kept / dropped, KB): [docs/AUDIO_PERM_CUTS.md](../../AUDIO_PERM_CUTS.md).

| map | sounds cut | permutations dropped | KB (sfx pak) | quality steps (of 22) before -> after | steps gained / lost |
|---|---|---|---|---|---|
| a30 | 60 | 185 | 949 | 9 -> 12 | + first person damage, weapon ready, weapon charge (class A rates) |
| b40 | 67 | 205 | 1125 | 9 -> 11 | + first person damage, weapon ready, weapon charge; - weapon empty |
| c40 | 72 | 234 | 1560 | 9 -> 10 | + first person damage, projectile detonation, weapon ready; - weapon empty, weapon idle |
| c10 | tried, not cut | | | 13 -> 12 with the cut | the greedy plan took weapon reload A for weapon overheat + weapon charge: no gain, left uncut |
