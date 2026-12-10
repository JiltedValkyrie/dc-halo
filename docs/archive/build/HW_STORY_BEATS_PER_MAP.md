# Story beats per map, what a tester must SEE (Scholar, 2026-12-02)

For docs/archive/build/HW_TEST_MATRIX.md section 2. Eyes and ears only, no serial log. Lengths from docs/cutscenes/<map>_*.md (compiled ticks), skip flags from the same files. Source for scene list: docs/archive/campaign/CUTSCENE_CENSUS.md, GAMEPLAY_CUTSCENES.md, PLAYBACK_CHECKLIST_<map>.md. Nothing here was booted. Voice lines per scene: docs/archive/campaign/CINEMATIC_AUDIT_<map>.md. Where I have no sourced beat I say "not sourced" and leave it out.

Canon bug (all maps): a scene that never starts, never ends, freezes, plays silent, leaves the player with no input or no HUD after it, or lets a "not skippable" scene be skipped. A "skippable (START)" scene that START does not skip is a bug too.

## a10 The Pillar of Autumn
1. Opening movie x10, 3:43, START skips. Bridge, hangar, Keyes, cryo. [CUTSCENE_CENSUS rank 1]
2. Cryo exit, about 30 s, in level, no skip. Chief stands up and leaves the pod. Title "training" on the letterbox. [census rank 3, GAMEPLAY_CUTSCENES]
3. Shield tutorial: HUD shield blinks, small damage. [tutorial_hud_shield]
4. Title "bridge", then movie x20, 2:25, START skips. Keyes, the explosion, final words, Cortana chip into the Chief. [census rank 4]
5. Handover, 6 s, no skip. Keyes gives the pistol. [x20_handover]
6. Fight through the ship. Title "escape". [title_escape]
7. Movie x30, 1:23, START skips. Lifepod launch. Then level ends. [census rank 5]
Bug: Chief without pistol after step 5; no letterbox on title cards.

## a30 Halo
1. In-level opening, about 23 s, A skips. Pod falls, Chief first person. [census rank 2]
2. Warthog / marine rescue beats: not sourced beyond mission scripts.
3. Mid level: bridge scene, 23.5 s, NO skip. Chief with the holo map, torpedo bridge slides. [a30_bridge, census rank 7]
4. Ending, ONE of three (cliff 20 s, rubble 14 s, river 25 s), A skips. Pelican extraction, then game won. [census rank 6]
Bug: all three endings never differ; ending skip does not go to the next map.

## a50 The Truth and Reconciliation
Full ordered list already exists: docs/archive/campaign/PLAYBACK_CHECKLIST_a50.md. Cutscenes:
1. Energy lift, 14 s, START skips. 2. Rescue, 1:45, START skips (control room). 3. Extraction, 40 s, START skips (hangar).
Bug: game_lost screen shows stale last camera pose (GAMEPLAY_CUTSCENES gap 1).

## b30 The Silent Cartographer
Full ordered list: PLAYBACK_CHECKLIST_b30.md (13+ beats). Cutscenes: insertion (in level, no skip), ledge 19.5 s NO skip, map 13.8 s START skips, extraction exit 50.6 s START skips. Known loss: F142 voices may be missing.
Bug: Warthog not delivered on the beach; door in shaft A never unlocks after shaft B switch.

## b40 Assault on the Control Room
Full list: PLAYBACK_CHECKLIST_b40.md. Cutscenes: insertion A 19 s NO skip, extraction 2:01 START skips.

## c10 343 Guilty Spark
Full list: PLAYBACK_CHECKLIST_c10.md. Cutscenes: x50 5:16 START skips, extraction 33.6 s START skips.

## c20 (disc 2)
Insertion 35.6 s START skips; extraction 1:04 NO skip. Other beats: not sourced here, see CINEMATIC_AUDIT_c20.md.

## c40 (disc 2)
Insertion 3:51 START skips (longest opening of the game after c10 x50); extraction 39.5 s START skips. Other beats: CINEMATIC_AUDIT_c40.md.

## d20 (disc 2)
Insertion 49.5 s START skips. Then lift 7.5 s, fall 6 s, captain 42.8 s, outro 14.8 s, all NO skip. Play order of lift / fall / captain: census file order, not verified against the script; check CINEMATIC_AUDIT_d20.md.

## d40 (disc 2)
Insertion 1:14 START skips. Bridge (x70_bridge) 2:06 START skips. Finale x70 2:46.7 NO skip; Legendary plays a different version (2:47.2, 63 cameras vs 59). Lose scene 11.5 s NO skip on death at the end. Then the credits roll (docs/cutscenes/credits.md).
Bug: Legendary shows the normal finale; credits do not follow the finale.

## Release-note facts (sourced only)
- All ten maps compile as campaign maps; chain a10 -> a30 -> a50 -> b30 -> b40 (MAPS.md). Not booted claims stay out of the notes.
- Everything else needs hardware boot: leave out.
