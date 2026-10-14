# Halo: Dreamcast Evolved (Halo: DCE)

Dreamcast port of Halo: Combat Evolved (Xbox), vertical slice for Sega Dreamcast. Title, settings,
cutscene, Pillar of Autumn, end cutscene, Thank You, back to title.

**Bootable menu prototype.** Campaign status, audio settings, controls and credits.
Original title music, menu sounds, logo, sky/ring models and camera path come from
your Xbox disc. Campaign not implemented yet. Decomp checkout not needed.
Built CDI boot and audio verified in Demul.

Edit `assets_editable/halo-logo.png` (640x256 transparent PNG), then rebuild.
Extraction preserves edits; `halo-logo-original.png` is the untouched backup.
Menu labels and the separate DREAMCAST EVOLVED text remain editable in `src/main.c`.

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
