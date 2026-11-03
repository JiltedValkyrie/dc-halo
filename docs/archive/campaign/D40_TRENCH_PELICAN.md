# d40 Echo 419 fly-in + shoot-down: what OpenCE shows, for Senior's sizing (Scholar, 2026-11-01)

Data: assets_build/d40/campaign/scripts.json (trench_scene, trench_attack_pelican, trench_attack_banshee_1/2, trench_scene_continue, trench_jeep_test, timer_begin), inventory.json objects, runtime_audit skipped. Lore: [Halopedia The Maw](https://www.halopedia.org/The_Maw) trivia. No boot.

## Sequence (OpenCE, ticks at 30/s)

| t | thread | what | port now |
| ---: | --- | --- | --- |
| 0 | trench_scene | ai_magically_see_players x2; wake trench_pelican_thread | - |
| 0 | trench_attack_pelican | object_create v_trench_pelican (vehicle type 8 = Pelican, object name 272), object_teleport to its flag, recording_play [recording 0x110] = Pelican flies the trench toward the player's platform | SKIPPED x3: recording_play, recording_time, object_teleport (Pelican not simulated on d40) |
| 60 (2 s) | trench_scene | wake trench_banshee1_thread + trench_banshee2_thread | compiled |
| 60 | trench_attack_banshee_1/2 | object_create v_trench_banshee_1/2 (273/274), teleport, recording_play [0x111 / 0x112] approach flight; after (recording_time - 450 ticks) ai_place trench_banshee_pilots/pilot1, vehicle_load_magic, ai_vehicle_encounter (Banshee 1 becomes AI, strafes; 2 recording only) | compiled (F34 "trench Banshees baked, verify") |
| 130 (4.3 s) | trench_scene | sound_impulse d40_400_cortana 7.8 s "Echo 419, we're at the ..." | compiled, voice staged |
| 295 (9.8 s) | trench_attack_pelican | effect_new (Pelican hit, flame) | runs even without Pelican? effect at object = nothing to attach: check |
| 325 | | sound_impulse d40_411_pilot 9.5 s Foehammer "I'm hit! ... going down" | compiled |
| 340..421 | | sound_impulse_stop (if), sleep 81, effect_new (second hit) | - |
| 560 | | effect_new (third), sleep 20, stop | - |
| 580 + (recording_time - 15) | | Pelican reaches crash point: sound burn_pel_out 5.1 s AT the Pelican object, sleep 15, object_destroy | recording_time skipped -> 0: sleep clamps to 0, burn sound centred, destroy no-op |
| after | trench_scene_continue (woken by kill_trench_scene / allow_continue) | sound_looping_stop bed, start new bed, d40_440_cortana 14.8 s "new route, Longsword bay 7", sleep 180, timer resumes (pause_hud_timer false, show), save, nav flag | compiled |

Recording lengths: not in scripts.json (recording_time of 0x110/0x111/0x112 = tag data; Senior read from vehpaths bake if the d40 chain exists, else from the scenario recorded animation block). Lore: Pelican "shot down by two Banshees ... crashes into hull"; Banshees have open cockpits and do not really destroy it: the kill is scripted effects + object_destroy, not damage. Approx whole beat 20-25 s.

## Gating
- Timer: timer_begin shows the HUD timer and wakes trench_jeep_test; trench_scene pauses it ($trench_jeep_test_paused) while Foehammer approaches and trench_scene_continue resumes it after 440 + 180 ticks. Lore matches ("freezes while John waits for Rawley").
- Nothing waits on the Pelican object or its recording_time except the two sleeps inside trench_attack_pelican. With the three ops skipped the thread still runs its sleeps, effects and voices, so trench_scene_continue fires and the level is finishable (HYPOTHESIS: boot to confirm no stall at the platform; playthrough sim ran d40 earlier sessions, see F-CAMPAIGN-BEAT).
- Not skippable: in-level, player keeps control (Warthog on platform).
- Legendary: timer 5 min vs 6 (timer_begin game_difficulty_get branch 310/320 cortana).

## What the player loses today
SEE: no Pelican in the trench; two Banshees fly in and fire at nothing; three hit effects at a missing object (likely nothing drawn); no crash fireball into the hull. HEAR: Cortana 400, Foehammer 411 "I'm hit", burn_pel_out (centred, not positioned), Cortana 440 all play. Story is readable by ear, broken by eye.

## Options for Senior (cost his)
A. Full Pelican sim on d40: vehicle type Pelican + the trench chain in vehpaths (same path as b30/a50 chains, recorded_paths D40 chain for recording 0x110; models/anims of the Pelican in d40 RAM: d40 already loads Banshee + Warthog; Pelican model ~300 KB class, check VRAM ledger on d40_b).
B. Stand-in: kinematic Pelican impostor/far mesh on the baked path, no seats, effects attached, destroyed at end (cheapest visible fix; path still needs the recording bake).
C. Leave skipped (today). Cheapest, story by ear only.
Scholar vote: B if A does not fit; the shoot-down is the emotional beat of the Warthog run.
