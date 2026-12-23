# Halo: Dreamcast Evolved (Halo: DCE)

A port of Halo: Combat Evolved (Xbox) to the Sega Dreamcast: a native KallistiOS engine that follows the OpenCE decompilation of the original, plus converters that read your own Xbox discs. Music, sounds, models, maps and camera paths come from your disc; no game files are in this repo. The goal is the whole campaign, start to finish, on real hardware, with the Xbox multiplayer maps alongside it.

## Box art

Official **Halo: Dreamcast Evolved** box art, rendered on real Dreamcast hardware. Free to use for GDemu, YouTube, and social media.

| North America | Europe | Japan |
| :---: | :---: | :---: |
| ![Halo: Dreamcast Evolved NA Box Art](docs/images/boxart-na.jpg) | ![Halo: Dreamcast Evolved EU Box Art](docs/images/boxart-eu.jpg) | ![Halo: Dreamcast Evolved JP Box Art](docs/images/boxart-jp.jpg) |

Current version: **v0.90** (campaign, the number is the percent done) and **MP 0.80** (multiplayer, its own percent). Both show on the title screen with the build number.

Controls: [docs/CONTROLS.md](docs/CONTROLS.md). What the settings and extras do: the in-game menus, and [docs/GAME_GUIDE.md](docs/GAME_GUIDE.md).

## Build

You need your own original Xbox Halo CE and Halo 2 discs (XISOs or extracted folders); both are required. Everything else is offered to you on the way.

1. **Download the source.** Clone this repository, or download the ZIP and unpack it.
2. **Run `dc-halo.bat`.** It checks for Python 3.12 or newer, builds `dc-halo.exe` and opens it.
3. **`dc-halo.exe` opens.** From now on, start that one.
4. **Go through SETUP.** How you play, your discs, the build tools, what to build. Each missing tool is offered once.
5. **Push the big BUILD button.**
6. **Play.**

Normal maps are always built in: no setting, no environment variable. The result is `halo-dce-v<0.PP>-b<N>.cdi` in your images folder; a multiplayer image carries `-mp<0.PP>` ([docs/VERSIONING.md](docs/VERSIONING.md)). Emulator and GDemu use one image with all ten maps; GD-ROM uses two discs (a10-b40, c10-d40). More: [docs/BUILD.md](docs/BUILD.md).

Your choices are saved in `config/config.local` (git-ignored), by key: `HALO_XISO`, `HALO2_XISO`, `HALO2_MMP_XISO` (discs; the Map Pack disc is optional), `KOS_BASE`, `KOS_CC_BASE` (build tools), `FLYCAST_EXE`, `DC_EMU`, `EMU` (emulators), `DC_OUT` (images folder), `PLAY_MODE` (how you play), `BUILD_CONTENT` (what the image holds).

### Linux

The steps above are for Windows. On Linux, a script builds the same images in a podman or docker container, without Wine: see [linux/README.md](linux/README.md).

## Launcher

One quiet window, four pages on the left rail: **PLAY**, **BUILD**, **SETUP**, **SETTINGS**. Nothing is downloaded without a question.

![Launcher, first start: SETUP with the first step open](docs/images/launcher-start.png)

**SETUP** asks four things, in order:
1. **How to play**: **Emulator**, **GDemu** (one image, no disc swap), **GD-ROM (CD-R)** (two images, disc swapping) or **Just build** (one image, no emulator step). Only with **Emulator**, SETUP also asks which one: **Flycast**, **Demul** or **Ask me**.
2. **Discs**: Halo CE and Halo 2, each as **Xbox ISO...** or **Xbox folder...** (MCC (PC) is not supported).
3. **Build tools**: each missing tool is offered once and fetched if you say yes.
4. **What to build**: **Campaign + Outpost**, **Multiplayer** or **Both** (one image, the menu hops between the halves).

**BUILD** has the big button. The build runs in the window with progress and a log, can be stopped, and stops at the first failing step.

![Launcher: the BUILD page, content and cores chosen, BUILD ready](docs/images/launcher-build.png)

**PLAY** shows the newest image and one big **PLAY** button; for GDemu, GD-ROM and Just build it opens the folder with the image. With Emulator or GDemu it also offers the cover the GDemu menu shows (NA, EU or JP) and writes it into GDMENU Card Manager ([docs/BUILD.md](docs/BUILD.md)). **SETTINGS** lists every saved path by name and can check them all again.

![Launcher with everything ready: PLAY is next](docs/images/launcher-start-ready.png)

**Updates** are opt-in: the first start asks once. It only looks at the `main` branch on GitHub and shows a badge; **Update now** pulls only a clean fast-forward and never overwrites your changes.

![Launcher: the update badge](docs/images/launcher-update-badge.png)

The launcher never touches files outside this repository without saying so; running with Demul changes one line in `Demul.ini` and keeps a backup.

## dce-map-editor

![dce-map-editor: a map open with an object selected, the position readout, the Outliner, Details and Budget & Issues panels](docs/images/dce-map-editor.png)

dce-map-editor (PySide6, Unreal Engine 5 viewport controls) shows what the Dreamcast build contains and lets you decide, per object in a map or a cutscene, how it is drawn: model, impostor card, or **Draw: off (still in game)** for a level object the game must keep (collision, doors, scripts) but never draw. Multi-select, group convert, card baking, move and turn, hero shadow, glow, gameplay layers (skulls, devices, spawns), export and import of actors, and saved versions. The viewport **readout** gives the camera, the selected object and the last clicked surface in the game's own numbers (position in world units, facing in degrees), Ctrl+C copies it; **Details** names every level object for a bug report: its **ID** (as the serial log and the tracker name it), scenario name, placement flags, and whether the game places it at load or a script creates it later. Build the game once, then double-click `dce-map-editor.bat`. **Save** (Ctrl+S) stores your changes as a version and makes it the one the next game build uses. **Build game** (Ctrl+B) saves if needed and opens the game launcher on its BUILD page; the launcher builds the game image. Outside the editor, `tools/build-game.ps1` or `python tools/assets/build_map.py --map a10` bakes the same saved version. See [dce-map-editor](docs/DCE_MAP_EDITOR.md) and [version settings](docs/CUTSCENE_EDITOR.md).

## Legal
No Halo game files here. You must own Xbox Halo CE and Halo 2 and supply your own disc images. Halo is Microsoft IP. This project distributes only original code and tools, plus the third-party code below, which keeps its own licence and notices.

The repository root is AGPL-3.0-or-later (`LICENSE`). Third-party code keeps its own licence and notices, named by a `SPDX-License-Identifier` line where applicable: `src/net/opence_*` is AGPL-3.0-or-later, `src/net/xp_*` is GPL-3.0-or-later. See [the crossplay licence list](docs/CROSSPLAY_LICENCES.md).

## Credits and third-party code
- **SH4ZAM** (`third_party/SH4DER-PVR/third_party/sh4zam`, a submodule of SH4DER-PVR, fetched with it): Dreamcast SH-4 maths library by Falco Girgis, MIT licence. The engine does all its maths with it.
- **NTSCRT** (Finn McKenty): the analog TV / VHS look of the CRT filter is studied from his free and open source app, with his OK (his public post of 2026-10-24 calls it "100% free and open source"). Its signal engine **ntsc-rs** is Apache-2.0 / ISC / MIT. Thank you, Finn.
- **SH4DER-PVR** (`third_party/SH4DER-PVR`, fetched at one pinned commit, not committed here): the effect library (the soft shadows included), Jilted Valkyrie, collaborator cypressru. Its submodules are SH4ZAM and KOSMOS Maths (`third_party/SH4DER-PVR/third_party/kosmaths`, SH-4 maths routines SH4ZAM lacks, Jilted Valkyrie), at the commits SH4DER-PVR records.
- **World Series 2K2 renderer files** (`third_party/JBrooksBSI`): by John Brooks, copyright Blue Shift, Inc., used with permission by John Brooks; see its `NOTICE.md`.
- **KallistiOS**: the Dreamcast SDK the engine is built on (own licence). **mkdcdisc** (Simulant): writes the disc image.
- **Mbed TLS** (Apache-2.0 OR GPL-2.0-or-later) and **Monocypher** (BSD-2-Clause OR CC0-1.0): TLS and signatures for the online directory, built from source at build time. See [the notices](tools/net/THIRD_PARTY_NOTICES.md). A normal build does not put these texts on the disc.
- **Invader** (SnowyMouse, GPLv3): its tag definitions are fetched separately and read at build time as a reference for the Halo tag layouts; none of its code is included here.
- **OpenCE** and the Halo decompilation behind it (bnunu's halo-1, from punpckhdq's halo): the authoritative reference for how the game behaves. **Halo 64** (Jack Tulli): optimisation ideas.
- The same names, and the Halo credits as the Xbox movie shows them, roll in the in-game credits.

## Approach
A DC-native KallistiOS engine (`src/`) plus asset converters (`tools/assets/`) that read YOUR disc. The OpenCE Xbox decomp is the authoritative reference for game behaviour; the engine follows it and records each Dreamcast departure (see [AGENTS.md](AGENTS.md)).
