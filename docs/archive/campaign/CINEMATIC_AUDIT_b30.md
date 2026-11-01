# b30 Silent Cartographer: cinematic + triggered sequence audit (Scholar, 2026-11-01)

Read only, no boot. Lore vs OpenCE compile; OpenCE data wins.
Lore: [Halopedia Silent Cartographer](https://www.halopedia.org/The_Silent_Cartographer) (transcript + trivia). halostory lv04 404.
Port: docs/cutscenes/b30_{ledge,map,extraction_exit}.md, assets_build/b30/campaign/runtime_audit.json (skipped: NONE), GAMEPLAY_CUTSCENES.md b30, CAMPAIGN_RUNTIME.md K1/K2 (9 chains, 13 baked paths, vehpaths.bin).

## Cutscenes

| Scene | Lore | Port | Verdict | Conf |
| --- | --- | --- | --- | --- |
| cutscene_insertion (in-level, real) | Echo 419 + Bravo 022 beach run, Foehammer disembark, title | compiles; Pelican baked chain; gap 2 projectiles CODED (F32) | OK | high |
| cutscene_map (in-level, baked locked) | Cortana at holo map "580" line, Chief pose + rifle | 27 rows, 4 cams, 1 voice; baked as locked scene (F32) | OK | high |
| cutscene_ledge (not skippable) | Chief kicks debris over shaft edge, Foehammer dropship warning + Waller after | 33 rows, 5 cams, chief_ledge_walk recording, ledge_music; rock anim F36 CODED unverified | OK (boot F36) | med |
| cutscene_extraction_exit | Cortana pickup, Foehammer "why underground", descent into shaft, fade | 99 rows, 11 cams, 5 voice (extract_010..070 cortana/pilot), 2 Pelican recordings; vehicle_hover MISSING = F88 DEPARTURE closed | OK | high |

## Triggered sequences

| # | Beat | Port | Verdict | Who |
| --- | --- | --- | --- | --- |
| 1 | Banshees / Ghosts on island (scenario encounters beach_banshee, beach_ghost) | CORRECTED 11-01: both encounters have 6 squads with normal diff count 0 and insane diff count 0, no script ai_place / ai_vehicle_encounter names them (scripts.json grep 0 hits), vehicle placements "not placed"; Halopedia walkthrough + halostory transcript list no Ghost or Banshee. OpenCE spawns NONE: scenario leftovers (cut Banshee flyby, Halopedia trivia) | NOT MISSING. Retract ask #5. Lore + data agree | - |
| 2 | Warthog delivery "Somebody order a Warthog?" (jeep_delivery) | baked Pelican chain + conv | OK (boot) | Parity |
| 3 | Locker Elite slams door, Keyes radio "by any means" | mission_shafta_lock compiled, locker_elite command list, conv | OK | - |
| 4 | Bravo 022 mayday + crash wreck + dead marines + smolder | mission_crash: ai_place downed, downed_smolder x23 objects, conv | OK | - |
| 5 | Spirit flyovers (3 flavor cships) | baked chains, unit_close hold | OK | - |
| 6 | Foehammer "two dropships", Waller holds LZ (crack_arrival, shaftb_arrival) | conv compiled; reins ai_place | OK | - |
| 7 | Hunters pairs x3, Zealot, stealth Elites | encounters placed by script | OK (boot) | - |
| 8 | Marine chatter / AI vox | ai_dialogue_triggers silent (cross-map) | WRONG known | Senior M5 |
| 9 | Voices + ambl1 bed LOST at runtime (RAM) | F142 PARKED by her 11-01 | WRONG, biggest player hit on b30 | Lead (parked) |
| 10 | hud help text (12 rows), objectives nav flags | compiled | OK | - |

## Ranked MISSING
1. #9 b30 voices lost (parked). 2. #8 chatter silent. (#1 Banshee/Ghost retracted: OpenCE never spawns them.)
