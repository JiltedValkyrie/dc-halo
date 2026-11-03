# b30 Silent Cartographer: boot playback checklist (Scholar, 2026-11-01)

For Parity's Flycast boot. Ordered beats; SEE / HEAR / thread / end state. Voice = tag (sound\dialog\b30\...) + gist (Halopedia transcript). Cutscene times from docs/cutscenes/b30_*.md. Known loss: F142 PARKED = b30 voices + ambl1 bed may NOT load (RAM): log `SFX block ... NOT loaded`, mark HEAR rows as F142 if so.

| # | Where | Trigger | SEE | HEAR | Thread / data | End state |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Load b30a | start | in-level insertion: Echo 419 + Bravo 022 low over water, land under fire, title "insertion", marines out, Pelicans leave (baked chains) | music_b30_01; Foehammer disembark line is cutscene audio | cutscene_insertion, main_b30 | player on beach, HUD on |
| 2 | Beach LZ | beach_lz volumes | camp / base / arch Covenant waves, marines advance | help text | mission_beach_lz | beach_lz_marine squad alive |
| 3 | Beach | jeep_delivery volume | Echo 419 returns, drops Warthog (baked chain) | jeep_delivery: 020 bisenti, 020 cortana, 030 pilot "Somebody order a Warthog?", 031 sarge2 house call, 032 pilot; jeep_load 060/070; jeep_go 080/040 | mission_beach_lz | Warthog driveable, 2 marines board |
| 4 | Island drive | beach_crack/pass/slab | Spirit flyover (flavor_shafta_entrance_cship, beach_3/5), Hunters pair at island path, Ghost / Banshee = MISSING (AI never created) | music_b30_02 | mission_beach, saves | - |
| 5 | Cartographer entrance (shaft A) | shaftA_entrance | Covenant + Zealot by open door; Spirit takes off; guards die, locker Elite slams door (device position 0) | shaftA_arrival 090 cortana, 100 bisenti, 110 cortana; shaftA_entered 120-140; lock_alert 150; shaftA_known_locked: 160-180 cortana, 190-230 captkeyes "by any means", 240 pilot, 250 sarge2, 260 bisenti, 270 keyes, 290 cortana; music_b30_03 | mission_shafta, mission_shafta_lock | door locked, title "override" objective |
| 6 | Security substation (shaft B) | valley volumes | valley crack/lid/mouth/canyon Covenant; Spirit flyover (flavor_lid_cship); Hunters pair | crack_arrival 681 cortana; shaftB_switch* 300-340 cortana "override, not map room" | mission_shaftb, crack_arrival | switch pressed, BSP switch b30a, Zealot charges out |
| 7 | Substation exit | shaftB_entrance_inv | stealth Elites ambush | shaftB_arrival 682 cortana | mission_shaftb (inv places) | - |
| 8 | Beach downed Pelican | downed_trigger | Bravo 022 wreck + dead marines + smolder x23, rocket launcher | downed_enter 350 pilot mayday, 390 cortana; downed_seen 400/410 cortana "heavy weapons" | mission_crash | - |
| 9 | Cartographer entrance again | shaftA_entrance | door unlocked, Hunters pair, Zealot gone | music_b30_031/032 | mission_shafta_inv, flavor_shafta_inv_cship | descend |
| 10 | CUTSCENE ledge (0:19.5, not skippable) | shaftA_platform | chief_ledge_walk recording onto platform, kicks debris (rock anim F36 unverified), 5 cams | ledge_music; no voice in scene | flavor_cutscene_ledge | back to play |
| 11 | Shaft descent | descent volumes | Elites guard, Waller radio | shaftA_descent 450 pilot "two dropships", 500-530 sarge2 Waller holds LZ, 510/540/550 cortana "Give em hell"; music_b30_05 | mission_shafta | - |
| 12 | CUTSCENE map (0:13.8, skippable) | shaftA_switchit | title "down"? / holo map, Chief pose + rifle, 4 cams, Cortana at console | b30_580_cortana "control center, shrine-like" | obj_shafta_goal -> cutscene_map | BSP b30b |
| 13 | Return up | switched | Covenant retook upper levels incl. Zealot, stealth Elites kill Warthog marines | shaftA_switch 590/600 cortana, 610/630 pilot, 620 cortana; music_b30_06 | mission_shafta_inv | reach surface |
| 14 | Surface | evac | Echo 419 circles | evac_1 690 cortana, 700 pilot | obj_shafta_goal | extraction trigger |
| 15 | CUTSCENE extraction_exit (0:50.6) | trigger | 0:01 Pelican recording, 0:09 pilot, 0:26 descent into shaft (recording 22), structure closes, fade | 0:01 extract_010 cortana pickup; 0:09 020 pilot "coordinates underground?"; 0:12 050 cortana "honeycombed"; 0:20 060 pilot; 0:26 070 cortana; extraction_music | cutscene_extraction_exit, pelican_fade | WIN -> b40 |

Expect (not boot bugs): 4 Banshee/Ghost absent, F142 audio loss, AI chatter silent, vehicle_hover departure F88 at 15.
