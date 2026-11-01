# c10 343 Guilty Spark: boot playback checklist (Scholar, 2026-11-01)

Ordered beats. Voice = tag + gist (Halopedia), seconds = source length; all staged (disc 2, dialog.bin). Cutscene times from docs/cutscenes/c10_*.md.

| # | Where | Trigger | SEE | HEAR | Thread / data | End state |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Swamp a | load | in-level insertion: Pelican night swamp drop, title | insertion conv: insert_030 pilot "Keyes dropship 12 h ago" 10.1 s, 040 7.8 s, 050 1.6 s; music_c10_01 | insertion, mission_c10 | on foot, HUD |
| 2 | Swamp | walk | crashed V933 dropship, Grunts + Jackals, log bridge, shadowy Flood on cliff, friendly blips vanish | swamp_b_pilot c10_200_pilot V933 distress loop 11.4 s (repeats); music_c10_02 | mission_swamp_a, enc_swamp1/2, inc_log | Covenant flee entrance |
| 3 | Lift down | enter structure | lift ride | - | ini_int_a_lift_a | int a |
| 4 | Crazy marine | int a hall | marine_suicidal fires at Chief, dies / rambles | ini_crazy_marine c10_050..150 crazymarine 11 lines (130 = 16.8 s "not turning me into one of those things") | ini_crazy_marine | marine dead |
| 5 | Spoofed door | open | falling marine body, Jenkins helmet, chip | - | ini_post_helmet_replace | x50 |
| 6 | CUTSCENE x50 (5:16, baked, skippable) | chip | night-vision look (filters b1 MISSING), Pelican V086 ride, Johnson/Mendoza, Elite corpse, spoofer, Lovik, infectors burst, Riley infected, cut-out, chip tossed; 37 cams | 55 voice rows: pelican men01..sgt03, door sgt04..05, check men05..men08/key01/02, lab key03..sgt20 (x50_bisenti 9.8 s, mar102 10.1 s), final x50_throw_chip | x50 | title "The Flood" (chapter_flood) |
| 7 | Flood release | after scene | doors break, infection + combat forms; lift collapses (ini_int_a_lift_a_destroy) | music_c10_03 | chapter_flood, enc_int_a_* | second lift |
| 8 | Int b / c | climb | combat forms force back up; marines hold room (ini_int_c_marines_1) | swamp_b conv c10_191_aussie Dubbo "Thank God you're here" 11.3 s | enc_int_b/c_* | int d |
| 9 | Int d labs | tinylabs | Flood waves, bsp biped recycler | music_c10_04/05 | enc_int_d_* | surface |
| 10 | Swamp b surface | exit | Flood emitter, Sentinels descend (enc_swamp_b_sentinels), Flood close on marines | c10_230_pilot Foehammer "tower above fog" 8.7 s; music_c10_06/07 | mission_swamp_b | tower |
| 11 | CUTSCENE extraction (0:34, baked) | tower | fade white, teleport to tower leg, Spark intro, teleport away; 12 cams | extract_010 monitor "Greetings, Monitor of Installation 04" 6.5 s, 020 1.6 s, 030 "someone released the Flood" 5.9 s, 040 1.4 s, 050 pilot "lost your signal" 4.6 s | mission_swamp_b -> cutscene_extraction, chapter_friends | WIN -> c20 |

Expect (not boot bugs): x50 filters b1, debug titles play_flash/ffw_flash skipped, AI vox silent.
