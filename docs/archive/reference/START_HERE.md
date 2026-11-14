# Start here (new contributors)

Halo: DCE ports Halo: Combat Evolved to the Sega Dreamcast by rewriting OpenCE's game logic in C for KallistiOS, with OpenCE as the reference, with our own tools baking the game data from your own Xbox discs (no game files are ever in the repo). The README says what it is; this page says how to get going and where to help.

## 1. Get a working checkout

1. Install Python 3.10+, Git and MSYS2 (with `make`, `git` and the MinGW gcc: `pacman -S --needed mingw-w64-x86_64-gcc`).
2. Clone the repo, then run `python launcher/launcher.py status`. It lists the steps in order and the one command to run next. `python launcher/launcher.py doctor` checks everything and says how to fix each problem.
3. `python launcher/launcher.py repos` fetches the public source repos (KallistiOS, SH4ZAM, Invader, OpenCE, mkdcdisc). `python launcher/launcher.py install kos` builds the toolchain; the launcher asks before every download.
4. `python launcher/launcher.py setup` asks for your own Halo CE and Halo 2 Xbox discs (ISO or extracted folder) and the emulator. Paths go to `config/config.local`, which is git-ignored.
5. The **Build** button (or `python launcher/launcher.py build`) first offers a private build Python (`tools/bin/build-venv`) and the host gcc, then bakes every map and writes the numbered image `out/halo-dce-v<M.m.p>-b<N>.cdi`. Details: [BUILD.md](../../BUILD.md).

A fresh clone was checked on 2026-10-29: `status`, `doctor` and the build-Python setup work from nothing; the discs, KOS, mkdcdisc and an emulator are the steps you do yourself. The first full build had not been run from a clean clone yet.

## 2. The rules that matter

Read [AGENTS.md](../../../AGENTS.md) once. In short:

- **OpenCE is the authority.** Trace the OpenCE source before you change gameplay, UI, audio, animation or lifecycle; write down the source path and function. A departure needs a concrete Dreamcast reason (hardware, memory, speed), the smallest adaptation, and a note of what still differs.
- **Never put a local path, user name or game data in committed text.** `tests/test_no_local_paths.py` enforces it.
- **Math: use SH4ZAM** (`third_party/sh4zam/include`) before writing your own.
- **Menu notes say what an option is, never where it is used:** one short sentence, about 60 characters. The long reference goes in [GAME_GUIDE.md](../../GAME_GUIDE.md); the menu note and the guide must agree.
- **Tests are part of the work:** a change adds or updates its tests, and a fix does not stop at "it compiles".
- **Nothing is permanently deleted** (Recycle Bin only, after asking), and every image is a numbered release from a clean committed tree.
- **Terms:** a **cross-quad** is the two-quad far stand-in for trees, rocks and plants; "card" and "impostor" are the deprecated atlas system.

## 3. How we work together

- The project is one shared tree. Edit your own files freely; for a file other people also touch (`src/level.c`, `src/gameplay.c`, `src/menu_draw.c`, the docs), re-read it right before you edit and keep each change small.
- Send changes as a branch or a patch against the current commit (`git diff <base>`), with the tests you ran. The lead integrates and builds; commits to `main` go through the lead.
- Check your changes compile for the Dreamcast, not only on the PC: `kos-cc -fsyntax-only` on the changed source (the commands are in [BUILD.md](../../BUILD.md) and [PERF_NOTES.md](../../PERF_NOTES.md)).
- Current state and open items: [b10block.md](../campaign/b10block.md). The per-map status is [docs/archive/campaign/MAPS.md](../campaign/MAPS.md); the long plan is [ROADMAP.md](../../ROADMAP.md).

## 4. Areas and where to start

| Area | Start with | Mostly touches |
|---|---|---|
| Multiplayer: OUTPOST / FIREFIGHT online play | [plans/FIREFIGHT.md](../firefight/FIREFIGHT.md), [plans/OUTPOST.md](../outpost/OUTPOST.md), [docs/archive/multiplayer/NETPLAY.md](../multiplayer/NETPLAY.md) | `src/firefight*`, `src/outpost*`, netcode |
| Halo CE online netcode (regular game) | [docs/archive/multiplayer/NETPLAY.md](../multiplayer/NETPLAY.md), OpenCE's network code | new netcode files, `src/gameplay.c` |
| Optimisation | [plans/PERF_PLAN.md](../../plans/PERF_PLAN.md), [PERF_NOTES.md](../../PERF_NOTES.md), [docs/archive/build/PROFILING.md](../build/PROFILING.md) | `src/level.c`, `src/dyndist.h`, `src/framefar.h` |
| Cutscenes and dialogue | [docs/archive/campaign/CAMPAIGN_RUNTIME.md](../campaign/CAMPAIGN_RUNTIME.md), `docs/cutscenes/` | `src/cinematic.c`, `tools/assets/campaign_maps/` |
| Vehicles: effects, sounds, AI | [docs/archive/feature/VEHICLES.md](../feature/VEHICLES.md) | `src/vehicle.c`, `tools/assets/export_vehicles.py` |
| Campaign scripts and AI | [docs/archive/campaign/CAMPAIGN_RUNTIME.md](../campaign/CAMPAIGN_RUNTIME.md), [plans/FEATURE_GAPS.md](../../plans/FEATURE_GAPS.md) | `tools/assets/convert_campaign.py`, `src/ai*.c` |
| Playtesting and bug reports | [plans/TODO_BOOT_2026_10_29.md](../bug/TODO_BOOT_2026_10_29.md) | none: file clear reports with the serial log |
