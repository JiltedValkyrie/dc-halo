# Halo: Dreamcast Evolved (Halo: DCE)

A port of Halo: Combat Evolved (Xbox) to the Sega Dreamcast: a native KallistiOS engine that follows the OpenCE decompilation of the original, plus converters that read
your own Xbox discs. The original music, sounds, models, maps and camera paths come from your disc; no game files are in this repo. The goal is the whole campaign,
start to finish, on real hardware.

Status and roadmap: [docs/ROADMAP.md](docs/ROADMAP.md). Controls: [docs/CONTROLS.md](docs/CONTROLS.md). What the settings and extras do: the in-game menus, and [docs/GAME_GUIDE.md](docs/GAME_GUIDE.md).

## Build

You supply your own original Xbox Halo CE and Halo 2 discs (XISOs or extracted folders); both are required.

**Install once**
- Python 3 with `python -m pip install -r requirements.txt` (Pillow, numpy and the optional Numba for a faster bake; the editor also needs `PySide6-Essentials PyOpenGL`)
- MSYS2 (make, git), FFmpeg
- KallistiOS with the sh-elf toolchain built (`utils/dc-chain`, then `make` in the KOS root); in an MSYS2 shell, source KOS `environ.sh` first so `kos-cc` is found
- [mkdcdisc](https://gitlab.com/simulant/mkdcdisc) 0.0.4: source in `third_party/mkdcdisc/`; put its Windows executable in `third_party/mkdcdisc/build/` or on your MSYS2 PATH
- Flycast (the launcher can fetch it for you), or Demul, or a real Dreamcast, to run it

**Build and run**
```
python launcher/launcher.py status    # where you are, and the one command to run next
python launcher/launcher.py repos     # fetch public build/reference repos only; no BIOS or game files
python launcher/launcher.py setup     # find and save your paths (private, git-ignored)
python launcher/launcher.py doctor    # shows what is missing
python launcher/launcher.py build     # menu assets, then compile
python launcher/launcher.py run       # or double-click dc-halo.exe / dc-halo.bat
```
Set `HALO_XISO` and `HALO2_XISO` to your Halo CE and Halo 2 discs. The build stops early if `HALO2_XISO` is missing.

**Campaign disc (all ten maps)**
```
python tools/assets/build_map.py --all       # converts the nine maps other than a10; needs HALO_XISO
python tools/assets/build_map.py --map a10   # converts a10 (models, textures, levels, audio, campaign), stages every built map
.\tools\build-game.ps1                       # PowerShell: bakes the editor's pinned version, builds the game image
```
The output is `out/halo-dce-v<NN>-b<N>.cdi`, the version and build number from [docs/VERSIONING.md](docs/VERSIONING.md). Open it in Emulator or GDemu, or burn it for a real console. Emulator and GDemu use one image with all ten maps; GD-ROM uses two discs (a10-b40, c10-d40). More: [docs/BUILD.md](docs/BUILD.md) (outputs, host tests).

## Launcher

Double-click `dc-halo.exe` (made once with `python tools/build_launcher_exe.py`), `dc-halo.bat` or run `python launcher/launcher.py` for a small window that takes the steps in order. Each row has one button; nothing is downloaded without a question.

![Launcher, first start: the first step open](docs/images/launcher-start.png)

1. **Halo CE disc** and **Halo 2 disc**: pick your own Xbox images (or extracted folders). MCC (PC) is greyed out for now; **Purchase Master Chief Collection (Steam)** opens its store page.
2. **Build tools**: finds KallistiOS, the compiler, make, mkdcdisc and FFmpeg, and can fetch what is missing.
3. **How to play**: Emulator or GDemu (one image, no disc swap), or GD-ROM (CD-R: two images, disc swapping).
4. **Emulator** (Emulator only): Flycast and Demul can both stay set up; choose which one Play starts, or ask each time.
5. **Build the game**: runs in the window, can be stopped, and stops at the first failing step.
6. **Play**: starts the newest image in the emulator.

![Launcher with everything ready: Play is next](docs/images/launcher-start-ready.png)

The same steps work in a terminal: `status` shows the checklist and the next command, `doctor` puts a fix under every problem, and `setup`, `install`, `repos`, `build`, `run` do the rest.
**Updates** are opt-in: the first start asks once whether to check automatically. It only looks at the `main` branch on GitHub (a fetch, once a day and at start) and shows a badge; **Update now** pulls only a clean fast-forward and never overwrites your changes, then tells you what the new version needs and restarts.

![Launcher: the update badge](docs/images/launcher-update-badge.png)

Your paths go to `config/config.local` (git-ignored). The launcher never touches files outside this repository without saying so; running with Demul changes one line in `Demul.ini` and keeps a backup.

## dce-map-editor

![dce-map-editor: a cutscene open with an actor selected, the Outliner, Details and Budget & Issues panels](docs/images/dce-map-editor.png)

dce-map-editor (PySide6, Unreal Engine 5 viewport controls) edits which actors and placements in maps and cutscenes are
drawn as impostor cards or models, with multi-select, group convert, card baking and saved versions. Map and cutscene
support grows as Halo DCE development progresses.
`python -m pip install PySide6-Essentials PyOpenGL numpy pillow`, build the map assets, then run `dce-map-editor.bat` (or
`python -m tools.mapeditor`). **Save** (Ctrl+S) stores your changes as a version and makes it the one the next game build
uses. **Build game** (Ctrl+B) saves if needed and builds the game image `out/halo-dce-v<NN>-b<N>.cdi`. Outside the editor, `tools/build-game.ps1` or `python tools/assets/build_map.py --map a10` bakes the same saved
version (a bare `make disc` needs a Windows Python with numpy and Pillow). See [dce-map-editor](docs/archive/build/DCE_MAP_EDITOR.md) and
[version settings](docs/archive/build/CUTSCENE_EDITOR.md).

## Legal
No Halo game files here. You must own Xbox Halo CE and Halo 2 and supply your own disc images. Halo is Microsoft IP. This project distributes only original code and tools, plus the
third-party code below, which keeps its own licence and notices.

The repository root is MIT. The crossplay files keep their own licence, named by a `SPDX-License-Identifier` line at the top of each file: `src/net/opence_*` and `chupathingy_flow.*` are AGPL-3.0-or-later, `src/net/xp_*` is GPL-3.0-or-later. An image built with `MP_CHUPATHINGY=1` goes out under GPL-3.0/AGPL-3.0 as a whole, with source offered. See [the crossplay licence list](docs/archive/multiplayer/CROSSPLAY_LICENCES.md).

## Credits and third-party code
- **SH4ZAM** (`third_party/sh4zam`, fetched by the launcher's `repos` step, not committed here): Dreamcast SH-4 maths library by Falco Girgis, MIT licence. The engine does its vector and matrix maths with it.
- **SH4DOW-DC** (`third_party/sh4dow-dc`): soft shadow library, implementation Jilted Valkyrie, collaborator cypressru.
- **World Series 2K2 renderer files** (`third_party/JBrooksBSI`): by John Brooks, copyright Blue Shift, Inc., used with permission by John Brooks; see its `NOTICE.md`.
- **KallistiOS**: the Dreamcast SDK the engine is built on (own licence). **mkdcdisc** (Simulant): writes the disc image.
- **Mbed TLS** (Apache-2.0 OR GPL-2.0-or-later) and **Monocypher** (BSD-2-Clause OR CC0-1.0): TLS and signatures for the online directory, built from source at build time. See [the notices](tools/net/THIRD_PARTY_NOTICES.md).
- **Invader** (SnowyMouse, GPLv3): its tag definitions are fetched separately and read at build time as a reference for the Halo tag layouts; none of its code is included here.
- **OpenCE** and the Halo decompilation behind it (bnunu's halo-1, from punpckhdq's halo): the authoritative reference for how the game behaves. **Halo 64** (Jack Tulli): optimisation ideas.
- The same names, and the Halo credits as the Xbox movie shows them, roll in the in-game credits.

## Approach
A DC-native KallistiOS engine (`src/`) plus asset converters (`tools/assets/`) that read YOUR disc. The OpenCE Xbox decomp is the authoritative reference for game behaviour; the engine
follows it and records each Dreamcast departure (see [AGENTS.md](AGENTS.md), [docs/archive/reference/DESIGN.md](docs/archive/reference/DESIGN.md)).
