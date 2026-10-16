# Halo: Dreamcast Evolved (Halo: DCE)

Dreamcast port of Halo: Combat Evolved (Xbox) for Sega Dreamcast. Title, settings, and a level select
with all ten campaign maps. The Pillar of Autumn (a10) is the full campaign: cutscenes, combat, doors,
checkpoints, ending, Thank You, back to title. The other nine are **Alpha maps**: they load and are
walkable, with placed objects, pickups and the HUD, but no AI, scripts, vehicles or cutscenes yet
(see [maps](docs/MAPS.md)). Original music, sounds, logo, models and camera paths come from
your Xbox disc. Story scenes use source cameras/audio with simplified actor poses
([presentation limitations](docs/CAMPAIGN_PRESENTATION.md)).

Status and roadmap: [docs/ROADMAP.md](docs/ROADMAP.md).

Edit `assets_editable/halo-logo.png` (640x256 transparent PNG), then rebuild.
Extraction preserves edits; `halo-logo-original.png` is the untouched backup.
Menu labels and the separate DREAMCAST EVOLVED text remain editable in `src/main.c`.

## Build

You need your own Xbox Halo CE disc image (XISO or extracted). Nothing from it is in this repo.

**Install once**
- Python 3 with `python -m pip install "Pillow>=12.3" numpy` (the editor also needs `PySide6-Essentials PyOpenGL`)
- MSYS2 (make, git), FFmpeg
- KallistiOS with the sh-elf toolchain built (`utils/dc-chain`, then `make` in the KOS root)
- [mkdcdisc](https://gitlab.com/simulant/mkdcdisc) 0.0.4: put `mkdcdisc.exe` in `tools/bin/` or on your MSYS2 PATH
- Demul, or a real Dreamcast, to run it

**Build and run**
```
python launcher/launcher.py setup     # find and save your paths (private, git-ignored)
python launcher/launcher.py doctor    # shows what is missing
python launcher/launcher.py build     # menu assets, then compile
python launcher/launcher.py run       # or double-click dc-halo.bat
```
Set `HALO_XISO` to your Xbox disc image (in `config/config.local` or the environment). In an MSYS2 shell, source KOS
`environ.sh` first so `kos-cc` is found.

**Campaign disc (all ten maps)**
```
python tools/assets/build_map.py --all   # converts the nine Alpha maps; needs HALO_XISO
python tools/assets/build_a10.py         # converts a10 (models, textures, levels, audio, campaign), stages every built map
.\tools\build-game.ps1                   # PowerShell: bakes the editor's pinned version, builds the dev image
```
The output is `out/halo-dce-dev.cdi`. Copy it over `out/halo-dce.cdi` by hand once it looks good. Burn the CDI with a
compatible image writer for a real console, or open it in Demul (the launcher's **Use latest build** picks the newer image).

Details, outputs and host tests: [docs/BUILD.md](docs/BUILD.md). Controls: [docs/CONTROLS.md](docs/CONTROLS.md).

## Video settings

VIDEO > QUALITY sets the resolution and every performance option at once. Change any one and the label reads CUSTOM;
pick a preset again, or RESTORE DEFAULTS (Balanced), to set them all. Widescreen and HUD margin are never part of a preset.

| Option | Performance | Balanced (default) | Fidelity |
|---|---|---|---|
| Resolution | 320x240 | 640x480 | 640x480 |
| Draw distance | 60% | 80% | 100% |
| Object detail | Performance | Balanced | Fidelity |
| Particles | 32 | 64 | 128 |
| Flashlight on objects | off | on | on |
| Detail distance | off | 9 wu | 24 wu |

320x240 is the real Dreamcast video mode (the hardware doubles the pixels, HUD included), applied when a level starts.
Object detail Performance draws actors as cards and everything else in its lowest LOD; Fidelity keeps the full model
while the vertex budget allows. Actors shooting at you are always drawn, as a card or lowest LOD when far.
Details: [docs/CONTROLS.md](docs/CONTROLS.md), [docs/CULLING.md](docs/CULLING.md).

## dce-map-editor

![dce-map-editor: level a10a with an actor selected, the Outliner, Details and Budget & Issues panels](docs/images/dce-map-editor.png)

dce-map-editor (PySide6, Unreal Engine 5 viewport controls) edits which cutscene actors and level placements are drawn as
impostor cards or models, with multi-select, group convert, card baking and saved versions.
`python -m pip install PySide6-Essentials PyOpenGL numpy pillow`, build the a10 assets, then run `dce-map-editor.bat` (or
`python -m tools.mapeditor`). Pin a saved version with **Build with this version**; the next
`tools/build-game.ps1` or `python tools/assets/build_a10.py` bakes it (a bare `make disc` needs a Windows Python with numpy and Pillow). See [dce-map-editor](docs/DCE_MAP_EDITOR.md) and
[version settings](docs/CUTSCENE_EDITOR.md).

## Legal
No Halo game files here. You must own Xbox Halo CE and supply your own disc
image via launcher. Halo is Microsoft IP. This project distributes only original code/tools.

## Approach
A DC-native KallistiOS engine (`src/`) plus asset converters (`tools/assets/`) that read YOUR disc.
The OpenCE Xbox decomp is the authoritative reference for game behaviour; the engine follows it and
records each Dreamcast departure (see [AGENTS.md](AGENTS.md)). See docs/DESIGN.md.
