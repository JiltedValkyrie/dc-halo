# Roadmap

Halo: Dreamcast Evolved. Halo CE campaign ported to Dreamcast from OpenCE, plus multiplayer. Hub page: status only, no detail.
Updated 2026-11-10. Live gap tracker: [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md). Images: [BUILDS.md](BUILDS.md). Rulings: [EXECUTIVEACTIONS.md](EXECUTIVEACTIONS.md). History: [archive/reference/ROADMAP_full.md](archive/reference/ROADMAP_full.md).

## Now

| Item | State | Date |
|---|---|---|
| Campaign version | v0.77 = 77 % ([log](archive/campaign/CAMPAIGN_PERCENT.md)); moves only on her boot | 2026-11-09 |
| Multiplayer version | label MP 0.33 (her order); proven basis 0.32 ([log](archive/multiplayer/MP_PERCENT.md), [basis](archive/multiplayer/MP_PERCENT_BASIS.md)) | 2026-11-10 |
| Image pair for her boots | v0.77 b12 (`halo-dce-v0.77-b12-full-mp0.33.cdi` + `-PARITYTEST`), branch feature/multiplayer; not booted by her yet | 2026-11-10 |
| Fallback | v0.77 b11 (no heap offset, a50_control 2 KB under the gate) | 2026-11-10 |
| Superseded | v0.77 b10 (bake defect: do not boot) | 2026-11-10 |
| Locked static bakes | Plan READY, implementation OPEN: reuse existing map visibility; new maps bake once ([plan](archive/build/STATIC_BAKES_PLAN.md), #310) | 2026-11-12 |

## Campaign status per map

| Map | State | Open |
|---|---|---|
| a10 Pillar of Autumn | beaten (b8 boot, hatch route) | physics hitches #122, #216 |
| a30 Halo | beaten (b8) | ally voices not resident #53 |
| a50 Truth and Reconciliation | beaten (b8) | heap gate #138 (a50_muster not measured), camo Elites #140, hangar frame rate #139 |
| b30 Silent Cartographer | beaten (tester play 11-08) | hitches #12 |
| b40 Assault on the Control Room | beaten (tester play 11-08) | - |
| c10 343 Guilty Spark | played to the Library (11-07) | lifts #86 #87, bridges #59, x50 doors #143, end teleport #96, sounds #93 |
| c20 The Library | completable (tester play 11-08) | end scene #105 #106 |
| c40 Two Betrayals | most played; END unproven | x10 scene #144 #167 |
| d20 Keyes | gameplay played; beatable unproven | captain scene #147, outro #148 #184 |
| d40 The Maw | ending not complete | reactor lift #114, x70 finale #149 #150 #151 |

7 of 10 beatable on her boots (5 beaten + c20 completable + c10 played to the Library). Fixes coded since b8 count 0 until booted.

## Road to 1.00: campaign (77 -> 100)

Percent steps are a GUESS until Lead rules; the number moves only on her boot.

1. b12 boots clean, the 7 beatable maps still beatable.
2. d20 beatable, then its two scenes.
3. c40 beatable to the end, then the x10 scene.
4. d40 beatable (reactor lift first), then the x70 finale and credits.
5. c10 and a50 loose ends (lifts, bridges, doors, heap gate).
6. Whole-campaign blockers: fall recovery #14, frame hangs #89, saving #79 #136, skulls #119.
7. Cutscene parity pass ([table](archive/campaign/CUTSCENE_PARITY_TABLE.md)).
8. One full playthrough a10 to credits on real hardware, both disc profiles, every release gate PASS.

## Road to 1.00: multiplayer (0.33 -> 1.00)

Order is a GUESS; weights come from the basis table (11 rows, sum 100).

1. To 0.40: prove what is coded: teams and colours, carnage report, vehicles on Blood Gulch, bot fixes.
2. To 0.55: other game types one at a time (CTF, Oddball, King, Race), announcer, menus.
3. To 0.70: crossplay on broadband with a pins file, Quick Slay, match end report, online setup.
4. To 0.85: all 16 maps booted, modem crossplay, 3+ humans on a console.
5. To 1.00: split-screen (or her decision to drop it), main-image hop, variant editor only if she wants it.

The lamb2k crossplay stack is merged and reviewed, not booted by her: 0 points today. Plan: [archive/multiplayer/MP_ROADMAP.md](archive/multiplayer/MP_ROADMAP.md).

She has both road lists as a private page (not in git, no link here).

## Release gates (every map, every image)

| Gate | Pass line | State |
|---|---|---|
| Main RAM | 2 MB free after a gameplay map loads | F-HEAP-DIET OPEN: b12 a50_control 2,118 KB in hidden Flycast (evidence only); a50_muster not measured; her boot owed |
| Texture uploads | UPFAIL 0 | no fail known since b8 |
| VRAM | free above the reserve | b12 a50_control 461 KB free (reserve 448), evidence only |
| Audio chip | no SFX block refused | open: c10 #93, a30 #53, d40 #45 |
| a10 displays | F78 / F82 output identical | frozen |
| Tests | 10 shards green before image and merge | - |

## Feature areas

| ID | Area | Status | Date |
|---|---|---|---|
| FA1 | Campaign | v0.77: 7 of 10 beatable on her boots; c40 end, d20, d40 end unproven | 2026-11-10 |
| FA2 | Multiplayer | MP 0.33 label: Slayer and Team Slayer with bots proven; crossplay coded, unbooted | 2026-11-10 |
| FA3 | Performance and resources | SH4ZAM sweep landed; -O3 default unbooted; heap gate open on a50 | 2026-11-10 |
| FA4 | Cutscenes | all scenes wired; parity gaps listed per map | 2026-11-09 |
| FA5 | Audio | chip room short on c10, a30, d40 | 2026-11-09 |
| FA6 | FIREFIGHT, OUTPOST | committed; outside campaign percent | 2026-11-07 |
| FA7 | Tools and editor | map editor with readout, object IDs, Draw: off; saved profiles ship as Recommended | 2026-11-08 |
| FA8 | Menus, HUD | themes under Designer; MP pages by type | 2026-11-05 |

## Links

[INDEX](INDEX.md) | [audio](audio/INDEX.md) | [bug](bug/INDEX.md) | [build](build/INDEX.md) | [campaign](campaign/INDEX.md) | [feature](feature/INDEX.md) | [firefight](firefight/INDEX.md) | [graphics](graphics/INDEX.md) | [multiplayer](multiplayer/INDEX.md) | [outpost](outpost/INDEX.md) | [reference](reference/INDEX.md) | [ui](ui/INDEX.md) | [full roadmap (history)](archive/reference/ROADMAP_full.md)
