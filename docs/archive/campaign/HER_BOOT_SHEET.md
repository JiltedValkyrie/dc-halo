# hardware BOOT SHEET (one page, 2026-11-01, Scholar from all audits + Parity)

Save serial every map: `LOADRAM`, `HEAP after load`, `VRAM LEDGER`, `Texture upload failed`, `SFX block ... NOT loaded`, `UPFAIL`, `Campaign failure:`, `Actor model unavailable:`, `Vehicle: no baked path`, `DEATH`, `ai_spawn_actor ... no unit made`, `RAM STEP`. Checklists with every beat: docs/archive/campaign/PLAYBACK_CHECKLIST_<map>.md (a50 b30 b40 c10).

## a10 / a30 (baseline, booted before)
- Only regression check: load count, frame rate at x10 bridge, visor colour (F75), a10d -> a10e load (F79).

## a50 Truth and Reconciliation (never finished by you: top priority)
1. Area 5: Spirit lands + unloads, Hunters pair appear with music, Echo 419 reins only if squad dead.
2. Lift cutscene -> gravity room: BSP switch no "no contiguous block" (F39), tint missing is known.
3. Hangar: Spirit HANGS in bay (hover), second one takes off; door hack Hunters; Pelican reins.
4. Brig: shields, rescue cutscene 1:46 with 14 lines + 2 titles; Keyes follows after; kill Keyes once on purpose = dead cam orbits him 4 s then LOST (F32).
5. Extraction cutscene: Hunters rammed, fade, b30 loads. NAV on Shade Grunt (F102b), 4 nearest marines lit at night (F157), zoom drops area 5 (F102a): see rebake section. Known gap: AI chatter silent.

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
2. Banshee required: pad Banshee flyable, Wraith, Shades. Pulse generator beam: shield drops, health stays (F31 CODED, see rebake section).
3. Cortana plan lines audible; 3 generators -> extraction scene.

## d20 Keyes
1. Insertion upside down; coolant fall scene; grav lift scene (filters known).
2. Spirit spec-ops drops (2); Keyes COM lines audible; captain cutscene; Banshee escape outro: player in Banshee.

## d40 Maw
1. Insertion crash scene; bridge scene 2:06 (display shatter MISSING known).
2. Reactors x4 alarms; Zuka; timer starts (6 / 5 min Legendary).
3. Warthog run: Pelican NOT visible (skipped, F151), Banshees fly, Foehammer "I'm hit" plays, timer resumes, run continues to Longsword. Confirm no stall at platform.
4. x70 scene / Legendary scene; credits.

## This rebake: check per fix (not booted, numbers predicted)
Bad sign = send serial + map + rough place.

Every map
- Menu + HUD text: looks same as before. Bad: missing, noisy, shifted letters (F-HEAP-DIET, 4-bit fonts).
- Map music: centred, both speakers. Bad: left only, silent (F-DISCPROFILE, map_mono).

a30, b30
- `HEAP after load`: a30 about 2400 KB, b30 about 2118 KB. Gate 2048 KB. Bad: below 2048, `UPFAIL` above 0.
- Elites, Grunts, Jackals move, fire, melee, die, board as before. Bad: T-pose, frozen unit, `Actor model unavailable:`. b30 sword Elite (Zealot, shaft B) no dive / evade / surprise: same as today, not bug (F-DIET-B30-CLIPS).
- Kill needler holder, pick up: first-person needler shows (F-PARITY-DIET-NEEDLER).

a30, a50, b30, b40, c10, c40 (a10 not changed)
- Conversation: lines play while fight + script go on, next trigger not wait for line end. Bad: two voices same line, line cut short, stall after conversation, script stuck (F-CONV-TRACKS).
- Save mid-conversation, load: map keeps going. Script may restart line, small. Bad: conversation never finishes, mission stuck.
- a50, b40 save keep fewer units (a50 105, b40 154; was 119, 175). Reload near big fight: bad = many enemies gone.

a50
- Area 5 enter (under the Truth and Reconciliation, grav lift): sniper zoom drops by itself, zoom-out sound (F102a).
- gun_runner NAV marker: on Shade Grunt (area 2), follows him. He die = marker holds last spot, DEPARTURE (F102b).
- Night: up to 4 nearest marines lit, video OBJECT LIGHTING LIGHTS+ only. Light at chest, no gel, no flare: DEPARTURE. Bad: frame drop there (about 0.6 ms ESTIMATE), heap change (F157).

c40
- Pulse generator: shield drops, health NOT, however big the hit. Bad: pulse kills through health, or nothing happens (F31).
- Sentinels from e65_a, e66_a arrive. Bad: `ai_spawn_actor ... no unit made` (F-PARITY-C40-SPAWN).

d40
- Engine room pistons ("oven", after reactors): damage through shield then body at reduced rate, not instant kill. Fade near end straight line, DEPARTURE (F31).

Still known, no report: AI chatter silent, screen filters, F142 b30 `SFX block ambl1 NOT loaded`, d40 Echo 419 not visible.

## Known-everywhere, not bugs: weapon cards in cutscenes, no AI in baked scenes, AI vox chatter silent, screen filters (b1).
