# Campaign index

Compiled campaign runtime, maps, cutscene census, gaps and plans. One row per item. Detail files agent-only, in docs/archive/campaign/ (link in last column).

| ID | Name | Short description | Status | Date | Detail |
|---|---|---|---|---|---|
| CMP-01 | Boot checklist, b2 image | b2 image boot checklist; FEATURE_GAPS boot column replaces it | SUPERSEDED | 2026-10-30 | [BOOT_CHECKLIST_b2.md](../archive/campaign/BOOT_CHECKLIST_b2.md) |
| CMP-02 | First boot checklist: the ten compiled campaigns | Boot checklist for 2026-10-22 dev image (build 108); dev naming retired | SUPERSEDED | 2026-10-23 | [BOOT_CHECKLIST_dev108.md](../archive/campaign/BOOT_CHECKLIST_dev108.md) |
| CMP-03 | Campaign vertical slice implementation plan for Claude | Phase plan 2026-10-14; superseded by CAMPAIGN_RUNTIME | ARCHIVED | 2026-10-16 | [CAMPAIGN_IMPLEMENTATION_PLAN.md](../archive/campaign/CAMPAIGN_IMPLEMENTATION_PLAN.md) |
| CMP-04 | Campaign presentation handoff | Scene presentation: camera, lights, glass, effects | LIVING | 2026-10-30 | [CAMPAIGN_PRESENTATION.md](../archive/campaign/CAMPAIGN_PRESENTATION.md) |
| CMP-05 | Campaign steps 1 + 2: Claude handoff | 2026-10-14 inspection record; superseded by CAMPAIGN_RUNTIME | ARCHIVED | 2026-10-26 | [CAMPAIGN_RECON.md](../archive/campaign/CAMPAIGN_RECON.md) |
| CMP-06 | Campaign runtime handoff | Compiled-campaign runtime status a10 to d40 (390 KB; uncommitted edit) | LIVING | 2026-10-30 | [CAMPAIGN_RUNTIME.md](../archive/campaign/CAMPAIGN_RUNTIME.md) |
| CMP-07 | Campaign build validation | 2026-10-14/15 a10 build and test record; status now in ROADMAP | ARCHIVED | 2026-10-29 | [CAMPAIGN_VALIDATION.md](../archive/campaign/CAMPAIGN_VALIDATION.md) |
| CMP-08 | Campaign checkpoint audit | Checkpoint and save OpenCE trace; lines 30-37 contradict src/autosave.c | LIVING, TRIM DUE | 2026-10-29 | [CHECKPOINT_AUDIT.md](../archive/campaign/CHECKPOINT_AUDIT.md) |
| CMP-09 | Cutscene census: a10 and a30 (2026-10-22) | Census of a10 and a30 cutscenes by exposure | LIVING | 2026-10-29 | [CUTSCENE_CENSUS.md](../archive/campaign/CUTSCENE_CENSUS.md) |
| CMP-10 | Disc 2 script gaps (c10, c20, c40, d20, d40) | 2026-10-22 disc 2 skip snapshot; FEATURE_GAPS covers it | SUPERSEDED | 2026-10-30 | [DISC2_GAPS.md](../archive/campaign/DISC2_GAPS.md) |
| CMP-11 | Disc load plan (pack map data for fast GD-ROM reads) | Disc load packing plan D0 to D6 (D0, D1 coded) | LIVING | 2026-10-27 | [DISC_LOAD_PLAN.md](../archive/campaign/DISC_LOAD_PLAN.md) |
| CMP-12 | E: ladder fall-through — NOT APPLICABLE, see lift/elevator census instead | Header says NOT APPLICABLE (her answer: lifts, not ladders) | SUPERSEDED | 2026-10-30 | [E_ladder_notes.md](../archive/campaign/E_ladder_notes.md) |
| CMP-13 | F102 / F103 design notes with costs (junior, 2026-10-31, proposal; no code written) | F102/F103 design notes with costs (proposal, no code yet) | OPEN PROPOSAL | 2026-10-31 | [F102_F103_notes.md](../archive/campaign/F102_F103_notes.md) |
| CMP-14 | F105 converter hunk (junior, for senior to apply to tools/assets/convert_campaign.py after F98) | F105 converter hunk for the senior to apply after F98 (proposal) | OPEN PROPOSAL | 2026-10-31 | [F105_convert_hunk.md](../archive/campaign/F105_convert_hunk.md) |
| CMP-15 | F90 note: a10b RAM tight and AICA refusals (junior, proposal only, 2026-10-31) | a10b RAM tight and AICA refusals from the b11 serial (proposal, nothing built) | OPEN PROPOSAL | 2026-10-31 | [F90_a10b_ram_aica.md](../archive/campaign/F90_a10b_ram_aica.md) |
| CMP-16 | F96 and F103b cost notes (senior, 2026-10-31, before any code) | F96 and F103b costs in numbers before any code (b11 serial) | OPEN PROPOSAL | 2026-10-31 | [F96_F103b_cost_notes.md](../archive/campaign/F96_F103b_cost_notes.md) |
| CMP-17 | F98 boot check: scripts that now wait for squads to arrive | Boot check: scripts that now wait for squads to arrive | OPEN, BOOT CHECK | 2026-10-31 | [F98_boot_check.md](../archive/campaign/F98_boot_check.md) |
| CMP-18 | Halo: DCE next phase: real combat, full campaign on 2 discs, multiplayer | Approved full-game plan 2026-10-15; live status in ROADMAP | LIVING | 2026-10-29 | [FULL_GAME_PLAN.md](../archive/campaign/FULL_GAME_PLAN.md) |
| CMP-19 | In-gameplay scripted sequences: audit (2026-10-30, read-only) | Audit of in-gameplay scripted sequences; open list | LIVING | 2026-10-30 | [GAMEPLAY_CUTSCENES.md](../archive/campaign/GAMEPLAY_CUTSCENES.md) |
| CMP-20 | All campaign maps (M7) | All ten maps: loading, discs, departures | LIVING | 2026-10-29 | [MAPS.md](../archive/campaign/MAPS.md) |
| CMP-21 | MAP_STARTS: campaign map starts and checkpoints vs OpenCE | Campaign map starts vs OpenCE; P items open | LIVING | 2026-10-27 | [MAP_STARTS.md](../archive/campaign/MAP_STARTS.md) |
| CMP-22 | MAP_STARTS notes: P5b scope, P4 design, P7b ruling, P8b (2026-10-26) | Companion notes for MAP_STARTS (P5b, P4, P7b, P8b); merge into MAP_STARTS.md | MERGED | 2026-10-26 | [MAP_STARTS_NOTES.md](../archive/campaign/MAP_STARTS_NOTES.md) |
| CMP-23 | RAM degrade ladder: tight maps shed OUR additions, never gameplay | RAM degrade ladder; tight maps shed our additions (partly coded) | LIVING | 2026-10-27 | [RAM_DEGRADE_LADDER.md](../archive/campaign/RAM_DEGRADE_LADDER.md) |
| CMP-24 | b10 / b11 status (brief for Codex) | b10/b11 per-piece history (AGENTS names it) | ARCHIVED | 2026-11-14 | [b10block.md](../archive/campaign/b10block.md) |
| CMP-25 | Campaign feature gaps: census of 2026-10-29 (standing updated 2026-10-30) | Living gap tracker (HARD RULE, fixed path) | LIVING | 2026-10-31 | [FEATURE_GAPS.md](../plans/FEATURE_GAPS.md) |
| CMP-27 | a50 cinematic + sequence audit | Lore vs OpenCE compile, a50; MISSING ranked | OPEN | 2026-11-01 | [CINEMATIC_AUDIT_a50.md](../archive/campaign/CINEMATIC_AUDIT_a50.md) |
| CMP-29 | b30 cinematic + sequence audit | Lore vs OpenCE compile, b30; MISSING ranked | OPEN | 2026-11-01 | [CINEMATIC_AUDIT_b30.md](../archive/campaign/CINEMATIC_AUDIT_b30.md) |
| CMP-30 | b40 cinematic + sequence audit | Lore vs OpenCE compile, b40; clean | OPEN | 2026-11-01 | [CINEMATIC_AUDIT_b40.md](../archive/campaign/CINEMATIC_AUDIT_b40.md) |
| CMP-31 | c10 cinematic + sequence audit | Lore vs OpenCE compile; MISSING ranked | OPEN | 2026-11-01 | [CINEMATIC_AUDIT_c10.md](../archive/campaign/CINEMATIC_AUDIT_c10.md) |
| CMP-32 | c20 cinematic + sequence audit | Lore vs OpenCE compile; MISSING ranked | OPEN | 2026-11-01 | [CINEMATIC_AUDIT_c20.md](../archive/campaign/CINEMATIC_AUDIT_c20.md) |
| CMP-33 | c40 cinematic + sequence audit | Lore vs OpenCE compile; MISSING ranked | OPEN | 2026-11-01 | [CINEMATIC_AUDIT_c40.md](../archive/campaign/CINEMATIC_AUDIT_c40.md) |
| CMP-34 | d20 cinematic + sequence audit | Lore vs OpenCE compile; MISSING ranked | OPEN | 2026-11-01 | [CINEMATIC_AUDIT_d20.md](../archive/campaign/CINEMATIC_AUDIT_d20.md) |
| CMP-35 | d40 cinematic + sequence audit | Lore vs OpenCE compile; MISSING ranked | OPEN | 2026-11-01 | [CINEMATIC_AUDIT_d40.md](../archive/campaign/CINEMATIC_AUDIT_d40.md) |
| CMP-36 | a50 boot playback checklist | Ordered beats SEE/HEAR for Parity Flycast boot | LIVING | 2026-11-01 | [PLAYBACK_CHECKLIST_a50.md](../archive/campaign/PLAYBACK_CHECKLIST_a50.md) |
| CMP-37 | b30 boot playback checklist | Ordered beats SEE/HEAR for Parity Flycast boot | LIVING | 2026-11-01 | [PLAYBACK_CHECKLIST_b30.md](../archive/campaign/PLAYBACK_CHECKLIST_b30.md) |
| CMP-38 | Disc 2 dialog play order | In-level lines per map, play order, seconds; voices staged, boot HEAR reference | LIVING | 2026-11-01 | [DISC2_DIALOG_PRIORITY.md](../archive/campaign/DISC2_DIALOG_PRIORITY.md) |
| CMP-39 | b40 boot playback checklist | Ordered beats SEE/HEAR | LIVING | 2026-11-01 | [PLAYBACK_CHECKLIST_b40.md](../archive/campaign/PLAYBACK_CHECKLIST_b40.md) |
| CMP-40 | c10 boot playback checklist | Ordered beats SEE/HEAR | LIVING | 2026-11-01 | [PLAYBACK_CHECKLIST_c10.md](../archive/campaign/PLAYBACK_CHECKLIST_c10.md) |
| CMP-41 | d40 Echo 419 shoot-down data | Sequence, timings, gating, options A/B/C for Senior | OPEN | 2026-11-01 | [D40_TRENCH_PELICAN.md](../archive/campaign/D40_TRENCH_PELICAN.md) |
| CMP-42 | b30 F142 audio loss ranked | Lost AICA blocks, KB, story weight; story lines streamed = safe | OPEN | 2026-11-01 | [B30_F142_AUDIO_LOSS.md](../archive/campaign/B30_F142_AUDIO_LOSS.md) |
| CMP-43 | HER BOOT SHEET | One page: what to check first per map, serial rows | LIVING | 2026-11-01 | [HER_BOOT_SHEET.md](../archive/campaign/HER_BOOT_SHEET.md) |
| CMP-44 | a10 cinematic audit (light) | Faces (unit_set_emotion) + x30 filters only | OPEN | 2026-11-01 | [CINEMATIC_AUDIT_a10.md](../archive/campaign/CINEMATIC_AUDIT_a10.md) |
| CMP-45 | a30 cinematic audit + start dropship/Banshee trace | Route-dependent chain; H1 conv status, H2 object_create refused | OPEN | 2026-11-01 | [CINEMATIC_AUDIT_a30.md](../archive/campaign/CINEMATIC_AUDIT_a30.md) |
| CMP-46 | Story static audit, all maps | Win chains, hard gates, loss paths, missing statements per map (Parity, unbooted) | DONE | 2026-11-02 | [STORY_STATIC_AUDIT_2026-11-02.md](../archive/campaign/STORY_STATIC_AUDIT_2026-11-02.md) |
| CMP-47 | Cutscene hookup rank vs OpenCE | 28 baked + 17 in-level rows, status and OpenCE script, ranked 1-9 for Senior | OPEN | 2026-11-02 | [CUTSCENE_HOOKUP_RANK.md](../archive/campaign/CUTSCENE_HOOKUP_RANK.md) |
| CMP-26 | docs/cutscenes/ | Generated scene tables per map, plus the credits roll text | GENERATED | 2026-10-30 | [cutscenes/](../cutscenes/) |
| CMP-48 | Campaign percent log | Scholar + Parity percent per commit, Lead's call; the campaign version | LIVING | 2026-11-01 | [CAMPAIGN_PERCENT.md](../archive/campaign/CAMPAIGN_PERCENT.md) |
| CMP-49 | Cutscene parity table (Scholar) | Every baked scene: OpenCE statement counts vs port C/D/H/M, cross-cutting gaps X1-X11, canon note, priority P0-P3 | OPEN | 2026-11-04 | [CUTSCENE_PARITY_TABLE.md](../archive/campaign/CUTSCENE_PARITY_TABLE.md) |
| CMP-50 | Cutscene audit, OpenCE source side (Parity) | What OpenCE does per cutscene step vs src/, P0 rows ranked, read-only | OPEN | 2026-11-04 | [CUTSCENE_OPENCE_AUDIT.md](../archive/campaign/CUTSCENE_OPENCE_AUDIT.md) |
| CMP-52 | Camera-critical cutscene scenes (Scholar, #319) | CRITICAL / SAFE tables for the camera editor: a camera edit on a CRITICAL scene waits for Lead; editor ids confirmed 2026-11-13 | LIVING | 2026-11-13 | [CAMERA_CRITICAL.md](../archive/campaign/CAMERA_CRITICAL.md) |
| CMP-51 | Boot checklist, next full image | One line per CODED row to check on boot; 2026-11-04 snapshot, FEATURE_GAPS boot column is live | SNAPSHOT | 2026-11-04 | [BOOT_CHECKLIST_NEXT_IMAGE.md](../archive/campaign/BOOT_CHECKLIST_NEXT_IMAGE.md) |
| CMP-53 | d20 object and triangle count | Measure only (#304 #287 #288): full-LOD triangles per model tag from placements.json and models.json | DONE | 2026-11-12 | [D20_OBJECT_COUNT.md](../archive/campaign/D20_OBJECT_COUNT.md) |
