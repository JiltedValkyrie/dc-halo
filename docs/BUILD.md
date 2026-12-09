# Build

Need: Python 3, MSYS2 (make, git), KallistiOS + sh-elf toolchain built,
mkdcdisc 0.0.4, FFmpeg with Xbox ADPCM decoding, Pillow 12.3+, own Halo CE and
Halo 2 original Xbox disc images, Flycast or Demul (or real DC).

**First run (`dc-halo.bat`, F-FIRST-RUN-317):** the batch file checks for Python 3.12 or newer and, when there is none, offers one winget install (`Python.Python.3.12`). It then builds `dc-halo.exe`: with MinGW (gcc) on the PATH it uses that; otherwise it builds the small C# stub with `csc.exe` from the .NET Framework that Windows ships. No exe is committed to the repo. Once built, it starts the launcher window.

1. Fetch public source/reference repos: double-click `setup-repos.bat` or run `python launcher/launcher.py repos`. It clones KallistiOS, SH4DER-PVR (with its SH4ZAM and KOSMOS Maths submodules), Invader (build-time schema reference), OpenCE, and mkdcdisc into ignored `third_party/` folders. No download of BIOS, Halo image, game data, build output. Existing folders left untouched.
2. Build toolchain: KallistiOS `utils/dc-chain` (see KOS README), then build KOS (`make` in KOS root
   after sourcing `environ.sh`).
3. `python launcher/launcher.py status` shows the steps in order (discs, build tools, how to play, emulator, build, play) and the one command to run next; the launcher window's **Start here** tab is the same checklist with a button per step. `setup` asks only for the two discs and for anything it cannot detect (emulator, BIOS, OpenCE and output folder sit behind one "change more settings?" question); it writes `config/config.local` and never copies an environment variable into it. `doctor` prints every check and, under each failure, what to do about it. Set `HALO_XISO` and `HALO2_XISO` to your own original Xbox Halo CE and Halo 2 discs (XISOs or extracted disc folders). Both discs required; you supply both. No game files included, downloaded, linked for download. MCC installed assets are not build input. The launcher has official Halo CE/Halo 2 information links to the [Master Chief Collection page](https://www.halowaypoint.com/halo-the-master-chief-collection), never ISO-download links.
4. Build/install [mkdcdisc](https://gitlab.com/simulant/mkdcdisc) following its
   BUILDING.md. The bootstrap puts its source at `third_party/mkdcdisc`; put its native Windows executable at `third_party/mkdcdisc/build/mkdcdisc.exe`, or
   put `mkdcdisc` on MSYS2 PATH. `MKDCDISC` can override the executable path.
5. `python launcher/launcher.py build`. Before menu extraction or compilation, it runs `tools/assets/h2_cortana.py --prepare-map`. For a Halo 2 XISO it calls `tools/audio/xiso.py extract` to put `maps/01b_spacestation.map` in ignored `export/h2/maps/`; for an extracted Halo 2 disc it copies that file from `maps/`. Then `tools/assets/h2_maps.py` does the same for every other Halo 2 map the bakes read (`mainmenu`, `shared`, `single_player_shared`, the scene-clip maps, `03a_oldmombasa`, the MP arenas `cyclotron` `lockout` `midship` `zanzibar`): once, skipping any already in `export/h2/maps/` or `DCE_H2_MAPS`, and stopping by name when the disc lacks one. The same step then converts what the disc stages are made from, each only when its output is missing: `convert_h2bsp.py <arena>.map --out assets_build/h2/<arena>` for lockout, zanzibar, midship and cyclotron (without them a first build has no Halo 2 war-game arenas and no MP Midship / Lockout / Cyclotron), `export_h2_sky.py` for `assets_build/menu/gallery_h2sky.bin` (the gallery sky) and `tools/extract-h2-music.py` for `assets_build/menu/gallery_h2theme.dcm` (the Halo 2 theme; needs ffmpeg), about 40 s together (`build-game.ps1` runs it too, before any bake). If `HALO2_XISO` is unset, the exact early failure is:

   ```text
   HALO2_XISO is required: set it to your own Halo 2 Xbox XISO or extracted disc folder; DCE needs maps/01b_spacestation.map for Cortana.
   ```
   The MULTIPLAYER ELF, and the image with both halves, also need `OPENCE_SOURCE` set to an OpenCE checkout holding commit 899219cc (directory TLS and signatures; `docs/MULTIPLAYER_BUILD.md`).

   This extracts/converts menu audio and graphics before compiling. Set `HALO_XISO` to your Halo CE Xbox XISO or extracted disc.
   Install the Python packages with `python -m pip install -r requirements.txt` if needed (Numba is optional and makes the bake several times faster; `tools/build-game.ps1` installs it for you when it is missing).
   A bake runs at normal priority, full speed, and leaves 2 CPU threads free: `BAKE_RESERVE_THREADS` in `config/config.local` (empty = 2 threads left free, her rule 2026-11-03). The budget (threads - reserve) is TOTAL across all parallel bake processes: nine maps at once get budget / 9 threads each; `build-game.ps1` runs the whole build at normal priority and lowers `make -jN` to the budget; never pass `-j8`, pass `-j32`. RGB565 stragglers (opaque-at-runtime map textures, `tools/assets/opaque_runtime.py`, F-RGB565-STRAGGLERS): bitmaps step input, same bytes as 4444.
6. Double-click `dc-halo.exe` (or `dc-halo.bat`; both find Python through `py -3`, then `python`, and say so when neither works). Build from the **Build** page (the build runs
   in the window, step by step, and stops at the first failing step with its exit code); then **Play** on the **Play** page.
   **The .exe launchers (F-LAUNCHER-EXE):** `python tools/build_launcher_exe.py` builds `dc-halo.exe` (the window), `dc-halo-cli.exe` (the terminal: `dc-halo-cli.exe status`,
   its exit code, questions work), `dce-map-editor.exe` and `setup-repos.exe` next to the .bat files, with the Halo H icon (about 30 KB each; needs the host gcc on PATH).
   They are built on your PC and never committed: Windows may still show SmartScreen ("unknown publisher") or an antivirus question for a new unsigned exe.
   They only find Python and start the repo's scripts, so a git pull or a launcher update needs no new exe. An exe that is already there and differs is left
   as it is unless `--replace` (the old one goes to the Recycle Bin). A window program's error text goes to `dc-halo-logs/launcher-last.txt` (or `map-editor-last.txt`)
   beside the repo folder, and a message names that file when it stops with an error. The .bat files stay and do the same.
   Browse also accepts another CDI/GDI; only an image you chose yourself is remembered, so a later build is never ignored in favour of a stale path.
   The **Settings** tab lists every path in plain words with its `config.local` key in small print.
   Pick the **Emulator** on the Play tab: **flycast** (the default) or **demul**. The launcher runs `flycast.exe <image.cdi>` for Flycast
   (portable: `emu.cfg` and `data/` beside the exe, your own `dc_boot.bin` in `data/`) and keeps Demul exactly as before:
   it selects Demul's `gdrImage` plugin automatically, backing up changed
   settings to `Demul.ini.launcher-backup` (it prints a line when it changes that file). Close an existing emulator game first.
   **Save Flycast's serial console to a log file** (Play page, **Save the emulator's serial log** under the Emulator; greyed out when Play starts Demul): with it ticked the launcher runs
   `flycast.exe -config config:Debug.SerialConsoleEnabled=yes <image.cdi>` with its output redirected to a new file (like `> log.txt 2>&1`), so no console window opens and no line is lost.
   The file goes in the log folder (`FLYCAST_LOG_DIR` in `config.local`; default: a `dc-halo-logs` folder beside the repo folder) and is named like the existing logs,
   `<date>-v<version>b<N>-<HHMM>.txt` (`20261101-v0.5.3b3-2358.txt`; `-2`, `-3` if that minute is taken, an existing log is never overwritten). The launcher prints the path.
   A plain `>` on `flycast.exe` stays empty: the stock exe is a windowed program and its serial code swaps stdout for a new console window. So the launcher runs a copy
   of the exe, `flycast-serial-<size>-<time>.exe` beside it (one 20 MB file per Flycast version, made once, the original untouched), with the PE subsystem set to console and
   started hidden; Flycast then keeps the redirected stdout. An old copy is not deleted when Flycast updates: recycle it by hand. If the copy cannot be made, the launch stops with the error.
   The `-config` value lasts for that one run: `emu.cfg` is never read for it or written, so nothing is backed up.
   The tick is saved as `FLYCAST_CONSOLE=1` (or `0`) in `config.local`; unticked the command line is exactly `flycast.exe <image.cdi>`.
   Configure a controller in the emulator's own input settings. Flycast gives the game no mouse or keyboard until a port is set to one, so KEYBOARD + MOUSE aim and Firefight chat typing both need the Play tab tick "Play with keyboard and mouse" (`FLYCAST_KM=1`, or `run --km`): the run gets a Dreamcast mouse on port B and keyboard on port C as `-config` values. The launcher never writes `emu.cfg`; Flycast's own menu save can add its `maple_` port keys during a run (`SaveSettings` -> `SaveMaplePorts`). In such a run the PC keyboard is the Dreamcast keyboard, no longer a pad on port A (intended; the pad or a controller still plays). A real console needs nothing.
   **How to play** (saved as `PLAY_MODE` in `config.local`; `setup` asks it too): **Emulator** and **GDemu** build one image (`halo-dce-v<NN>-b<N>.cdi`, no disc swap; for GDemu copy the image: it is the Emulator image byte for byte, all ten maps, so the game never asks for a disc and drops its disc numbers, by the single-image rule in `src/disc_prompt.c`; the serial log's boot row reads `Disc swap: SINGLE IMAGE: all 10 maps present, disc prompts off`); **Just build** (`PLAY_MODE=build`) makes that same single image and stops: no Emulator step, nothing to copy or burn, the same full quality and the same bake record (`tools/assets/disc_profile.py` reads it as `emulator`, so switching to it rebakes nothing); **GD-ROM (CD-R)** builds two images
   (`halo-dce-disc1.cdi`, `halo-dce-disc2.cdi`: the build, then `tools/stage_discs.py`, then `make disc` per disc, as in "The two release discs" below) and the game asks you to swap discs. It needs the converted campaign maps
   and no `assets_build/discs/` from an earlier run (the launcher never deletes or overwrites). The **Emulator** step appears only for Emulator; keep Flycast and Demul both set up and choose which one Play starts (`EMU`: flycast, demul or ask).
   **The cover in the GDemu menu (F-GDEMU-COVER).** openMenu, the menu GDMENU Card Manager puts on a GDemu's SD card, reads no picture from the disc. It finds a disc's box art and icon in its own three database files (`BOX_EX.DAT`, `ICON_EX.DAT`, `META.DAT`) by the disc's product number (`mkdcdisc -s`). One number has one cover, so with Emulator or GDemu the PLAY page asks which: **NA** (the default), **EU** or **JP**. Each writes under its own disc's number: NA under `HALODCE001` (the Makefile's US disc), EU under `HALODCE002` (the EU copy, packed again with its own number and the EU cover inside), so one card can hold both discs, each with its cover. JP has no disc of its own yet: it writes under `HALODCE001` and replaces the NA cover on the US disc until a JP disc gets a number. The pick is saved as `GDEMU_COVER` in `config.local`.
   **Write it to GDMENU Card Manager** asks for the Card Manager's folder the first time (saved as `GDMENU_DIR`; its `tools\openMenu\menu_data` folder, or that folder itself, is accepted), asks once more, then runs `tools/gdemu_cover.py` with the build Python (it needs Pillow). The tool:
   1. Reads the three files. If one is missing or has no entries it stops and writes nothing: those files hold every other disc's art, so a cover is never written from an empty base.
   2. Copies them into a new dated folder under `<output folder>/gdemu-cover-backup/` and checks each copy.
   3. Scales `assets_editable/halo-box-art-<NA|EU|JP>.png` (1080 x 1080, not in git) with Lanczos to a 256 x 256 box and a 128 x 128 icon, as RGB565 PVR textures.
   4. Adds or replaces that disc number's entry in each file and keeps every other entry. `META.DAT` keeps an entry this disc already has; a new one says one player and 35 VMU blocks, with no description.
   Then rebuild the card's menu in GDMENU Card Manager: that is the step that copies the files to the SD card. To undo, copy the three files from the backup folder back into `menu_data`. From a terminal: `python tools/gdemu_cover.py --region NA --menu-data <menu_data folder> --backup <folder>`.
   Halo discs: only Xbox ISOs/folders are build input. **MCC (PC)** is shown greyed out ("not supported"). The window has no purchase or store button.
   **The window (2026-11-06, F-LAUNCHER-WINDOW):** dark, one accent, a rail (PLAY, BUILD, SETUP, SETTINGS) and the title-screen logo. One fixed size, 1000 x 720 at 100 % (smaller when the desktop is smaller); the log drawer is on the Build page. `launcher/gui_tk.py` draws it, `launcher/controller.py` decides (no Tk), `launcher/launcher_cores.py` holds the cores rules. It has its own minimise and close buttons (a borderless window; any failure keeps the normal frame). The Build page shows **Cores** (`BAKE_RESERVE_THREADS` = logical cores minus the cores used, saved as you press - / +, counted from every logical processor as the bake counts them; the recommendation keeps 4 free from 12 cores up, 2 from 6 to 11, 1 below), the note that a full build takes hours, and after a successful build `Last build on this PC: <time>, <N> cores` (`LAST_BUILD_SECONDS`, `LAST_BUILD_CORES`). A running build shows the step (`Step 4 of 9`) and the elapsed time, never a time left. The rail footer reads the campaign percent from `src/version.h`.
   CLI: `python launcher/launcher.py run` (asks Flycast or Demul when both are found and `EMU` is not saved), `run --emu demul`, `run --console` (Flycast with its serial console saved to a log file, this run only), `run --km` (Flycast with a Dreamcast mouse and keyboard, this run only), or `run "path/to/game.cdi"`.
   Config keys: `EMU=flycast|demul`, `FLYCAST_EXE`, `DC_EMU` (Demul), `FLYCAST_CONSOLE=1|0` (the serial log tick), `FLYCAST_KM=1|0` (the keyboard + mouse tick), `FLYCAST_LOG_DIR` (where those logs go); `setup` finds sibling `flycast*` and `demul*` folders.
   **Missing tools:** `python launcher/launcher.py install` (or the **Get missing tools** button, or `doctor`'s hints) offers, one question at a time and
   never silently, to fetch Flycast (the official release zip, or `git clone --recursive` plus cmake), to explain where to get Demul (closed source: no automatic download; official site
   https://demul.emulation64.com/), and to clone and build KallistiOS with its toolchain, SH4DER-PVR and mkdcdisc with the scripts above. Existing folders are never overwritten or deleted. It never downloads a BIOS:
   with `DC_BIOS_DIR` set it offers to COPY your own `dc_boot.bin` into Flycast's `data/`.
   **Fresh checkout (2026-10-29):** before any long step the Build button (and `launcher.py build`) asks, one question at a time, to set up the **build Python**
   (`tools/setup_build_venv.py`: a venv in `tools/bin/build-venv`, git-ignored, with `numpy`, `Pillow` and the optional `numba` from `requirements.txt`; your system Python is left alone) and to
   install the **host gcc** (MSYS2 `pacman -S --needed mingw-w64-x86_64-gcc`; the bake and the C tests need real MinGW gcc), plus FFmpeg and mkdcdisc as before. Once the venv exists every build step and `build-game.ps1` use it
   (`PYTHON` in `config.local` still wins). `build-game.ps1` bakes every Alpha map with `build_map.py --all`, then **a10, last and alone**: the full campaign bake when `assets_build/a10` is missing
   (the first build in a checkout), only a restage when it is there (`--refresh-stale` keeps it current). Declining a question never blocks the build; the step that needed it may fail later and says what to run.
   **Build recovery:** when a build step fails and a Python package (numpy, Pillow: `PY_REQUIREMENTS` in `launcher/launcher.py`, the same list `doctor` checks), FFmpeg or mkdcdisc is missing, the launcher asks to install it (pip, winget, the mkdcdisc installer), then runs the failed step once more; declined or failed, it prints the exact command to run by hand.
   **Updates:** `config/config.local` keys `UPDATE_CHECK` (`yes`/`no`, absent until the first-run question is answered; no network call before a yes) and `UPDATE_LAST` (time of the last check). A check is a `git fetch` of `main` from https://github.com/JiltedValkyrie/dc-halo.git only, at launcher start and once a day; any failure is silent. **Update now** (works without the opt-in) does `git merge --ff-only` of that fetch and refuses a modified tracked file, another branch or a history that is not a fast-forward, changing nothing. After an update the launcher runs `launcher.py requirements` of the new code (JSON of the failing `doctor` checks), lists what is new compared with before, and offers a restart.
7. Campaign maps: `python tools/assets/build_map.py --all` converts the nine Alpha maps into `assets_build/<map>`
   (`--map a30` for one, `--skip-audio` to keep converted audio), then `python tools/assets/build_map.py --map a10` converts a10 and
   stages every built map into `assets_build/disc` (`--stage-only` restages without converting). See [docs/archive/campaign/MAPS.md](archive/campaign/MAPS.md).
   One builder for all ten maps (2026-10-27): `tools/assets/build_a10.py` is a shim that forwards its arguments to `build_map.py --map a10`
   for one release (old commands keep working), then it goes. A map's Dreamcast cutscene rules (the x20 + Keyes handover stitch, a START
   lock, a trim) live in its cutscene patch `tools/assets/cs_patch/<map>.json` ([docs/archive/reference/ASSETS.md](archive/reference/ASSETS.md) "Cutscene patches"); a patch that names
   a scene or option the map does not have stops the build before its first step.
   A clone with no editor folder yet bakes from the shipped Recommended Settings (`tools/mapeditor/recommended/`, read-only: nothing is written); a new editor profile starts from them too (File > New profiles start from Recommended Settings, default on; Reset to source defaults still gives the OpenCE state).
   A non-a10 map bakes its OWN editor pin (2026-11-05): `convert_placements` its placement rows (disabled rows leave the `.pl`, LOD, cutscene-hidden, offset, cull, halo, Card), `convert_campaign` its spawn rows, `build_cinematics` its cutscene actor rows; stale rows stop the build; a10 keeps its own pin. Disabled actor rows (spawns, bipeds, vehicles) stay enabled (her ruling 2026-11-04). After editing a pin: `build_map.py --maps <maps> --only placements,campaign-runtime` (+ `cinematics` for a map with actor rows).
   Then `.\tools\build-game.ps1` (PowerShell) bakes the pinned dce-map-editor version and builds the game image.

Outputs: `out/halo-dce.elf` and the numbered image **`out/halo-dce-v<NN>-b<N>.cdi`** (or configured DC_OUT; the name is the next build number, `python tools/build_number.py name`). There are no dev builds. The launcher's **Use newest build** picks the newest numbered image.

Several maps in one run (`--all`, `--maps`) bake by step type, not map by map: P0 core, P1 lights (object-lights, dynamic-lights, planar-fog), P2a sound, P2b campaign chain (campaign, campaign-runtime, cinematics), P2c sound, P3 cutscene-cards, P4 chunk-vis one map at a time; the audio phases run two maps at most (AUDIO_PHASE_WIDTH, b19: three hit the page file), and a failed map stops the bake before the next phase (docs/archive/build/BUILD_PHASES.md). One map alone and the MULTIPLAYER maps keep the table's own order.

A full map build (`build_map.py --all` or `--map <name>`) rebakes a map's impostors only when a pack of the map folder is not byte-identical to what it was at the last impostor bake (the sha256 of every `.pak` and `weapons.json`, kept in `assets_build/<map>/impostors_inputs.json`, `build_map.impostors_current`): the step took 3-4 minutes per map (the user, 2026-10-28). The first build after this check was added bakes once to record them. A change to `bake_impostors.py` alone is not seen: `--bake-impostors` rebakes regardless, and `--only impostors` always bakes.
The CDI contains a self-boot MIL-CD layout, bootstrap and scrambled 1ST_READ.BIN.
Old `halo-dce.iso` files are obsolete; a plain ISO is not the self-boot artifact.
For hardware, burn the CDI as a disc image with a compatible multisession image
writer, or use a CDI-compatible optical drive emulator. Physical console testing
is still pending; Demul boot was visually verified on 2026-10-14.

Menu has no dependency on sh4zam or the decomp checkout. PowerVR renders the
original sky/ring meshes with converted ARGB4444 textures. The original 11
camera_set/sleep commands drive a smooth camera loop. Fixed-function materials
approximate Xbox shaders; reflections and original shader effects are not exact.
Editable Dreamcast text is composed into a transparent 640x480 overlay.

Menu audio extraction (`tools/extract-menu-audio.py`) does XISO lookup, Xbox map
decompression, sound-tag lookup, permutation-chain assembly and Xbox ADPCM decoding.
It selects only title music and UI sounds; map audio is converted by
`tools/audio/convert_audio.py` (see [docs/archive/audio/AUDIO.md](archive/audio/AUDIO.md)).
`python tools/extract-menu-audio.py --source path/to/ui.map` also accepts a map
directly. FFmpeg converts the chant and Halo theme to 22050 Hz stereo PCM16.
The chant plays once (33.3s), then the theme loops (108.3s). Music streams from CD;
menu effects are small mono AICA samples. Runtime buffers do not hold the whole song.
Settings adjust music enable/volume and menu sounds; values last until reset.

`python tools/extract-menu-graphics.py` extracts original graphics and bakes the
logo. Its source is **tools/assets/data/menu_logo_white.png** (tracked), baked to
PAL4 512x64; `--logos-only` bakes it alone and needs no game files.
Title ring build keys, no player setting: RING_RELIEF: unset or 1 = on, 0 = off (any other value = off); RING_SKY: unset or 1 = on, 0 = off; RING_SUN: unset or 1 = on, 0 = off; RING_SHEEN: unset or 1 = on, 0 = off; RING_GLINT: unset = off, test images only. assets_build/
contains private game-derived files and is git-ignored.

Direct make users must run both extraction commands first. The disc packs
`assets_build/disc` at its root using mkdcdisc `-D` once `assets_build/disc/a10/map.bin`
is staged, otherwise `assets_build/menu`. Staging copies runtime files only: it refuses
PC-only files (json, png, obj, md, txt, py) and anything from assets_editable/. Size and
budget reports go to `assets_build/disc_report/` (a10's index is `disc_report/a10_index.json`)
and never reach the disc.

The two release discs: `python tools/stage_discs.py` copies the staged folder into `assets_build/discs/disc1` (menu root + a10 a30 a50 b30 b40) and `disc2`
(menu root + c10 c20 c40 d20 d40), never overwriting; then `make disc DISC_ASSETS=assets_build/discs/disc1 CDI_OUT=<out>/halo-dce-disc1.cdi` (and disc2).
Each carries the same ELF and the menu root; the game asks for the other disc by the map folder (docs/archive/campaign/MAPS.md "Two release discs").
Each disc must burn to an 800 MB (90-minute, 405,000 sectors) CD-R (mkdcdisc still warns past 360,000 sectors), with 3 % free (392,850 sectors): the songs of MORE > MUSIC and DISCOGRAPHY go
to one disc only (the credits song is on every disc since 2026-11-27: +15,083 sectors on disc 1 and disc 3, disc 3's burn size is its padding floor and does not grow) (`stage_discs.ROOT_ONE_DISC`; the game lists only the songs the disc has). `python tools/stage_discs.py --sizes` prints both discs'
sectors without copying; the split prints them too and fails when a disc cannot burn. The single image (Emulator, GDemu) keeps every file.
Details and numbers: [plans/DISC_LOAD_PLAN.md](archive/campaign/DISC_LOAD_PLAN.md) "CD-R fit".
Bump relief set (F-BUMP-RELIEF-SET, her 2026-11-23): the nine campaign maps with the live bump layers keep TWO baked relief pictures per metal base map: the soft one (data index 0) for BUMP ON (Fidelity: dot3 pass on top) and the original one (`RELIEF_LEGACY_DATA_INDEX` 0xB4, same tag, same size and format) for BUMP OFF (Balanced, Performance: no live pass). +2.4 to 3 MB on the nine campaign maps' `bitmaps.pak` (ESTIMATE, measured at the next bake; CD-R counts it in the `gdrom` profile). VRAM and RAM: the same as before for each setting (one entry is uploaded, never both).
World base maps at 256 px (`convert_bitmaps.py WORLD_TEXTURE_LIMIT`, F80) add 0.36 to 0.77 MB to each map's `bitmaps.pak`; disc 2 is 18,025 sectors (36.9 MB) over a CD-R and 30,175 sectors (61.8 MB) over the 3 % release limit (stage_discs --sizes, 2026-11-01), so the growth only matters in the `gdrom` profile (Emulator and GDemu keep the single image at full quality).
a30 BSP chunks (F-BSP-CHUNKS, build step `bsp-chunks`, `tools/assets/cut_bsp_chunks.py`): the a30 bake also writes `bsp/a30_a_out` and `bsp/a30_a_cave` (`.dcb`, `.dco`, `.dcn`, cut from the baked `a30_a` at portal 47; the other sidecars stay the whole BSP's): +1,768,752 B (1.69 MiB) on the a30 folder, disc 1, in every profile. Only DEBUG AI > BSP CHUNKS loads them (default OFF), so a player sees no difference until it becomes the default. `gdrom`: no cut is taken for it today; disc 1 must still burn (`stage_discs --sizes` fails when it does not). If it does not fit, the cut that gives the 1.69 MiB back applies only with PLAY_MODE `gdrom`: once the chunks are the default, `a30_a.dcb/.dco/.dcn` (1,749,144 B, the whole BSP) are left off that disc; GDemu and the emulators keep every file.


**Disc profile** (`tools/assets/disc_profile.py`; AGENTS.md "Disc profiles"). Size cuts are named options in `DISC_CUTS` (environment or `config/config.local`, a comma list; unset = the
defaults (`map_mono`), empty = none, full quality). GDemu and the emulators keep full quality: the `gdrom` cuts are ignored outside `PLAY_MODE=gdrom`, never applied silently.

| Cut | Modes | What it does | Saves (single image) |
| --- | --- | --- | --- |
| `map_mono` | all | the missions' map music (`audio/music.bin`) is an L+R mono downmix, played centred (the stereo track played its left channel only); title/menu music, root songs and every other pak unchanged | 92.5 MB (disc 1 31, disc 2 61) |
| `music_rates` | gdrom | root songs and menu music above 22050 Hz are baked at 22050 Hz (stereo kept; soxr resample with its own low pass), credits included; the four OUTPOST songs (`tools/assets/outpost_music.py`) are 44100 Hz in full mode and 22050 Hz here | 61 MB, almost all disc 2, plus 64 MB for the four OUTPOST songs (128 MB at 44100 vs 64 MB) |
| `voice_rates` | gdrom | cutscene voice at most 33000 Hz, dialogue at most 16000 Hz | 14.6 MB |
| song drop (not a `DISC_CUTS` name; always, in the disc split) | gdrom | the DISCOGRAPHY copies `dce_outpost_covenant.dcm` (HOLD THE DOOR), `dce_outpost_flood.dcm` (THE WELD GIVES WAY) and `dce_no_god_amongst_men.dcm` are on neither release disc (`tools/disc_drop.py` GDROM_DROP, the launcher's gdrom split; `stage_discs.py` itself is unchanged and `stage_discs.py` plain still splits with them); the fights play the `ffmusic/` copies, DISCOGRAPHY lists fewer tracks, the single image keeps all three at full quality | 74.5 MiB (38,133 sectors, all disc 2) |

**gdrom disc 2:** with the song drop disc 2 fits at full song quality with the default `map_mono` alone: 387,609 sectors (405,000 CD-R limit, 392,850 at 3 % free; 5,241 under), disc 1 353,824, disc 3 335,546 (`python tools/disc_drop.py --sizes`, 2026-12-04; plain `stage_discs --sizes` still counts the songs). Before the drop disc 2 was 425,742, 20,742 sectors over a CD-R. `music_rates` and `voice_rates` are no longer needed to fit; they only add room. The drop is made while the discs are copied (the wrapper `tools/disc_drop.py`: `stage_discs.py` is in every map's bake fingerprint, so it stays untouched): no baked byte changes, no map rebake, no `profile_record.json` key, no rebake; the split never overwrites a staged disc, so a disc staged before the drop is replaced by recycling `assets_build/discs`.

The audio bake keeps the active profile in `audio_manifest.json` (`encoding.profile`, only when it is not "full", so a default bake is byte-identical to a bake made before the profile existed);
the song tools keep it in `assets_build/menu/profile_record.json` and `<map>/audio/profile_record.json` (PC only, never staged). `tools/verify_build_inputs.py` refuses an image whose audio or songs were baked
with other cuts than the build uses, and prints the rebake command: switching `PLAY_MODE` or `DISC_CUTS` rebakes the audio steps (`--only audio,stitch-music,dialogue,aivox,footsteps,ambient,weapon-audio,vehicle-audio,outpost-voices,sfx`
per map) and the song tools. `python tools/stage_discs.py --sizes` shows what a profile leaves on each disc.

The disc build also writes a load-order sort file next to the image (`<image>.sort.txt`, `tools/disc_sort.py`, passed to mkdcdisc as `-S`):
every staged file once, each map's files in the order the game reads them. `DISC_SORT=0` (environment or `make ... DISC_SORT=0`) builds in mkdcdisc's own
order. Docs: [plans/DISC_LOAD_PLAN.md](archive/campaign/DISC_LOAD_PLAN.md) D2.

Every image carries the fixed disc serial `HALODCE001` (mkdcdisc `-s`). mkdcdisc's default serial is `IND-` plus a hash of the boot binary, and
Flycast's per-game VMU is keyed on the serial: without the fixed one every build (and each disc) got a new, empty VMU, so settings and the campaign save
seemed to vanish.

**Rebuild all maps: the checklist and the traps that cost hours (2026-10-29).**

1. `python tools/assets/build_map.py --all` (nine maps at once, never a10). Wait for its exit status; a failure in one map stops the run with a traceback at the end of the log, so read the tail, not the start.
2. `python tools/assets/build_map.py --map a10`, only after step 1 has finished.
3. `python tools/assets/build_map.py --stage`, once, after both.
4. Host suite (`tools/bin/cc-venv/Scripts/python.exe -m unittest discover -s tests`, see the gcc paragraph below), then commit, then the numbered image.

Traps:
- **`--skip-audio` is only for runs where nothing changed the sound plan.** A new sound reference (a weapon's zoom sounds, an attachment, a vehicle loop) changes the planned class rates, and `sfx_areas.py` then stops with `the audio must be converted again with the planned class rates` (exit 2, "sfx quality") on the first map it reaches: the whole run fails late, after the slow steps. After such a change run without `--skip-audio`, every map.
- **Never run `--all` and `--map a10` at the same time** (see the order rule below).
- **Check the exit status of every step before the next one**; the chain stops at the first failure. A build "finished" line in the log is not success.
- **Assets and `weapons.bin`:** a version bump of any exported bin (weapons.bin v10) makes every built map stale; rebuild all maps, then the tests that read built data pass again.
- **Converter changes that touch geometry** (BSP winding, collision) change the built `.dcb` of many maps; the arena tables (`tools/assets/outpost_arenas/*.bin`) are baked from them and `tests/test_firefight_arena.py` fails when the committed `.bin` no longer matches. Check it before blaming the arena.
- **Scratch and logs** go under the session's scratch folder, with `TEMP` and `TMP` pointed there; never on C:.

**Map asset build order (the user, 2026-10-29): a10 always builds last, on its own.** `build_map.py --all` builds the other nine maps (all at once) and never a10; start `build_map.py --map a10` only after that run has finished (two runs touching a10's files at the same time left its anims and graph data inconsistent), then stage once with `build_map.py --stage`.
Host checks: `python -m unittest discover -s tests -v`. The Python suites also compile
and run the C tests (`tests/*_test.c`) with the host `gcc`. Run `tools/setup_cc_venv.ps1` once, then run the suite
with `tools/bin/cc-venv/Scripts/python.exe` (it brings a `gcc` launcher onto `PATH` for itself and its child processes).
The launcher (`tools/cc_shim/ccshim.py`) runs a real gcc first: the `HOST_GCC` env var (full path to gcc.exe), else the
`MINGW_BIN` key (bin dir of MinGW-w64 gcc, MSYS2 `mingw64/bin`) from `config/config.local`. Only when neither is set does it
fall back to `zig cc` (clang, so clang-only warnings can fail `-Werror`). Reinstall after editing the shim:
`tools/bin/cc-venv/Scripts/python.exe -m pip install ./tools/cc_shim`;
the editor suites need `QT_QPA_PLATFORM=offscreen`. Most tests use synthetic data; some
read the built assets in `assets_build/` and skip when they are missing.

All paths live in `config/config.local` or env vars (KOS_BASE, KOS_CC_BASE, HALO_XISO, EMU, FLYCAST_EXE, DC_EMU,
DC_BIOS_DIR, DC_OUT). Never commit that file.

Note: Makefile uses `kos-cc`; source KOS `environ.sh` in the same shell first (sets KOS_CC_BASE etc.). The Makefile carries `-DNDEBUG` itself (asserts off, the release flags): it adds the flag to the exported `KOS_CFLAGS` when `environ.sh` lacks it, never twice (`tools/build-kos.sh` also turns the sample's line on for a fresh clone). `ALLOW_ASSERTS=1` is the one switch for a build with asserts: it takes `-DNDEBUG` out (`make ALLOW_ASSERTS=1`, or the same in the environment); a build that still ends without `-DNDEBUG` (or with `-UNDEBUG`) and no `ALLOW_ASSERTS=1` stops; F-NDEBUG-GUARD).

## Gallery-only test image

`make gallery CDI_OUT=out/gallery.cdi` (KOS shell, `PYTHON` a Windows Python) builds `halo-dce-gallery.elf` with `HALO_GALLERY_ONLY=1`: it boots straight into ONI DATABASE, with no title or menu, and leaving the model list enters it again.
Its controls default to DUAL STICK with INVERT Y on (the right stick's up / down inverted; `src/main.c`, her rulings: she is its only user and it has no menu to change them); the game's own defaults (SOUTHPAW, INVERT Y off) are unchanged.
`tools/stage_gallery.py` copies only what the viewer opens from the staged disc tree into `build/gallery_disc`: fonts, menu sounds, the viewer's music, `gallery.pak`, `gallery_shadow_proxy.pak`, `gallery_h2sky.bin` and four a10 files for the backdrops (map.bin, tagindex.bin, bitmaps.pak, models.pak).
The target refuses an existing `CDI_OUT`. Name a new file (`out/gallery-2.cdi`, ...) instead.
It is a test image, not a numbered release: it gets no `docs/BUILDS.md` row, and its version hash is that of the tree it was built from (`-dirty` with uncommitted edits).
Never give it to a tester as a game build.

## MULTIPLAYER test image (disc 3)

`make mp-elf` builds `out/halo-dce-mp.elf` in `build/mp/`: every object again with the campaign's flags plus `-DDCE_MULTIPLAYER=1` (mk/mp.mk, read by the Makefile's last line).
`make mp-disc` makes the disc 3 image from `assets_build/discs/disc3` (`tools/stage_discs.py` after the MP bake), with the MP ELF as its boot file. Its name always ends in `-PARITYTEST.cdi`, and it refuses any other name or an existing file.
`make mp-clean` removes only the MP objects, their `.d` files, the MP serial stamp and the MP ELF. It never removes an image, and plain `clean` does not touch them.
Run these from an MSYS2 shell (`tools/build-game.ps1`) or from Windows Python / PowerShell. Never run them from Git Bash: MSYS2's make started there loses its arguments and environment.
Full step-by-step for a new developer (bake, stage, build, run, tests, source map): [MULTIPLAYER_BUILD.md](MULTIPLAYER_BUILD.md). Steps, times and boot checks: docs/archive/multiplayer/MP_PORT_PLAN.md section 13.
Death voices (F15.y): an MP map's `aivox` step is `tools/assets/mp_deathvox.py` (its `audio` step converts the categories `sfx,aivox`). The male Spartan's are the map's own (the player unit's death sounds, 11025 Hz). The female Spartan's are a Halo 2 asset, a DEPARTURE like the Cortana import: eight wordless cries of the `marine_tough` bank, read from `maps/01b_spacestation.map` of your Halo 2 disc (the file step 5 already extracts) and kept at 22050 Hz. Without that map the female body uses the male voice. AICA cost per map: about 134 KB male + 44 KB female, in every area (sfx_areas.py counts it; its tier plan lowers sound-effect rates first). No disc profile cut.

### Build profiles: campaign, multiplayer or both (F15.content, Lead 2026-11-03)

The launcher's `BUILD_CONTENT` (setup question "What do you want to build?", step "What to build") picks the half or halves a build makes; `PLAY_MODE` still picks
the image layout, and the CD-R cuts stay `gdrom` only. Unset is `campaign`: the build as before.

| BUILD_CONTENT | Emulator / GDemu | GD-ROM (CD-R) |
|---|---|---|
| campaign | `halo-dce-v<NN>-b<N>.cdi` (about 1,250 MB) | disc 1 + disc 2 |
| multiplayer | `...-b<N>-mp<0.NN>.cdi` (about 300 MB with 13 maps; staged in `assets_build/disc_mp`, mkdcdisc `--no-padding`) | disc 3 only (padded) |
| both | one `...-b<N>-full-mp<0.NN>.cdi`: the campaign stage + every MP map (`stage_discs.py --add-mp`), campaign ELF as 1ST_READ, `MP.BIN` + `HALO.BIN` at the root (F15.exec) | disc 1, 2 and 3 (disc 1 + `HALO.BIN`, disc 3 + `MP.BIN`) |

F15.exec (2026-11-04): MAIN > MULTIPLAYER on the campaign ELF hands over to the MULTIPLAYER ELF with KOS `arch_exec` (`src/exec_hop.c`), CAMPAIGN / FIREFIGHT on the MP ELF
hands back. `arch_exec` needs a plain image, never the scrambled 1ST_READ, so `make disc` / `make mp-disc` write `MP.BIN` / `HALO.BIN` into `build/exec`
(`tools/mp_exec_image.py --disc`: build identity scrubbed, padded to 32 B, leak checked) and hand them to mkdcdisc with `-f`; the staged folder is never
written. Which go on: a single image of both gets both (about 2.07 + 2.03 MB); a release disc 1 gets `HALO.BIN`, disc 3 `MP.BIN`; a one-half single image
gets none (the row says "MULTIPLAYER is not on this disc."). `-Content both` bakes both halves in one batch (`build_map.py --all --mp-all`) for every PLAY_MODE.

`tools/build-game.ps1 -Content multiplayer` bakes every MP map at once (`build_map.py --mp-all`), stages (`tools/stage_discs.py --mp-stage`, or `-MpRelease`
for disc 3) and runs `make mp-disc` (`MP_PADDING=0` for the single image). The default `-Content campaign` also writes the image marker into
`assets_build/disc` (`tools/stage_discs.py --marker`), and refuses a stage that holds an MP map. The marker says single image only over a whole half: a
campaign stage missing any of the ten maps' map.bin gets single 0 (INSERT DISC prompts as before) and the names printed; a MULTIPLAYER or both stage
missing any MP map is refused. Every staged folder gets `/image.bin` (16 B, src/disc_swap.h):
a single image says which halves it holds (the game's "CAMPAIGN is not on this image" note and the hidden CREDITS / RECORDINGS rows read it; that menu.c wiring lands after the networking lane's menu hunk), each
release disc says it is a release disc. GD-ROM discs are the same in every profile; each carries `/image.bin` since F15.content (16 B, single 0). OpenCE
has no disc marker (one Xbox DVD); the marker is Dreamcast only. The MULTIPLAYER-only single image leaves out OUTPOST's opening and end theme, its story
pictures and the CREDITS files (Lead 2026-11-03): a content scope cut (that image has no campaign half to read them), NOT a fit cut, so it applies in
every PLAY_MODE; release disc 3 keeps them. `MP_PADDING=0` (`--no-padding`) on that single image is a load speed HYPOTHESIS until her GDemu check;
release disc 3 stays padded. A stage folder is never deleted or overwritten: move it to
the Recycle Bin and build again. Saved: about 238 MB (campaign only) or about 1,190 MB (multiplayer only) against both.

## Packed BSP vertices (F-BSP-VPACK, #138)

Staging a map (`build_map.py --stage`) writes the BSPs named in `tools/assets/pack_bsp.py` `PACKED_BSPS` (a50_muster, a50_hangar) to the disc with 20 B vertices instead of 32 B (DCBS version 8); `assets_build` keeps the float file. A memory cut in every play mode (not a disc profile cut): muster -1,127,304 B, hangar -959,528 B of main RAM. Positions on a 1/1024 wu grid (hangar's widest chunks 1/256), no rebake.

## Compiler flags: -O3 on by default (her yes 2026-11-10)

Two build switches are ON for every image, TESTER and PARITYTEST included (she ran the b9 -O3 PARITYTEST: it runs well, and the a10 command display and nav wall screens look fine by eye). Both are a relink, no bake; mk/mp.mk follows the Makefile, so the MP ELF has them too.

| Switch | What it does | ELF text (measured, kos-cc 15.2) |
|---|---|---|
| `COLLISION_O3` (default 1; tracker F-COLLISION-O3) | the walk and trace objects (`bipmove`, `collision`, `objcoll`, `actor_mover`, `devices`) at `-O3` | +18,112 B |
| `MODEL_SUPPORT_O3` (default 1; tracker F-MODEL-SUPPORT-O3) | the model path's support objects (`anim`, `fx`, `objlight`, `dynlight`, `matfx`) at `-O3`; `level.c` untouched | +22,340 B (anim +6,568, fx +6,960, objlight +5,260, dynlight +1,840, matfx +1,712; data / bss 0) |
| `LEVEL_MODELS_O3` (default 1; tracker F-LEVEL-O3, `src/level_opt.h`) | `level.c`'s 20 hot draw functions at `-O3`; the F78 / F82 display paths stay at their `-O2` code | +44,576 B |
| `PERF_MARKS` (default 1; tracker F-PERF-MARKS, `src/perf_marks.h`; `make PERF_MARKS=0` is for an A/B run, never a numbered image) | 0 turns the statistic timing marks of `level.c` into plain statements (no timer read, no bucket); the marks the game reads stay; a PARITYTEST image keeps all marks | 0 B at the default (code and sections identical to before, .debug_line +32 B from a line shift; the disc is unchanged); `=0` campaign text -21,588 B, rodata -135 B (-21,723 B in all), bss -168 B; MP release (SERIAL_VERBOSE=0) text -17,032 B, rodata -252 B, bss -168 B; PARITYTEST MP: no-op (marks kept) |
| `LEVEL_COLD_SIZE` (default 1; tracker F-B10-LEVEL-COLD, `src/level_opt.h`) | the offset: `level.c`'s 19 functions that never run in a gameplay frame (ONI DATABASE viewer helpers, DEBUG INFO / serial diag, level and model loaders) marked `cold`, built for size; not `level_gallery` itself (sh-elf-gcc 15.2 ICE with `-m4-single`, the b11 image build); display paths and `pv_*` unchanged (tests/test_level_opt.py compiles the cold campaign and MP builds) | -69,010 B (campaign PARITYTEST), -68,526 B (campaign release), -70,931 B (MP) |

b10 measured the gate: a50_control HEAP after load 2,046 KB free, 2 KB under (Parity's hidden boot, 2026-11-10). `LEVEL_COLD_SIZE` takes about 67 KB back; ESTIMATE until a boot: a50_control about 2,113 KB free. Before it: together +62,688 B resident text with no offset, data / bss 0, VRAM 0, AICA 0. **Not measured with -O3 yet:** the HEAP-after-load FREE rows (a10, a50 muster, a50 hangar, one MP map; the gate is at least 2,048 KB free). The earlier 'a10 heap about 2,289 KB' figure is unverified (no b9 log exists). The first PARITYTEST image boot must log the LOADRAM / HEAP after load rows; if any of them is under 2,048 KB the defaults go back to 0. A/B escape: `make COLLISION_O3=0 LEVEL_MODELS_O3=0 ...` (a make argument or an environment value) builds the old `-O2` code; each switch has its own stamp, so a changed value rebuilds exactly its objects.

## Serial log tier

`SERIAL_BOOT` (F-SERIAL-OFF, 2026-12-05, `src/serial_out.h`): the boot tier from the name (Lead ruling): a numbered tester / release name `1` ERRORS (errors and one-line summaries, a few bytes a load), a PARITYTEST or unnumbered name `0` OFF (KOS `dbgio_disable`, nothing reaches the UART), `2` FULL, `3` FLOOD (PARITYTEST). A Flycast / Parity log run: `make disc SERIAL_BOOT=2` on a PARITYTEST or unnumbered name (a TESTER name refuses it), or DEBUG > SERIAL LOG = FULL before the load. `SERIAL_VERBOSE` then picks what FULL compiles in (`src/serial_tier.h`, tracker F-SERIAL-TIER). `1`, FULL: every row. `0`, QUIET: errors and one line summaries, about 4 KB of the 40 KB a map load prints (a30, b25 log). Rows leave at 115200 baud, about 87 us a byte (measured in Flycast, 1081 B 94 ms; on a console with no cable it is read from KOS `scif.c`, not measured), so FULL costs about 3 s a load.

A `CDI_OUT` name holding `PARITYTEST` is FULL, every other image QUIET; `make disc SERIAL_VERBOSE=1` or the environment overrides. DEBUG > SERIAL LOG picks OFF / ERRORS / FULL (FLOOD on a PARITYTEST image: the flood rows of `serial_tier.h SERIAL_FLOOD_PREFIX` too) for one session without a new image. `make disc CINE_SHAKE_OFF=1` (only with `SERIAL_VERBOSE` 1, a PARITYTEST name or `make SERIAL_VERBOSE=1`; ignored when it is 0; own stamp, `mk/mp.mk` the same for the MP ELF) draws no camera shake in a baked scene and prints one `CINE SHAKE OFF` row at every BSP load of the scene, so a scene over several BSPs prints one per BSP (F-CINE-CHIEF-STAR). The Chief rows (`CINE CHIEF`) of the same row cost PARITYTEST image BSS +7,172 B (cine_row_last 128 x 52 B + cine_row_obj 128 x 4 B + cine_row_tick 4 B, about 7.2 KB; text +1,208 B), a release image 0. The boot sheet's `LOADRAM` rows are FULL only: a boot read for them needs a PARITYTEST image or SERIAL LOG FULL. `GREN_STAGGER` (F-GRENADE-STAGGER, #122): follows `SERIAL_VERBOSE` (a PARITYTEST image 1, a release image 0; own stamp; the MP ELF always 0): 1 compiles in the staggered, heading-first grenade walk used with DEBUG > RENDER GRENADE FLEE on (ai.o text +961 B, data +4 B; compiled out +164 B: the cache fixes); `make disc GREN_STAGGER=0` with a PARITYTEST name is the A / B image with the OpenCE timing.

`DEV_OVERLAYS` (F-RAM-DEV-OVERLAYS, `src/dev_overlays.h`) follows the same name: a PARITYTEST / dev image keeps the DEBUG INFO stats screens, the CAMDIAG rows and the ocean DEBUG panel; every other image drops that code (about 18 KB of text, measured from the linked ELF). `make DEV_OVERLAYS=1` forces them on. The achievement toast, the SAVING corner and the OUTPOST PROFILE page are player screens and stay.

## Fresh clone

A fresh clone needs no manual git or pip step. Build runs `tools/fresh_deps.py --ensure` first: SH4DER-PVR (one pinned commit, 8ae4b4a) with its two submodules, SH4ZAM and KOSMOS Maths, at the commits that SH4DER-PVR commit records; the game builds its maths only from those two folders. Each folder is checked by its content, not by a version string, so a copy from another commit is refused with the fix. Moving SH4DER-PVR's pin moves all three. The Invader definitions and OpenCE are cloned when missing, and OpenCE gets the pinned commit the multiplayer directory needs (a fetch, no checkout). The full list of outside dependencies and who provides each is in that script's header. The launcher's Cores number caps the whole build: the launcher and build-game.ps1 pin themselves to that many logical cores, and every step inherits it (#314).

First start on a new PC (#317):

- `dc-halo.bat` needs Python 3.12 or newer. When it is missing, the bat offers winget (`Python.Python.3.12`, for this user; that accepts the Python licence and the winget source terms). Then it makes `dc-halo.exe` (MinGW when present, else Windows' own C# compiler, `launcher/exe/Stub.cs`) and starts it.
- SETUP > **Get missing tools** asks once for each missing item, in this order:
  - MSYS2 (winget, `C:\msys64`) plus one pacman line (make, git, gcc; plus meson, ninja, autotools, libtool, libiconv and libpng while mkdcdisc is not built);
  - the build Python (`requirements.txt`, with Numba);
  - FFmpeg (winget; the launcher reads the new PATH itself, so no relaunch);
  - an emulator;
  - KallistiOS and its toolchain;
  - SH4DER-PVR with SH4ZAM and KOSMOS Maths;
  - mkdcdisc, built from `third_party/mkdcdisc` with MSYS2;
  - `dc-halo.exe`.
- Build does not start while MSYS2 or a build tool is still missing. It says which one, and SETUP installs it.

## Release path

The launcher's Build (BOTH, Emulator or GDemu) makes the same image as the team's tester release (her order, #316). `tools/release_build.py` holds the steps, and Lead's release batch runs the same code:

1. `release_build.py preflight` stops when:
   - the tracked tree has changes;
   - for an image with MULTIPLAYER, `XP_OFFICIAL_PINS_FILE` is set but the file is missing or invalid (its value is never printed).

   With the key unset it uses the repo's own `config/xppins.cfg` (the official servers); only with no file at all does it print one warning and go on with no official crossplay server (broadband still lists v42 servers). It then hashes what a bake must never change: BSPs, collision, chunk visibility (`bsp/*.vis`), ambient and dialogue indexes, audio paks. The staged disc and `static_bakes_candidate/` are left out.
2. `build-game.ps1 -Content both -BakeOnly`: every map at once, then the saved editor version. There is no bake-effort choice; the Cores number is the only throttle.
3. `release_build.py gates`, stopping at the first failure with one line:
   - **Keep-identical.** Never a silent skip.
     - It stops when the bake changed a tracked file, or when the source changed during the build.
     - A changed keep file stops the build and is named, unless one of its own producers changed since the bake that made it. A producer is a tool that can write THAT file's path, plus the local modules it imports at module level (`release_build.py KEEP_WRITERS`, narrowed per file by `writers_for`). A campaign `bsp/` `.dcb` comes from `convert_bsp` / `refresh_materials`, an `h2/` arena's `.dcb` / `.dcc` from `convert_h2bsp` only, and `.dcc` from `convert_collision`. `.vis` comes from `export_chunk_vis` / `static_bakes`, and a change to the approved store `tools/assets/static_bakes/` also counts. `sfx/ambient.bin` comes from `ambient_bank`, plus `h2_ambience` on the MP hosts only. The dialogue indexes come from `build_dialogue` / `discography_pack`, and `menu/` from `outpost_music`. `tests/test_release_build.py` scans `tools/` and fails on a writer missing from the table. The migration allowance (a tree with no record) is used once: `build/release/migrated.json` is written with the first record, and with it present a missing `last_bake.json` stops the build. New discs or a new play mode also allow the change. Every change is listed in `build/release/keep_changed.txt`.
     - A first bake has no keep files to protect.
   - **Stale.** A stale recorded step is refreshed first (#329): the launcher's gate step runs `build_map.py --refresh-stale` itself, hidden, logged to `build/release/refresh_stale.log`, then checks again ONCE; only a step still stale after that stops the build, with the plain reason. It runs before the keep-identical check, and the files the refresh itself rewrote (a models rebake changes `dialogue_index.bin`, the refresh rebakes it) become the keep baseline (listed in `build/release/keep_refreshed.txt`); a file the bake had already changed, or one the refresh did not write, still stops unless its producer changed. `build-game.ps1` also runs the refresh after the preferred models, so a10's audio chain follows models / bitmaps / custom-models. The one exception is the `audio` record of the 13 MP maps (the fanfare false positive), which is never cleared by running `audio` and never starts a refresh. a10's anims step is a recorded step too (#334: `anims.pak`, `ffbody.bin`; the Alpha maps' anims are rebaked whole by `--all`): a changed `convert_anims.py` rebakes a10's anims, custom-models, preferred-models and skull-model, then the audio chain, so the OUTPOST bodies never keep an old `ffbody.bin`.
   - **Audio.** `tools/audio_consistency.py`.
   - **Locks and census.** The a10 locks (`test_a10_displays_locked`, `test_a10_frozen_golden`, `test_a10_bridge_isolation`), then the a50 census. Each must run at least one test.
     - The c20 census runs once its test exists.
     - The ratrace MP census is dropped: no test exists for it.
   - **Record.** When every gate passes, `build/release/last_bake.json` records the source and settings for the next compare.
4. `build-game.ps1 -Content both -SkipProfileBake -Tester -MakeArgs disc,-j<cores>`: the tester name without `-PARITYTEST`, so the serial log is QUIET. Multiplayer approval stays off.

`release_build.py bake PLAN.json` is the team's batch rebake: preflight, then one job per map, all at once, then the gallery, then one stage, then the gates. `release_build.py images --expect <name>` builds the PARITYTEST image, then the tester one, and never overwrites an image. Logs go to `build/release/`.

## Strict build requirements (the user's rules, 2026-10-23)

Every image that leaves the machine, tester or dev, obeys all of these. They exist because an image once shipped with the wrong Cortana, in the wrong place, under a name nobody could place.

1. **Never build with Halo CE's Cortana. Forbidden, period.** Halo: DCE draws only the Halo 2 Cortana (`import/prefer/characters/cortana/cortana.dcactor`, applied by `tools/assets/apply_preferred_models.py` to a10, b40, c40 and d40). `make disc` runs `tools/verify_build_inputs.py` first and REFUSES to build when any of those four maps still holds the retail model, or when the staged `assets_build/disc/<map>/models.pak` differs from `assets_build/<map>/models.pak`. Do not bypass it, do not edit it out, do not build with `make -o`/by hand around it. If it refuses, fix the assets (`apply_preferred_models.py --map <map>`, then `build_map.py --map a10 --stage-only`) and build again.
2. **Rebuilding a map's models rebuilds Cortana's swap.** Any `convert_models.py` / `build_map.py` run that rewrites a map's `models.pak` (a10, b40, c40, d40) is followed by `apply_preferred_models.py --map <map>` and a restage before the next image. `tools/build-game.ps1` does both on every run.
3. **Clean tree, no `-dirty`.** Images come from a clean worktree of `HEAD` (docs/VERSIONING.md "What a tester build must be"). A `-dirty` string never goes to a tester.
4. **Output location.** Builds go to `<release folder>\` (a kept tester or milestone image is copied to `<release folder>\NotableReleases\`). The image is the numbered `out/halo-dce-v<NN>-b<N>.cdi`. Never leave a finished image only under `out/` with an odd name, and never leave `.tmp.cdi` behind (if an emulator holds the file, rename after it closes).
5. **File name: `halo-dce-v<NN>-b<N>.cdi`**, the version and the image count on the title screen (for example `halo-dce-v0.3.8-b3.cdi`; one row per image goes into `docs/BUILDS.md` by `tools/build-game.ps1`; add `-note` only for a labelled one, such as `halo-dce-v0.3.8-b3-majorissues.cdi`) (docs/VERSIONING.md). **Never `batch##`**: a batch is not a release identity.
6. **A failed load names itself.** A level that cannot load shows the last stage and asset in a pop-up over the title (COULD NOT LOAD LEVEL, the whole text, an OK that A, ENTER, START or B dismiss; `menu_show_load_error`, `menu_draw_load_error`) (`Level a30 failed: <stage> <asset>`; an out-of-memory render buffer says `Out of RAM: render buffers` with the KB free and needed). Do not replace that with a generic message.
7. **Tests before the image:** `python -m unittest discover -s tests` (or the suites for the touched files) and the KOS compile of touched objects with the image's real flags: `make -n` for the object's line, the KOS environment sourced with sh-elf-gcc and the MinGW DLLs already on PATH (else environ.sh falls back to `-m4-single-only`, a different ABI: the b11 LEVEL_COLD ICE was missed that way). Report failures; do not hide them.
8. **Nobody boots the emulator but the user.** An image is "built", never "verified", until she says so.

## Build self-checks (the user's ruling 2026-10-27: every numbered image verifies itself)

Crossplay `disc` and `mp-disc` carry no certificate: the game list is fetched over plain HTTP (`src/net/crossplay_warthog.h`: host, format and limits; no certificate, no clock),
and the old `XPLISTCA.DER` packaging step is gone (2026-11-19; one data sector, 543 bytes, less on the disc). `tools/build-game.ps1 -Content both|multiplayer` (the launcher's Build) adds `MP_CHUPATHINGY=1` and `DIRECTORY_CONSOLE_SETUP=1` itself unless you pass your own value (her rule 2026-11-10, #249); the campaign-only image has neither. Non-crossplay packaging is unchanged.

The DCE directory (ONLINE SETUP and the server list, #339) comes from the disc too: with `DIRECTORY_CONSOLE_SETUP=1`, `disc` and
`mp-disc` put `DIRDCE.CFG` at the disc root from `DIRECTORY_CONFIG_FILE` (make argument or environment, else the `config/config.local`
key of the same name), through `tools/net/stage_directory_config.py` (checks the DCEDIR header and the network version; make the file with
`tools/net/configure_directory.py --family dce`: the directory's HTTPS origin, its Ed25519 master public key, the DER trust anchor). That is
public values, like config/xppins.cfg: config/dirdce.cfg in the repo is the default. No file at all: one warning line, no file, the build goes on; the disc's ONLINE SETUP then says
"This disc cannot go online." (the b6 / b7 images had none). Campaign and stock MP images are unchanged.

Official crossplay servers come from the disc: crossplay `disc` and `mp-disc`
puts `XPPINS.CFG` at the disc root from `XP_OFFICIAL_PINS_FILE` (make argument or
environment, else the `config/config.local` key of the same name, else the repo's
`config/xppins.cfg`, the official servers, her ruling 2026-11-13: the invite is readable on every disc anyway,
so every player's own build ships it). Layout in `config/xppins.example.cfg`:

- 1 to 4 lines `<invite><TAB><name>`, LF or CRLF. Invite: 64 lowercase hex (the first 32
  are the server key's hash). Name: 1 to 15 printable characters.
- Every line is an official server, in order, on broadband and modem alike (owner
  2026-11-10): its row shows first, with the pin's name and invite, and a listed copy of
  its key hash is never an ordinary row. The modem profile (`MP_XP_MODEM_PROFILE=1`)
  also makes those the only servers a modem joins with crossplay on.
- `tools/net/prepare_crossplay_pins.py` checks it with the game's own rules and refuses a
  bad file (`--check <file>` checks one by hand). Unset: one warning line, and the disc
  has no official server (broadband still lists every v42 server; a modem with crossplay
  on joins nothing and says so).
- A new server key or token needs only a new file and a new image, no code change.
- Cost: one data sector (at most 328 bytes); RAM 332 bytes static (parsed pins), about
  0.5 to 0.7 KB more code (SH-4 -Os), 329 bytes of list-worker stack during the one read;
  VRAM and AICA 0.

`tools/build-game.ps1` and `make disc` check their own inputs, so an image is never made from a stale or hand-patched asset. Each failure names the map, the file, why, and the exact command that fixes it; nothing is bypassed.

- **Self-repair, then preflight (the user's ruling 2026-10-28: the launcher's bake / build / image must succeed every time):** `build-game.ps1` first runs `build_map.py --refresh-stale`, which rebakes any map's `models.pak` / `bitmaps.pak` / `vehcoll.pak` / `matfx.bin` made by other generator files than the tree's (and what must follow them), and restages. `--all` never rebakes a10, so this is what keeps a10 current after a converter change. Just before the compile it runs `verify_build_inputs.py` on the staged disc (the check `make disc` runs again), so a refusal costs seconds, not a finished bake and compile.
- **Rebake order (2026-11-02):** a bitmaps rebake runs the chain `verify_build_inputs.rebake_cmd` prints, never a bare `--only bitmaps`: bitmaps -> (a10) custom-models -> preferred-models -> (FIREFIGHT maps) ff-terminal. The later steps append to `bitmaps.pak` / `models.pak`, so a bare bitmaps run drops the Cortana textures (about 125 KB on a10, b40, c40, d40), a10's imported actor and the terminal copy; the dither-stale check prints the full chain.
- **Cortana package:** the package is tracked in git, so the build never rewrites it. `build-game.ps1` runs `tools/assets/h2_cortana.py --no-preview --out build/cortana_check.dcactor` and stops when those bytes differ from `import/prefer/characters/cortana/cortana.dcactor` (the zip has fixed timestamps: the same code and disc give the same bytes). Fix: `python tools/assets/h2_cortana.py --no-preview`, then commit the regenerated package.
- **gallery.pak:** no map build makes it. `build-game.ps1` asks `tools/verify_build_inputs.py --gallery-status`; when an input changed it runs `python tools/assets/build_gallery.py --all`, and it copies `assets_build/gallery/disc1/gallery.pak` + `gallery_shadow_proxy.pak` into `assets_build/disc` after the restage. A full gallery build writes `assets_build/gallery/gallery_inputs.json` (the hashes of its tools, `src/gallery.h`, the Cortana package and the built map files it reads, and which Halo 2 scene maps were there); without that record the file times decide.
- **`make disc` (`tools/verify_build_inputs.py`, standard library only, read only, a few seconds) refuses the image when:**
  - a10, b40, c40 or d40 holds Halo CE's Cortana, or her model / textures carry another package's signature than the tracked package (`preferred_skin`, `preferred_tex` in `models.json`). Fix: `apply_preferred_models.py --map <map>`, then `build_map.py --map a10 --stage-only`;
  - a built map of the disc is not staged, or a staged `models.pak`, `bitmaps.pak`, `tagindex.bin`, `anims.pak`, `vehcoll.pak`, `vehfeat.pak`, `sfx/matfx.bin` differs from `assets_build/<map>`, or a staged `arenas.bin` (also `ffc40/`, `ffmaw/`) differs from `tools/assets/outpost_arenas/<map>.bin`. Fix: `build_map.py --map a10 --stage-only`;
  - a staged `models.pak`, `bitmaps.pak`, `vehcoll.pak` / `vehfeat.pak`, `sfx/matfx.bin` or `sfx/vehsfx.bin` is older than its generator (`verify_build_inputs.py STEP_SOURCES`: `convert_models.py` + `texanim.py` + `custom_models.py` + `shadow_proxy.py` and its JSON, `convert_bitmaps.py`, `convert_vehicle_collision.py`, `export_matfx.py`, `vehicle_audio.py` + `ambient_bank.py`). The vehicle sound step always runs with the sound planner behind it (`--only vehicle-audio,sfx`, what `rebake_cmd` prints): `sfx` has no record of its own, so a bare `--only vehicle-audio` leaves `sfx_quality.json` stale and the gate cannot see it. `sfx_areas.py` (the reach walk, `chunk_boxes`) and `build_map.py` (`MP_VEHICLE_MAPS`, `has_vehicles`) are not among the vehicle sources: a change there needs the same two steps by hand. `build_map.py` writes `assets_build/<map>/bake_record.json` (the generator hashes) after each of those steps; with a record the hashes decide, without one the times do (a clean tracked file counts from its last commit, so a fresh clone does not look newer than its assets), and a `models.pak` without a record is a warning that names the re-bake;
  - the FIREFIGHT / OUTPOST buy terminal (`h computer bank`) is not whole (tagindex, models.pak, bitmaps.pak) in a30, b30, b40, c10, c20, c40, d20 (the `ff-terminal` step) or a10, d40 (their own tags);
  - the disc root lacks `difficulty.argb` (`tools/extract-menu-graphics.py`), its `gallery.pak` is stale or not the built one, or `story_art.pak` is older than `docs/images/outpost` or not the built one (no pictures folder: a warning);
  - a **numbered** image (`CDI_OUT` named `halo-dce-v<NN>-b<N>...cdi`, or `DCE_RELEASE=1`) lacks the Halo 2 maps of her scene clips (`05b_deltatowers.map`, `07b_forerunnership.map`, `08b_deltacontrol.map` in `export/h2/maps` or `DCE_H2_MAPS`): the message gives `python tools/audio/xiso.py extract "<your Halo 2 disc image>" maps/<name> export/h2/maps/<name>`. Any other build gets a warning.
  - the disc profile of the audio and the songs is not the one the build runs with (`profile_problems`: a PLAY_MODE / DISC_CUTS switch after the bake), or a listed map's `bitmaps.json` holds a normal map at another side than `tools/assets/torch_bump.py` lists, or none of them (`torch_problems`; the list is always on, so there is no switch to read). `torch_bump.py` is an input of the `models` and `bitmaps` stale gate.
- **Release path gates (Parity's audit, row 4.1a, 2026-12-03):** decided before the bake, so a refusal costs seconds:
  - `build-game.ps1` sets TEMP, TMP and TMPDIR to `BUILD_TMP` (config.local) or `build/tmp` in the checkout, whatever the caller had; a folder on the system drive stops the build (her order: no temp on the system drive). It prints `Temp: <folder>`.
  - a `CDI_OUT` / `MP_CDI_OUT` the caller named (make argument, environment, config.local) that already exists stops the build before the bake; make says the same after the compile.
  - `tools/release_gate.py tree`: an image is built from a clean committed tree. A changed tracked file (`docs/BUILDS.md` aside, the row of the image before) or an untracked file under `src/`, `mk/`, `tools/`, `import/` or the `Makefile` stops it, before the bake and again before the compile. The Makefile stamps such a tree `-dirty` (untracked sources included), and `build_number.py record` writes no BUILDS row for a `-dirty` stamp.
  - `build_number.py check` runs before the bake: a build number already recorded for other code stops it. `record` exits 3 (no more silent skip) when the number is taken at the end.
  - `tools/release_gate.py disc`: a staged single image against the name and the switches. A campaign stage under a `-full-mp` name (or the reverse), the multiplayer-only stage under `make disc`, or a both stage without `MP_CHUPATHINGY=1` and `DIRECTORY_CONSOLE_SETUP=1` (rule #249) is refused: `build-game.ps1` before the compile, `make disc` again at the top of its recipe.
  - the preflight (`verify_build_inputs.py`) runs for `mp-disc` too, and `-Content campaign` / `both` without the staged campaign half (`assets_build/disc/a10/map.bin`) is an error, no longer a skipped check.
  - `tools/release_gate.py switches` (TC-1, Parity's audit): the Makefile reads its switches with `?=`, so an environment variable or a make argument beat the image name. On a **numbered** name the serial tier, the dev screens and the PVR tier (`SERIAL_VERBOSE`, `MP_SERIAL_VERBOSE`, `DEV_OVERLAYS`, `MP_DEV_OVERLAYS`, `PVR_FX`, `OCEAN_SCENE`) must be what the name says (`PARITYTEST` = verbose, no `PARITYTEST` = quiet, `-OCEAN-` = the ocean scene), and a **tester** name (no `PARITYTEST`) keeps every test and A/B switch at its Makefile default (`CINE_SHAKE_OFF`, `GREN_STAGGER`, `PERF_MARKS`, `COLLISION_O3`, `PERCEPTION_ON`, `OPTFLAGS`, `X10PERF`, `SHADERS_TEST`, the network test switches, and the rest of `TESTER_DEFAULTS`). `DISC_SORT`, `XP_VEHICLES`, `MP_XP_MODEM_PROFILE`, `OCEAN_GALLERY` hold their Makefile value on **every** numbered name, and `MP_OPENCE` / `MP_OPENCE_WORLD_PROBE` equal `MP_CHUPATHINGY` (mk/mp.mk takes the first `?=` that runs: 1 under crossplay, else 0). A `PARITYTEST` image may still run the documented A/B switches. An **unnumbered** `CDI_OUT` (`out/x.cdi`) is the test image: any switch. `build-game.ps1` asks before the bake (the environment and the `K=V` make arguments, with the name this build will get); `make disc` and `make mp-disc` ask again as their first prerequisite. `tests/test_release_gate.py` pins each default to its `?=` line, so a changed default is a test failure.
  - `tools/stage_discs.py --require-whole` (PF-7, Parity's audit): a **numbered** image needs EVERY map of its half staged, not only `a10`. `-Content campaign` needs all ten campaign `map.bin`, `-Content both` and the MULTIPLAYER maps. `build-game.ps1` asks before the compile (after the stage, with the name), `stage_discs.py --marker ... --cdi <image>` refuses instead of writing the quiet `single 0` marker (INSERT DISC prompts) a partly staged campaign used to get, and `release_gate.py disc` (so `make disc` too) refuses a numbered name over a marker that says it is not a whole single image. A test image's own name (`out/x.cdi`) keeps the old rule: a partial stage builds, with its prompts.
  - `verify_build_inputs.py` step 9, bake reuse (PF-3, Parity's audit): the image gate compared step hashes and file times and never read `assets_build/<map>/bake_reuse.json`, so a change of data, settings or flags the reuse fingerprint covers could pass it. Each staged map but a10 (campaign and MULTIPLAYER) is now asked `bake_reuse.check`, the verdict `build_map.py --all` acts on (complete record of this version, today's steps, scripts, data, settings, tools, flags and files read from other maps, folder as recorded): a map it would bake again is **refused on a numbered image** (a warning on a test image), with the map and the first thing that moved. The step-hash gate (3) still runs on its own, so the two cannot disagree (PF-11). `python tools/verify_build_inputs.py --reuse-status [disc]` prints every map's verdict, read only. Needs the Windows Python (numpy): a Python without it REFUSES a numbered image (a skipped check is a hole) and only warns on a test image; `build-game.ps1`'s preflight runs it with the right one. The gate only ever adds a refusal: no check is skipped because a record says current.
- `make gallery` checks the staged gallery the same way (`verify_build_inputs.py --gallery-only`).
- Read only, against any tree: `python tools/verify_build_inputs.py assets_build/disc assets_build --cdi out/halo-dce-v<NN>-b<N>.cdi` lists everything a numbered build would refuse.

## Bake step stamps: a current step is skipped (#315, Lead 2026-11-13)

`tools/assets/step_stamps.py` stamps the declared steps (audio, cinematics, bitmaps, models, mp-nav, mp-nav-<h2>): their scripts and imports, the
repo data and the assets_build files they read, the settings and tool versions, and the bytes they wrote. A step is skipped only when that stamp
is unchanged AND every recorded output still has its bytes; any other step always runs. bitmaps / models keep their own outputs in
`assets_build/<map>/.step_cache/` and a skip copies them back, because later steps rewrite those paks in place. A step whose outputs a later
step rewrites and that has no cache (campaign audio: music.bin, cutscene.bin, audio_manifest.json, tagindex.bin) is never current, so it runs.

- Default: skip. `DCE_STEP_STAMPS=off` runs every step (still records); `DCE_STEP_STAMPS=dry` runs every step and writes
  `build/reports/step_stamps_dry.jsonl`; `python tools/assets/step_stamps.py --compare` checks that report.
- Proof (S2, 2026-11-13, commit cac6fa91, `build_map.py --all --mp-all --effort 0`, two bakes in a row, dry): 82 would-skip steps wrote the same
  bytes, 0 DIFFERENT (bitmaps 22, models 22, mp-nav 17, audio 13, cinematics 8). Bake 2 still ran: campaign audio on 9 maps (rewritten later,
  see above), c10 cinematics (its own bin was declared as an input; removed).
- Not cached: campaign audio would need 456 MB more in `.step_cache` (9 maps, MEASURED) for about 1,410 s of audio step time per bake
  (MEASURED, summed over the maps, which run side by side).

## Bake reuse: a current map is kept (the user, 2026-11-29)

`build_map.py --all` / `--mp-all` keep a map whose bake is current (`tools/assets/bake_reuse.py`, record `assets_build/<map>/bake_reuse.json`,
PC only) and bake the others whole, as before. Current = the record is complete; every step's argv and the .py files its script imports or runs
are unchanged; the tracked data (tools/assets, tools/audio, tools/mapeditor, import, assets_editable: the map's own editor folder only; the tag
schema; src/lang_*.json, src/tag_text_en.json, src/menu_widgets.h and the Exo 2, Saira, IBM Plex JP / Greek fonts; the probe C files the host
DLLs compile and every header they include) is unchanged; the settings (disc profile cuts, DCE_SENV_R565, DC_BAKE_NUMBA, the
source discs, the Halo 2 maps, FFMPEG, KOS_BASE, src/level.c's `CORTANA2` switch), the tools (ffmpeg, wav2adpcm, gcc, numba, numpy, Pillow,
Python) and `--bake-impostors` are unchanged; every file of the folder is the one the last whole bake left; the files it reads from other folders
(ff-terminal donors, bloodgulch's tags for the skull, assets_build/h2) are unchanged and no such map is baked in the same run; and
`verify_build_inputs.stale_bake_steps` reports nothing. The bake prints `reused` or `baked (<first reason>)` per map.

- `--rebake-all` (build-game.ps1 `-RebakeAll`) bakes every map. `--only` and `--skip-audio` never reuse. A map named with `--map` / `--maps` is
  always baked; with `--mp-all` the MULTIPLAYER maps it adds may be reused. Any build of a map marks its record incomplete (once, before its
  first job) until a batch bakes it whole again.
- A map is recorded when its own whole bake succeeded (Lead 2026-11-29): the maps are independent, so an MP failure keeps the campaign maps'
  records and a failed map is baked again next run.
- Order: the phase decision is made from the requested maps (two or more campaign maps: phases, even when reuse leaves one). The campaign maps
  finish before the MULTIPLAYER jobs start (zanzibar's ambience reads b30's loops.bin). When bloodgulch is baked in the run, every campaign
  skull-model that read its tags.pak (P3, before the MP jobs) runs again after bloodgulch's bake, in the same run, and that map is recorded from
  this run's tags.pak: the image never carries an old skull graph. A failed bloodgulch leaves those maps unrecorded.
- Not per step: preferred-models, ff-terminal, skull-model and the fanfare rewrite earlier packs in place, so one stale step rebakes the map.
  Per-step reuse is the step stamps' (above).
- `make disc` (`tools/verify_build_inputs.py`) stays the authority and does not read the reuse record.
- A first bake of a reader and its donor in one run: the reader may bake once more next run (it recorded the donor file as missing; never a
  wrong reuse).
- Residuals (accepted, Lead 2026-11-29): a file is hashed again only when its size or mtime moved, and the source discs and Halo 2 maps are
  known by name, size and mtime. A same-size same-mtime replacement is not detected; use --rebake-all. The host DLL caches of
  cinematic_vehicles.py / recorded_paths.py (in %TEMP%) still key on their first-level sources; the reuse fingerprint follows every header.

## Bake, build and test rules (learned the hard way)

Written 2026-11-10 after the b10 / b11 / b12 night. Rulings: docs/EXECUTIVEACTIONS.md.

Bake:
- Never run one step of a bake chain alone. The campaign audio chain (audio, stitch-music, dialogue, aivox, footsteps, ambient,
  weapon-audio, vehicle-audio, sfx, sfx-use ...) runs whole. The b10 images were broken by running `audio` alone (superseded).
- Footsteps never go alone. The 22 table maps: `build_map.py --only footsteps,matfx,vehfx,sfx,sfx-use` (`sfx-use` reads the sfx
  runtime_audit.json); on a vehicle map add `vehicle-audio` before `sfx`. a10 differs (A10_STEPS): footsteps, matfx, ambient,
  weapon-audio, vehicle-audio, sfx, sfx-use, and NO vehfx.
- A footsteps-only change needs NO `audio` step: footsteps reads the audio manifest and writes none.
- Multiplayer maps hosted from Halo 2: `h2-ambience` runs after `ambient`, before `sfx`. Running `ambient` alone drops the hosted
  arenas' ambience; `sfx` alone does not, so a footsteps rebake does not need `h2-ambience`.
- After every bake: the post-bake shard run and the a10 display lock tests.
- The bake record stores the generator file hashes per step. A stale record means rebake, not a hand edit.
- The a10 pak golden is recaptured on purpose only, after an a10 models + bitmaps rebake, with an EXECUTIVEACTIONS entry.

Pins:
- `tests/test_mp_guest.py` holds a campaign-identity baseline that pins a commit hash. After any commit that changes campaign
  tokens of `level.c`, `gameplay.c` or `gameplay.h`, move the baseline to that commit in the NEXT commit.
- A comment-only change does not move it. Run `test_mp_guest` on every such commit.

Test environment:
- Export the three keys the shard runner exports from `config/config.local`: KOS_BASE, KOS_CC_BASE, HALO2_XISO. Do NOT export every key: DC_OUT (an absolute output folder) makes four `test_mp_makefile` tests fail (they expect `out/`).
- Put the repo and `tests` folders on PYTHONPATH.
- MinGW `bin` FIRST on PATH: the Git Bash gcc fails silently otherwise.
- TMP and TEMP on the data drive, never the system drive.
- Tests run in 4 shards at below-normal priority (the machine stays usable), never one module after another (48 min). A shard with MemoryError (or VirtualAlloc / VirtualProtect failed, out of memory allocating, a host compiler crash) reruns only those modules, serially; a module that passes alone is not a failure.
- Real KOS compile flags are `-m4-single`. The `-m4-single-only` fallback hides compiler crashes; the Makefile guard refuses it.

Images:
- Commit the BUILDS rows BEFORE the next build: `tools/build_number.py` reads them.
- Images only from a clean committed tree. Order: PARITYTEST, then TESTER. Never overwrite an image.
- The pins file: `XP_OFFICIAL_PINS_FILE` in `config/config.local` if set, else the repo's `config/xppins.cfg` (her ruling 2026-11-13: it ships in the repo so every player's own build has the official servers).
- Build of full / multiplayer adds `MP_CHUPATHINGY=1` and `DIRECTORY_CONSOLE_SETUP=1` itself (#249).

Scratch:
- All scratch on the data drive, under each session's own folder.
- Lead recycles after each commit (sessions report "scratch done: paths"). Nothing is deleted from disk.
- The recycle script refuses ReparsePoints, tracked edits and paths in use.

## Languages on the disc (F-LANG-TABLE, H3)

A translation is `src/lang_<code>.json` (our own text; Russian: `src/lang_ru.json`, Gouache 2026-11-13). The disc stage bakes each one to
`/cd/lang_<code>.bin` in its code page (`tools/lang_strings.py bake --lang`, Russian CP1251) and `tools/assets/convert_fonts.py` writes the
Russian menu font `dossier_fonts_ru.pak` (Saira ASCII + the Cyrillic the text uses in Exo 2 Regular, third_party/exo2, OFL 1.1). The game offers
a language only when both files are on the disc; `tools/verify_build_inputs.py` refuses a disc with `src/lang_ru.json` and either file missing.
Russian adds about 88 KB to every disc profile (no cut: `lang_ru.bin` 50,748 B + `dossier_fonts_ru.pak` 39,150 B); the Latin pak grows 308 B
(the Russian name's six letters).

Every disc stage (`build_map.py` stage_a10_disc: the launcher, `build-game.ps1` and `make disc` all stage through it) first runs
`convert_fonts.py --if-stale`: it writes `fonts.pak`, the subtitle rows and the DOSSIER paks only when `assets_build/menu/fonts_stamp.json` (PC only)
does not match the tree (the converter and its imports, `src/menu_widgets.h`, `src/lang_ru.json`, the Saira and Exo 2 files, the map, `HALO_XISO`) or a
pak is missing or not as written; its lines go to `build/convert_fonts.log`, one line on the console. A stage-only build (a10 already baked) gets
new paks when the Russian text or the converter changes; a fresh clone gets them at its first stage.

With the Russian text the font step also writes `hud_fonts_ru.pak` (14,756 B, every disc profile): the HUD's Cyrillic, read at a level's start and
freed (O3); without it a Russian level keeps English HUD text.

**Subtitles (F-SUBTITLES-BAKE, #327).** The dialogue lines are our own text, committed per language and map as `assets_editable/subtitles/<code>/<map>.json` (`en`, `pt_br`, `ru`, `fr`, `ja`, `el`; no `it` or `de` lines exist yet; one row per clip permutation: folder, clip, tag, speaker, text). The `subtitles` step (`tools/assets/convert_subtitles.py`, after `dialogue`) bakes each to `assets_build/<map>/subtitles_<code>.bin` (DCSB, `tools/assets/subtitle_blob.py`; Latin-1 en, pt_br and fr, CP1251 ru, CP1253 el, two-byte glyph codes ja plus a glyph file `subtitles_ja_font.bin` a map). The step bakes every language that has a file; `subtitle_blob.disc_file_names()` is the one list the stage, the disc order and the stage check read, and a language switched off in `src/lang.h` (Greek and Japanese outside `DCE_LANG_ALL=1`, and on every gdrom disc) is neither staged nor checked. Disc cost of the ten campaign maps: fr 77 KB, el 59 KB, ja 57 KB plus 665 KB of glyph files; a gdrom (CD-R) disc takes fr only (+77 KB); a row the build does not hold (tag, folder or permutation) stops the step naming it. No file for a map and language: nothing is baked and the step's older output is removed. A10 rows use the folders x10, x20, x30. `--out <folder>` (tests) reads a map's audio from `<folder>/<map>/audio`, a10 too: with another layout the step stops on the missing file, never writes a wrong blob. Host only; resident cost per map and language is the blob (about 10 KB for the 191 Russian a10 lines).

**Greek and Japanese test flag (#431, her call 2026-12-04).** Greek and Japanese stay off by default (`src/lang.h` LANG_DISABLED_MASK). One opt-in flag turns both on: `DCE_LANG_ALL=1` in the environment of the build (the launcher's build inherits it). The same flag drives the objects (Makefile LANG_ALL: every object `-DLANG_DISABLED_MASK=0u`, the MP ELF too) and the disc stage (`tools/lang_strings.py` disabled_codes: the el / ja tables and paks are staged). emulator, GDemu and build images only, any image name; a gdrom build never takes it (objects: DISC_GATE 1 or PLAY_MODE gdrom; stage: PLAY_MODE gdrom; PLAY_MODE from the environment, else config.local) and a release candidate never does (`tools/release_build.py` make args LANG_ALL=0 and drops the flag; the launcher's release bake and image steps remove it from their environment). Unset = the default objects and disc. Cost on the single image: about 1.0 MB (520 sectors): Greek 281 KB (tables 18 files, three font paks), Japanese 747 KB (the menu pak 618 KB). Switching the flag rebuilds every object (own stamp); no rebake.

**Japanese pause paks.** The pause menu cannot hold the whole Japanese menu font (617 KB of pak, 768 KB of atlas against the pause's 48 KB and 40 KB), so each group of pause pages has a small font of its own, and each of its three sizes (page name, rows, notes) holds only the characters that size draws. The page names are a few characters, so the title size stays tiny and a whole group fits. The groups, their files and what each costs while it is up (disc bytes, VRAM; one is open at a time, none in gameplay):

| File | Pages | Disc | VRAM |
|---|---|---|---|
| `ja_pause.pak` | the pause page and its confirm cards | 15,364 B | 16,384 B |
| `ja_settings.pak` | SETTINGS, AUDIO, CONSOLE, VMU, the restore-defaults card | 24,568 B | 28,672 B |
| `ja_controls.pak` | CONTROLS, REMAP, BUTTON GUIDE | 32,432 B | 36,864 B |
| `ja_video.pak` | VIDEO (all tabs), its cards | 36,008 B | 36,864 B |
| `ja_wide.pak` | the resolution test | 11,492 B | 12,288 B |

`tools/assets/ja_pause_pages.json` lists the characters of each group and size; `python tools/assets/ja_pause_paks.py` reads them off the real menu (it draws every page through a recording sink with the Japanese table in, steps the cursor through every row and the right arrow through every value) and `--write` rewrites the list when the menu text changes; `python tools/assets/ja_settings_paks.py` prints what each pak costs. `tests/test_ja_pause_pak.py` fails while the list is stale or a pak is over 40 KB of VRAM or 48 KB of RAM. A kanji outside the 常用 list is written in hiragana. The menu table is the same one (`lang_ja.bin`): the paks hold the same glyph ids as the whole pak, only fewer. They go on the disc with Japanese (`DCE_LANG_ALL=1`; never on a gdrom disc), and the pause reads the pak of the page on screen: moving to a page of another group closes one pak and reads the next. A page outside the groups has no pak, so the pause closes the table there and draws English; a text a pak lacks a glyph of (the objective line, the save result, an untranslated note) is drawn by the HUD's own fonts.

**Japanese text replacements.** Every Japanese string (subtitles, speaker names, HUD, tag and menu rows) goes through `tools/lang_strings.py` `ja_fold` before it is encoded: `tools/assets/ja_fallback_readings.json` lists each old word and the common word (or kana) that replaces it, so no table, pak or glyph file holds a kanji outside the 2,136 常用 kanji (`tools/assets/joyo_kanji.json`). `src/lang_ja.json` and `assets_editable/subtitles/ja` keep the text as written. The glyph list is sorted by code point, so a change to the table renumbers it: bake the maps, the menu tables and the menu paks together. The data credit is in `third_party/edrdg/NOTICE.md`.

## Logo and menu labels

Edit `tools/assets/data/menu_logo_white.png`, then run `python tools/extract-menu-graphics.py --logos-only` and rebuild.
Menu labels and the separate DREAMCAST EVOLVED text remain editable in `src/menu_draw.c` (the pages) and `src/main.c` (the title).
