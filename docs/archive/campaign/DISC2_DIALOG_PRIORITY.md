# Disc 2 in-level dialog: play order + priority for streaming (Scholar, 2026-11-01)

CORRECTED 11-01 (Senior): disc 2 in-level voices ARE staged + indexed (dialog.bin, map.c:134); no streaming work. This list stays as boot HEAR reference (play order, seconds). Task dropped by Lead.
Source: assets_build/<map>/campaign/scripts.json sound_impulse_start per script (script order), inventory.json ai conversations, audio_manifest.json source_sound_duration_ms (every tag below is already STAGED in the map's manifest as a sound entry; the gap is the in-level play path, not disc space). Gist from Halopedia transcripts. Cutscene lines left out (already play).
Priority: S = story-critical (plot, objective reveal), O = objective hint / radio order, A = ambient / flavour. Length = source seconds.

Totals (in-level, S+O+A): c20 33 lines 7.2 min raw; c40 ~44 lines; d40 ~70; c10 ~20 + 11 crazy; d20 36.

## c20 The Library (Spark narration; owner script = line name; played by monitorN_x threads per floor)

| order | line | s | pri | gist |
| --- | --- | ---: | --- | --- |
| 1 | c20_010_monitor | 2.7 | S | "Index must be collected" follow-up on floor 1 |
| 2 | c20_020_monitor | 4.5 | S | suit Class Two, recommends Class Twelve |
| 3 | c20_040_monitor | 5.1 | O | Sentinels sent to help |
| 4 | c20_050_monitor | 3.8 | O | wrong way warning |
| 5 | c20_060_monitor | 7.0 | A | remarks on weapons |
| 6 | c20_flavor_010/020/040 | 5.9/4.3/5.3 | A | floor 1 flavour |
| 7 | c20_flavor_050 | 16.6 | A | long flavour (cut first if tight) |
| 8 | c20_130_monitor | 2.9 | O | leaves to repair conduit breach (before lift 1) |
| 9 | c20_flavor_110 | 6.6 | A | - |
| 10 | c20_070_monitor | 12.9 | S | floor 2: resets drone control subsystem, returns, door open |
| 11 | c20_090_monitor | 12.6 | S | Sentinel beams only hold Flood briefly |
| 12 | c20_180_monitor | 4.7 | O | wait at large door |
| 13 | c20_120_monitor | 2.9 | O | leaves (used again as 125 floor 3) |
| 14 | c20_140_monitor | 10.1 | S | environment suit useful / design praise |
| 15 | c20_flavor_030/070/060/080 | 6.9/6.5/4.4/5.7 | A | floor 2 flavour |
| 16 | c20_200_monitor | 1.0 | O | lift 2 |
| 17 | c20_190_monitor | 4.0 | S | floor 3: Covenant released Flood, samples kept |
| 18 | c20_flavor_090/150 | 8.1/11.1 | A | floor 3 flavour |
| 19 | c20_135 (=130), c20_125 (=120) | 2.9/2.9 | O | leaves / returns (reuse tags) |
| 20 | c20_flavor_130/140 | 17.6/12.4 | A | long flavour (cut first) |
| 21 | c20_210_monitor | 3.2 | S | locked door deactivated, urge speed |
| 22 | c20_flavor_100 | 7.4 | A | floor 4 |
| 23 | c20_310/320_monitor | 5.1/2.5 | S | Flood repairing Pillar of Autumn (floor 4; also in extraction scene) |

Core-first set for c20 (S+O): 010 020 040 050 130 070 090 180 120 140 200 190 210 310 320 = 15 lines, ~1.3 min.

## c40 Two Betrayals (Cortana; conversations cortana_block_* are the plan)

| order | line | s | pri | gist |
| --- | --- | ---: | --- | --- |
| 1 | c40_010_cortana (e1_a) | 0.6 | O | first contact |
| 2 | cortana_block_1: 020/030/040 | 5.1/21.9/12.0 | S | "Gun pointed at head of the universe": detonate Autumn reactors, need Keyes implants |
| 3 | cortana_block_2: 050/060/070/080 | 10.3/18.0/8.5/6.1 | S | pulse generators plan, Banshee |
| 4 | cortana_block_3: 090 | 5.6 | S | - |
| 5 | c40_110_cortana (banshee_help) | 3.9 | O | take the Banshee |
| 6 | c40_120/150/160 (e7_b) | 6.1/11.5/7.3 | S | first generator approach |
| 7 | c40_170 + c40_generator_overload (e7_c) | 8.3/5.7 | S | generator 1 down (overload sfx too) |
| 8 | c40_180/190 (e8_a/b) | 7.1/2.9 | O | Breaking Stuff: bridges, Flood vs Covenant |
| 9 | c40_200 (e46_speech) | 2.7 | O | - |
| 10 | c40_210 (speech_check) | 6.9 | O | - |
| 11 | c40_220 + overload (e53_a) | 3.4/5.7 | S | generator 2 down |
| 12 | cortana_230_250: 230/240/250 | 8.6/11.2/3.6 | S | Tunnels Below: Autumn crash site found, self-destruct needs Keyes |
| 13 | cortana_260 | 6.2 | O | Final Run |
| 14 | c40_270 + overload (end) | 2.7/5.7 | S | generator 3 down -> extraction |

Core-first c40: blocks 1-3, 110, 170, 220, 230-250, 270 + generator_overload = ~14 lines, ~2.3 min.

## d40 The Maw (Cortana + Foehammer + Spark)

| order | line | s | pri | gist |
| --- | --- | ---: | --- | --- |
| 1 | insertion_dialog 020-060 + insertion_2 070 | ~10 | S | after crash: plan, "we'll make it" aftermath |
| 2 | d40_010/020/030 | 12.8/2.8/6.0 | S | overload fusion engines through Keyes implants; route to bridge |
| 3 | d40_050-080 | ~14 | O | bridge approach |
| 4 | d40_100-180 | ~60 | S/O | bridge aftermath, Spark halted countdown, go to Engineering (120 13.9 s, 180 11.8 s = S) |
| 5 | bridge_1/bridge_2/monitor_1 (cor_01..12, mon_01..05, che_01/02) | ~70 | S | engine room: Spark pleads for Cortana, Chief/Cortana banter (mon_03 10.3, mon_04 14.8) |
| 6 | open_manifold_* oven_door_alarm x4, destroy_manifold_* reactor_destroyed x4 | 2.8 ea | O | sfx cues per reactor (not voice) |
| 7 | enc5_1_sents_spawn d40_monitor_player/self | 5.9/4.3 | A | Spark taunts |
| 8 | d40_200-230 | ~30 | S | reactors done, Zuka elevator, Cortana calls Echo 419 |
| 9 | d40_240/260/270 pilot, 250/280 cortana | 3.5/3.7/5.8/12.7/9.6 | S | Foehammer inbound, countdown starts (6 min / 5 Legendary) |
| 10 | d40_300-380, 362/363 | ~60 | O | Warthog run guidance (time calls) |
| 11 | d40_390/410/420 pilot, 400 cortana, trench_attack_pelican 411 + burn_pel_out | 3.5/10.7/2.8/7.8/9.5/5.1 | S | Echo 419 shot down by Banshees, crash (needs F151 Pelican sim) |
| 12 | d40_440/441/450 | 14.8/5.5/4.1 | S | new route, Longsword bay 7 |
| 13 | hangar_1/2, int_2/3/4, space_3 (cor_13..24, che_03..05) | ~30 | S | Longsword / x70 lead-in |
| 14 | happy_easter sgt_easter_01/02 | 8.7/3.1 | A | Legendary ending (x70 legendary) |
| 15 | food_nipple_test grunty_thirst | 9.5 | A | Thirsty Grunt (clip skipped F31) |

Core-first d40: 010-030, 120, 180, 200-230, 240-280, 390-420 + 411, 440-450 = ~20 lines, ~3.5 min.

## c10 343 Guilty Spark

| order | line | s | pri | gist |
| --- | --- | ---: | --- | --- |
| 1 | insertion conv: c10_insert_030/040/050_pilot | 10.1/7.8/1.6 | S | Foehammer: Keyes dropship last transmission 12 h ago |
| 2 | swamp_b_pilot c10_200_pilot | 11.4 | S | V933 distress loop (Keyes captured) |
| 3 | crazy_marine conv / ini_crazy_marine c10_050-150 (11 lines) | 55 total (130 = 16.8) | S | "Stay back, you're not turning me into one of those things" |
| 4 | swamp_b conv c10_191_aussie, c10_230_pilot | 11.3/8.7 | S | Dubbo "Thank God you're here"; Foehammer directs to tower |
| 5 | x50_ffw / x50_ffw_play | 0.3/2.8 | A | helmet cam fast-forward sfx (debug titles) |

Core-first c10: all S = 17 lines, ~1.8 min. (Jenkins helmet-cam lines pelican/door/check/lab/final are the x50 scene, already play.)

## d20 Keyes (Cortana + Keyes COM)

| order | line | s | pri | gist |
| --- | --- | ---: | --- | --- |
| 1 | d20_010/020/030 | 8.1/7.6/15.1 | S | after teleport: Covenant abandoning Halo, Keyes transponder, implants intact |
| 2 | d20_050 + oops insert_052/053 | 2.1/3.0/1.2 | O | "we need to jump now" into coolant |
| 3 | d20_070-073 | 10.8/1.8/3.1/2.5 | S | reactor should have gone critical; grav lift way back in |
| 4 | d20_090, 120, 130 | 2.7/3.0/10.1 | O | Upstairs Downstairs nav |
| 5 | d20_flavor_010-060 (keyes/cortana alternating) | 4.8/3.3/3.9/2.9/3.1/3.8 | S | Keyes in pain "pull out", Cortana "keep searching" |
| 6 | d20_140-160 | 2.7/10.1/8.2 | O | shuttle bay, spec ops dropship |
| 7 | d20_180-220 | 2.9/7.6/4.3/4.9/2.1 | S | vitals fading, bridge |
| 8 | d20_240/250 | 4.6/4.9 | S | post-cutscene: escort Banshee, escape |

Core-first d20: 010-030, 070, flavor x6, 180-220, 240/250 = ~17 lines, ~1.6 min.
