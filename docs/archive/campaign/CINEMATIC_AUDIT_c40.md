# c40 Two Betrayals: cinematic + triggered sequence audit (Scholar, 2026-11-01)

Read only, no boot. Lore: [Halopedia Two Betrayals](https://www.halopedia.org/Two_Betrayals). Port: docs/cutscenes/c40_{insertion,extraction}.md, assets_build/c40/campaign/runtime_audit.json, DIALOGUE_CENSUS (c40 disc 2, NO voice stream, 75 scripted lines), F60 (Index room look).

| Scene | Lore | Port | Verdict |
| --- | --- | --- | --- |
| cutscene_insertion (Index room, baked) | Spark infection talk, Index insert, lights fade, Cortana knocks Spark, "devoid of life", Sentinels "take his head", teleport | 421 rows, 88 cams, 45 voice staged (93 manifest), 466 CONFIRMED, 41 DEPARTURE, 9 MISSING = screen filters (b1) | OK minus filters; look F60 |
| titles | 4 chapter titles | compiled | OK |
| cutscene_extraction | Chief at dead generator, "find a ride", Cortana teleport grid, fade | 54 rows, 13 cams, 9 voice staged, 72 CONFIRMED 2 DEPARTURE | OK |

Triggered: Banshee required (banshee_help, banshee_alt, banshee_save1-3, ban_spawn_2, ai_vehicle_encounter 12): simulated, compiled. Wraith (mortar_dead) + Shades + Flood vs Covenant encounters e1..e65 compiled. Music "Rock Anthem" music_c40 + banshee_music. Spirits: 0 refs in scenario (lore source silent too) = none. Skipped: damage_object x3 in e7_c, e53_a, end = the three pulse generator EMP beams (player material modifier): lore + OpenCE drain Chief shields when he steps in. F31 "left on purpose" (oven). Scholar: reopen; shield drain is the generator's teeth on Legendary.

## MISSING ranked
1. Cortana 75 in-level lines silent (reactor plan, "Gun pointed at the head of the universe"): plot carried by voice. Disc 2 voice gap.
2. Generator EMP shield drain skipped (damage_object x3). Senior: cost of player-material damage_object (tiny). Lead ruling vs F31.
3. Index room screen filters (b1).
