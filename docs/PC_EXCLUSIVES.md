# Optional Halo CE Retail PC Multiplayer Exclusives

This document explains how the optional **Halo: Combat Evolved (Retail PC)** multiplayer add-on integrates into **Halo: Dreamcast Evolved**, how to set it up from your own legal backups, and how vanilla Xbox / Halo 2 builds and online multiplayer compatibility remain completely untouched when it is disabled.

---

## 1. Zero-IP Policy

**No copyrighted game assets are shipped in this repository.**

Every map BSP, collision hull, texture, shader bake, weapon/vehicle model, animation rig, audio bank, HUD sprite, and optional GDEMU cover image is extracted and compiled locally at build time from the user's own legal backups:

- **`HALO_XISO`** — Your own retail Halo: Combat Evolved (Xbox) disc image or extracted folder (existing upstream requirement).
- **`HALO_PC_DIR`** *(optional)* — Your own retail Halo: Combat Evolved (PC) install folder, `MAPS/` folder, mounted CD drive, or loose-file `.iso` containing `bitmaps.map`, `sounds.map`, and the 6 PC-exclusive multiplayer maps (`dangercanyon.map`, `deathisland.map`, `gephyrophobia.map`, `icefields.map`, `infinity.map`, `timberland.map`).

Only pure-code converters, runtime C modules, unit tests, and numeric metadata (tag-ID lists in `tools/assets/opaque_runtime/*.json` and bot nav coordinates in `tools/assets/data/nav_train/deathisland.tsv`, matching the existing upstream format) are stored in git.

---

## 2. Vanilla & Online Multiplayer Safety Guarantees

- **Opt-in by default:** Leaving `HALO_PC_DIR` unset leaves the standard upstream build flow unchanged.
- **Zero PC code in Campaign:** `Makefile` explicitly filters `src/pc_water.c`, `src/pc_flame.c`, and `src/pc_fuelrod.c` out of the Campaign ELF (`out/halo-dce.elf`). Verified with `sh-elf-nm` (`0` PC symbols).
- **13 vanilla Xbox MP maps untouched:** All 13 stock Xbox multiplayer maps (including `bloodgulch`), `net_version` checks, and stock HUD behavior remain unchanged so players stay 100% compatible with vanilla builds and online multiplayer.
- **Strict feature gating:** PC weapons (`WPN_PC_KINDS=2`), PC map shader/texanim passes (`IS_PC`), PC spawn/pickup caps (`PICKUP_SETTLE_MAX`, `MP_LEVEL_MAX_STARTS`), and the OpenCE motion-tracker blend/sonar pass are strictly gated behind PC build flags.

---

## 3. Step-by-Step Setup & Integration Guide

### Step 1 — Configure `HALO_PC_DIR` (User-Provided Backup)

Point `tools/assets/pc_install.py` at your own legal Halo CE Retail PC installation folder, its `MAPS/` directory, a mounted CD drive, or a `.iso` image containing loose `MAPS/*.map` files:

```bash
# Option A: Point directly at an installed Halo PC folder (no copy) and write config/config.local
python tools/assets/pc_install.py --source "/path/to/Halo" --write-config

# Option B: Copy the 8 required .map files into git-ignored assets_editable/pc-maps/
python tools/assets/pc_install.py --source "/path/to/Halo/MAPS" --copy --write-config

# Validate the configured HALO_PC_DIR at any time
python tools/assets/pc_install.py --check
```

You can also configure `HALO_PC_DIR` directly through `launcher/launcher.py` (listed under optional settings as **Halo PC maps / CD**).

> **Note for retail CDs:** Retail Halo PC CDs pack `MAPS/*.map` inside an InstallShield CAB archive. Install Halo PC from your retail CD first and point `--source` at the installed `Halo/MAPS` directory.

### Step 2 — Convert the 6 PC Multiplayer Maps

With `HALO_XISO` and `HALO_PC_DIR` set in `config/config.local`, convert any or all of the 6 PC maps through the standard asset pipeline:

```bash
for m in dangercanyon deathisland gephyrophobia icefields infinity timberland; do
    python tools/assets/build_map.py "$m"
done
```

Each map exports to `assets_build/<map>/` (git-ignored), producing BSP/collision, `512x512` RGB565 macro terrain + detail layer 0, `256x256` cliffs, `models_x.pak` mid-distance scenery, PC weapon/vehicle packs, AICA audio banks, and verified bot navigation.

### Step 3 — Build Campaign & Multiplayer ELFs and Package the CDI

From your KOS / SH-4 build shell (MSYS2, WSL, or Linux container):

```bash
# 1. Build vanilla Campaign ELF and confirm zero PC symbols are linked
make all
sh-elf-nm out/halo-dce.elf | grep -E 'pc_flame|pc_fuelrod|pc_rwarthog|pc_water' || echo "Campaign ELF PC symbols: 0"

# 2. Build Multiplayer ELF (includes PC weapons/vehicles under WPN_PC_KINDS=2)
make mp-elf

# 3. Verify disc tail / media layout and build CDI (default audio-data layout)
python tools/check_disc_tail.py
make disc CDI_OUT=out/halo-pc-dce.cdi DISC_NAME="HALO PC DCE" DISC_SERIAL=HALODCEPC1
```

### Step 4 — Run the Verification Suite

Run the host unit tests (Python + host C tests via `gcc` + SH4ZAM headers):

```bash
python -m unittest \
    tests.test_pc_flame \
    tests.test_pc_fuelrod \
    tests.test_pc_rwarthog \
    tests.test_pc_water \
    tests.test_pc_portal_bfs \
    tests.test_pc_r10_fixes \
    tests.test_vehicle \
    tests.test_banshee \
    tests.test_mp_banshee \
    tests.test_mp_engine \
    tests.test_assets \
    tests.test_disc_cdr_fit
```

### Step 5 — Optional GDEMU / openMenu Cover Art (Locally Derived)

If you want custom 1080p / `256x256` `BOX.DAT` / `128x128` `ICON.DAT` RGB565 twiddled PVR artwork for GDEMU `openMenu`, supply your own base 1080x1080 cover image locally:

```bash
python tools/assets/pc_cover_art.py \
    --src assets_editable/halo-box-art-NA.jpg \
    --out-dir assets_build/gdemu_artwork \
    --badge-title "HALO PC" \
    --badge-sub "PC EXCLUSIVES"
```

Outputs are written into git-ignored `assets_build/gdemu_artwork/` and cross-checked byte-for-byte against `tools/gdemu_cover.to_pvr()`.

---

## 4. Architecture Map (For Selective Review or Cherry-Picking)

| Area | Files | Notes |
| --- | --- | --- |
| **Installer & Launcher** | `tools/assets/pc_install.py`, `tools/assets/pc_map.py`, `launcher/launcher.py` | Optional `HALO_PC_DIR` validation & config wiring |
| **Build System** | `Makefile`, `mk/mp.mk`, `tools/check_disc_tail.py` | Campaign exclusion of `src/pc_*.c`; `WPN_PC_KINDS=2`; `DISC_NAME`/`DISC_SERIAL` |
| **Flamethrower** | `src/pc_flame.c/.h`, `tools/assets/pc_flamethrower.py`, `tests/pc_flame_test.c`, `tests/test_pc_flame.py` | FP rig, alpha-blend fire clouds, char decals, PSI gauge, bot AI |
| **Fuel Rod Gun** | `src/pc_fuelrod.c/.h`, `tools/assets/pc_fuelrod.py`, `tests/pc_fuelrod_test.c`, `tests/test_pc_fuelrod.py` | FP rig, Covenant sheen, plasma orbs, contrail, blast clouds, overheat |
| **Rocket Warthog, Banshee & Shade Turret** | `src/pc_rwarthog.h`, `src/vehicle.c/.h`, `src/level.c`, `tools/assets/pc_vehicles_audit.py`, `tools/assets/export_vehicles.py`, `tools/assets/export_attachments.py`, `tests/pc_rwarthog_test.c`, `tests/pc_r10_fixes_test.c`, `tests/vehicle_test.c` | Rocket salvo & reload bar, Banshee canopy/wing flares/contrails/bomb cooldown, Shade rise/hover/recoil & OpenCE cyan `beam tendril` |
| **Water, Shields, Teleporters & Terrain** | `src/pc_water.c/.h`, `tools/assets/convert_bsp.py`, `tools/assets/convert_bitmaps.py`, `tools/assets/convert_models.py`, `tools/assets/texanim.py`, `tools/assets/pc_water_audit.py`, `tests/pc_water_test.c`, `tests/test_pc_portal_bfs.py` | `IS_PC`-gated `scex` shield bakes, teleporter mist/scroll shaders, 512px terrain + detail layer 0, `XFAR_MP_PC` scenery, open-air portal BFS |
| **HUD & Audio** | `src/hud_game.c`, `src/weapon_audio.c/.h`, `tools/assets/export_hud_sprites.py`, `tools/assets/ambient_bank.py`, `tools/assets/sfx_areas.py`, `tools/audio/*.py` | `WPN_PC_KINDS==2`-gated OpenCE motion tracker blend/sonar ring; AICA-budgeted PC audio banks |
| **Optional GDEMU Art** | `tools/assets/pc_cover_art.py` | Pure-code local PVR generator from user-supplied base image |

---

## 5. Example Initial Setup & Integration Prompt

If you want a single self-contained checklist or starter prompt to inspect, test, or selectively integrate this add-on into a working checkout of `dc-halo`, you can copy and adapt the block below:

```text
Integrate and verify the optional Halo CE Retail PC multiplayer exclusives branch
(`pr/halo-pc-exclusives`) on top of `dc-halo` `main`:

1. Pre-flight (keep vanilla builds 100% intact):
   - Confirm `HALO_XISO` is set in `config/config.local` and no copyrighted assets
     are tracked in git (`git status`, `git diff --stat main`).
   - Run `python tools/assets/pc_install.py --source "<YOUR_HALO_PC_DIR>" --write-config`
     followed by `python tools/assets/pc_install.py --check` to verify `bitmaps.map`,
     `sounds.map`, and all 6 PC maps (`dangercanyon`, `deathisland`, `gephyrophobia`,
     `icefields`, `infinity`, `timberland`).

2. Review modular boundaries (optional cherry-pick points):
   - Installer/config only: `tools/assets/pc_install.py`, `tools/assets/pc_map.py`,
     `launcher/launcher.py`.
   - PC weapons: `src/pc_flame.*`, `src/pc_fuelrod.*`, `tools/assets/pc_flamethrower.py`,
     `tools/assets/pc_fuelrod.py`, `tools/assets/pc_weapons.py`.
   - PC vehicles & vehicle polish: `src/pc_rwarthog.h`, `src/vehicle.c`,
     `tools/assets/export_vehicles.py`, `tools/assets/export_attachments.py`.
   - PC maps/shaders/water/teleporters: `src/pc_water.*`, `src/level.c`,
     `tools/assets/convert_bsp.py`, `tools/assets/convert_bitmaps.py`,
     `tools/assets/convert_models.py`, `tools/assets/texanim.py`, `tools/assets/mp_maps.py`.
   - Optional HUD radar blend/sweeper (strictly gated on `WPN_PC_KINDS == 2 && DCE_MULTIPLAYER`):
     `src/hud_game.c`.

3. Build & verify both vanilla safety and PC features:
   - Convert the 6 PC maps with `python tools/assets/build_map.py <map>`.
   - Build Campaign ELF (`make all`) and assert `sh-elf-nm out/halo-dce.elf`
     contains 0 symbols matching `pc_flame|pc_fuelrod|pc_rwarthog|pc_water`.
   - Confirm vanilla `bloodgulch` build output and `net_version` are unchanged.
   - Build MP ELF (`make mp-elf`) and run `python tools/check_disc_tail.py`.
   - Run host unit tests:
     `python -m unittest tests.test_pc_flame tests.test_pc_fuelrod tests.test_pc_rwarthog tests.test_pc_water tests.test_pc_portal_bfs tests.test_pc_r10_fixes tests.test_vehicle tests.test_banshee tests.test_mp_banshee tests.test_mp_engine tests.test_assets tests.test_disc_cdr_fit`
   - Package a test CDI with `make disc CDI_OUT=out/halo-pc-dce.cdi DISC_NAME="HALO PC DCE" DISC_SERIAL=HALODCEPC1`
     using the default `audio-data` layout and verify in Flycast or on GDEMU hardware.
```
