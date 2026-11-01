# HER BOOT SHEET (one page, 2026-11-01, Scholar from all audits + Parity)

Save serial every map: `LOADRAM`, `HEAP after load`, `VRAM LEDGER`, `Texture upload failed`, `SFX block ... NOT loaded`, `UPFAIL`, `Campaign failure:`, `Actor model unavailable:`, `Vehicle: no baked path`, `DEATH`, `ai_spawn_actor ... no unit made`, `RAM STEP`. Checklists with every beat: docs/archive/campaign/PLAYBACK_CHECKLIST_<map>.md (a50 b30 b40 c10).

## a10 / a30 (baseline, booted before)
- Only regression check: load count, frame rate at x10 bridge, visor colour (F75), a10d -> a10e load (F79).

## a50 Truth and Reconciliation (never finished by you: top priority)
1. Area 5: Spirit lands + unloads, Hunters pair appear with music, Echo 419 reins only if squad dead.
2. Lift cutscene -> gravity room: BSP switch no "no contiguous block" (F39), tint missing is known.
3. Hangar: Spirit HANGS in bay (hover), second one takes off; door hack Hunters; Pelican reins.
4. Brig: shields, rescue cutscene 1:46 with 14 lines + 2 titles; Keyes follows after; kill Keyes once on purpose = dead cam orbits him 4 s then LOST (F32).
5. Extraction cutscene: Hunters rammed, fade, b30 loads. Known gaps: no NAV on Shade Grunt, marines dark (flashlights GO, Senior), zoom not dropped area 5, AI chatter silent.

## b30 Silent Cartographer
1. Load: `SFX block ambl1 NOT loaded` = F142 interior hum gone (parked). Story lines unaffected (streamed).
2. Beach: Warthog drop by Echo 419 (chain), 2 marines board; Spirit flyovers x3.
3. Door slam by Elite + Keyes radio; substation switch -> BSP switch; Bravo 022 wreck + 23 smolders.
4. Ledge cutscene (rock anim F36), map cutscene (holo), descent Waller lines, return stealth Elites.
5. Extraction: Pelican dives into shaft. No Banshee / Ghost expected (OpenCE has none).

## b40 Assault on the Control Room
1. Insertion scene Grunt + Pelican rise; Chief present on platform (F39 Chief missing b30/b40).
2. First bridge: Pelican flyover, Legendary Banshee; canyon Wraith mortars, Ghosts, Shades.
3. Zulu Pelican drops Warthog; Scorpion ride; Spirit drops x5; crevasse Hunters.
4. c bridge Banshee takeoff; Ghost pilots; pyramid.
5. Control room cutscene 2:01, 21 lines, tint (F56); WIN -> c10.

## c10 343 Guilty Spark
1. Insertion voice (Foehammer 12 h) + V933 distress loop audible (disc 2 dialog HEAR check).
2. Crazy marine shoots + rambles; helmet -> x50 scene 5:16 (night-vision filter missing: known).
3. Flood release + lift collapse; Dubbo "Thank God"; `no unit made` rows?
4. Surface: Sentinels, Foehammer "tower"; Spark cutscene teleport; WIN -> c20.

## c20 Library
1. Spark lines per floor audible (33, HEAR check); spawner waves fill (watch `no unit made` cap).
2. Doors / lifts gate right; Index cutscene; WIN.

## c40 Two Betrayals
1. Index room cutscene 3:52 look (F60) + 45 lines; filters missing known.
2. Banshee required: pad Banshee flyable, Wraith, Shades. Generator beam: shield drain MISSING (c40 EMP, ruling pending).
3. Cortana plan lines audible; 3 generators -> extraction scene.

## d20 Keyes
1. Insertion upside down; coolant fall scene; grav lift scene (filters known).
2. Spirit spec-ops drops (2); Keyes COM lines audible; captain cutscene; Banshee escape outro: player in Banshee.

## d40 Maw
1. Insertion crash scene; bridge scene 2:06 (display shatter MISSING known).
2. Reactors x4 alarms; Zuka; timer starts (6 / 5 min Legendary).
3. Warthog run: Pelican NOT visible (skipped, F151), Banshees fly, Foehammer "I'm hit" plays, timer resumes, run continues to Longsword. Confirm no stall at platform.
4. x70 scene / Legendary scene; credits.

## Known-everywhere, not bugs: weapon cards in cutscenes, no AI in baked scenes, AI vox chatter silent, screen filters (b1).
