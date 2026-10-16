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
   capacity, two discs hold the ten maps (docs/MAPS.md); a10's dialog.bin goes from 67.6 to 33.8 MB. Each dialogue index entry
   carries its own rate, so the runtime needs no change). Output: assets_build/audio for a10, assets_build/<map>/audio for every
   other map (`halotags.audio_dir`); `--categories sfx` converts only the sound effects an Alpha map uses.
4. KOS `wav2adpcm` encodes AICA ADPCM, headerless, stereo interleaved.

## Output
| File | Contents | Use at runtime |
| --- | --- | --- |
| `sfx.bin` | impacts, weapons, vehicles, ambience, UI, foley | split by `tools/assets/sfx_areas.py` into `sfx/sfx_{common,script,<bsp>}.bin` + `sfx_index.bin`, which replace it on the disc (docs/ASSETS.md) |
| `music.bin` | `sound\music\*` | stream from CD |
| `dialog.bin` | `sound\dialog\*` | stream from CD |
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
offline lookup. The two streamed channels reserve 64 KB AICA RAM in this KOS
build (`snd_stream_alloc` reserves `bufsize * max_channels` per handle).

## Limits
AICA RAM is 2 MB, so the whole `sfx.bin` cannot be resident. `src/sfx.c` loads the effects of the current area's groups
(common, script, BSP) before play, within a 1800 KB budget (`SFX_BUDGET_BYTES`). Music and dialog stay on the disc.
Re-encoding Xbox ADPCM into AICA ADPCM loses some quality (both 4 bit).
