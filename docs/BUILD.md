# Build

Needs: Python 3, MSYS2 (make, git), KallistiOS + sh-elf toolchain built,
mkdcdisc 0.0.4, FFmpeg with Xbox ADPCM decoding, Pillow 12.3+, your Halo CE Xbox
disc image, and Demul (or real DC).

1. Build toolchain: KallistiOS `utils/dc-chain` (see KOS README), then build KOS (`make` in KOS root
   after sourcing `environ.sh`).
2. `python launcher/launcher.py setup` then `doctor`.
3. Build/install [mkdcdisc](https://gitlab.com/simulant/mkdcdisc) following its
   BUILDING.md. Put native Windows executable at `tools/bin/mkdcdisc.exe`, or
   put `mkdcdisc` on MSYS2 PATH. `MKDCDISC` can override the executable path.
4. `python launcher/launcher.py build`. This extracts/converts menu audio and
   graphics before compiling. Set HALO_XISO to your Xbox XISO or extracted disc.
   Install Pillow with `python -m pip install 'Pillow>=12.3'` if needed.
5. Double-click `dc-halo.bat` (also `halo-dc.bat`). On the **Image** tab, choose
   **Use latest build**, then **Launch game**. Browse also accepts another CDI/GDI.
   Image selection is remembered; emulator launch does not block the window.
   Configure a controller in Demul input settings.
   Launcher selects Demul's `gdrImage` plugin automatically, backing up changed
   settings to `Demul.ini.launcher-backup`. Close an existing Demul game first.
   CLI: `python launcher/launcher.py run` or `run "path/to/game.cdi"`.

Outputs: `out/halo-dce.elf` and the dev image **`out/halo-dce-dev.cdi`** (or configured DC_OUT). `out/halo-dce.cdi` is the
promoted image: copy the dev image over it by hand once it looks good. The launcher's **Use latest build** picks the newer of
the two.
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

Audio extraction is reusable groundwork: XISO lookup, Xbox map decompression,
sound-tag lookup, permutation-chain assembly, Xbox ADPCM decoding. The current
command selects only title music and UI sounds; it is not a whole-game converter.
`python tools/extract-menu-audio.py --source path/to/ui.map` also accepts a map
directly. FFmpeg converts the chant and Halo theme to 22050 Hz stereo PCM16.
The chant plays once (33.3s), then the theme loops (108.3s). Music streams from CD;
menu effects are small mono AICA samples. Runtime buffers do not hold the whole song.
Settings adjust music enable/volume and menu sounds; values last until reset.

`python tools/extract-menu-graphics.py` extracts original graphics and rebuilds
the logo texture. Edit **assets_editable/halo-logo.png**, keep 640x256 and alpha,
then rebuild. It is created only when missing and never overwritten by extraction.
Keep `halo-logo-original.png` as the untouched reference. Both assets_editable/
and assets_build/ contain private game-derived files and are git-ignored.

Direct make users must run both extraction commands first. The disc packs the
contents of assets_build/menu at its root using mkdcdisc `-D`.

Host checks: `python -m unittest discover -s tests -v` and
`gcc -std=c11 -Wall -Wextra -Werror -Isrc tests/menu_test.c src/menu.c -o build/menu-test`
followed by `build/menu-test`. Tests use synthetic data, not game files.

All paths live in `config/config.local` or env vars (KOS_BASE, KOS_CC_BASE, HALO_XISO, DC_EMU,
DC_BIOS_DIR, DC_OUT). Never commit that file.

Note: Makefile uses `kos-cc`; source KOS `environ.sh` in the same shell first (sets KOS_CC_BASE etc.).
