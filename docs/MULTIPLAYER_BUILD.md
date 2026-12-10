# MULTIPLAYER build guide (for the network developer)

Status: 2026-11-03, branch `feature/multiplayer`. Everything below is host-tested or built; the MP image has been built once (b3, 3 maps) and not yet played end to end by a person. The network layer exists up to the match loop: start with [NET_START_HERE.md](archive/multiplayer/NET_START_HERE.md).


Contributor integration: `feature/pvp-modern` merges the newer multiplayer base
and adds the crossplay/admission work. Its target image and runtime gates remain
open; use [PVP_MODERN_PLAN.md](archive/multiplayer/PVP_MODERN_PLAN.md) for current
evidence and recovery steps. The upstream b3 report above does not certify the
combined branch.

## 1. What this is

Halo: DCE is a port of Halo CE (Xbox) to the Dreamcast on KallistiOS, following the OpenCE decompilation. Multiplayer here is a separate executable (the "MP ELF") built from the same source with `-DDCE_MULTIPLAYER=1`, shipped on its own disc (Disc 3). It plays Slayer and Team Slayer, offline against up to 7 bots, on 16 maps (13 Halo CE maps plus Midship, Lockout and Ivory Tower from Halo 2). Networking is the next step and is yours.

- The campaign ELF is untouched by multiplayer: with the flag off, every campaign object file must stay byte-identical (we check this on real SH-4 flags). Keep all MP code behind `DCE_MULTIPLAYER`.
- OpenCE is the reference. The Halo CE netgame is system link / Xbox Live, so the Dreamcast net layer is a departure; the replication model we adapt is written up in `docs/archive/multiplayer/OPENCE_REPLICATION_MODEL.md`.

## 2. What you need

- Your own original Xbox Halo CE and Halo 2 discs (XISO or extracted folders). No game data is in the repo; all assets are converted from your discs at build time.
- The install list in the top-level `README.md` (Python 3 and `requirements.txt`, MSYS2 with make and git, FFmpeg, KallistiOS with the sh-elf toolchain, mkdcdisc 0.0.4, Flycast).
- An OpenCE clone holding commit 899219cc, named by `OPENCE_SOURCE` in `config/config.local`. The MP ELF takes its directory TLS and crypto from that commit's Git objects; the working tree can sit anywhere. Without it `make mp-elf` stops. If the clone lacks it, Build (launcher or tools/build-game.ps1) fetches that one commit itself (tools/fresh_deps.py, #313); by hand: `git -C <OpenCE checkout> fetch origin 899219cc0a14b03bc12f0517a1e9ee4c37158af8` (a fetch, no checkout). Without `OPENCE_SOURCE` the build uses `third_party/OpenCE`. Check with `make directory-deps`.
- Set `HALO_XISO` and `HALO2_XISO` (Halo CE and Halo 2 discs). `python launcher/launcher.py status`, `doctor` and `setup` walk through paths and tell you what is missing. Paths live in `config/config.local` (git-ignored).
- Run `make` from an MSYS2 shell (`tools/build-game.ps1` starts one) or from Windows Python / PowerShell. Never from Git Bash: two msys runtimes, and MSYS2's make started from Git Bash loses its arguments and environment.

## 3. Get the branch

```
git clone https://github.com/JiltedValkyrie/dc-halo.git
cd dc-halo
git checkout feature/multiplayer
setup-repos.bat            # fetches the public third-party repos
```

Work on branches off `feature/multiplayer`. `main` holds only what has been booted and approved; the project lead merges and commits there. Read `AGENTS.md` once: it holds the project rules (OpenCE first, one tracker, review gates).

## 4. Build the multiplayer disc, step by step

| Step | What | Command | Output |
|---|---|---|---|
| 1 | Convert the three Halo 2 maps first (Midship, Lockout, Ivory Tower, internal name `cyclotron`). They are hosted in the `hangemhigh` folder; the `hangemhigh` bake stages them and stops with an error if any of the three is missing. | `python tools/assets/convert_h2bsp.py <the map's .map file from your Halo 2 disc> --out assets_build/h2/<name>` for `midship`, `lockout` and `cyclotron` | `assets_build/h2/<name>/` |
| 2 | Bake the 13 Halo CE multiplayer maps, plus `hangemhigh` (which also stages the three Halo 2 maps and writes their `mpgame_<name>.bin` and `mpnav_<name>.bin`). Run the bakes one after another or all at once through the build tool, never two bake jobs side by side (the Numba bake uses all cores). The CE list is `MP_MAPS` in `tools/assets/mp_maps.py`, in Xbox menu order; the Halo 2 maps are `MP_H2_HOSTED` and are not `--map` targets. A Blood Gulch bake takes about 2 minutes. | `python tools/assets/build_map.py --map bloodgulch` (and each other CE MP map) | `assets_build/<map>/`, including `mpgame.bin` (starts, flags, items) and `mpnav.bin` (bot waypoints) |
| 3 | Stage the discs. Disc 3 is the MP folders plus the shared root files. It never overwrites: if the destination exists, delete it or give another one. | `python tools/stage_discs.py` | `assets_build/discs/disc3` |
| 4 | Build the MP executable: every source file again in `build/mp/` with the campaign's flags plus `-DDCE_MULTIPLAYER=1`. Needs `OPENCE_SOURCE` (section 2). | `make mp-elf` | `out/halo-dce-mp.elf` |
| 5 | Build the disc image. Disc 3 boots the MP ELF directly (no hop from the campaign ELF yet). It needs a baked `bloodgulch` or `hangemhigh` in the staged disc. | `make mp-disc` | `out/halo-dce-v<M.m.p>-b<N>-PARITYTEST.cdi` |

Notes:
- On `feature/pvp-modern`, after final staging and before `make mp-disc`, generate
  each network map's manifest: `python -m tools.net.pvp_manifest <staged-disc-root> beavercreek`
  (repeat with the actual CE map folders). Missing/corrupt manifests refuse network
  admission. Generation is currently explicit, not automatic in the image recipe.
- The MP image name always ends in `-PARITYTEST` and `make mp-disc` refuses any other name and any existing file: images are never overwritten. A PARITYTEST image prints every serial row (`SERIAL_VERBOSE 1`).
- `make mp-clean` removes only the MP objects, stamps and ELF; it never touches an image. `make disc` / `make all` build exactly what they built before (`tests/test_mp_makefile.py` compares their `make -n` output).
- GDemu and emulator get one full-quality image. The CD-R size cuts (lower music rates, `docs/BUILD.md` "Disc profiles") apply only when `PLAY_MODE` is `gdrom`.
- Boot flow and every serial row to check after a boot: `docs/archive/multiplayer/MP_PORT_PLAN.md` section 13.

## 5. Run it

Open the `-PARITYTEST.cdi` in Flycast. Disc 3 boots to the title, then MULTIPLAYER: pick a map, game type (Slayer / Team Slayer), bots and score, START. Controls and menu notes: `docs/CONTROLS.md`, `docs/GAME_GUIDE.md`. Serial output: start Flycast with `-config Debug.SerialConsoleEnabled=yes`.

Rows worth watching: `MULTIPLAYER <map>: ... KB RAM free, KB VRAM free`, `MP vehicles: ...`, `MULTIPLAYER items: ...`.

## 6. Tests on the PC

Most multiplayer logic is header-only C under `src/mp_*.h`, tested on the PC with host gcc by `tests/mp_*_test.c`, driven from Python. From the repo root:

```
python -m unittest tests.test_mp_engine tests.test_mp_makefile tests.test_mp_disc3 tests.test_mp_nav_bake
```

`tests/test_mp_exec_image.py` and `tests/test_mp_spartan_f.py` are also multiplayer tests. Some tests need your retail discs and skip without them. The project lead runs the full suite as 10 shards before a merge; you do not need to.

## 7. Where things are (source map)

| File | What it holds |
|---|---|
| `src/mp_engine.h` | match state, game types, scoring and rules (after OpenCE `game_engine.c`, `slayer.c`) |
| `src/mp_level.h` | the glue to `level.c`: `mp_match_died` (the only scoring path, called from `mp_level_died` in `level.c`), spawns, respawn, damage hook; the tick is `mp_level_tick` in `level.c` |
| `src/mp_netgame.h` | reader for the map's netgame data (`mpgame.bin`) |
| `src/mp_items.h`, `mp_loadout.h`, `mp_vehicles.h` | pickups, spawn loadout, vehicle sets per game type |
| `src/mp_bot*.h`, `mp_nav.h` | the bots (a departure: OpenCE has no bots) and the waypoint graph |
| `src/mp_hud.h`, `mp_carnage.h` | the scoreboard, kill lines, the carnage report |
| `src/mp_camo.h`, `mp_body.h` | active camo rules, bot body animation |
| `src/mp_video.h`, `mp_xfar.h` | parked items (a fixed match video profile, a far-player model); not wired in |
| `src/level.c` | the `#if DCE_MULTIPLAYER` hooks (search for `mp_mode`) |
| `tools/assets/mp_*.py`, `export_netgame*.py`, `build_map.py` | the MP bake steps |
| `mk/mp.mk` | the MP build targets |

## 8. Network work: where to start

Start with `docs/archive/multiplayer/NET_START_HERE.md`: what is coded (link, handshake, HOST / JOIN pages, input and snapshot encoders, a localhost demo), what is not wired (the match loop, prediction, reliable events), and the agreed design with its cost. The wire format, one table: `docs/archive/multiplayer/NET_PROTOCOL.md`. The design and a test plan:
- `docs/archive/multiplayer/NETPLAY_SPIKE.md`: BBA over UDP, host-authoritative snapshots, about 5 KB/s for 2 players.
- `docs/archive/multiplayer/OPENCE_REPLICATION_MODEL.md`: how OpenCE replicates, with source cites, and what we adapt.
- `docs/archive/multiplayer/NETPLAY.md`: the first design (modem co-op for Firefight), with what KOS gives you (net stack, BBA driver, non-blocking UDP).
- `docs/archive/multiplayer/NETPLAY_TEST_PLAN.md`: 1-on-1 on Midship with two Flycast copies, the serial log rows to add, and the offline comparison of the two logs.

First target agreed: a 1-on-1 match on a small map with two Flycast instances talking over the emulated BBA. Serial (cable) is two players only and is not planned for the first version; the LAN option over the broadband adapter is the one that scales to more players.

Seams to keep in mind:
- The host decides damage, deaths, spawns, pickups and scores; clients predict their own player. The only scoring path today is `mp_level_died` (`level.c`) -> `mp_match_died` (`mp_level.h`); a client must never score locally.
- Bots run on the host only.
- Speech and sound effects are local on each machine.

## 9. Rules that will bite you

- **Memory gates (a review sends the change back otherwise):** end-of-load heap at least 1 MB free in a match (the campaign keeps 2 MB; the log row `MULTIPLAYER RAM free after load` shows the lowest free memory in play), VRAM free at least 448 KB, no failed texture uploads (`UPFAIL` 0). Say the cost in KB before writing the code.
- **No per-frame serial printf:** serial is 115200 baud, 1 KB takes 94 ms. Print once per load, scene or event, or cap it.
- **Math:** use SH4ZAM (`third_party/SH4DER-PVR/third_party/sh4zam/include`) first.
- **MP-only code stays out of the campaign build:** after a change, compare the campaign `level.o` against before (the project keeps a hash and checks it).
- **Departures from OpenCE need a row** in `docs/plans/FEATURE_GAPS.md` (status DEPARTURE plus the reason) and a source cite for what OpenCE does. That file is the only tracker.
- **Player text** (menus, notes) says what, never where, and the same change updates `docs/GAME_GUIDE.md` and `docs/CONTROLS.md`.
- **Never delete or overwrite** an image or someone's scratch; builds only rewrite their own output.

## 10. Coming later

The main (campaign) image will also offer MULTIPLAYER on its title menu, so GDemu and emulator can play everything from one disc. That needs the campaign ELF to start the MP ELF from the menu (the plan is in `docs/archive/multiplayer/MP_PORT_PLAN.md` section 12, with memory and size gates). Until then, MP lives on Disc 3, which boots the MP ELF directly. Do not assume the two are linked yet.
