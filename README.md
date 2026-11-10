# Halo: Dreamcast Evolved (Halo: DCE)

A port of Halo: Combat Evolved (Xbox) to the Sega Dreamcast: a native KallistiOS engine that follows the OpenCE decompilation of the original, plus converters that read your own Xbox discs. Music, sounds, models, maps and camera paths come from your disc; no game files are in this repo. The goal is the whole campaign, start to finish, on real hardware, with the Xbox multiplayer maps alongside it.

Current version: **v0.72** (campaign, the number is the percent done) and **MP 0.32** (multiplayer, its own percent). Both show on the title screen with the build number.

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
python launcher/launcher.py status    # the checklist: what is done, what is next
python launcher/launcher.py repos     # fetch public build/reference repos only; no BIOS or game files
python launcher/launcher.py setup     # choose your discs and how you play (saved privately, git-ignored)
python launcher/launcher.py install   # fetch Flycast and the build tools, one question at a time
python launcher/launcher.py doctor    # every check, with a fix under each failure
python launcher/launcher.py build     # bake the saved editor version, convert, compile, write the image
python launcher/launcher.py run       # or double-click dc-halo.exe / dc-halo.bat
```
Your settings live in `config/config.local` (git-ignored), by key: `HALO_XISO` and `HALO2_XISO` (your discs), `KOS_BASE` and `KOS_CC_BASE` (KallistiOS and the compiler), `FLYCAST_EXE` and `DC_EMU` (emulators), `DC_OUT` (where images go), `PLAY_MODE` (how you play), `BUILD_CONTENT` (what the image holds), `EMU` (which emulator Play starts). The build stops early if `HALO2_XISO` is missing.

**Campaign disc by hand (all ten maps)**
```
python tools/assets/build_map.py --all       # converts the nine maps other than a10; needs HALO_XISO
python tools/assets/build_map.py --map a10   # converts a10 (models, textures, levels, audio, campaign), stages every built map
.\tools\build-game.ps1                       # PowerShell: bakes the editor's saved version, builds the game image
.\tools\build-game.ps1 -Content both         # one image with the campaign and the multiplayer half
```
The output is `halo-dce-v<0.PP>-b<N>.cdi` in your images folder (`DC_OUT`), version and build number from [docs/VERSIONING.md](docs/VERSIONING.md); a multiplayer image carries `-mp<0.PP>`. Emulator and GDemu use one image with all ten maps; GD-ROM uses two discs (a10-b40, c10-d40). More: [docs/BUILD.md](docs/BUILD.md) (outputs, host tests).

## Launcher

Double-click `dc-halo.exe` (made once with `python tools/build_launcher_exe.py`), `dc-halo.bat` or run `python launcher/launcher.py`. One quiet window, four pages on the left rail: **PLAY**, **BUILD**, **SETUP**, **SETTINGS**. Nothing is downloaded without a question.

![Launcher, first start: SETUP with the first step open](docs/images/launcher-start.png)

**SETUP** takes the steps in the order a player does them. Each step has its buttons:
1. **Halo CE disc** and **Halo 2 disc**: **Xbox ISO...** or **Xbox folder...** (MCC (PC) is shown as not supported).
2. **Build tools**: **Get missing tools** finds KallistiOS, the compiler, make, mkdcdisc and FFmpeg, and fetches what is missing.
3. **How to play**: **Emulator**, **GDemu** (one image, no disc swap), **GD-ROM (CD-R)** (two images, disc swapping) or **Just build** (one image, no emulator step).
4. **What to build**: **Campaign + Outpost**, **Multiplayer** or **Both** (one image, the menu hops between the halves).
5. **Emulator** (Emulator only): **Get Flycast**, then **Flycast**, **Demul** or **Ask me** for which one Play starts.
6. **Build the game**: **Build game** runs in the window, can be stopped (**Stop build**), and stops at the first failing step.
7. **Play**: **Play** starts the newest image, or **Open output folder** for GDemu, GD-ROM and Just build.

**PLAY** shows the newest image, when it was built and one big **PLAY** button (**BUILD** when there is no image yet; **OPEN IMAGE FOLDER** / **OPEN DISC FOLDER** when you play off the emulator). **With the console** keeps Flycast's serial console in a log file. **BUILD** picks the content and how many cores the build may use, then runs it with progress, elapsed time and the log drawer. **SETTINGS** lists every saved path by name (Discs, Tools, Emulators, Output) with **Check everything**, **Fetch source repos** and **Get missing tools**.

![Launcher with everything ready: PLAY is next](docs/images/launcher-start-ready.png)

![Launcher: the BUILD page, content and cores chosen, BUILD ready](docs/images/launcher-build.png)

The same steps work in a terminal (`status`, `setup`, `install`, `repos`, `doctor`, `build`, `run`). **Updates** are opt-in: the first start asks once whether to check automatically. It only looks at the `main` branch on GitHub (a fetch, once a day and at start) and shows a badge; **Update now** pulls only a clean fast-forward and never overwrites your changes, then tells you what the new version needs and restarts.

![Launcher: the update badge](docs/images/launcher-update-badge.png)

The launcher never touches files outside this repository without saying so; running with Demul changes one line in `Demul.ini` and keeps a backup.

## dce-map-editor

![dce-map-editor: a map open with an object selected, the position readout, the Outliner, Details and Budget & Issues panels](docs/images/dce-map-editor.png)

dce-map-editor (PySide6, Unreal Engine 5 viewport controls) shows what the Dreamcast build contains and lets you decide, per object in a map or a cutscene, how it is drawn: model, impostor card, or **Draw: off (still in game)** for a level object the game must keep (collision, doors, scripts) but never draw. Multi-select, group convert, card baking, move and turn, hero shadow, glow, gameplay layers (skulls, devices, spawns), export and import of actors, and saved versions. The viewport **readout** gives the camera, the selected object and the last clicked surface in the game's own numbers (position in world units, facing in degrees), Ctrl+C copies it; **Details** names every level object for a bug report: its **ID** (as the serial log and the tracker name it), scenario name, placement flags, and whether the game places it at load or a script creates it later. `python -m pip install PySide6-Essentials PyOpenGL numpy pillow`, build the map assets, then run `dce-map-editor.exe`, `dce-map-editor.bat` or `python -m tools.mapeditor`. **Save** (Ctrl+S) stores your changes as a version and makes it the one the next game build uses. **Build game** (Ctrl+B) saves if needed and builds the game image. Outside the editor, `tools/build-game.ps1` or `python tools/assets/build_map.py --map a10` bakes the same saved version. See [dce-map-editor](docs/archive/build/DCE_MAP_EDITOR.md) and [version settings](docs/archive/build/CUTSCENE_EDITOR.md).

## Legal
No Halo game files here. You must own Xbox Halo CE and Halo 2 and supply your own disc images. Halo is Microsoft IP. This project distributes only original code and tools, plus the third-party code below, which keeps its own licence and notices.

The repository root is MIT. The crossplay files keep their own licence, named by a `SPDX-License-Identifier` line at the top of each file: `src/net/opence_*` and `chupathingy_flow.*` are AGPL-3.0-or-later, `src/net/xp_*` is GPL-3.0-or-later. An image built with `MP_CHUPATHINGY=1` goes out under GPL-3.0/AGPL-3.0 as a whole, with source offered. See [the crossplay licence list](docs/archive/multiplayer/CROSSPLAY_LICENCES.md).

## Credits and third-party code
- **SH4ZAM** (`third_party/sh4zam`, fetched by the launcher's `repos` step, not committed here): Dreamcast SH-4 maths library by Falco Girgis, MIT licence. The engine does all its maths with it.
- **NTSCRT** (Finn McKenty): the analog TV / VHS look of the CRT filter is studied from his free and open source app, with his OK (his public post of 2026-10-24 calls it "100% free and open source"). Its signal engine **ntsc-rs** is Apache-2.0 / ISC / MIT. Thank you, Finn.
- **SH4DOW-DC** (`third_party/sh4dow-dc`): soft shadow library, implementation Jilted Valkyrie, collaborator cypressru.
- **World Series 2K2 renderer files** (`third_party/JBrooksBSI`): by John Brooks, copyright Blue Shift, Inc., used with permission by John Brooks; see its `NOTICE.md`.
- **KallistiOS**: the Dreamcast SDK the engine is built on (own licence). **mkdcdisc** (Simulant): writes the disc image.
- **Mbed TLS** (Apache-2.0 OR GPL-2.0-or-later) and **Monocypher** (BSD-2-Clause OR CC0-1.0): TLS and signatures for the online directory, built from source at build time. See [the notices](tools/net/THIRD_PARTY_NOTICES.md). A normal build does not put these texts on the disc.
- **Invader** (SnowyMouse, GPLv3): its tag definitions are fetched separately and read at build time as a reference for the Halo tag layouts; none of its code is included here.
- **OpenCE** and the Halo decompilation behind it (bnunu's halo-1, from punpckhdq's halo): the authoritative reference for how the game behaves. **Halo 64** (Jack Tulli): optimisation ideas.
- The same names, and the Halo credits as the Xbox movie shows them, roll in the in-game credits.

## Approach
A DC-native KallistiOS engine (`src/`) plus asset converters (`tools/assets/`) that read YOUR disc. The OpenCE Xbox decomp is the authoritative reference for game behaviour; the engine follows it and records each Dreamcast departure (see [AGENTS.md](AGENTS.md), [docs/archive/reference/DESIGN.md](docs/archive/reference/DESIGN.md)).
