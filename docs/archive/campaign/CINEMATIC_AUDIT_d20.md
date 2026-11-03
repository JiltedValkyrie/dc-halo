# d20 Keyes: cinematic + triggered sequence audit (Scholar, 2026-11-01)

Read only, no boot. Lore: [Halopedia Keyes](https://www.halopedia.org/Keyes_(level)). Port: docs/cutscenes/d20_{insertion,fall,lift,captain,outro}.md, assets_build/d20/campaign/runtime_audit.json (skipped NONE, 2 dropship squad rows, F34 D20_PLANE_CHAINS), DIALOGUE_CENSUS (d20 disc 2, NO voice stream, 36 lines).

| Scene | Lore | Port | Verdict |
| --- | --- | --- | --- |
| cutscene_insertion (SKIPPABLE: `mission` wraps `cinematic_intro` in cinematic_skip_start, 2026-11-02) | teleport in upside down, Cortana: Covenant abandon Halo, Keyes transponder | 72 rows, 17 cams, 3 voice staged; MISSING object_pvs_set_object (no visual) | OK |
| cutscene_fall | pushed into coolant hole | 30 rows, 4 cams | OK |
| cutscene_lift | grav lift ride back in | 25 rows, 3 cams; 8 MISSING = screen filters (b1) | OK minus filters |
| cutscene_captain | Proto-Gravemind with Keyes face, "no human life signs", implants, "I have the code" | 60 rows, 12 cams, 4 voice staged | OK |
| cinematic_outro (Banshee escape) | Chief takes Banshee, Shade fire, fade | 14 rows, 2 cams; 4 MISSING = banshee seat VM ops (campaign VM side: ending_banshee1 load) | OK (boot: player in Banshee) |

Triggered: Keyes COM in pain + Cortana nav (enc4_x_dialogue threads) STAGED (corrected 11-01). Spirit deliveries (enc5_7_dropship_delivery, 2 squads) simulated per F34 (audit limitation text "c_dropship not simulated" STALE). Escort Banshees (banshee_safety_net gate F8 DONE), Shade turret, spawners ai_spawn_actor 19 compiled. Wraith/Ghost aboard static (lore: not drivable) OK.

## MISSING ranked
1. (corrected) 36 lines staged; boot HEAR check.
2. Lift cutscene screen filters (b1).
