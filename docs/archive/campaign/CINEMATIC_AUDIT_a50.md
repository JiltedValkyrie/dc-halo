# a50 Truth and Reconciliation: cinematic + triggered sequence audit (Scholar, 2026-11-01)

Read only. Lore source vs OpenCE compile. OpenCE data wins on conflict. No boot: everything below is data audit, not seen in game.

Lore sources: [Halo Story transcript](https://halostory.bungie.org/level_transcripts/lv03_truth.html), [Halopedia level page](https://www.halopedia.org/The_Truth_and_Reconciliation), [Halopedia walkthrough](https://www.halopedia.org/CE:The_Truth_and_Reconciliation/Walkthrough), [Suspended dropships](https://www.halopedia.org/Suspended_dropships).
Port sources: docs/cutscenes/a50_energy_lift.md, a50_rescue.md, a50_extraction.md (compiled from OpenCE scenario), assets_build/a50/campaign/runtime_audit.json, events.json, scripts.json, assets_build/a50/audio/audio_manifest.json, docs/archive/campaign/GAMEPLAY_CUTSCENES.md, F102_F103_notes.md.

## Cutscenes (baked)

| Scene | Lore beats | Port | Verdict | Conf |
| --- | --- | --- | --- | --- |
| cutscene_insertion (in-level, real) | Pelican night drop, title, Cortana "Keyes held aboard", marine/Sgt lift banter | compiles as written; dialog_insertion 4 voice lines; title + shake; projectiles purge (gap 2 CODED F32) | OK | high |
| cutscene_energy_lift | Chief + 6 marines ride lift up, title "gravity_lift", marine "Whoa!"/"Yeeehaw!" | 75 rows, 10 cam keys, 6 lift_marine seats, title, fades, lift music + foley loops. NO voice row in scene; lift voices not in a50 voice manifest (only a50_lift_foley / a50_lift_music) | WRONG? "Whoa/Yeehaw" are AI vox (marine exclaim), not scripted dialog, per OpenCE table (no sound_impulse). Lore says audible. Treat as ai vox gap (F ai_dialogue_triggers silent) | med |
| cutscene_rescue | Keyes freed, "Stow it Corporal", cells open "Wow!", Halo briefing, Cortana intercept, "You have the point", titles shut_up / sir | 152 rows, 24 cam keys, 14 voice rows (prison_020..140 keyes/cortana/marines x3), both titles, music + foley, door class muted. Departures: weapon in hand = impostor card (user ruling), PVS, HUD | OK | high |
| cutscene_extraction | "dropship is loose", Keyes flies, "Captain! Hunters!", "Hang on!" ram, "Nice one sir", "Time for payback" | 61 rows, 14 cam keys, 8 voice rows (extract_010..080 incl aussie marine), 2 hunters recorded, ram shot hunter_smash. Departures: ai_kill = clip, no AI | OK | high |
| game_lost (Keyes dies) | dead cam orbit Keyes | camera_set_dead CODED F32 (deadcam.c), rebaked, not booted | CODED | med |

## Triggered in-game sequences (compiled threads vs lore)

| # | Beat (lore) | Port thread / state | Verdict | Who |
| --- | --- | --- | --- | --- |
| 1 | Cortana NAV marks Grunt running to Shade (area 2) | ini_gun_runner compiled; activate_team_nav_point_object over ai_actors SKIPPED (F102b PARKED, 0 RAM design) | MISSING, player-visible | Senior (F102b) |
| 2 | Marine flashlights on at night (insertion squad, area4 reins, area5 pelican squad) | units_set_desired_flashlight_state x4 SKIPPED (F31 "left on purpose") | WRONG cosmetic: night level, marines dark. Scholar asks reopen: lore + OpenCE both light them. Cost ask Senior | Lead ruling |
| 3 | Sniper zoom dropped entering area 5 | players_unzoom_all SKIPPED (F102a PARKED, ~6 lines) | MISSING minor | Senior |
| 4 | Grunts man Shade turrets, Legendary variants | ini_enter_turret_area2..5_norm/_leg compiled; turret enter/aim/fire coded (tracker 412) boot only | OK (boot) | Parity boot |
| 5 | Spirit dropships area4 + area5 land Elites/Grunts/Jackals | dropship_squads 5 rows, vehicle_load_magic + unload (P-C3), truth_left_flag | OK | - |
| 6 | Echo 419 reinforcement Pelican when marines <1 (area5, hangar) | ini_area5_pelican, ini_hangar_pelican_a, pelican_hangar_a compiled, dialog_area5_guns | OK (boot) | Parity |
| 7 | Covenant descend lift, Hunters pair at lift + music cue | ini_gravity_wave, enc_area5_hunters, music_a50_04 | OK | - |
| 8 | Gravity room: stealth Elite, Hunters-vs-Jackals branch, marines revive, purple tint | enc_grav_stealth_ini, enc_grav_hunters, gravity_marines_revive; mission_gravity_room screen_effect = DC departure (GAMEPLAY_CUTSCENES gap 6) | OK, tint departure | - |
| 9 | Hangar: Spirits hovering in bay (lore "suspended dropships"), one takes off | ini_hover_hangar_dropships events show ONLY `(sleep 1)`; object_create + vehicle_hover not in skipped list nor approximations (only ai_braindead). hangar_dropship_a/_b recordings exist | OK at compile (Parity 11-01: a50.dccp track = object_create hangar_dropship_a, vehicle_hover, sleep, end; events.json is raw candidate list, never compiled output). Boot check: Spirit hangs in hangar | Parity boot |
| 10 | Cortana hacks door, Hunters attack hangar | enc_hangar_hunters, ini_hangar_hall_open, dialog | OK | - |
| 11 | Bridge: Zealot, Parker squad holds; on return stealth Elites killed them | enc_control_in_room, enc_control_return(_reins) | OK | - |
| 12 | Brig: cells, traitor if marines/Keyes shot under shields | traitor_bitch gate DONE F8, F19 | OK | - |
| 13 | Marine AI combat chatter ("No Covenant! Ya had to open your mouth") | ai_dialogue_triggers silent all maps (tracker 2.5), conversations variant 1 only (tracker 388, a50 19/122) | WRONG, cross-map, known | Senior (M5) |
| 14 | Door sounds muted in cutscene | sound_class_set_gain rows CONFIRMED in a50 tables; tracker 390 "not wired a50 5" looks stale | OK? re-check tracker line | Lead doc |
| 15 | Flood blood decal corridor, dead marine corpses | cosmetic scenery; not checked | skip | - |

## Ranked MISSING by player impact
1. #13 marine chatter silent (every level).
2. #2 marine flashlights off at night.
3. #1 Shade Grunt NAV marker.
4. #3 unzoom area 5.

Confirmed = compiled from OpenCE scenario (cinematic tables). Hypothesis = lift voices. Adaptation = impostor weapon cards, no AI in baked scene, tint skipped.
