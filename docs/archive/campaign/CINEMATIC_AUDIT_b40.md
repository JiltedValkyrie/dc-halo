# b40 Assault on the Control Room: cinematic + triggered sequence audit (Scholar, 2026-11-01)

Read only, no boot. Lore vs OpenCE compile; OpenCE data wins.
Lore: [Halopedia AotCR](https://www.halopedia.org/Assault_on_the_Control_Room) (transcript + trivia).
Port: docs/cutscenes/b40_{insertion,extraction}.md, assets_build/b40/campaign/runtime_audit.json (skipped NONE; 170 threads; 9 dropship squad rows), GAMEPLAY_CUTSCENES.md b40, CAMPAIGN_RUNTIME.md 9c P5 (Ghost, Wraith, Banshee, turrets, Warthog, Pelican, c_dropship simulated; Scorpion tank solver in).

## Cutscenes

| Scene | Lore | Port | Verdict | Conf |
| --- | --- | --- | --- | --- |
| cutscene_insertion_a (baked) | Grunt startled, Pelican rises from chasm | 45 rows, 7 cams, awake_1 grunt; MISSING unit_enter_vehicle player x2 = handled by in-level insertion_b (ride) | OK | high |
| cutscene_insertion_b (in-level, real) | Foehammer "can go no further", Cortana, exit on platform; title | fade, ride, exit, title_intro | OK | high |
| titles thunder / control | "Rolling Thunder", "If I had a super weapon" | title_thunder, title_control compiled | OK | high |
| cutscene_extraction (control room, baked) | Cortana plugs in, "fortress world" rapture, Covenant found something, Keyes heading there, Chief runs out | 192 rows, 46 cams, 21 voice lines (extract_010..200 cortana/chief), tint F56 CODED; MISSING game_won = campaign VM (game_win_script) | OK | high |
| Covenant alive near control room killed at cutscene (except Hunters, Banshees) | lore | mission_control object_destroy_containing b5_dump/c1_dump + ai ops compiled | OK | med |

## Triggered sequences

| # | Beat | Port | Verdict |
| --- | --- | --- | --- |
| 1 | Legendary Banshee at first bridge; Banshees ext_a area c, ext_b x2, c bridge | ini_*_banshee + enc_c_bridge_banshee compiled; ai_vehicle_encounter 43 / ai_go_to_vehicle 49 not skipped; Banshee simulated 9c P5 | OK (boot: Banshee AI flies, strafes) |
| 2 | Fireteam Zulu Pelican flyover drawing fire, drops Warthog; Scorpion group | ini_cinematic_ext_a_pelican (vehicle_load_magic), ini_jeep_exit, ini_tank_exit compiled; Pelican chains baked | OK (boot) |
| 3 | Wraith mortars x2, Shade turrets, Ghosts strafing marines | Wraith + turrets + Ghost pilots simulated; dialog_ext_a_c_wraith conv | OK (boot) |
| 4 | Spirit drops behind marines (Rolling Thunder) x3 + ext_b x2 | ini_ext_a_c_dropship_a/b/c, ini_ext_b_a/b dropship rows (9 squads, unload) | OK |
| 5 | 20 Hunters, Zealot, stealth Elites, sleeping Grunts | encounters | OK (boot) |
| 6 | Marine chatter / sergeant lines (Zulu "hold it together") | scripted conv compiled (24); AI vox silent cross-map | WRONG known |
| 7 | help text tank / banshee | help_tank, help_banshee compiled | OK |
| 8 | Lost Muse / Siege of Madrigal easter cue | music tracks b40_01..08 compiled; Madrigal ledge trigger not checked | skip |
| 9 | Pelican death glitch (stay aboard = crash) | not modelled; lore glitch, not intent | skip |

## Ranked MISSING
None level-specific. Only cross-map: AI vox silent. b40 cleanest so far. Boot list: Banshee AI, Wraith, Zulu Pelican drop, Scorpion ride.
