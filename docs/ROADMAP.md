# Roadmap

Halo: Dreamcast Evolved (Halo CE campaign ported to Dreamcast from OpenCE).
Latest image: v0.5.0 b14 (`halo-dce-v0.5.0-b14.cdi`, branch feature/campaign-wiring). Updated 2026-10-31 (later fixes are committed, not yet in an image).
Live gap tracker: [plans/FEATURE_GAPS.md](plans/FEATURE_GAPS.md). History: [archive/reference/ROADMAP_full.md](archive/reference/ROADMAP_full.md).

## Campaign status per map

| Map | State | Open (tracker row) |
|---|---|---|
| a10 | booted b11/b12 through a10a-a10b-x10; cutscenes fine; fixes since b12 unbooted | F116 anim trim (-1.1 MB RAM), F89/F91 Chief+arms, F92 double load, F93 voices: all coded |
| a30 | booted b12 (a30a): VRAM/RAM/AICA problems found | F112/F118 VRAM order and XFAR, F113/F119 audio: coded, unbooted |
| a50 | wired; not confirmed booted | F62 T&R collision cost needs a PHYSDIAG boot row; F98 arrival waits |
| b30 | wired; b12 upload fails seen | F103a/b extraction + boarding coded; F112 coded |
| b40 | wired; not confirmed booted | F105 follow AI coded |
| c10 | wired; not confirmed booted | F106 flicker bridge coded |
| c20 | wired; not confirmed booted | F110 death loop (fall_killerz) fixed in code |
| c40 | wired; not confirmed booted | boot check Banshee flight (F13) |
| d20 | wired; not confirmed booted | F34 dropships coded |
| d40 | wired; not confirmed booted | F110 enc5 player hits fixed in code; F107 flights parked |

## Feature areas

| ID | Area | Status | Date |
|---|---|---|---|
| FA1 | Campaign (scripts, cutscenes, saves) | all ten maps wired; fixes coded, boot pending | 2026-10-31 |
| FA2 | Vehicles | coded; F111 jets off | 2026-10-31 |
| FA3 | Weapons | M3 melee, W1-W9 coded | 2026-10-30 |
| FA4 | AI | F98 real arrival tests, F105 follow, F21 perception OPEN | 2026-10-31 |
| FA5 | Audio | F93 voices, F113/F119 AICA priority coded; F96/F99/F104 parked | 2026-10-31 |
| FA6 | Graphics | Chief low path + glint, banding fixes coded | 2026-10-31 |
| FA7 | Performance and resources | F112/F116/F118 memory fixes coded; target 2 MB free, UPFAIL 0; boot pending | 2026-10-31 |
| FA8 | FIREFIGHT | arenas and bots committed; unbooted | 2026-10-25 |
| FA9 | OUTPOST | missions, bots, story committed | 2026-10-30 |
| FA10 | Multiplayer | not started (design only) | 2026-10-30 |
| FA11 | Tools and editor | PySide6 map editor, PC only | 2026-10-26 |
| FA12 | Menus | video presets and notes in place | 2026-10-30 |

## Open blockers

| Row | Blocker | Status |
|---|---|---|
| F112/F118 | uploads fail, XFAR skipped (VRAM order) | CODED, boot pending |
| F116/F117 | main RAM under 2 MB free (a10b fixed in code; a30a needs measured rows) | CODED / OPEN |
| F98 | real arrival waits can stall if an ally never arrives | CODED, boot check a10 containment_1, c20, d40 |
| F62 | T&R collision cost 36 ms | OPEN, needs a50 VERBOSE PHYSDIAG boot row |
| F90 | a10b AICA blocks refused | PARTLY (F113/F119) |
| F21 | actor perception from tags | OPEN |
| F15 | multiplayer | OPEN (not started) |
| F25 | music alternate crossfade | OPEN |

## Links

[INDEX](INDEX.md) | [audio](audio/INDEX.md) | [bug](bug/INDEX.md) | [campaign](campaign/INDEX.md) | [feature](feature/INDEX.md) | [firefight](firefight/INDEX.md) | [graphics](graphics/INDEX.md) | [multiplayer](multiplayer/INDEX.md) | [outpost](outpost/INDEX.md) | [reference](reference/INDEX.md) | [ui](ui/INDEX.md) | [full roadmap (history)](archive/reference/ROADMAP_full.md)
