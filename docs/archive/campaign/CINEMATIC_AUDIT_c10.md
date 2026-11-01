# c10 343 Guilty Spark: cinematic + triggered sequence audit (Scholar, 2026-11-01)

Read only, no boot. Lore: [Halopedia 343 Guilty Spark](https://www.halopedia.org/343_Guilty_Spark_(level)). Port: docs/cutscenes/c10_{x50,extraction}.md, assets_build/c10/campaign/runtime_audit.json, DIALOGUE_CENSUS.md (c10 disc 2, voice stream NO), FEATURE_GAPS F33.

| Scene | Lore | Port | Verdict |
| --- | --- | --- | --- |
| insertion (in-level, real) | Foehammer: Keyes dropship 12 h silent; V933 distress loop | compiles (ride, exit, conv); voice lines staged + indexed (CORRECTED 11-01) | OK (boot) |
| x50 Jenkins helmet cam (baked) | Johnson/Mendoza flip music, Elite corpse, spoofer, Lovik "not Covenant", infectors, cut-out | 704 rows, 37 cams, 55 voice rows staged (x50 72 manifest entries), 598 CONFIRMED; 20 MISSING = screen filters (session b1), set_video x2; F33 PARTLY | OK minus filters |
| chapter titles | "The Flood" etc | 11 cinematic_set_title; play_flash/ffw_flash test titles skipped (debug) | OK |
| cutscene_extraction (Spark arrival, teleport) | Sentinels cut Flood, fade white, "I am 343 Guilty Spark", "Chief, I've lost your signal!" | 54 rows, 12 cams, 5 voice rows staged | OK |

Triggered: crazy marine (ini_crazy_marine: vitality, attach), lift collapse (ini_int_a_lift_a_destroy), Dubbo marines (ini_int_c_marines_1), Flood emitter swamp_b, Sentinels (enc_swamp_b_sentinels), bsp biped recycler: compiled, skipped NONE but debug titles. Lore "Shade at crash site": no ai_go_to_vehicle on c10, turrets static, OK.

## MISSING ranked
1. CORRECTED 11-01: 73 in-level lines are STAGED + indexed (dialog.bin; map.c:134, build_map.py:71). My "silent" came from tools/assets/dialogue_census.py:29 (a10..b40 only). Boot check HEAR; stream-drop hypothesis level.c:30447-30480.
2. x50 screen filters (night-vision look of helmet cam) owned by session b1; set_video x2 not compiled (F33).
