# d40 The Maw: cinematic + triggered sequence audit (Scholar, 2026-11-01)

Read only, no boot. Lore: [Halopedia The Maw](https://www.halopedia.org/The_Maw). Port: docs/cutscenes/d40_{insertion,bridge,lose,x70,x70_legendary}.md, credits.md, assets_build/d40/campaign/runtime_audit.json (13 skipped rows), DIALOGUE_CENSUS (d40 disc 2, NO voice stream, 83 lines).

| Scene | Lore | Port | Verdict |
| --- | --- | --- | --- |
| cutscene_insertion | Banshee smashes into Autumn, "We'll make it" | 78 rows, 18 cams, 7 voice staged | OK |
| cutscene bridge | Cortana in terminal, countdown, Spark halts it, Sentinels shatter display, Chief takes Cortana | 253 rows, 54 cams, 19 voice staged, 4 MISSING = filters (b1) | OK minus filters |
| cutscene_lose | timer zero | 18 rows; 4 MISSING filters | OK |
| x70 finale + legendary | Longsword escape, Halo breaks, "We're all that's left", Monitor light; Johnson + Elite hug | 585 / 436 rows, 59 / 63 cams, 9 / 13 voice; 19 MISSING filters each; 124 / 95 DEPARTURE | OK minus filters (big departure count: review list in table) |
| credits | roll | hand doc credits.md | OK |

Triggered / skipped (runtime_audit skipped):

| # | Beat | Port | Verdict |
| --- | --- | --- | --- |
| 1 | Echo 419 approach, shot down by two Banshees, crashes into hull (Warthog run heart) | trench_pelican_thread: recording_play + recording_time + object_teleport SKIPPED (pelican not simulated on d40); enc6_5_6 dropship/lifepod recording + hover + ranged_attack_inhibited SKIPPED. Voice silent too | MISSING, top story beat of level. F34 "trench Banshees baked piece 6 to verify" covers Banshees only |
| 2 | Sentinels shatter bridge display | breakable_surfaces_reset / _enable SKIPPED | MISSING minor visual |
| 3 | Countdown timer + Cortana calls (timer_begin) | compiled; voice silent | WRONG: silent |
| 4 | Thirsty Grunt easter egg clip | food_nipple_test custom_animation SKIPPED (F31 d40 grunt clip) | skip, on purpose |
| 5 | Endgame object_destroy_all | SKIPPED (test_for_endgame) | HARMLESS (Parity 11-01): x70 / lose are baked scenes with own load (level.c:14818, :33007), gameplay actors not loaded; OpenCE hs_library_external.c:508 only ejects player then game_won/lost. Boot: x70 start no stray body |
| 6 | Flood/Sentinel spawners x12, spec ops, Zuka | compiled | OK (boot) |

## MISSING ranked
1. Echo 419 fly-in + shoot-down skipped (no Pelican on d40) + all 83 lines silent (Foehammer, Cortana countdown, Spark). Lead: Pelican simulate on d40 = Senior RAM number; disc 2 voices.
2. Bridge display shatter.
3. x70 filters (b1).
