# Boot checklist, b2 image

One page: what to look at per map, and the serial lines to capture. Source: the "Unverified" lines of [docs/archive/campaign/b10block.md](b10block.md). Nothing here has been booted yet. Capture the whole serial log of every map, then search it for the lines named below.

## Every map (search the log for these)

| Line | Means |
|---|---|
| `Campaign failure:` / `Actor model unavailable:` | a package or model failed to load: send the line |
| `Player body: RAM ... largest block ...` | wanted on a30, b30, b40. `Player body unavailable (RAM` or `HEAPFRAG body placeholder` = bad |
| `AUDIO:` failure lines | any is a miss (disc 2 maps especially) |
| `Vehicle: no baked path for recording` | a recorded vehicle ride has no path (b40: recording 19 must NOT show) |
| `XFAR: n cross-quads` | wanted on b30, b40, c10, c40, d20 |
| `DEVFX: n device effect sounds (m NOT resident), k of 5 HUD sounds not resident, ...` | b40 doors and Chief HUD sounds were silent before; this line says why. Send it in full |
| `Chunk visibility: n cells (3.0 wu) for m chunks` | prints on a50, a30, b40, d20, d40 only (c40 draws everything) |
| the 27,152 B persistent heap chunk | VERBOSE heap rows, any map: send the row |

## Per map

- **a10:** nothing new except the cutscenes must look exactly as before the lens flares (no flares in cinema).
- **a30:** bridge at a distance and in the bridge cutscene (distant pieces). Holo controls animate. Chunk visibility on the river and outdoors: turn SHOW HIDDEN WALLS (TOOLS) on and off, no wall may pop in at the edge of a view.
- **a50:** lag in the long exterior corridor (frame time with SHOW HIDDEN WALLS on and off). Brig doors open, the rescue scene plays with Keyes' lines, START skips it, Keyes follows. If Keyes dies: the level reverts about 3 s after the loss, no checkpoint loop. Spotlight glow size and fade.
- **b30:** Chief visible (player body line above). No missing walls.
- **b40:** opening plays (insertion, gah, sleepers shots), then the ride from the Pelican's position, drop-off. Door sounds and Chief HUD sounds: see the DEVFX line. Fall down the lift shaft pit: death. Chunk visibility as a30.
- **c10:** x50 scene plays with its dialogue and eased camera, chapter titles show.
- **c20:** opening and ending scenes play with their dialogue.
- **c40:** extraction plays with its lines, START skips it, the chain continues. Warthog headlight spot at night.
- **c40 / d20 Banshee:** fly the Banshee (throttle and look); leaving it mid-air makes it fall; a destroyed one can be boarded again. The feel is unverified.
- **d20:** ending: Banshee seat gates, `game_won`. Outro Banshee scene. Chunk visibility as a30.
- **d40:** opening, bridge, time-up scenes play with dialogue. Watch the bridge for Flood or sentinels standing out of place. Chunk visibility as a30.
- **Disc 2 maps (c10, c20, c40, d20, d40):** voices, lip sync, mission lines, music.

- **HUD parity (b3):** the motion tracker shows vehicles (yellow, red with an enemy aboard) and your own orange blip; a Hunter's blip is large, an infection form's small. In a Banshee, Ghost, Warthog or turret gunner seat the vehicle weapon's reticle and heat meter show; a driver seat shows no crosshair. c10 x50: the teal HALT / TERMINATED titles at the left. Pause menu: RESTART LEVEL starts the level from its beginning; DIFFICULTY shows its description and the saved-progress warning.

## Gameplay (any campaign map)

- Over shield: pick up, bar goes past full and decays. Camo: enemies stop seeing the player.
- Pickup sounds for health, over shield, camo.
- Grenades drop from dead Covenant that carried them.
- Doors and elevators: quiet at distance, loud when close (0.9 to 5 wu for doors).
- Plasma pistol / rifle: overheat sound, dead battery clicks empty.
- Lens flares on lamps (size and brightness), none in cutscenes.
- Falling from a height hurts like Halo CE (about 4.4 to 6.2 wu/s starts to hurt).

- How the Chief moves: run 2.25, jump 2.1 (higher than before), floaty air, a hard landing freezes the Chief for up to a second; deliberate change from OpenCE tags.
- Plasma bolts stun (slow walk, turn, jump); marines throw frags at bunched Covenant, grunts throw plasma; Normal/Hard Elites sometimes major; allies take damage from the player's shots and blasts.
- Motion tracker shows vehicles and your own blip; the c10 x50 scene shows the teal HALT / TERMINATED titles; a swap or pickup in a seat shows no stray crosshair; pause menu has RESTART LEVEL.
- c10: the opening Pelican ride; watch the heap rows (the Pelican is now a gameplay model).
- **Conversation gates (F26), a30 / b30 / b40 / c10 / a10 / a50:** a conversation with a trigger distance waits until the nearest speaker is within it of you (no line before, never more than 45 s); its speakers then RUN TO YOU (up to the conversation's run distance, 12 s at most) and a line flagged to wait for them speaks when they arrive or give up. Check a30 (Keyes / marines with run-to-player lines), b40 and c10: no conversation hangs or never starts, nobody keeps running at you after the line, serial line `Campaign: layout id ... package hash ...` on every load.

## Far sprites and the c10 lift lights (what to ask her for, 2026-10-30)

Code audit only so far (docs/archive/graphics/SPRITE_AUDIT.md); these screenshots and rows decide the rest. Always with DEBUG INFO on VERBOSE, one screenshot per spot, plus the serial log.

1. **Far sprites, a50 exterior and c10 exteriora (two frames each):** stand where the far glows are visible and look at them. Screenshot with VERBOSE showing the `XFAR cross-quads ... reach: mesh / xfar / clip` row and the `ENERGY ... FILL sprites ... EMIT ... cull` row, and a second one with DEBUG COMPARE > CROSS-QUADS OFF (and FAR ROCKS OFF): if the far things vanish they are cross-quads (trees and rocks), if not they are glows (halos, lens flares, lift halos). Say what they look like: round soft discs = halos or flares; cross-shaped trees and rocks = cross-quads; smoke billboards = particles. Frame rate with and without them.
2. **a50 lift column:** one frame close to the lift (the discs' fill) and one from 100 wu away; the `FILL` row; fps both.
3. **c10 lift_a, three frames:** the shaft top (the lift at rest), the platform mid-descent (look at the platform's lighting: flicker, popping, brightness jumps) and the bottom area (post_lifta: the two red or cyan light pairs and the small doors). Repeat the mid-descent frame with OBJECT LIGHTING at Performance and at Xtreme.
4. **The post_lifta lights:** colour they show (red while the lift is locked, cyan once it is open; each state is 4 point lights, never both colours at one post).
5. **Serial rows worth keeping:** `Loading` stage lines of the BSP, any `UPFAIL`, `TEXANIM DEV`, `DEVFX: ... NOT resident`, and the `HEAPFRAG` / `Player body` lines.

## Send back

The serial log of each map, a note per item that looked wrong (map, where, what), and the frame rate on a50 with SHOW HIDDEN WALLS on and off.
