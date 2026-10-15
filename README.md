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

## Cutscene editor

After building the a10 assets and exporting OBJ previews, run
`python tools/cutscene_editor.py` (or `cutscene-editor.bat`). Editor uses the
x10/x20/x30 source timeline, a WGL/OpenGL GPU viewport, Dreamcast model/card
catalogue, and named settings versions. Pin a saved version with **Build with
this version**; the next `make disc` or `python tools/assets/build_a10.py`
bakes that version. Defaults backup stays separate from saved experiments. See
[editor notes](docs/CUTSCENE_EDITOR.md).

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
