# Halo: Dreamcast Evolved (Halo: DCE)

Dreamcast port of Halo: Combat Evolved (Xbox), vertical slice for Sega Dreamcast. Title, settings,
cutscene, Pillar of Autumn, end cutscene, Thank You, back to title.

**Campaign adaptation implemented; hardware acceptance pending.** Full a10 event
route, combat, doors, checkpoints, in-engine scenes and ending now integrated.
Original title music, menu sounds, logo, sky/ring models and camera path come from
your Xbox disc. Story scenes use source cameras/audio with simplified actor poses.
Host tests cover progression and state restoration; full rendered playthrough,
Dreamcast memory and frame timing remain unverified. Earlier menu CDI boot/audio
was checked in Demul; that does not validate this campaign build.
See [campaign status](docs/CAMPAIGN_IMPLEMENTATION_PLAN.md) and
[presentation limitations](docs/CAMPAIGN_PRESENTATION.md).

Edit `assets_editable/halo-logo.png` (640x256 transparent PNG), then rebuild.
Extraction preserves edits; `halo-logo-original.png` is the untouched backup.
Menu labels and the separate DREAMCAST EVOLVED text remain editable in `src/main.c`.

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
Halo CE Xbox decomp (halo-re/halo) is incomplete (~7% code matched) and x86/64MB RAM, so
direct recompile to SH4 (16MB RAM) is not realistic. We build a DC-native KallistiOS
engine plus asset converter that reads YOUR disc. Decomp is reference only. See docs/DESIGN.md.

## Quick start
```
python launcher/launcher.py setup     # find/save paths (private, git-ignored)
python launcher/launcher.py doctor    # what missing
python launcher/launcher.py build
python launcher/launcher.py run
```
See docs/BUILD.md. Controls: docs/CONTROLS.md.
