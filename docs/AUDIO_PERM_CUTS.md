# Rarely heard sound permutations cut (her ruling 2026-10-30)

Generated from `assets_build/<map>/sfx/perm_cuts.json` (tools/assets/sfx_areas.py `PERM_CUT_MAPS`, `PERM_CUT_CLASSES`). On a30, b40 and c40 every sound of the classes projectile impact, projectile detonation, weapon fire, object / particle / slow particle impacts keeps its first 3 permutations (OpenCE's own order) and drops the rest: every distinct sound stays, only extra variants of the same sound go. Dialogue, music, HUD, device and ambience sounds are untouched. c10 was tried and left uncut: its quality steps went 13 -> 12 (the greedy fit took a larger higher priority step instead of two smaller ones). AICA RAM is a hardware limit, so the cut applies in every PLAY_MODE. KB = the dropped clips' size in the map's sfx pak at its current rates (what leaves the disc; the AICA saving is the part of it a BSP pins or preloads).

## a30: 60 sounds, 185 permutations dropped, 949 KB

| class | sound (snd! tag) | kept | dropped | KB |
|---|---|---|---|---|
| projectile impact | sound\sfx\impulse\impacts\bullets_projectile (139) | 3 | 7 | 94.4 |
| slow particle impacts | sound\sfx\impulse\impacts\water_driving (1417) | 3 | 17 | 93.1 |
| slow particle impacts | sound\sfx\impulse\impacts\panel_details (1473) | 3 | 4 | 67.5 |
| object impacts | sound\sfx\impulse\bodyfalls\marines\general (403) | 3 | 8 | 64.2 |
| projectile impact | sound\sfx\impulse\impacts\bullet_ricc (247) | 3 | 7 | 54.3 |
| particle impacts | sound\sfx\impulse\impacts\medrocks (172) | 3 | 7 | 38.1 |
| object impacts | sound\sfx\impulse\impacts\vehicle_impact (1429) | 3 | 7 | 37.1 |
| object impacts | sound\sfx\impulse\impacts\jeep_hit_solid (1408) | 3 | 3 | 33.4 |
| particle impacts | sound\sfx\impulse\impacts\lrgrocks (173) | 3 | 4 | 26.4 |
| object impacts | sound\sfx\impulse\impacts\granhit (159) | 3 | 4 | 26.4 |
| particle impacts | sound\sfx\impulse\glass\glass_large (1438) | 3 | 2 | 25.4 |
| weapon fire | sound\sfx\weapons\sniper rifle\fire (1838) | 3 | 1 | 24.8 |
| projectile impact | sound\sfx\impulse\impacts\needle_ricc (2624) | 3 | 3 | 16.7 |
| weapon fire | sound\sfx\weapons\plasma rifle\fire (1552) | 3 | 2 | 15.7 |
| projectile detonation | sound\sfx\weapons\plasma grenade\plasmagrenexpl (2871) | 3 | 1 | 13.1 |
| particle impacts | sound\sfx\impulse\impacts\smallrock (171) | 3 | 4 | 12.8 |
| projectile impact | sound\sfx\impulse\impacts\med_dirthits (1361) | 3 | 2 | 12.3 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\water\jump_up (1246) | 3 | 5 | 11.4 |
| projectile impact | sound\sfx\impulse\footsteps\elite\water\jump_up (2453) | 3 | 5 | 11.4 |
| slow particle impacts | sound\sfx\impulse\impacts\panel_death (1478) | 3 | 4 | 11.2 |
| projectile impact | sound\sfx\impulse\impacts\glass_hits (205) | 3 | 2 | 10.8 |
| slow particle impacts | sound\sfx\impulse\impacts\water_tires (1424) | 3 | 1 | 10.7 |
| object impacts | sound\sfx\impulse\melee\melee_impact_fleshy (2965) | 3 | 2 | 9.6 |
| particle impacts | sound\sfx\impulse\impacts\blood_splatters (236) | 3 | 3 | 8.9 |
| particle impacts | sound\sfx\impulse\impacts\metal_chip_med (211) | 3 | 2 | 8.6 |
| particle impacts | sound\sfx\impulse\shellcasings\single_shell_metal (318) | 3 | 2 | 8.5 |
| projectile impact | sound\sfx\impulse\impacts\snow_hits (175) | 3 | 3 | 8.5 |
| particle impacts | sound\sfx\impulse\shellcasings\single_shell_dirt (315) | 3 | 2 | 8.5 |
| particle impacts | sound\sfx\impulse\shellcasings\double_shell_dirt (316) | 3 | 1 | 8.2 |
| particle impacts | sound\sfx\impulse\shellcasings\double_shell_metal (319) | 3 | 1 | 8.2 |
| projectile impact | sound\sfx\weapons\plasma rifle\sparks_plasma (2051) | 3 | 1 | 8.2 |
| weapon fire | sound\sfx\weapons\chaingun\fire (1396) | 3 | 2 | 8.1 |
| object impacts | sound\sfx\impulse\impacts\warthog_suspension (1407) | 3 | 2 | 7.7 |
| projectile impact | sound\sfx\impulse\impacts\woodhit (186) | 3 | 3 | 7.0 |
| projectile impact | sound\sfx\impulse\impacts\ice_hits (301) | 3 | 3 | 6.9 |
| object impacts | sound\sfx\impulse\material_effects\impacts_metal (1164) | 3 | 2 | 6.6 |
| weapon fire | sound\sfx\weapons\assault rifle\fire (309) | 3 | 1 | 6.4 |
| projectile impact | sound\sfx\impulse\impacts\ar_water (285) | 3 | 1 | 5.9 |
| projectile impact | sound\sfx\impulse\impacts\metalhit (194) | 3 | 2 | 5.8 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\dirt\jump_up (1237) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\gravel\jump_up (1238) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\grtcement\jump_up (1239) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\snow\jump_up (1240) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\grating\jump_up (1242) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\cleancement\jump_up (1243) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\jump\genericjump (1244) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\marble\jump_up (1245) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\dirt\jump_up (2447) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\gravel\jump_up (2448) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\snow\jump_up (2450) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\grating\jump_up (2452) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\jump\genericjump (2454) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\impacts\fleshhit (216) | 3 | 3 | 5.2 |
| projectile impact | sound\sfx\impulse\impacts\dirthits (142) | 3 | 2 | 5.0 |
| projectile impact | sound\sfx\weapons\needler\granite (2621) | 3 | 1 | 5.0 |
| object impacts | sound\sfx\impulse\melee\melee_metal (2962) | 3 | 1 | 4.7 |
| projectile impact | sound\sfx\impulse\impacts\plasrif_projectile (2019) | 3 | 1 | 4.6 |
| particle impacts | sound\sfx\impulse\impacts\metal_chips (210) | 3 | 2 | 3.4 |
| object impacts | sound\sfx\impulse\melee\melee_concrete (2958) | 3 | 2 | 3.3 |
| object impacts | sound\sfx\impulse\melee\melee_wood (2960) | 3 | 1 | 2.2 |

## b40: 67 sounds, 205 permutations dropped, 1125 KB

| class | sound (snd! tag) | kept | dropped | KB |
|---|---|---|---|---|
| projectile impact | sound\sfx\impulse\impacts\bullets_projectile (170) | 3 | 7 | 94.4 |
| slow particle impacts | sound\sfx\impulse\impacts\water_driving (2354) | 3 | 17 | 93.1 |
| object impacts | sound\sfx\impulse\animations\hunter\alertunarmedmovefront (2070) | 3 | 5 | 74.3 |
| slow particle impacts | sound\sfx\impulse\impacts\panel_details (936) | 3 | 4 | 67.5 |
| object impacts | sound\sfx\impulse\bodyfalls\marines\general (47) | 3 | 8 | 64.2 |
| projectile impact | sound\sfx\impulse\impacts\bullet_ricc (268) | 3 | 7 | 54.3 |
| object impacts | sound\sfx\impulse\animations\hunter\standunarmedmovefront (2075) | 3 | 5 | 38.3 |
| particle impacts | sound\sfx\impulse\impacts\medrocks (200) | 3 | 7 | 38.1 |
| object impacts | sound\sfx\impulse\impacts\vehicle_impact (2366) | 3 | 7 | 37.1 |
| object impacts | sound\sfx\impulse\impacts\jeep_hit_solid (2345) | 3 | 3 | 33.4 |
| particle impacts | sound\sfx\impulse\impacts\lrgrocks (201) | 3 | 4 | 26.4 |
| object impacts | sound\sfx\impulse\impacts\granhit (189) | 3 | 4 | 26.4 |
| particle impacts | sound\sfx\impulse\glass\glass_large (2375) | 3 | 2 | 25.4 |
| weapon fire | sound\sfx\weapons\sniper rifle\fire (2825) | 3 | 1 | 24.8 |
| projectile impact | sound\sfx\impulse\impacts\needle_ricc (2886) | 3 | 3 | 16.7 |
| weapon fire | sound\sfx\weapons\plasma rifle\fire (801) | 3 | 2 | 15.7 |
| object impacts | sound\sfx\impulse\animations\hunter\crouchmove_left (2073) | 3 | 2 | 14.2 |
| object impacts | sound\sfx\impulse\animations\hunter\crouchmove_right (2074) | 3 | 2 | 14.0 |
| object impacts | sound\sfx\impulse\animations\hunter\crouchmove_back (2072) | 3 | 2 | 13.8 |
| object impacts | sound\sfx\impulse\animations\hunter\couchmove_front (2071) | 3 | 2 | 13.8 |
| projectile detonation | sound\sfx\weapons\plasma grenade\plasmagrenexpl (3272) | 3 | 1 | 13.1 |
| particle impacts | sound\sfx\impulse\impacts\smallrock (199) | 3 | 4 | 12.8 |
| projectile impact | sound\sfx\impulse\impacts\med_dirthits (822) | 3 | 2 | 12.3 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\water\jump_up (465) | 3 | 5 | 11.4 |
| projectile impact | sound\sfx\impulse\footsteps\elite\water\jump_up (1366) | 3 | 5 | 11.4 |
| slow particle impacts | sound\sfx\impulse\impacts\panel_death (938) | 3 | 4 | 11.2 |
| projectile impact | sound\sfx\impulse\impacts\glass_hits (231) | 3 | 2 | 10.8 |
| slow particle impacts | sound\sfx\impulse\impacts\water_tires (2361) | 3 | 1 | 10.7 |
| object impacts | sound\sfx\impulse\melee\melee_impact_fleshy (3359) | 3 | 2 | 9.6 |
| particle impacts | sound\sfx\impulse\impacts\blood_splatters (91) | 3 | 3 | 8.9 |
| particle impacts | sound\sfx\impulse\impacts\metal_chip_med (237) | 3 | 2 | 8.6 |
| particle impacts | sound\sfx\impulse\shellcasings\single_shell_metal (333) | 3 | 2 | 8.5 |
| projectile impact | sound\sfx\impulse\impacts\snow_hits (203) | 3 | 3 | 8.5 |
| particle impacts | sound\sfx\impulse\shellcasings\single_shell_dirt (330) | 3 | 2 | 8.5 |
| particle impacts | sound\sfx\impulse\shellcasings\double_shell_dirt (331) | 3 | 1 | 8.2 |
| particle impacts | sound\sfx\impulse\shellcasings\double_shell_metal (334) | 3 | 1 | 8.2 |
| projectile impact | sound\sfx\weapons\plasma rifle\sparks_plasma (821) | 3 | 1 | 8.2 |
| weapon fire | sound\sfx\weapons\chaingun\fire (2333) | 3 | 2 | 8.1 |
| object impacts | sound\sfx\impulse\impacts\warthog_suspension (2344) | 3 | 2 | 7.7 |
| object impacts | sound\sfx\impulse\impacts\scorpion_suspension (2503) | 3 | 2 | 7.7 |
| projectile impact | sound\sfx\impulse\impacts\woodhit (214) | 3 | 3 | 7.0 |
| projectile impact | sound\sfx\impulse\impacts\ice_hits (314) | 3 | 3 | 6.9 |
| object impacts | sound\sfx\impulse\material_effects\impacts_metal (134) | 3 | 2 | 6.6 |
| weapon fire | sound\sfx\weapons\assault rifle\fire (323) | 3 | 1 | 6.4 |
| projectile impact | sound\sfx\impulse\impacts\ar_water (298) | 3 | 1 | 5.9 |
| projectile impact | sound\sfx\impulse\impacts\metalhit (222) | 3 | 2 | 5.8 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\dirt\jump_up (456) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\gravel\jump_up (457) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\grtcement\jump_up (458) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\snow\jump_up (459) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\grating\jump_up (461) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\cleancement\jump_up (462) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\jump\genericjump (463) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\marble\jump_up (464) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\dirt\jump_up (1360) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\gravel\jump_up (1361) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\snow\jump_up (1363) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\grating\jump_up (1365) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\jump\genericjump (1367) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\impacts\fleshhit (242) | 3 | 3 | 5.2 |
| projectile impact | sound\sfx\impulse\impacts\dirthits (173) | 3 | 2 | 5.0 |
| projectile impact | sound\sfx\weapons\needler\granite (2883) | 3 | 1 | 5.0 |
| object impacts | sound\sfx\impulse\melee\melee_metal (3356) | 3 | 1 | 4.7 |
| projectile impact | sound\sfx\impulse\impacts\plasrif_projectile (750) | 3 | 1 | 4.6 |
| particle impacts | sound\sfx\impulse\impacts\metal_chips (236) | 3 | 2 | 3.4 |
| object impacts | sound\sfx\impulse\melee\melee_concrete (3352) | 3 | 2 | 3.3 |
| object impacts | sound\sfx\impulse\melee\melee_wood (3354) | 3 | 1 | 2.2 |

## c40: 72 sounds, 234 permutations dropped, 1560 KB

| class | sound (snd! tag) | kept | dropped | KB |
|---|---|---|---|---|
| projectile detonation | sound\sfx\impulse\impacts\large_explosion (2274) | 3 | 5 | 150.2 |
| projectile detonation | sound\sfx\impulse\impacts\med_explosion (2259) | 3 | 6 | 146.9 |
| projectile impact | sound\sfx\impulse\impacts\bullets_projectile (1993) | 3 | 7 | 94.4 |
| slow particle impacts | sound\sfx\impulse\impacts\water_driving (1439) | 3 | 17 | 93.1 |
| object impacts | sound\sfx\impulse\animations\hunter\alertunarmedmovefront (2556) | 3 | 5 | 74.3 |
| particle impacts | sound\sfx\impulse\shellcasings\shotgun_shell_thin_metal (1962) | 3 | 9 | 73.6 |
| slow particle impacts | sound\sfx\impulse\impacts\panel_details (1368) | 3 | 4 | 67.5 |
| object impacts | sound\sfx\impulse\bodyfalls\marines\general (319) | 3 | 8 | 64.2 |
| projectile impact | sound\sfx\impulse\impacts\bullet_ricc (1046) | 3 | 7 | 54.3 |
| particle impacts | sound\sfx\impulse\shellcasings\shotgun_shell_thick_metal (1961) | 3 | 4 | 44.7 |
| object impacts | sound\sfx\impulse\animations\hunter\standunarmedmovefront (2561) | 3 | 5 | 38.3 |
| particle impacts | sound\sfx\impulse\impacts\medrocks (974) | 3 | 7 | 38.1 |
| object impacts | sound\sfx\impulse\impacts\vehicle_impact (1464) | 3 | 7 | 37.1 |
| object impacts | sound\sfx\impulse\impacts\jeep_hit_solid (1430) | 3 | 3 | 33.4 |
| particle impacts | sound\sfx\impulse\impacts\lrgrocks (975) | 3 | 4 | 26.4 |
| object impacts | sound\sfx\impulse\impacts\granhit (1925) | 3 | 4 | 26.4 |
| particle impacts | sound\sfx\impulse\glass\glass_large (1473) | 3 | 2 | 25.4 |
| weapon fire | sound\sfx\weapons\sniper rifle\fire (2160) | 3 | 1 | 24.8 |
| particle impacts | sound\sfx\impulse\impacts\flood_limbs (773) | 3 | 5 | 21.6 |
| projectile impact | sound\sfx\impulse\impacts\needle_ricc (2401) | 3 | 3 | 16.7 |
| weapon fire | sound\sfx\weapons\plasma rifle\fire (1048) | 3 | 2 | 15.7 |
| object impacts | sound\sfx\impulse\animations\hunter\crouchmove_left (2559) | 3 | 2 | 14.2 |
| object impacts | sound\sfx\impulse\animations\hunter\crouchmove_right (2560) | 3 | 2 | 14.0 |
| object impacts | sound\sfx\impulse\animations\hunter\crouchmove_back (2558) | 3 | 2 | 13.8 |
| object impacts | sound\sfx\impulse\animations\hunter\couchmove_front (2557) | 3 | 2 | 13.8 |
| projectile detonation | sound\sfx\weapons\plasma grenade\plasmagrenexpl (1796) | 3 | 1 | 13.1 |
| particle impacts | sound\sfx\impulse\impacts\smallrock (973) | 3 | 4 | 12.8 |
| projectile impact | sound\sfx\impulse\impacts\med_dirthits (1274) | 3 | 2 | 12.3 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\water\jump_up (425) | 3 | 5 | 11.4 |
| projectile impact | sound\sfx\impulse\footsteps\elite\water\jump_up (1088) | 3 | 5 | 11.4 |
| slow particle impacts | sound\sfx\impulse\impacts\panel_death (1373) | 3 | 4 | 11.2 |
| projectile impact | sound\sfx\impulse\impacts\glass_hits (1934) | 3 | 2 | 10.8 |
| slow particle impacts | sound\sfx\impulse\impacts\water_tires (1455) | 3 | 1 | 10.7 |
| object impacts | sound\sfx\impulse\melee\melee_impact_fleshy (2921) | 3 | 2 | 9.6 |
| particle impacts | sound\sfx\impulse\impacts\blood_splatters (355) | 3 | 3 | 8.9 |
| particle impacts | sound\sfx\impulse\impacts\metal_chip_med (105) | 3 | 2 | 8.6 |
| particle impacts | sound\sfx\impulse\shellcasings\single_shell_metal (2037) | 3 | 2 | 8.5 |
| projectile impact | sound\sfx\impulse\impacts\snow_hits (1927) | 3 | 3 | 8.5 |
| particle impacts | sound\sfx\impulse\shellcasings\single_shell_dirt (2034) | 3 | 2 | 8.5 |
| particle impacts | sound\sfx\impulse\shellcasings\double_shell_dirt (2035) | 3 | 1 | 8.2 |
| particle impacts | sound\sfx\impulse\shellcasings\double_shell_metal (2038) | 3 | 1 | 8.2 |
| projectile impact | sound\sfx\weapons\plasma rifle\sparks_plasma (1273) | 3 | 1 | 8.2 |
| weapon fire | sound\sfx\weapons\chaingun\fire (1723) | 3 | 2 | 8.1 |
| object impacts | sound\sfx\impulse\impacts\warthog_suspension (1429) | 3 | 2 | 7.7 |
| projectile impact | sound\sfx\impulse\impacts\woodhit (1688) | 3 | 3 | 7.0 |
| projectile impact | sound\sfx\impulse\impacts\ice_hits (1720) | 3 | 3 | 6.9 |
| object impacts | sound\sfx\impulse\material_effects\impacts_metal (920) | 3 | 2 | 6.6 |
| weapon fire | sound\sfx\weapons\assault rifle\fire (2078) | 3 | 1 | 6.4 |
| projectile impact | sound\sfx\impulse\impacts\ar_water (1718) | 3 | 1 | 5.9 |
| projectile impact | sound\sfx\impulse\impacts\metalhit (1249) | 3 | 2 | 5.8 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\dirt\jump_up (416) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\gravel\jump_up (417) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\grtcement\jump_up (418) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\snow\jump_up (419) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\grating\jump_up (421) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\cleancement\jump_up (422) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\jump\genericjump (423) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\cyborg\marble\jump_up (424) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\dirt\jump_up (1082) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\gravel\jump_up (1083) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\snow\jump_up (1085) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\grating\jump_up (1087) | 3 | 3 | 5.6 |
| projectile impact | sound\sfx\impulse\footsteps\elite\jump\genericjump (1089) | 3 | 3 | 5.6 |
| particle impacts | sound\sfx\impulse\shellcasings\shotgun_shell_dirt (1960) | 3 | 2 | 5.5 |
| projectile impact | sound\sfx\impulse\impacts\fleshhit (757) | 3 | 3 | 5.2 |
| projectile impact | sound\sfx\impulse\impacts\dirthits (1679) | 3 | 2 | 5.0 |
| projectile impact | sound\sfx\weapons\needler\granite (2398) | 3 | 1 | 5.0 |
| object impacts | sound\sfx\impulse\melee\melee_metal (2918) | 3 | 1 | 4.7 |
| projectile impact | sound\sfx\impulse\impacts\plasrif_projectile (954) | 3 | 1 | 4.6 |
| particle impacts | sound\sfx\impulse\impacts\metal_chips (104) | 3 | 2 | 3.4 |
| object impacts | sound\sfx\impulse\melee\melee_concrete (2914) | 3 | 2 | 3.3 |
| object impacts | sound\sfx\impulse\melee\melee_wood (2916) | 3 | 1 | 2.2 |

