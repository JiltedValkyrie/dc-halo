# Roadmap

Halo: Dreamcast Evolved. Halo CE campaign ported to Dreamcast from OpenCE, plus multiplayer. Hub page: status only, no detail.
Updated 2026-12-09. Live gap tracker: [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md). Images: [BUILDS.md](BUILDS.md). Rulings: [EXECUTIVEACTIONS.md](EXECUTIVEACTIONS.md). History: archive/reference/ROADMAP_full.md.

## Now

| Item | State | Date |
|---|---|---|
| Campaign version | v1.00 = 100 % (campaign percent log); all 10 levels beaten start to finish (2026-11-16 boot) | 2026-12-09 |
| Multiplayer version | MP 0.80 = 80 %: all maps and modes played, online host/join + live Chupathingy server list proven; the Halo 2 arena content (guns, arms, props, dual wield, CTF single flag) counted before its first boot by a project decision | 2026-12-10 |
| Current beta image | v1.00 b47 (`halo-dce-v1.00-b47-full-mp0.77.cdi` + EU `HALODCE002` copy, sent 2026-12-08 to closed beta testers; next build number in `src/version.h` is `b48`) | 2026-12-08 |

## Campaign status per map

| Map | State | Open |
|---|---|---|
| a10 Pillar of Autumn | beaten (100 % campaign boot 2026-11-16) | beta polish and open items in [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md) |
| a30 Halo | beaten (100 % campaign boot 2026-11-16) | beta polish and open items in [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md) |
| a50 Truth and Reconciliation | beaten (100 % campaign boot 2026-11-16) | beta polish and open items in [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md) |
| b30 Silent Cartographer | beaten (100 % campaign boot 2026-11-16) | beta polish and open items in [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md) |
| b40 Assault on the Control Room | beaten (100 % campaign boot 2026-11-16) | beta polish and open items in [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md) |
| c10 343 Guilty Spark | beaten (100 % campaign boot 2026-11-16) | beta polish and open items in [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md) |
| c20 The Library | beaten (100 % campaign boot 2026-11-16) | beta polish and open items in [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md) |
| c40 Two Betrayals | beaten (100 % campaign boot 2026-11-16) | beta polish and open items in [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md) |
| d20 Keyes | beaten (100 % campaign boot 2026-11-16) | beta polish and open items in [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md) |
| d40 The Maw | beaten (100 % campaign boot 2026-11-16) | beta polish and open items in [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md) |

10 of 10 levels beaten start to finish (including x70 finale and credits).

## Beta to public release (campaign)

1. Collect closed beta feedback from `v1.00 b47` and close remaining S1/S2 beta issues.
2. Verify release-gate numbers on real hardware (`2 MB` free RAM after load, `UPFAIL 0`, VRAM above reserve, audio chip fit) across both disc profiles (GDemu / emulator and GD-ROM).
3. Final clean release build from `main` after beta sign-off.

## Road to 1.00: multiplayer (0.80 -> 1.00)

Remaining unproven items from MP percent log and basis:

1. Full 16-player match and READY / lobby flow end-to-end.
2. Crossplay-ON host and live match stability.
3. Modem, remaining announcer/colour/female-body checks, and split-screen decision.

## Release gates (every map, every image)

| Gate | Pass line | State |
|---|---|---|
| Main RAM | 2 MB free after a gameplay map loads | tracked per build in [BUILDS.md](BUILDS.md) and [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md) |
| Texture uploads | UPFAIL 0 | tracked per build in [BUILDS.md](BUILDS.md) |
| VRAM | free above the reserve | tracked per build in [BUILDS.md](BUILDS.md) |
| Audio chip | no SFX block refused | tracked per build in [BUILDS.md](BUILDS.md) and [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md) |
| a10 displays | F78 / F82 output identical | frozen |
| Tests | 4 shards green (`tools/run_tests.py`) + touched modules before image and merge | active |

## Feature areas

| ID | Area | Status | Date |
|---|---|---|---|
| FA1 | Campaign | v1.00: all 10 levels beaten start to finish; closed beta b47 | 2026-12-09 |
| FA2 | Multiplayer | MP 0.80: all maps and modes played, online host/join + live list proven; Halo 2 arena content coded, first boot in v1.00 b1 (MP 0.80) | 2026-12-10 |
| FA3 | Performance and resources | SH4ZAM + KOSMOS Maths store-queue paths active; per-build RAM/VRAM audits | 2026-12-09 |
| FA4 | Cutscenes | all scenes wired and completable; cutscene parity tracked in cutscene parity table | 2026-12-09 |
| FA5 | Audio | per-map audio budgets and subtitle/voice support active | 2026-12-09 |
| FA6 | FIREFIGHT, OUTPOST | committed; outside campaign percent | 2026-12-09 |
| FA7 | Tools and editor | map editor (`dce-map-editor`), launcher (`dc-halo.exe`), release gates | 2026-12-09 |
| FA8 | Menus, HUD | FEET FIRST and DOSSIER themes; multi-language pause/settings/subtitles | 2026-12-09 |

## Links

[INDEX](INDEX.md) | [audio](audio/INDEX.md) | [bug](bug/INDEX.md) | [build](build/INDEX.md) | [campaign](campaign/INDEX.md) | [feature](feature/INDEX.md) | [firefight](firefight/INDEX.md) | [graphics](graphics/INDEX.md) | [multiplayer](multiplayer/INDEX.md) | [outpost](outpost/INDEX.md) | [reference](reference/INDEX.md) | [ui](ui/INDEX.md) | full roadmap (history)
