# Audio conversion (Pillar of Autumn, a10)

`python tools/audio/convert_audio.py` reads **your own** disc image (`HALO_XISO`) and writes
Dreamcast-ready audio to `assets_build/audio/` (git-ignored, private). Needs ffmpeg on PATH (or `FFMPEG`)
and built KallistiOS (`KOS_BASE`, uses `utils/wav2adpcm`).

## Pipeline
1. `tools/audio/xiso.py`: read the Xbox disc (XDVDFS).
2. `tools/audio/halomap.py`: a10.map is a zlib payload after a 0x800 header. Parse tag index, every `snd!` tag
   (pitch ranges, permutations) and `lsnd` looping sounds. Layouts follow OpenCE `sound_definitions.h`.
3. Samples are Xbox ADPCM (36 byte blocks, 64 samples) or PCM16. ffmpeg decodes (`adpcm_ima_xbox`) and resamples
   (max 22050 Hz; sound effects 11025 Hz, `--sfx-rate`).
4. KOS `wav2adpcm` encodes AICA ADPCM, headerless, stereo interleaved.

## Output
| File | Contents | Use at runtime |
| --- | --- | --- |
| `sfx.bin` | impacts, weapons, vehicles, ambience, UI, foley | load to AICA RAM (2 MB total, cache by need) |
| `music.bin` | `sound\music\*` | stream from CD |
| `dialog.bin` | `sound\dialog\*` | stream from CD |
| `cutscene.bin` | `sound\sinomatixx*` (cutscene music/foley) | stream from CD |
| `audio_manifest.json` | one entry per permutation: `sound`, `perm`, `pak`, `offset`, `size`, `rate`, `channels`, `samples`, `gain`, `rms`, `peak`; plus `loops` (lsnd tracks: start/loop/stop sound tag index) | index |

Stereo data is interleaved per sample: each byte holds one left and one right sample (left = high nibble).
Mono: low nibble first. Round trip verified against an independent ffmpeg decode of the Xbox source
(correlation 0.999+ mono, 1.0 stereo). `python tools/audio/preview.py <name-part>` writes listenable WAVs.

Every entry offset is 32-byte aligned. `rate` is the AICA playback frequency. `samples` is PCM frames.

## Limits
AICA RAM is 2 MB, so the whole `sfx.bin` cannot be resident; the engine must page SFX by area. Music and dialog stay on
the disc.
Re-encoding Xbox ADPCM into AICA ADPCM loses some quality (both 4 bit).
