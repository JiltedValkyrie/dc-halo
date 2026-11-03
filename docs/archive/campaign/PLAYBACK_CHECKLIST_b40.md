# b40 Assault on the Control Room: boot playback checklist (Scholar, 2026-11-01)

Ordered beats for the boot. Voice = tag (sound\dialog\b40\...) + gist (Halopedia transcript), seconds = source length. Cutscene times from docs/cutscenes/b40_*.md. All voices staged.

| # | Where | Trigger | SEE | HEAR | Thread / data | End state |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | CUTSCENE insertion_a (0:19, baked) | load b40_a1 | Grunt awake_1 startled, Pelican rises from chasm, 7 cams | - | cutscene_insertion_a | - |
| 2 | In-level insertion_b | after scene | fade in, ride Pelican, exit on platform, title "intro" | intro_dialogue: insert_010 pilot "can go no further" 2.4 s, 020 cortana 4.3 s, 020 pilot 2.9 s | mission_insertion_b, title_intro, pelican_up | HUD on, Pelican gone |
| 3 | a1 rooms | clear | Covenant circular rooms, insertion_turrets | a1_clear 020 cortana "more than expected" 5.2 s; music_b40_01 | mission_a1 | door |
| 4 | First bridge (a_bridge) | enter | snow bridge, Legendary Banshee patrol (ini_ext_a_banshee), Pelican flyover drawing fire, 2 Shade turrets near/far | a_bridge_ini 030 cortana weather 11.6 s; a_bridge_marines 040 sarge Zulu "help", 050/060 cortana, 100 cortana, 101 sarge; music_b40_011 | mission_a_bridge, ini_a_bridge_turret_* | Zealot + Grunts ambush far side |
| 5 | a2 | enter | top/bottom Covenant, reins | a2_clear 110 cortana 7.8 s, 120 sarge, 130/140 cortana; music_b40_02 | mission_a2 | ext a |
| 6 | Exterior A canyon | enter | marines cornered by overturned Warthog, Wraith mortars, Shades, Ghosts; Zulu Pelican flyover drops Warthog (ini_cinematic_ext_a_pelican, vehicle_load_magic) | ext_a_marines 150 bisenti; ext_a_a_clear 160/180 sarge "saved us" 13.1 s; ext_a_a 210 bisenti; music_b40_03 | mission_ext_a, ini_jeep_exit_a | Warthog driveable |
| 7 | Ext A area b | clear | Scorpion group, marines panic | ext_a_b_clear 220 fitzgerald, 230 bisenti, 240 sarge "hold it together", 250 cortana "no evac", 260 sarge; ini_tank_exit | enc_ext_a_area_b | Scorpion driveable |
| 8 | Ext A area c | enter | Spirit x3 drops (ini_ext_a_c_dropship_a/b/c), Wraith, Banshee (ini_ext_a_area_c_banshee), turrets | ext_a_c 310 bisenti, 320/330 cortana; wraith_eng 340 / wraith_des 350 bisenti; music_b40_04 | mission_ext_a | crevasse door |
| 9 | Crevasse / tunnel | door | Hunters in cavern, 5 turrets | crev_door 360 cortana; scorpion_destroyed 380 bisenti (if lost); crev_door_open 420 cortana; enter_crev 430 bisenti | mission_crevasse, ini_crev_dialog | ext b |
| 10 | Exterior B (Rolling Thunder) | enter | title "thunder"; Wraith, 2 Hunters; 2 more chase marine squad; Spirit behind marines (ini_ext_b_a_dropship_a, 6 squads), guns in rocks; Banshee a | ext_b_b_ini 170 cortana; ext_b_b_reins 410 bisenti, 500 aussie; music_b40_041 | title_thunder, mission_ext_b | ridge |
| 11 | Ext B c | enter | Banshee b, Ghosts, Spirit (ini_ext_b_b_dropship_a) | ext_b_c 450 bisenti, 460/470 cortana "how did marines survive" 8.9 s, 480 bisenti; ext_b_c_clear 510 cortana distress signal Zulu evac 11.4 s, 520 bisenti; music_b40_042 | mission_ext_b | b3 |
| 12 | b3 / b4 / b5 interior | enter | lift Covenant, bridge, Hunters x2, Grunts, Jackals; b4 bridge cheat | b5_clear 530 cortana "resistance increasing, close"; music_b40_05/06/061 | mission_b3*, mission_b5 | c bridge |
| 13 | Third chasm (c bridge) | enter | title "control"; view of Control Room pyramid; Banshee on pad (ini_c_bridge_banshee) takes off | view_zig 540/570 cortana identify Control Room; c_bridge_banshee 550, takeoff 560 cortana; music_b40_07 | title_control, mission_c_bridge | rock bridge |
| 14 | c1 + ext c | enter | Ghost pilots (enc_ext_c_ghost_pilots), zig bottom/top, pyramid climb | ext_c_ini 600/580 cortana "commandeer a Ghost"; music_b40_071 | mission_ext_c | control door |
| 15 | Control corridor | enter | Zealot, control_cov; Covenant alive die at cutscene (b5_dump/c1_dump destroyed) | control_clear 590 cortana "area clear"; music_b40_08 | mission_control, ini_control_door | door |
| 16 | CUTSCENE extraction (2:01, baked) | enter control room | 46 cams; Cortana plugs in, rapture, tint F56; 21 voice rows 0:06..1:55 | extract_010..200 cortana/chief: fortress world, Covenant found something, Keyes heading there, "stop him" | game_win_script | WIN -> c10 |

Expect (not boot bugs): AI vox chatter silent; Pelican death glitch not modelled.
