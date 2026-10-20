# Halo: Dreamcast Evolved (Halo: DCE)

Dreamcast port of Halo: Combat Evolved (Xbox) for Sega Dreamcast. Title, settings, and a level select
with all ten campaign maps. The Pillar of Autumn (a10) is the full campaign: cutscenes, combat, doors,
checkpoints, ending, Thank You, back to title. a30, a50, b30 and b40 are **compiled-campaign bring-ups** (scripts, AI and
checkpoints run, not complete). The other five are **Alpha maps**: they load and are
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
python tools/assets/build_map.py --all   # converts the nine maps other than a10; needs HALO_XISO
python tools/assets/build_a10.py         # converts a10 (models, textures, levels, audio, campaign), stages every built map
.\tools\build-game.ps1                   # PowerShell: bakes the editor's pinned version, builds the dev image
```
The output is `out/halo-dce-dev.cdi`. Copy it over `out/halo-dce.cdi` by hand once it looks good. Burn the CDI with a
compatible image writer for a real console, or open it in Demul (the launcher's **Use latest build** picks the newer image).

Details, outputs and host tests: [docs/BUILD.md](docs/BUILD.md). Controls: [docs/CONTROLS.md](docs/CONTROLS.md).

## Video settings

Main menu (or pause) > VIDEO. The page has five tabs, switched with the **L and R triggers** (keyboard: Q and E, or
PgUp and PgDn): **DISPLAY**, **WORLD**, **OBJECTS**, **REFLECTIONS** and **EFFECTS**. **QUALITY** is in **DISPLAY** only.
It (Performance, Balanced, Fidelity, Xtreme) sets resolution, anti-aliasing and every performance option on every tab at once. Change any one of those and the label reads **CUSTOM**. Pick a preset again, or **RESTORE DEFAULTS**,
to set them all. Defaults are **Balanced**. Widescreen and HUD margin are the TV/display, never part of a preset
(RESTORE DEFAULTS still resets those two: widescreen off, HUD margin medium).

All of these are Dreamcast-only (OpenCE has no quality slider), except anti-aliasing (OpenCE's own option). Pause-menu changes apply on resume; a resolution
or anti-aliasing change applies only after exiting to the menu and loading again. **XTREME** recommends 320x240; its confirmation can keep the current resolution instead. Menus and movies stay 640x480. Saved on the first VMU
(`HALOCFG`). Menu copy and extra notes: [docs/CONTROLS.md](docs/CONTROLS.md).

Keep this section in sync with `menu.c video_presets` / `video_apply_options` (see AGENTS.md).

### Presets (what QUALITY sets)

| Setting | Performance | Balanced (default) | Fidelity | Xtreme |
|---|---|---|---|---|
| Resolution | 640x480 | 640x480 | 640x480 | 320x240 recommended (pixel-doubled) |
| Draw distance | 60% of the map far clip | 80% | 100% | 100% |
| Object detail | Performance | Balanced | Fidelity | Fidelity |
| Master Chief model (set by Object detail) | 1270 triangles | 1643 triangles | 2023 triangles (full Xbox) | 2023 triangles (full Xbox) |
| First-person arms (set by Object detail) | 990 triangles | 1300 triangles | 1618 triangles (full Xbox) | 1618 triangles (full Xbox) |
| Cortana model (set by Object detail; Halo 2 Cortana) | 1135 triangles (Halo 2 low model), still code | 1738 triangles (Halo 2 high model), moving code rain | 2551 triangles (Halo 2 cutscene model), moving code rain | 2551 triangles (full Halo 2 cutscene model), moving code rain |
| Particles (live sprites) | 32 | 64 | 128 | 128 |
| Scorch marks (count / life / fade) | 24 / 8 s / 2 s | 64 / 22 s / 5 s | 128 / 45 s / 10 s | 128 / 45 s / 10 s |
| Flashlight on objects | off (world only) | on | on | on |
| Detail maps | 6 wu | 6 wu | 16 wu | 24 wu |
| Bump maps | off | 6 wu | off | 24 wu |
| Wall reflections | Basic (fast sheen) | Basic (fast sheen) | Full (real reflection) | Full (real reflection) |
| Reflection distance | 6 wu | 6 wu | 16 wu | 24 wu |
| Vehicle reflections | Basic | Basic | Full (all) | Full (all) |
| Armour reflections | Basic (visor only) | Medium (finer visor) | Full (finest visor + armour) | Full (finest visor + armour) |
| Actor + landscape textures | cap 128 px | baked size | baked size | baked size |
| Object lighting | Simple (fixed grey sun) | Lightmap | Lightmap | Lightmap |
| Object shadows | off | 8 nearest | 16 nearest | 16 nearest |
| Anti-aliasing | off | 2X | 2X | 2X |

Scorches share the **PARTICLES** row (same 0/1/2 index as the preset). Custom mixes use that row for both sprite
count and scorch pool. One black plasma-burn stamp for every weapon: tiny on bullets, larger on explosions.

### Not in a preset (display)

| Setting | Choices | Default |
|---|---|---|
| Widescreen 16:9 | off / on | off (squeeze 16:9 into 4:3; stretch the TV) |
| HUD margin | none / small / medium / large | medium (24x18 px in from the edges; none is OpenCE's edge placement) |

### Every row, by tab (including values a preset does not pick)

| Tab | Rows |
|---|---|
| DISPLAY | Quality, Widescreen, Resolution, HUD margin, Restore defaults |
| WORLD | Draw distance, Detail distance, Bump map |
| OBJECTS | Object detail, Object lighting, Object shadows |
| REFLECTIONS | Wall reflections, Reflection distance, Vehicle reflections, Armour reflections |
| EFFECTS | Particles, Flashlight on objects, Anti-aliasing |


| Setting | Values | What it does |
|---|---|---|
| Object detail | Performance, Balanced, Fidelity | Performance: every actor with a card is a card, everything else lowest LOD. Balanced: far mesh then cards by size/distance. Fidelity: near mesh while the vertex budget allows. These card/threshold rules are gameplay-only. The Master Chief tier applies in cutscenes too: Performance keeps his second-lowest mesh to 12 wu, then uses his far mesh; Balanced 1643 and Fidelity 2023 triangles (full Xbox). First-person arms are 990 / 1300 / 1618 triangles. Cortana is 1135 / 1738 / 2551 triangles (Halo 2's own low, high and cutscene models, less the teeth, eyeball backs and mouth inside that would shine through her see-through face); far away she always uses the low one, and she is never a card. At Balanced and Fidelity the code rain on her body slides down her (a second see-through layer over her, about 1700 / 2500 more triangles drawn and 7.5 KB of texture memory while she is on screen); Performance and her far version keep it still. |
| Particles | 32, 64, 128 | Live muzzle/impact/explosion sprites. Also sets scorch count and lifetime (table above). |
| Flashlight on objects | on / off | Off: beam lights the BSP only. |
| Anti-aliasing | off, 2X | 2X draws every frame at twice the width (1280x480, or 640x240 at 320x240) and the video chip blends each pair of pixels: smoother, steadier near-vertical edges (poles, door frames, walls' sides). Horizontal only: flat, near-horizontal edges keep their steps (the Dreamcast cannot supersample vertically). The HUD is drawn the same way. Costs about 2x the graphics chip's drawing time, no CPU and no texture memory; the game is CPU limited (the graphics chip measured 6-14% busy), so the frame rate should not drop (not yet measured with 2X on). Quality: 2X on every preset, including Performance (OpenCE's own default is off: the Xbox drew without any). A saved Performance preset from before this loads as 2X. OFF chosen by hand stays OFF. Applies after exiting to the menu and loading again. |
| Detail distance | off, 3, 6, 9, 12, 16, 24 wu | How far real OpenCE detail maps draw; they fade over the last 30%. [DETAIL_MAPS.md](docs/DETAIL_MAPS.md). |
| Bump map | off, 3, 6, 9, 12, 16, 24 wu | Real PVR bump lighting on supported walls: moving camera-side light reveals the normal-map surface. Range fades over the last 30%. Native maps up to 64x64; one extra surface pass. OFF skips bump uploads and releases their VRAM on resume. Quality: Performance off, Balanced 6 wu, Fidelity off, Xtreme 24 wu. [DETAIL_MAPS.md](docs/DETAIL_MAPS.md). |
| Wall reflections | off, basic, medium, full | Shiny walls, floors and pipes (the level's metal shaders). FULL is the real reflection: the reflection map drawn over the surface a second time (costs a second pass over every reflective vertex in range). BASIC and MEDIUM are a fast sheen added in the same pass (no second pass): MEDIUM takes the colour the reflection map has in the reflected direction, BASIC the map's average colour. The sheen is soft (no sharp reflected image) and has no banding. BASIC and MEDIUM keep each wall's sheen colour between frames: it is exact while you stand still, and while you move each wall recomputes on every 3rd frame (or after 1 wu of movement). Quality: Performance/ Balanced Basic, Fidelity/Xtreme Full. |
| Reflection distance | 6, 9, 12, 16, 24, 32 wu | How far wall reflections (and Medium vehicle reflections) reach; they fade out over the last 30%, like the detail maps. Quality: Performance/Balanced 6, Fidelity 16, Xtreme 24 wu. |
| Vehicle reflections | off, basic, medium, full | BASIC: only the vehicle you ride, as a soft sheen (the fast kind, no second pass over the vehicle, no sharp reflected image). MEDIUM and FULL draw the real reflection. MEDIUM: also vehicles within the reflection distance. FULL: every vehicle. Quality: Performance/Balanced Basic, Fidelity/Xtreme Full. |
| Armour reflections | off, basic, medium, full | Master Chief. BASIC: the visor on its base mesh. MEDIUM: the visor on a 4x finer mesh (smoother reflection). FULL: the visor on a 16x finer mesh plus the armour. Cutscenes always use the finest level unless this is OFF. MEDIUM and FULL also give enemies (Elites, Grunts, Jackals) a faint metal sheen on their close-up model only (never on far models or cards, never on Performance): their shader's own strength and distance fade (Elites fade out between 10 and 12 wu), limited to the armour parts by the shader's mask. Quality: Performance Basic, Balanced Medium, Fidelity/Xtreme Full. |
| Object lighting | simple, lightmap | LIGHTMAP (OpenCE): characters, vehicles, props and your gun take the colour and direction of the light on the floor under them, so they darken in dim rooms and pick up coloured light. SIMPLE: one fixed grey sun, the same in every room (a little cheaper per model vertex). Quality: Performance Simple, all other tiers Lightmap. |
| Object shadows | off, 4, 8, 16 | How many of the nearest characters, bodies and vehicles get a soft shadow on the floor, cast away from the room's light. Shadows fade out below 30-45 px on screen and in bright light, as on Xbox. Quality: Performance off, Balanced 8, Fidelity/Xtreme 16. |

Draw distance also scales model/card far ranges. Static scenery still draws to the scaled far clip (low LOD sooner:
always-low at 60%, from 16 wu at 80%, from 24 wu at 100%). Cutscenes and per-placement editor distances are not scaled.
Object-detail pixel/distance thresholds: Performance 96 px / 6 px / 9 wu, Balanced 64 / 4 / 12, Fidelity near-always /
3 px / unlimited (`impostor_detail_levels`). Culling: [docs/CULLING.md](docs/CULLING.md).

Which materials may reflect at all is chosen per object and per level in the map editor (Details panel, Reflections): an object's
shiny materials can be switched off to save the second pass. That choice is built into the game files and is not a QUALITY or VIDEO
setting; the presets above only decide how the materials that are left reflect. By default every shiny material reflects.
"Use on all maps" in that panel applies one choice to every map for materials with the same file name (a choice made on one map or object still wins); each map must be rebuilt to use it.
The list groups materials of the same name under one master checkbox, has a search box, and shows the material's texture when you hover its name.

Distance fog is always on and costs nothing (the Dreamcast fog table): each map uses its sky's fog. On the Pillar of
Autumn the interior fades to black from 1 wu to fully black at 120 wu; on a30 the outdoors fades toward blue-grey up to
half density at 160 wu, the interiors toward purple up to 80% at 120 wu.

## dce-map-editor

![dce-map-editor: a cutscene open with an actor selected, the Outliner, Details and Budget & Issues panels](docs/images/dce-map-editor.png)

dce-map-editor (PySide6, Unreal Engine 5 viewport controls) edits which actors and placements in maps and cutscenes are
drawn as impostor cards or models, with multi-select, group convert, card baking and saved versions. Map and cutscene
support grows as Halo DCE development progresses.
`python -m pip install PySide6-Essentials PyOpenGL numpy pillow`, build the map assets, then run `dce-map-editor.bat` (or
`python -m tools.mapeditor`). **Save** (Ctrl+S) stores your changes as a version and makes it the one the next game build
uses. **Build game** (Ctrl+B) saves if needed and builds the dev disc image `out/halo-dce-dev.cdi`; it never touches
`out/halo-dce.cdi`. Outside the editor, `tools/build-game.ps1` or `python tools/assets/build_a10.py` bakes the same saved
version (a bare `make disc` needs a Windows Python with numpy and Pillow). See [dce-map-editor](docs/DCE_MAP_EDITOR.md) and
[version settings](docs/CUTSCENE_EDITOR.md).

## Legal
No Halo game files here. You must own Xbox Halo CE and supply your own disc
image via launcher. Halo is Microsoft IP. This project distributes only original code/tools.

## Approach
A DC-native KallistiOS engine (`src/`) plus asset converters (`tools/assets/`) that read YOUR disc.
The OpenCE Xbox decomp is the authoritative reference for game behaviour; the engine follows it and
records each Dreamcast departure (see [AGENTS.md](AGENTS.md)). See docs/DESIGN.md.
