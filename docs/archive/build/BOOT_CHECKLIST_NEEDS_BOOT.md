# Boot checklist: open needs-boot issues #282-#313

Written by Parity, 2026-11-13, from the open `needs-boot` issues. One line per issue: map, what to look at, preset, pass condition. Grouped by map so one boot covers many. "As shipped" = the preset the build starts with. Her answers for #284, #288, #293 and #297 are in (Lead, 2026-11-13); #293 is closed as designed and not on this boot.

## Launcher and build (no game boot, fresh-clone check)

- #309 | launcher campaign bake | Build a fresh setup past P0 BSP | as shipped | nine maps pass P0 with no `ModuleNotFoundError: pymeshlab`
- #310 | launcher Build, existing maps | Build log: chunk-vis step | as shipped | the build reuses the six existing .vis files and does not rebake them
- #313 | launcher Build, fresh clone | Build through the multiplayer / directory step | as shipped | no manual `git fetch` of the OpenCE pin; step completes

## Menu and settings (any map, title and pause)

- #282 | any map, VIDEO > OBJECTS | LIGHTS row on BALANCED+ | BALANCED+ | LIGHTS reads MAX on the BALANCED+ row
- #283 | any map, first start of the new build | old settings file from an earlier build | as shipped | old values ignored, new defaults shown
- #291 | any map, right stick on foot | pitch vs yaw turn rate at default | as shipped | pitch and yaw rates match the OpenCE default; if not, note which is slower
- #292 | any map, combat | reload press with the flashlight bound to the same button | as shipped | a tap reloads on every try; it no longer toggles the light instead
- #295 | any map, flashlight | new save, beam look | as shipped | SPOT C is the default beam
- #303 | any map, DEBUG > RENDER | sh4der rows listed | as shipped | every new row is OFF at start; the release picture is unchanged
- #305 | pause menu, any map | OBJECTIVE text | as shipped | the text wraps inside the left panel; none runs off the edge
- #301 | PARITYTEST image, serial log | log size after the gate-rows cut | as shipped | the log is about 1.4 MB (was 4.83 MB) and still has the LOADRAM, HEAP after load and VRAM LEDGER lines

## Any map (campaign)

- #284 | b40, Warthog (campaign) | exit the Warthog | as shipped | she gets out on foot and can move
- #294 | any cutscene | Lights setting while a cutscene plays | as shipped | during a cutscene the lights look like SIMPLE; back in play they return to your menu setting
- #300 | any map with two BSP chunks | flashlight on, cross a chunk change | as shipped | flashlight stays on after the change
- #298 | any map with a Banshee; compare d40 intro | Banshee wing-tip contrails | as shipped | Banshee wing tips leave trails in normal play, as they do in the d40 intro

## a30 (start)

- #296 | a30 start, and every map except a10 | sky dome from the start view | as shipped | the sky no longer bends or stretches; the floor / sea band at the bottom of the dome is there
- #297 | a30 start, the Banshees | shoot one down | as shipped | it crashes (breaks up or falls); it does not fly away
- #302 | a30 start | grass tuft ring | as shipped | ring out to 8 wu with the new tuft texture (later build; not in this pair)

## c40

- #285 | c40, the driveable Banshee pair (side by side) | board and look at the hull | as shipped | neither hull sits in the floor
- #286 | c40, fly a Banshee through a zone change | Banshee after the zone change | as shipped | Banshee stays; it does not fade out after about 1 s

## d20

- #288 | d20 captain scene, on the b5 PARITYTEST image with serial log | Flood Keyes and Chief in the captain scene | PARITYTEST b5 image, as shipped | Flood Keyes is visible; the Chief does not pop out in the wide shot; in the close-up the Chief reaches Keyes and Keyes is visible; keep the serial log
- #289 | d20 hangar, load | load d20_hangar | as shipped | level loads; no `COULD NOT LOAD LEVEL` line; no `LOAD SHORT` in the serial log
- #287 | d20 Flood cave, debug overlay on | Tris and CPU at the Flood cave | as shipped | write down Tris and CPU; it passes if Tris is under 6,000 (no fix yet: this is a measurement)
- #304 | d20, just after the first two Elites | frame cost with off-screen models | as shipped | write down CPU ms before and after the two Elites drop in; the fix is chosen from these numbers

## Added 2026-11-14 (Junior): needs-boot issues the list above did not carry

Pass conditions come from the Boot cell of each issue's FEATURE_GAPS row. #340 (b7 rainbow weapon colours) is OPEN with no fix: its line is a repro, not a pass.

- #340 | b7 or later PARITYTEST image, a level with the assault rifle | Effects on, toggle BLOOM, GODRAYS, SH4FTS, GRAIN, VIGNETTE one at a time, also in pause | PARITYTEST | note which toggle makes the weapon colours flicker; with that one off they stay steady (no fix yet)
- #339 | b8 with DIRECTORY_CONFIG_FILE set, ONLINE SETUP with a VMU in A1 | open ONLINE SETUP | as shipped | the row and its note show; without the file, "This disc cannot go online. LOCAL (LAN) still works." stays until you press a button
- #328 | d20 Keyes cutscenes x10, x20 | the Flood captain, normal and punched head | as shipped | the 1,294-triangle captain reads right; Gouache judges a shot
- #279 | a30 from the start, no scene first | holo panels in the cave | as shipped | the panels animate with no stripes; the serial log shows "HOLO FLIP type 0: 4 frames" right after "VRAM LEDGER: end of load", and no "Texture upload failed" (#280 same boot)
- #270 | a10 bridge, x10 bridge, d40 bridge | holo column foot, alert lamps, rail strip | as shipped | the holo column is blue at its base; the alert lamps still sweep; in x10 the rail light strip is teal (Gouache judges)
- #261 | win a level with an achievement left (a10, new profile) | level end, load, a30 intro | as shipped | no achievement pop-up on the end screen, the load or the intro; it shows with the fanfare within a second of getting control in the next level; SAVING still shows at the level end
- #264 | pause, any map | RESTART CHECKPOINT, RESTART LEVEL, SAVE AND QUIT confirms; VIDEO FILTER note | as shipped | no menu text shows through the confirm box; the page behind it dims
- #215 | pause, any map | the same three confirms | as shipped | each asks YES / NO (NO lit first) before it acts
- #343 | OUTPOST contract 2 LIFEBOAT BAY | walk the corridor past the three pod mouths (y 37 at x -69 / -66.5 / -64) | as shipped | a blue barrier in each pod mouth; nobody walks in; no bot stuck in a channel
- #227 | MP Boarding Action CTF with bots | bots at their barricade and ladders | as shipped | no bot waits at a barricade for more than about 6 s; bots use ladders and warp gates; in the serial log, "BOT stuck" rows with plan_failed 1 do not keep repeating at one spot (a fresh nav bake equals the committed one: no bake change)
- #228 | MP Blood Gulch Team Slayer with bots | crossing to the enemy | as shipped | Zealot and Zerger head for the enemy base even with no enemy in sight; Ranger stays on his roof (#233: Tango goes for the rocket launcher or sniper rifle once it is back)
- #256 | a 5 minute bot match, Outpost / Firefight spots where enemies hang on objects | any unit standing still | as shipped | no unit stays in one spot past about 2 s; none walks off a ledge
- #214 | MP Oddball | pick up the ball | as shipped | you hold the ball in your hands, with no ammo count or crosshair; a bot carrying it holds it in its hand

## Pass for the whole list

Each line above passes on its own pass condition. A line marked "record" is a measurement: the numbers go in the issue, and Lead decides.
