# Feature index

Built mechanics and their specs. One row per item. Detail files agent-only, in docs/archive/feature/ (link in last column).

| ID | Name | Short description | Status | Date | Detail |
|---|---|---|---|---|---|
| FEA-01 | Covenant feedback / enemy visibility — 2026-10-21 | Enemy visibility and weapon feedback trace 2026-10-21 | LIVING | 2026-10-26 | [COVENANT_FEEDBACK_VISIBILITY.md](../archive/feature/COVENANT_FEEDBACK_VISIBILITY.md) |
| FEA-02 | Doors and device machines: OpenCE behaviour on the Dreamcast (spec) | Doors and device machines spec (built, host tested) | LIVING | 2026-10-29 | [DOORS_SPEC.md](../archive/feature/DOORS_SPEC.md) |
| FEA-03 | ONI DATABASE (extras model viewer + main menu restyle; named DREAMCAST MAGIC until her rename of 202 | ONI DATABASE extras viewer and menu restyle | LIVING | 2026-10-30 | [DREAMCAST_MAGIC.md](../archive/feature/DREAMCAST_MAGIC.md) |
| FEA-04 | Dreamcast Magic VMU bios: TAB/LABEL/BIO per line. UPPERCASE ASCII, charset A-Z 0-9 space . , - ' ! ? | VMU bio text; tools/assets/gen_gallery_bios.py reads this path | DATA | 2026-10-30 | [DREAMCAST_MAGIC_BIOS.txt](../archive/feature/DREAMCAST_MAGIC_BIOS.txt) |
| FEA-05 | Enemy behaviour census (Jackal, Hunter, Flood, Sentinel) | Enemy behaviour J-series: Jackal, Hunter, Flood, Sentinel | LIVING | 2026-10-26 | [ENEMY_BEHAVIOUR.md](../archive/feature/ENEMY_BEHAVIOUR.md) |
| FEA-06 | Ghost, player-driven (VEHICLES A, piece 1): design note | Ghost player-driven design; pieces G1-G6 open | LIVING | 2026-10-29 | [GHOST_DESIGN.md](../archive/feature/GHOST_DESIGN.md) |
| FEA-07 | Handoff: the vehicles lane (written 2026-10-30 by the retiring vehicles session) | Vehicles lane handoff 2026-10-30 (retiring session); 0 refs | HANDOFF | 2026-10-30 | [HANDOFF_VEHICLES.md](../archive/feature/HANDOFF_VEHICLES.md) |
| FEA-08 | HUD and aiming | HUD and aiming, OpenCE HUD tags | LIVING | 2026-10-30 | [HUD.md](../archive/feature/HUD.md) |
| FEA-09 | Enemy perception from the actor tags: design and test plan | Enemy perception design; stage 1 in code | LIVING | 2026-10-30 | [PERCEPTION.md](../archive/feature/PERCEPTION.md) |
| FEA-10 | Jump Pack rumble | Jump Pack rumble, OpenCE rules | LIVING | 2026-10-29 | [RUMBLE.md](../archive/feature/RUMBLE.md) |
| FEA-11 | Campaign save on the VMU (ROADMAP M6) | Campaign save on the VMU (coded, not booted) | LIVING | 2026-10-21 | [SAVEGAME.md](../archive/feature/SAVEGAME.md) |
| FEA-12 | Vehicles (a30 gameplay vehicles) | a30 vehicles: Warthog, Banshee, ships (288 KB) | LIVING | 2026-10-30 | [VEHICLES.md](../archive/feature/VEHICLES.md) |
| FEA-13 | HSC census (vehicles spec phase P-A1) | HSC census notes (vehicles P-A1) | LIVING | 2026-10-19 | [VEHICLES_CENSUS.md](../archive/feature/VEHICLES_CENSUS.md) |
| FEA-14 | Vehicles and the a30 (Halo) campaign: OpenCE behaviour on the Dreamcast (spec) | Vehicles and a30 spec; P-A and P-B done | LIVING | 2026-10-27 | [VEHICLES_SPEC.md](../archive/feature/VEHICLES_SPEC.md) |
| FEA-15 | VMU minigame: train and share your OUTPOST Spartan (design and feasibility, F57) | VMU minigame design only | LIVING | 2026-10-30 | [VMU_MINIGAME.md](../archive/feature/VMU_MINIGAME.md) |
| FEA-16 | Spec: add all 8 player weapons to Halo DCE (a10 behaviour unchanged) | Eight player weapons spec (W1-W9 coded) | LIVING | 2026-10-26 | [WEAPONS_SPEC.md](../archive/feature/WEAPONS_SPEC.md) |
| FEA-17 | Phase 6 weapon trigger audit (a10) | Weapon trigger, heat and age audit vs OpenCE | LIVING | 2026-10-30 | [WEAPON_AUDIT.md](../archive/feature/WEAPON_AUDIT.md) |
| FEA-18 | MCC Halo CE localization tables (reverse notes) | The <XX>_Halo1.bin string table format, counts, subtitle lines, how ids map to our strings; research, no code, nothing copied | LIVING | 2026-11-13 | [MCC_LOCALIZATION_BIN.md](../archive/feature/MCC_LOCALIZATION_BIN.md) |
| FEA-19 | DCSB: the baked subtitle blob (prototype format) | Per map and language: (clip tag, permutation), speaker, text in the language's byte code page, hold; 3.2 to 11.7 KB a map; DEPARTURE (OpenCE has no subtitle reader); made-up text in tests | LIVING | 2026-11-13 | [SUBTITLE_BLOB.md](../archive/feature/SUBTITLE_BLOB.md) |
| FEA-20 | Subtitles: reader and draw (F-SUBTITLES-DRAW) | The DCSB reader and its checks, the dialogue hook, the bottom-centre draw, the Latin / RU font rows, RAM / VRAM gates; DEPARTURE | CODED | 2026-11-13 | [SUBTITLES_DRAW.md](../archive/feature/SUBTITLES_DRAW.md) |
| FEA-21 | MCC as an asset source: study (no MCC data) | Layout, tag identity 2,313 vs 1,696, BSP proven identical on longest, models easy, bitmaps and sounds medium, scripts not the Xbox build, OpenCE gates; Xbox stays the source | LIVING | 2026-11-13 | [MCC_SOURCE_STUDY.md](../archive/feature/MCC_SOURCE_STUDY.md) |
| FEA-22 | Subtitle bake from our translations (F-SUBTITLES-BAKE) | assets_editable/subtitles/<code>/<map>.json -> subtitles_<code>.bin by the `subtitles` step; a row the build lacks stops | CODED | 2026-11-13 | [SUBTITLE_BLOB.md](../archive/feature/SUBTITLE_BLOB.md) |
| FEA-23 | PT-BR language pick, localisation and subtitles: research | Scholar's research for the language pick (no code) | DONE | 2026-11-13 | [PTBR_LOCALISATION_RESEARCH.md](../archive/feature/PTBR_LOCALISATION_RESEARCH.md) |
| FEA-24 | FR / IT / DE language glossary, string rules, review route (Refs #415 #416 #417) | Shared terms, Latin-1 rules, length fit, tools/lang_review.py | LIVING | 2026-11-16 | [LANG_GLOSSARY.md](../archive/feature/LANG_GLOSSARY.md) |
