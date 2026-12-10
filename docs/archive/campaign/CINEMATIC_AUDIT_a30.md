# a30 Halo: cinematic + triggered sequence audit, light pass + start-sequence trace (Scholar, 2026-11-01)

Port: docs/cutscenes/a30_bridge.md, a30_in_level_audio.md (57 CONFIRMED, 6 HYPOTHESIS, 2 MISSING), assets_build/a30/campaign/{runtime_audit,scripts,inventory}.json. b21/b22 boots: start dropship + Banshees sometimes missing, "seems random".

| Scene | Lore | Port | Verdict |
| --- | --- | --- | --- |
| cutscene_intro (in-level, real) | pod crash, Chief wakes, pilot dead, Cortana "we have to move" | camera intro_1..3, fades, 2 loops, 2 voice, pods; skipped: pilot_intro attach + 3 custom_animation + detach (flying pilot not drawn) | OK; pilot body in pod not animated = DEPARTURE known |
| mission_a30 hold | letterbox, input off ~5 s, intro conv | real (F32 gun gate fixed) | OK |
| cutscene_bridge (energy bridge, baked) | Cortana activates light bridge | 26 rows, 7 cams; F122 span absent in b14 PARTLY | boot |
| extraction x3 (cliff / rubble / river, in-level) | Pelican lands, marines board, Foehammer | real (P-C2 chains); in_level_audio 2 MISSING = ? (see table) | OK (booted) |
| title | "Halo" | compiled | OK |

## Start sequence: dropship + Banshees (the "random" one)

Script chain (scripts.json, mission_lz; waits are `sleep_until A OR B`):
1. mission_a30: after intro, waits player LEAVES lz_lifeboat volume, then wakes mission_lz.
2. mission_lz: wait (player in plant_trigger OR lz_bridge), timeout $delay_dawdle.
3. wait (conv intro_1 status > 4 = finished OR player in lz_bridge). Then ai_conversation lz_prompt_1 (Cortana 050/060); wait (finished OR lz_bridge).
4. wait (plant_trigger OR lz_bridge), NO timeout (Parity 11-01); if in plant_trigger: conv flavor_plant (130), wait finished OR lz_bridge.
5. **wake mission_lz_dropship**: object_create lz_cship, unit_close, place lz_search/cship_toon (9 Covenant) braindead, vehicle_load_magic, teleport to flag, recording_play_and_hover [recording 0]; sleep (recording_time - 750 ticks = 25 s before landing); conv lz_cship_enter (Cortana 090 "Covenant dropship inbound"); wait conv > 4; sleep recording_time; conv lz_cship_safe / lz_cship_danger by volume (lz_bridge / lz_landing); unload (begin_random 8 children in order); vehicle_hover; recording_play_and_hover (leave); $mark_lz_dropship set only after ai_living_count lz_search = 0 (the 9 dropped Covenant dead), end of mission_lz_dropship (Parity 11-01), NOT at recording end.
6. mission_lz waits ($mark_lz_dropship OR player in lz_ledge_safe).
7. **wake mission_lz_banshee**: object_create 2 Banshees (not enterable), place lz_banshee/pilot_1/2, load, teleport, command lists lz_banshee_1/2 (patrol); sleep 90; ai_magically_see_players; wait (ai_strength lz_banshee < 0.6 OR player in pass_mouth) timeout $delay_fail; sleep 90; command list lz_banshee_3 (leave); sets $mark_lz_banshee.
8. mission_lz waits ($mark_lz_banshee OR lz_ledge), migrates, waits lz_pass, places pass_grunt/elite.

So in OpenCE: Banshees appear ONLY after the dropship sequence ENDS = its 9 Covenant killed (or player reaches lz_ledge_safe); the dropship appears only after the Cortana intro conversations finish (or player enters lz_bridge). A player who runs straight to the structure skips both by volume (lz_bridge, lz_ledge_safe) in OpenCE too: the sequence is route dependent by design. That alone can read as "random".

Port hypotheses for MISSING (Parity to check, asked):
- H1 conversation status: REFUTED static (Parity 11-01: status advances by timer at ack, campaign.c:975, no link to the stream). Parity found instead: inline ai_conversation BLOCKS its thread (sent Lead; fix may shift beat timings here).
- H2 object_create refused: REFUTED by serial logs b12-b17 (Banshee + c_dropship models load every a30 start, no refusal rows, UPFAIL 0; b12 only dropship texture upload failed = white ship, gone by b14).
- H3 begin_random "in order" adaptation: harmless to visibility.
- H4 recording 0 length: dropship hovers 25 s before Cortana line; if she left the LZ fast it happens behind her: not a bug.
Ask her: did she cross the bridge (lz_bridge) or go along the ledge; how long after the pod did she look back.

## MISSING ranked
1. Start dropship + Banshees not seen (hardware boots): route-dependent by OpenCE design (confirmed Parity); H1 + H2 refuted; open: inline ai_conversation blocking thread (Parity -> Lead). Boot: cross lz_bridge, kill the 9 dropped Covenant, then look for Banshees.
2. pilot_intro not drawn / animated in the intro pod (skipped x6): DEPARTURE, cosmetic, players see empty pilot seat for 2 s. PARK unless cheap.
3. cutscene_bridge span (F122 PARTLY).
4. AI vox refused on a30a (F113 v_grunt / v_jackal 168 KB): Grunts silent on first contact. Diagnostic coded F114.
