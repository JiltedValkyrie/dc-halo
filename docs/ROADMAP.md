# Roadmap and status

Start here after a context reset. This file is the live status of the full-game plan; update it at the end of every milestone or
sub-phase (status, date, what the user verified on boot, what comes next).

- Full plan (approved 2026-10-15, background and per-milestone design): [plans/FULL_GAME_PLAN.md](plans/FULL_GAME_PLAN.md)
- Current specs in progress: [plans/weapons/SPEC.md](plans/weapons/SPEC.md), [plans/doors/SPEC.md](plans/doors/SPEC.md)
- Rules: [../AGENTS.md](../AGENTS.md) (OpenCE authoritative, SH4ZAM math, dev image only, never boot the emulator)

Status words: **todo**, **next**, **wip**, **coded** (host tests pass, in dev image), **booted** (user booted the dev image and
accepted it), **promoted** (copied to `out/halo-dce.cdi`, only on the user's word), **skipped**.

## Milestones

| M | What | Status | Doc |
|---|---|---|---|
| M0 | HUD meter: per-round thresholds from byte 0, OpenCE combiner colours | coded, in dev image | [HUD.md](HUD.md) adaptation 2 |
| M1 | Model markers, weapons.bin (DCWP v2), variant table, per-weapon sounds, pickups by tag | coded, in dev image | [WEAPON_AUDIT.md](WEAPON_AUDIT.md) M1 |
| M2 | NPCs hold weapons as cards at the hand marker; stance clips by weapon class | booted 2026-10-15 ("fine") | [IMPOSTORS.md](IMPOSTORS.md) Held weapons, [WEAPON_AUDIT.md](WEAPON_AUDIT.md) M2 |
| M7 | All 10 maps, level select, Alpha banner, map.bin v2, generic sky, DCAM v3, sbsp strip, dialogue 11025 Hz, PC-only files kept off disc | booted 2026-10-16 (user booted the dev image) | [MAPS.md](MAPS.md), [AUDIO.md](AUDIO.md) |
| D | Doors and device machines as OpenCE: groups, tag speeds, script events, animated panels, collision follows the panels. A10 and all ten maps (same converter) | **coded** (host tested, in dev image out/halo-dce-dev.cdi) | [plans/doors/SPEC.md](plans/doors/SPEC.md), [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) Devices |
| W | All 8 player weapons (sniper, shotgun, rocket, needler + the 4 a10 ones), 2-slot inventory, projectile pool. Pulled forward from M3 by the user | **next** (phase W1) | [plans/weapons/SPEC.md](plans/weapons/SPEC.md) |
| M3 | Rest of M3: FP throw/melee/overheat states, grenade models + bounce, tag-driven fx baker, material impacts, enemy fire effects | todo (after W) | plan M3 |
| M4 | Death and ping anims, persistent per-actor animator, corpse pool | todo | plan M4 |
| M5 | AI vocals and combat sound (`ai_vox.c`, positional sfx) | todo | plan M5 |
| M6 | VMU campaign save (quit-to-menu + map won), title Continue, disc swap | todo | plan M6 |
| M8 | Perf gate (16 fps now, target stable 30 or a measured floor); outdoor map perf | todo | plan M8 |
| M9 | HSC census + generic campaign compiler; **shared tag pack per disc** (deferred here from M7) | todo | plan M9 |
| M10-11 | Vehicles: Warthog core, then gunner, Ghost, Scorpion, Banshee | todo | plan M10-11 |
| M12-13 | Multiplayer: 2P Slayer on Blood Gulch, then game types + 13 MP maps | todo | plan M12-13 |
| M14-16 | AI pathfinding/vehicle AI, new actor types (Jackal, Hunter, Flood, Sentinel), dropships/recordings | todo | plan M14-16 |
| M17+ | One Alpha map at a time to full campaign: a30, b30, a50, b40, then disc 2 | todo | plan M17+ |

The user skipped M3 once ("Just skip m3. Make all maps available and with level select. Then do M3."), so M7 ran before M3, and
then asked for the extra weapons first ("Add those weapons first").

## Weapon expansion (W) phases

Spec: [plans/weapons/SPEC.md](plans/weapons/SPEC.md). Decisions D1-D6 there are settled (8 kinds in order pistol, AR, plasma
pistol, plasma rifle, sniper, shotgun, rocket, needler; hitscan below 4.0 wu/tick; one 64-slot projectile pool; 2-slot inventory,
hold reload 7+ ticks to swap; FP rigs resident per BSP; AI projectiles last).

| Phase | What | Status |
|---|---|---|
| W1 | weapons.bin v3: 8 kinds, projectile + response tables, FP slots 11/23-25, zoom fields, header 48 B | **next** |
| W2 | Two-slot inventory, swap, ready lockout, shotgun shell reload | todo |
| W3 | Pickups, swap prompt, drops (player and actor death), dropped-weapon drawing, grenade type switch | todo |
| W4 | Projectile pool replacing grenades: homing, attach, area damage, needler super-combine | todo |
| W5 | Player firing: error cone, pellets, distance damage, overpenetration, zoom, charged bolt | todo |
| W6 | FP rigs for all kinds (shared hands), convert_anims WEAPONS, per-BSP FP budget | todo |
| W7 | Projectile/tracer rendering, per-map fx sheets | todo |
| W8 | AI projectiles behind `GP_AI_PROJECTILES` | todo |
| W9 | Tests, docs (departures into WEAPON_AUDIT.md) | todo |

## Doors and device machines (D)

Spec: [plans/doors/SPEC.md](plans/doors/SPEC.md) (OpenCE evidence table, as-built differences). Done in code: DCAM v4, OpenCE group
model in `devices.c`, six script events, `DCDV` + machine graphs, `pose_device` drawing, `DCD2` collision with live pose. Not done:
rebuild every map, stage, dev image, user boot. Do not build the dev image before the maps are rebuilt (`campaign_load` rejects v3).

Rebuild: `python tools/assets/build_a10.py --only campaign-runtime,door-collision,anims`, then
`python tools/assets/build_map.py --all --only campaign-runtime,door-collision,anims`, then `build_a10.py --stage-only`.

To check on boot: small doors open when approached (0.8 s) and close about 1.5 s after the player leaves; blast doors stay as
scripts leave them and take 14 s when scripted; the half gate stays half and is crouchable; a closed door blocks, an open one does
not, a moving one blocks where its panels are; doors behind the player stay shut after `mission_bsp`; a `space_battle` machine
must not open from far away (radius 100 rule unchecked); doors really animate (the baked clip must be an overlay, unverified).

Follow-ups (out of scope for D):

- F1 controls (`ctrl`): action key, `device_frontfacing`, `device_can_change_position`, `control_toggle` on the position group.
  Maps a30, a50, b30, b40, c10, c40, d40 (a10 has none).
- F2 elevators (`mach` flag bit2): carry bipeds by the elevator node delta (`units/bipeds.c:3003-3030`).
- F3 door effects: open/close/opened/closed/depowered/repowered effects via positional `sfx_play`; the `locked` cue.
- F4 `objcoll` wiring is separate work; do not break it.
- F5 `device_group_change_only_once_more_set`, `device_one_sided_set`, `device_set_never_appears_locked` events when a map's
  scripts need them (a10 does not); non-door machine collision.

## Open items carried forward

- Start points for non-start BSPs on Alpha maps are not floor-snapped.
- Outdoor map performance not measured; sky parts use the base map only.
- Detail pass ([DETAIL_MAPS.md](DETAIL_MAPS.md), coded 2026-10-16, not booted; a30/b30 not rebuilt as DCBS v5 yet): fill-rate unmeasured,
  blended ground single layer, tree boughs none. Far ground ~3.5% dark from 565 grey (unverified).
- Detail slider + fade and object detail (DCMD v2, coded, not booted): needs models.pak v2 and a card rebake. Check on a30/b30
  boulders and pine trunks for z-fighting or floating detail, and the fade band at several DETAIL DISTANCE values.
- Resolution and quality presets (2026-10-16, booted and approved, promoted): the render-to-texture scaler is removed (it ran slower than 640x480: 26 fps at 100%,
  21 at 25%). VIDEO > RESOLUTION is now 640x480 or the real 320x240 video mode ([CONTROLS.md](CONTROLS.md), `level_pvr_start`). Check on
  hardware and in the emulator: the switch at level and cutscene start, HUD/text/pause menu/loading screens at 320x240, fps, HALOCFG v4
  migration. Option on the table: more modes (768x480 interlaced exists in KOS; 800x600 does not on real hardware).
- VIDEO MORE options and HALOCFG v3 ([CONTROLS.md](CONTROLS.md)): check they apply after resume and survive a VMU save and reload.
  Draw distance 60% may show the background colour sooner on fog-matched maps.
- Object collision ([CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md), coded, not booted): build and stage `objcoll.pak` (v2) for every
  map. Check blocked by rocks and trees, standing on boulders, walking through shrubs, a10 barricades and doorways. Perm 0 instead
  of OpenCE's random permutation; script-created placements never become solid.
- Culling pass ([CULLING.md](CULLING.md) 2026-10-16, booted and approved 2026-10-16, promoted to halo-dce.cdi): objects take OpenCE's portal-flood
  cluster list and a portal-rectangle test; BSP chunks split per sbsp subcluster cell (a10a 218 -> 642 chunks). User: cutscenes
  at 100% resolution and max settings now beat the old 50% with lower settings. Approved in play 2026-10-16 (was to check: actors no longer drawn
  through walls, Tris facing a wall, no popping of objects at doorways or of world pieces at room edges).
- Release build: two CDIs (Makefile `DISC=1/2`), `mkdcdisc -N` to drop padding, fail if a disc payload > 680 MB.
- All work since commit `f8c265a` is uncommitted. Commit only when the user asks.

## User decisions (standing)

- NPC weapons are sprite cards (vertex budget departure).
- All maps get vehicles; every map except a10 shows the "Alpha" warning.
- Two discs. Disc 1: a10, a30, a50, b30, b40 + MP. Disc 2: c10, c20, c40, d20, d40 + same MP. Dev image is ONE CDI with all 10 maps.
- All dialogue 11025 Hz mono. A shared tag pack per disc is vital (M9).
- VMU save on quit-to-menu and on map won.
- Multiplayer is built (2P cap on vehicle/outdoor maps).
- The map editor and every file of it (json, reports, previews) stay on the PC; the disc holds runtime binaries only.
- Autopilot: make executive decisions from these choices, build the dev image, the user boots it.

## How to build and test

- Host tests (Bash): `PATH="/c/Program Files/Python312:/c/msys64/mingw64/bin:$PATH" python -m unittest discover -s tests`
  (editor suites need `QT_QPA_PLATFORM=offscreen`). 609 tests green on 2026-10-16.
- Rebuild one Alpha map: `python tools/assets/build_map.py --map a30` (`--all`, `--only step,step`, `--skip-audio`).
- a10 + staging: `python tools/assets/build_a10.py` (`--stage-only` restages every built map into `assets_build/disc`).
- Dev image (PowerShell, repo root): `.\tools\build-game.ps1` writes `out/halo-dce-dev.cdi`. If make says nothing to do after a
  restage, delete `out/halo-dce-dev.cdi` (never `halo-dce.cdi`). Use `-SkipProfileBake` when the map editor is open.
- Harness tests regex-copy functions from `src/level.c`; when level.c gains a symbol they use, add a stub in the fixture.

## Log

- 2026-10-15: plan approved; M0, M1, M2 coded; M2 booted "fine".
- 2026-10-16: M7 coded (all 10 maps, 574 MB staged); PC-only files removed from the disc; weapon spec approved; this file added. All 24 hand-written docs
  audited against the code and brought up to date (none obsolete enough to delete). Detail map pass coded (VIS-08, DCBS v5,
  128 px faded detail maps, TR multiply layers); not booted. Later: pipelined RTT and wait accounting, default 100%, VIDEO MORE
  page (HALOCFG v3), detail distance slider with fade, object detail (DCMD v2), scenery collision (objcoll.pak, DCOC v2) and the
  door collision region fix. All coded and host tested, ELF links, assets not rebuilt, not booted.
- 2026-10-16: doors pass (D) coded: DCAM v4, OpenCE device model, `DCDV` animation, DCD2 collision. Host tests green except one
  pre-existing editor texture test; dev image built 2026-10-16, not booted.
