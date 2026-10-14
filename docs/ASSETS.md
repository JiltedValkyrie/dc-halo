# a10 (Pillar of Autumn) asset pipeline

All assets are converted from the user's own Xbox disc (`HALO_XISO` in `config/config.local`); nothing is committed.

```
python tools/assets/build_a10.py          # everything, stages assets_build/disc/ (menu files + a10/)
make disc                                  # (or tools/build-game.ps1) uses assets_build/disc when present
```

Individual steps (all take `--map a10`): `halotags.py inventory|dump`, `convert_bitmaps.py [--preview]`,
`convert_bsp.py [--obj]`, `convert_models.py [--obj]`, `export_tags.py`, `convert_video.py`, `tools/audio/convert_audio.py`.
Shared reader: `tools/assets/halotags.py` (generic tag walker driven by Invader's definition JSON in
`build/invader-reference/src/tag/hek/definition/`).

| Output (`a10/` on disc) | Source tags | Format |
| --- | --- | --- |
| `tagindex.bin` | all 3357 tags | `DCTI` + `{class[4], name_off, reachable}` + names. **Tag index is the id used by every pak.** |
| `bitmaps.pak` (+ `.json`) | 485 `bitm` | `DCBM`, 32-byte entries, PVR textures: twiddled, mipmapped, VQ (≥32px), RGB565/ARGB1555/ARGB4444; max 128px (64 detail/sprite/cube, 256 UI/lightmap). Sprite sequences in json. 3D textures and P8 bump/height maps skipped (32 data elements). |
| `bsp/*.dcb` | 9 `sbsp` | `DCBS` v2 render chunks per cluster x material, decimated (`--ratio 0.5` requested, ~30% achieved because chunk outlines and UV seams are locked), lightmaps baked into vertex colour (`--lm-gain`), 32-byte PVR-ready vertices, portals, player start. |
| `models.pak` | 76 `mode` | `DCMD` skinned models: nodes, regions/permutations (best + lowest LOD), markers, 24-byte vertices, per-shader base bitmap and blend kind. |
| `tags.pak` | scnr, matg, shaders, objects, actors, dialogue, animations, collision, effects, UI, sbsp logic data, ... (1191 tags) | `DCTG`; original Xbox struct layout with rebased pointers (see header of `export_tags.py`). Scripts (hsc) are the scenario's syntax-node and string data, untouched. |
| `audio/{music,dialog,cutscene}.bin` + manifest | 1468 `snd!` | AICA ADPCM paks (streamed from CD; sfx 11025 Hz, rest 22050 Hz), see `docs/AUDIO.md`. |
| `sfx/sfx_{common,script,<bsp>}.bin` + `sfx_index.bin` + `sfx_areas.json` | sfx-category `snd!` | The sound effects split by residency group (`tools/assets/sfx_areas.py`: tag dependency walk from globals, scenario and per-BSP placements) with per-area preload lists. |
| `bsp/*.pl` | scenario placements | `DCPL` per BSP: model tag, position, yaw/pitch/roll for scenery, bipeds, vehicles, equipment, weapons, machines, controls, light fixtures (1126 placements, rest pose). |
| `video/intro.{vqv,pcm}` | `bink/intro.bik` | 385 frames of PowerVR VQ textures (256x256 RGB565, 18 KB each, ~430 KB/s) + 22050 Hz stereo 16-bit PCM; no CPU decoding. Plays at boot, START/A skips. |

Runtime access: `src/assets.c` (`asset_pak_open/find/load`, `asset_tagindex_open`). `src/level.c` is a fly-through viewer for one BSP (CAMPAIGN > A in the menu): CPU transform, cluster/portal visibility, PVR textures from `bitmaps.pak`, baked vertex lighting. It re-initialises the PVR with a 2 MB vertex buffer (the default 512 KB holds ~5k triangles) and has no punch-through list, so alpha-tested surfaces are drawn blended.
`python tools/assets/preview_bsp.py a10a` renders a quick software preview on the PC.
`src/video.c` plays the intro, `src/sfx.c` is the effects manager (index, per-area preload, LRU in 1.8 MB of AICA RAM; stereo and >65534-sample sounds are flagged unplayable).
Viewer controls: stick move/turn, D-pad look, A/B up/down (fly), **Y** fly/walk (walk follows the render geometry as floor, no walls), **X** baked lighting on/off, **L** run, **R + D-pad up/down** brightness, **R + D-pad left** stats box (fps, triangles, clusters, brightness, AICA use), **R + A** play a random effect (tests the cache). Placed models are drawn in rest pose with two LODs (no animation, no skinning).

## Budgets (current numbers in `a10/index.json`)
- Disc: ~183 MB total. Textures 7.3 MB for the whole level (not all resident). Models 2.7 MB. BSP render data 20.7 MB (max 3.3 MB per section). Tag blobs 36.6 MB (30 MB are `sbsp` collision/pathfinding/nodes, streamed per section).
- Sound RAM: all effects are 7 MB against ~1.8 MB usable AICA RAM. The shared set (player 1.6 MB, grenades, weapons, shared AI) is already ~5.4 MB, so area-only paging cannot fit; each area gets a preload list (60% of the budget, smallest sounds first) and the rest must be loaded on first use into an LRU cache.

## Not done yet
- Gameplay code: animation/skinning, AI, the hsc interpreter, weapons, real collision (collision BSP is in `tags.pak`, unused), dialogue/music playback from the paks.
- Deeper BSP decimation / model decimation (BSP is ~30% lighter; models are the original LODs).
- Viewer is untested on hardware and only partly on Demul (first boot looped the title music and crashed because the PT list was not enabled and the music stream was not polled; both fixed, not re-tested).
- Real usage frequencies for the SFX preload (it is size ordered), stereo SFX, skipped bitmaps (3D, bump), `antr` keyframe quantization (animations are raw tag data, 4.5 MB).
- `credits.bik` and attract videos (intentionally skipped).
- Xbox-only `Soul` tag class has no struct mapping (1 tag, unreachable).
