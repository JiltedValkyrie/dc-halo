# Disc 2 script gaps (c10, c20, c40, d20, d40)

What the compiled campaigns of disc 2 still skip (convert_campaign.py skip-and-log, `campaign/runtime_audit.json` "skipped"), ranked by what a player
notices, and the piece that closes each. Counted on 2026-10-22 after the per-difficulty squads (44c4d5f) and the d40 effect globals. OpenCE is the rule
for every row; nothing here was booted. Owner: dc-halo-66 unless named.

Skipped nodes per map: c10 289, c20 58, c40 85 (+ 4 whole cutscene scripts), d20 133, d40 179.

| rank | what the player sees | maps (count) | cause | piece | status |
| ---: | --- | --- | --- | --- | --- |
| 1 | c40's opening cutscenes are missing entirely (the Chief's return to the control room, Keyes' handoff, Cortana and the Monitor: `return`, `handoff`, `chill_woman`, `revelation`, 88 cameras, 25 custom animations) | c40 | SKIPPED_STATICS: the free monitor's command lists waited without a timeout | G1: cutscene_insertion is the baked scene "insertion" (vm: switch_bsp, the players' teleports, sleep, fade_in) in a real skip window; the monitor's flights baked from OpenCE's flying biped physics | patch 66_c40_opening |
| 2 | the in-level cutscenes run their cameras over actors that stand still: no custom animations, attaches, recordings (c10 `intro` 33 cameras, `lab`, `final`, `cutscene_extraction`; c20 `cutscene_insertion` / `_extraction`; d20 `cutscene_insertion`, `cutscene_captain` (Keyes), `cutscene_lift`, `cutscene_fall`; d40 `insertion_1/2`, `bridge_1/2`, `monitor_1`) | c10 (custom_animation 20, objects_attach 12, recording_play 28), c20, d20, d40 (custom_animation 24) | the in-level compiler has no actor animation; the baked scene does | G2: each one a CINEMATIC_SCENES row (vm for its campaign statements), in the order c10 intro, d20 captain, d40 bridge, c20, the rest | d20 done (patch 66_d20_cutscenes); c10 x50 + extraction coded with the first person camera (patch 66_c10_x50, data to rebuild) |
| 3 | the reactor run of d40 has no explosions | d40 (effect_new 155) | the effect is named through a global (`$explosion_large_no` ...), read as a tag | G3: resolve an effect global that no script sets to its initialization expression: 150 explosions; `$current_explosion` (set by enc5_1_explosions, 15 calls) stays logged | committed 719ca77 |
| 4 | scripted damage does not happen (doors blown, units killed by the script) | c20 10, c40 5, d40 10 (damage_object) | not compiled | G4: CAMP damage of an object name (OpenCE damage_object -> damage_new at the object) | open |
| 5 | Keyes' / the Flood forms' permutations do not change (d20 `cutscene_captain`, the infected states) | d20 10, c20 2, d40 4 (object_set_permutation) | not compiled | G5: region permutation event | open |
| 6 | the vehicle encounters of c40 (Ghosts, Banshees, the Warthog run) do not board | c40 (ai_vehicle_encounter 12, enterable 20, vehicle_test_seat_list 9) | vehicles not simulated on c40 | the vehicle sessions (c5 Ghost / Banshee) | owned elsewhere |
| 7 | invulnerable / scripted vitality units die or live wrongly (c10's monitor, Jenkins) | c10 (unit_impervious 6, unit_set_*_vitality 2), c10/c20/d20/d40 (object_can/cannot_take_damage 21) | not compiled | G6: object flags event | open |
| 8 | chapter titles on the letterbox | c10 10, c20 6, d20 3, d40 4 (cinematic_set_title) | not compiled on disc 2 | G7: the a30 title path for disc 2 | open |
| 9 | sound class gains in scripted scenes | all (sound_class_set_gain 98) | no class gain | the sound session (4d) | owned elsewhere |
| 10 | AI orders not followed (ai_maneuver, ai_link_activation, ai_prefer_target, ai_disregard, ai_follow_distance) | all (35) | not compiled | G8: per op, OpenCE ai_script.c | open |

Rows not listed are invisible (garbage_collect_now, object_pvs_*, unit_suspended in gameplay) or debug.
