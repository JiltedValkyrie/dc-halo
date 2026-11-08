# Game guide

What the menus and extras do, in the order a player meets them. The in-game menu notes carry the same detail next to each setting.

**First start.** With no saved settings the game asks, after PRESS START, which controls you have: CLASSIC, SOUTHPAW, DUAL STICK or KEYBOARD + MOUSE. DUAL STICK warns that it needs two Next it asks for a menu theme: FEET FIRST (the default, dark glass, one ice-blue line) or DOSSIER (steel and white, thin lines). The page shows the highlighted theme; SETTINGS > THEME changes it later.
sticks, so a PantherDC or a USB4Maple adapter, and lets you keep it or choose another. With a second stick, the right stick scrolls the menus up and down like the D-pad (a one-stick pad is unchanged). The answer is saved with the settings (CONTROLS changes it later). With KEYBOARD + MOUSE the menus show
the keys (ENTER, ESC, Q, E) instead of the pad's buttons and the title says PRESS ENTER. BUTTON GUIDE lists the bindings of the scheme you picked, remaps included.

## Video settings

Hold LEFT / RIGHT on sliders: one immediate step, then one step every 140 ms after a 400 ms delay. Short taps move one step; AGE also keeps one-step repeats.

SETTINGS (main menu or pause) > VIDEO. The page has five tabs, switched with the **LT and RT triggers** (keyboard: Q and E, or
PgUp and PgDn): **DISPLAY**, **DISTANCE**, **OBJECTS**, **SHINE** and **EFFECTS**. **WATER RIPPLES** (OFF, 25 / 50 / 75 / 100 %, a busier moving surface) is set by QUALITY: OFF on Performance and Balanced, 100 % on Fidelity and Xtreme. **MIP BIAS** (sharper far textures on the world and first-person models) is 0.75 on every QUALITY preset and saved (Pillar of Autumn: 1.00 always); its row (1.00, 0.75) is in test images only. Test images only: **WATER DEPTH TEST** (OFF, LADDER, RIPPLE, NEAR; not saved, compares water edges), **FORCE DETAIL** (OFF, 49, 37, 27, 18, 9 m), **DETAIL FADE** (70, 85 %; neither saved), **GRASS** (OFF, SOFT, SHARP: blades within 9 metres, SOFT also rough turf within 18; SHARP applies from the next level, on one grassy level only) and **SNOW** (OFF, LOW, HIGH: a soft crust within 18 metres) are OFF by default, in no preset. **QUALITY** is in **DISPLAY** only.
It (Performance, Balanced, Fidelity, Xtreme) sets resolution, anti-aliasing and every performance option on every tab at once. Change any one of those and the label reads **CUSTOM**. Pick a preset again, or **RESTORE DEFAULTS**,
to set them all. Defaults are **Balanced**. Screen shape and HUD margin are never part of a preset
(RESTORE DEFAULTS still resets them: screen shape 4:3, HUD margin medium).

Distances are shown in metres. Halo measures in world units (1 world unit = 10 feet = 3.048 m), so 16 world units is 49 m.

In a MULTIPLAYER match (disc 3) every preset draws at a fixed **100%**; your saved values are kept for the campaign. On disc 3 the VIDEO tabs leave out the rows that change nothing in a match: Draw distance, Cutscene detail, Chest motion (and on test images Grass, Snow, Play scene and Enemy hide/sleep off). In a match no player is hidden by distance.

Pause-menu changes apply on resume; a resolution
or anti-aliasing change applies only after exiting to the menu and loading again. **XTREME** recommends 320x240; its confirmation (UP / DOWN choose, A selects) can keep the current resolution instead. Menus and movies stay 640x480.

**768x480 WIDE (experimental).** On the main menu, RESOLUTION has a third value, **768x480 WIDE**. Stepping onto it does not change anything yet: the display switches to 768x480 and a test screen asks **ACCEPT CHANGES** or **CANCEL**, with the focus on CANCEL. Press **UP then A** to accept; A on CANCEL, **B**, or no button for **10 seconds** puts the display back to 640x480 and keeps the old value (nothing is saved). It can make the screen go blank on some TVs and adapters: if it does, do nothing and it comes back by itself in 10 seconds. 768x480 loads a map with the Performance texture cap (128 px actors and landscape). **2X anti-aliasing is forced off** and its row is greyed ("Off at 768x480."), and the screen shape offers 16:10 and 16:9 only (4:3 moves to 16:10). The QUALITY presets keep 768x480; cutscenes, the credits and ONI DATABASE run at 640x480.

**In a running game** (SETTINGS from the pause menu) **RESOLUTION cannot be changed at all**: the row is greyed, with "Locked in a running game. Quit to the title to change it.". The four QUALITY presets and RESTORE DEFAULTS set everything else and leave the resolution as it is. The one exception is **XTREME** when the game is at 640x480: it asks first, and **SAVE, MAIN MENU** saves the game to the VMU and leaves for the main menu with XTREME on; **CONTINUE** (loading that save) then runs at 320x240. **KEEP CURRENT** applies XTREME at the current resolution and the game goes on. If the save fails (no VMU, VMU full), nothing changes: you stay in your game and the VIDEO page says why. Saved on the first VMU
(`HALOCFG`). Menu copy and extra notes: [docs/CONTROLS.md](CONTROLS.md).

Keep this section in sync with `menu.c video_presets` / `video_apply_options` (see AGENTS.md).

### Presets (what QUALITY sets)

Every row climbs from Performance to Xtreme, except Balanced: DYNAMIC draw distance (50 to 90%; the only preset with it, Performance is a fixed 30%, Fidelity 75%, Xtreme 90%) and DYNAMIC object detail (Medium's models, lowers far characters on slow frames; the only preset with it), full armour
shine. Fidelity keeps Medium's character models and spends the rest on distance: 73 m detail maps and objects, High shine.

**First start.** After the control and theme questions, a new profile is asked **WHAT KIND OF EXPERIENCE DO YOU WANT?**: PERFORMANCE, BALANCED (highlighted), FIDELITY or XTREME, the same four QUALITY presets. XTREME asks the 320x240 question first. B goes back to the theme. A save from an older version is never asked.

| Setting | Performance | Balanced (default) | Fidelity | Xtreme |
|---|---|---|---|---|
| Campaign FOV | 60 degrees | 60 degrees | 60 degrees | 70 degrees |
| Resolution | 640x480 | 640x480 | 640x480 | 320x240 recommended (pixel-doubled) |
| Draw distance | 30% | DYNAMIC (50 to 90%) | 75% | 90% |
| Object detail (gameplay) | Low | DYNAMIC (Medium's models; under 30 fps the first-person hands lose their armour detail first, then the furthest characters go simpler; the one you aim at, or last aimed at, keeps its model) | Medium | Super high |
| Cutscene detail (the Chief, Cortana and other stars; everyone else in cutscenes that load their own scene stays at low) | Medium | Medium (the Chief alone is High while the camera is within about 15 metres of him) | High | Super high |
| Enemies far away | lowest model past 14 m | past 41 m | past 41 m | past 41 m |
| Particles (live sprites) | 32 | 64 | 128 | 256 (Xtreme) |
| Vehicle particles (the vehicles' own dust, spray, smoke, fire and exhaust, as a share of Halo's count) | 50% | 70% | 80% | 100% |
| Steam, fire and smoke from Halo's own emitters (burning wreckage, steam pipes, sparking panels, waterfall spray) | the 4 nearest within 46 m, at half Halo's rate | the 8 nearest within 76 m, 3/4 rate | the 16 nearest within 122 m, Halo's rate | every one in view, Halo's rate and counts |
| Plasma ground light | the nearest 2 bolts within 37 m light the floor | same | same | same |
| Scorch and blood marks (count / life / fade) | 24 / 8 s / 2 s | 64 / 22 s / 5 s | 128 / 45 s / 10 s | 128 / 45 s / 10 s |
| Flashlight on objects | on | on | on | on |
| Flashlight sensitivity (not set by QUALITY) | 125% | 125% | 125% | 125% |
| Detail maps | 9 m | 49 m | 73 m | 73 m |
| Bridge screen bump (Pillar of Autumn nav screens, no menu row) | off | 9 m | 27 m | 73 m |
| Object distance | 49 m | 49 m | 73 m | far clip |
| Far props | On | On | On | On |
| Enemies past the object distance | hidden until they fight you (they fade in over half a second) | same | same | always drawn |
| Enemies farther than 152 m | idle ones (not fighting, not on the move, not in a vehicle) stop moving and thinking until hurt or until you come closer | same | same | same |
| Wall + glass shine | Off (glass: tint only) | Low (shine on every glass, no wall shine) | High (walls and glass, in each level's colour) | Max: real reflections in cutscenes, High in play (Halo's reflection maps on walls and glass) |
| Reflection distance | 18 m | 37 m | 37 m | 73 m |
| Vehicle shine | Off | Chrome, yours (the vehicle you ride) | Real, near in cutscenes (yours and vehicles in reach); chrome, yours in play | Real, all in cutscenes; chrome, yours in play |
| Character shine | Light (visor and Guilty Spark) | Finest, enemies too (16x finer visor in cutscenes) | Finest, enemies too | Finest, enemies too |
| Actor + landscape textures | cap 128 px | baked size | baked size | baked size |
| Any texture, every preset | never wider than 256 px (the 512 px sky, Warthog and first-person hand maps load at 256) | same | same | same |
| Character textures in cutscenes | stay at their normal size | up to 512 px for every character in the scene, the main characters first; any that do not fit keep their normal size | same | same |
| Object lighting | Fixed sun | Room light | Room + lamps | Room + all lamps |
| Object shadows | Fairy (Rockfort (high) in cutscenes) | Rockfort (low) | Rockfort (high) | Rockfort (high) |
| Armour detail (the Chief's detail map) | off | on | on | on |
| Anti-aliasing | off | 2X | 2X | 2X |
| Moving beach surf (Silent Cartographer) | 1 wave layer | 2 | 2 | 2 |
| Water ripples | off | off | 100% | 100% |
| Texture sharpness (mip bias) | 0.75 | 0.75 | 0.75 | 0.75 |

Weapon battery percentage and heat follow the held weapon. Ammo/grenade digits use Halo's own size at Halo anchors, with solid colour and a one-pixel dark shadow for TV readability; empty counts show zero. Plasma pistol hold keeps its charging hum and green glow. Overheated plasma weapons vent at up to 12 puffs/s on all presets.

Live enemies keep their lowest model beyond the "Enemies far away" distance on every preset. Past the object distance an enemy that is not fighting is hidden (see Object distance); animation stays active on every enemy that is drawn.

Scorches and the steam / fire / smoke emitters share the **PARTICLES** row (same index as the preset; Xtreme keeps Fidelity's
scorches). Custom mixes use that row for sprite count, scorch pool and emitters. One black plasma-burn stamp for every weapon: tiny on bullets, larger on explosions.
A round that hits a body throws blood in the colour of that species' impact effect, as Halo's tags set it. From a bullet: Grunts blue, Elites and Jackals purple,
Flood green, marines red. Plasma and the other weapons splash their own colour (a plasma pistol's is yellow). It is drawn as a soft smoke puff in that colour, and it can leave
a splat on the floor or a wall right behind or below. A hit on a shield sprays the shield's energy sparks instead, with no blood: cyan on a Covenant shield, yellow on the
Chief's. The Chief's armour bleeds like the others (bursts, drops, splats). A Hunter's armour throws pale sparks, no splat.
The blood takes sprites from the same count, and the splats share the scorch marks' pool, count and lifetime: the oldest mark goes first, scorch or blood.

### Not in a preset (display)

| Setting | Choices | Default |
|---|---|---|
| Screen shape (DISPLAY) | 4:3 / 16:10 / 16:9 | 4:3. Your TV's shape: the picture is squeezed into the frame so a TV set to stretch fills with the right proportions. The 3D view and the HUD squeeze to **1.0** (4:3), **0.833** (16:10) or **0.75** (16:9) of their width at 640x480, and **1.0** (16:10) or **0.9** (16:9) at 768x480 WIDE (no 4:3 there). Menus and the intro movie stay at 4:3 proportions. |
| Resolution (DISPLAY) | 320x240 / 640x480 / 768x480 WIDE (experimental) | 640x480. 768x480 WIDE is chosen on the main menu only, behind a test screen (above); it is never changeable in a running game. |
| Campaign FOV (DISPLAY) | 40 to 90 degrees, steps of 1 | Campaign gameplay horizontal view, including vehicle view and weapon zoom. Narrower views show less of the world. Performance / Balanced / Fidelity 60 degrees; Xtreme 70 degrees. Cinematics, scripted cameras, the model viewer and OUTPOST / FIREFIGHT keep their own lenses. Screen shape still widens the horizontal view. Applies on resume. |
| Frame rate (DISPLAY) | 30 cap / uncapped | 30 cap, in every preset (none sets it; RESTORE DEFAULTS puts it back). 30 cap locks the picture to 30 frames a second. Uncapped draws a frame every refresh, up to 60: it mostly smooths the camera and aim, not the actors. Applies at once, also from the pause menu. ONI DATABASE (the model viewer) is always 30 and ignores the row. OUTPOST FIREFIGHT has its own FRAME RATE row (see OUTPOST FIREFIGHT). |
| HUD margin | none / small / medium / large | medium (24x18 px in from the edges) |

### MEMORY on the card

The VIDEO card (FEET FIRST; DOSSIER at the right of its foot block) and the first start's EXPERIENCE page show **MEMORY**: two bars with figures in MB, **SYSTEM** (used of the console's 16 MB) and **VIDEO** (used of the video memory the level's textures may have). They are what the game measured once after the last level loaded, labelled **THIS LEVEL** in a game and **LAST LEVEL** from the menus; before any level has loaded the block reads "After a level loads". They do not move while you change rows: a setting that loads more shows on the next load. (Until 2026-11-03 the card showed relative CPU / GPU / VRAM pips; Gouache's pass 2 replaced them with these real figures.)

### Every row, by tab (including values a preset does not pick)

| Tab | Rows |
|---|---|
| DISPLAY | Quality, Screen shape, Resolution, Frame rate, Anti-aliasing, Field of view, HUD margin, Restore defaults |
| DISTANCE | Draw distance, Object distance, Far props, Detail distance, Reflection distance |
| OBJECTS | Object detail, Cutscene detail, Object lighting, Object shadows, Armour detail, Flashlight on objects, Flashlight sensitivity, Chest motion |
| SHINE | Wall + glass shine, Vehicle shine, Character shine |
| EFFECTS | Particles, Vehicle particles, Water ripples (test images also: Grass, Snow) |


| Setting | Values | What it does |
|---|---|---|
| Draw distance | 30% to 100% in 5% steps, DYNAMIC, DYNAMIC (STRONG) | Each heavy open map has its own highest value (a30 95%, c10 50%, c40 50%, d40 65%; every other map 100%): DYNAMIC starts at 90% or that, whichever is lower, and never goes above it. How far the world, models and flat cards are drawn, as a share of the map's full range. Presets: 30% / DYNAMIC / 75% / 90%. Both DYNAMIC values stay at or under 90%. **DYNAMIC** (the default, Balanced only) stays between 50% and 90%. **DYNAMIC (STRONG)** goes down to 30% and reacts twice as fast (a quarter of a second over budget, each 5% sliding in 0.375 s). Below, DYNAMIC's own timings. It starts at 90% and watches how long each frame takes: when it stays over 33 ms for half a second it shortens the distance by 5%, and when it has been under 31 ms for four seconds it lengthens it by 5% (after a shortening it waits twice as long, up to 16 s). Between 31 and 33 ms nothing changes. Each 5% takes 0.75 s to slide, and it stays between 50% (STRONG: 30%) and 90%; in any seat of a vehicle never under 50% (boarding below that slides it up to 50% in about 3 s; getting out does not drop it at once). In a30's cave it is fixed at 90% from the first stretch under the rock roof until you come out at either mouth. It works as one budget with OBJECT DETAIL DYNAMIC: when that is on, the far characters and your hands go simpler first, and the distance only shortens after half a second with nothing left for them to drop. On the way back the distance returns first, then the characters; the characters and your hands can stay simpler while frames sit near 30 ms. The row shows the percent it is at now. It holds still in cutscenes and while paused, OUTPOST and FIREFIGHT keep their fixed 30%, and a MULTIPLAYER match its fixed 90%. Fog thickens from 60% to 90% of the distance and is solid from there, so what appears at the edge is already hidden; this is on at 100% too, except where the map's own fog is already solid before the edge, and places with no fog of their own (a black fog colour) stay clear. Scenery (trees, rocks, crates) switches to its simpler model at once at 30 to 60%, then from 12 / 24 / 37 / 49 m at 65 / 70 / 75 / 80% and 55 / 61 / 67 / 73 m at 85 / 90 / 95 / 100%. Cutscenes and per-placement editor distances are not scaled. [docs/archive/graphics/CULLING.md](archive/graphics/CULLING.md). |
| Object detail | DYNAMIC, DYNAMIC (STRONG), low, medium, high, super high (Halo's own names after DYNAMIC) | How detailed models are up close. Presets: Low / DYNAMIC / Medium / Super high. **DYNAMIC** (the default, Balanced) and **DYNAMIC (STRONG)**: Medium's models and rules, plus (DYNAMIC only: the character you aim at keeps its model, and so does the last one you aimed at until you aim at another): when the game's own work per frame stays over 31 ms for a quarter of a second (too much for 30 fps), the first-person hands lose their armour detail first (campaign only; in FIREFIGHT and OUTPOST, with ARMOUR DETAIL off, zoomed or in a vehicle that detail is not drawn, so the characters go first); if frames stay slow, the furthest enemy or ally shown with its full model switches to its simpler model, one character at a time, at most one every 0.25 s. A switched character keeps its simpler model while you cannot see it (for up to 5 s), so turning away and back never swaps it. One switches back, the nearest first, only when there is room for it: the work stays under 30 ms by more than that character's own drawing time plus 1.5 ms, for 4 s (8 s, then 16 s, when a character had to switch again within 8 s of one coming back; 4 s again after 30 s with no switch). With DRAW DISTANCE DYNAMIC that happens only once the distance is back at 100% and the detail maps at their setting: the hands' armour detail and the characters are the first thing to go and the last to come back. Your hands (first person) always use their simplest model, at every setting. The hands' armour detail comes back last of all, once every character is back, under the same room rule. The Chief's body, Cortana, the heroes, riders, OUTPOST / FIREFIGHT bots, cutscenes and the model viewer are never switched. With Low, Medium, High or Super high nothing switches on frame time. **Low**: the simplest models; things past 37 m turn into flat cards. **Medium**: Low character models during gameplay, flat cards for small far things. In play at Medium only 2 enemies at once get sharp models: the one you aim at, then the nearest in view; every other enemy uses its simplest model, even up close, and one that drops out of the 2 keeps the sharper model for half a second (Hunters always keep theirs; allies, the Chief, Cortana, vehicles and cutscenes are not affected). **High**: rounder, sharper models up close. **Super high** (Xtreme): the sharpest vehicles. Cortana changes when you resume; vehicles, weapons, props and other characters (marines, Elites, Grunts, Jackals) change **at each load**: the next area of the map, the next map or a new game (until then a vehicle, weapon or prop keeps the detail it loaded with, or its simplest model). A character closer than about 24 m (marines 37 m) always shows its near model, except an enemy at Medium or DYNAMIC past the 2 above, and the furthest ones DYNAMIC switches while frames are slow. The Chief always uses the low model in play (on foot, riding, dead) and in scenes inside a level, at every setting; his sharper models are for story cutscenes. Cutscenes use CUTSCENE DETAIL for the Chief, Cortana, Johnson, code rain, glow and the Low setting's Rockfort (high) shadow fallback. The Pillar of Autumn's hull in the opening space shots is lit per pixel at Fidelity and Xtreme. At Balanced and up the Chief's and Cortana's cutscene textures are drawn at 512 px while the camera is within 3 m of them. |
| Cutscene detail | low, medium, high, super high | Chief, Cortana and Johnson change on resume; Keyes, Guilty Spark, the pilot and some story marines use this setting in story cutscenes that load their own scene, and everyone and everything else there stays at low, whatever the setting. In-level cinematics keep the loaded gameplay character models (the Chief's is the low one). First-person hands always use their simplest model. Presets: Medium / Medium / High / Super high. |
| Chest motion | 0 (off) to 99 | How lively Cortana's chest moves. Starts at 30. No preset changes it; your saved value stays as you left it. |
| Particles | 32, 64, 128, 256 + all emitters | Live muzzle/impact/blood/explosion/steam/fire sprites (Xtreme: 256). The rocket and mortar smoke trail hangs 0.5 s at 32, 1 s at 64, 2 s at 128 and 2.4 s at 256, each puff paler the longer it lasts. At every value the nearest 2 plasma bolts and needles within 37 m also light the floor (a needle's light is pink). Plasma and needle shots are drawn the same at every value, as a bright core inside a wider soft halo in their own colour (the needle pink, a plasma weapon its own green or blue), with a small glow at the head; a needle also trails a 0.6 s streak behind it while it flies. A shot that flies straight at you is a round glow, not a line. Also sets the scorch and blood mark count and lifetime (table above) and Halo's steam, fire and smoke emitters: 32 the 4 nearest within 46 m at half rate, 64 the 8 nearest within 76 m at 3/4 rate, 128 the 16 nearest within 122 m at Halo's rate, Xtreme every emitter in view at Halo's rate and counts. Splashes and tyre slip (water spray where you or an enemy walk in water; dust, gravel, spray, grass or sparks from a skidding vehicle's tyres): 32 your own feet only, at 1/4 of Halo's sprite count; 64 also the tyres of the vehicle you ride, 1/3 of the count; 128 also enemies' feet and every vehicle within 30 m, 1/2 of the count; Xtreme every vehicle at Halo's full count. Water entry splashes (a bullet, plasma bolt, needle, rocket or grenade crossing the sea, swamp or coolant surface): 32 none, 64 your own shots, 128 also enemies' shots within 30 m, Xtreme every shot, at the same fractions of Halo's count as the tyres. In play every value also shows the glow of nearby lamps (alarm lights, door lights, spotlights): up to 8 at once, the nearest, fading in with distance as the lamp does in Halo; not in cutscenes. |
| Vehicle particles | 25, 40, 50, 60, 70, 80, 90, 100 % | How much of Halo's particle count the vehicles' effects make: the dust, dirt and water spray under slipping tyres, the burning particles of a destroyed vehicle, the smoke from a damaged one and its exhaust, steam and damage fire. 100% is Halo's count (the Xtreme preset); Performance 50%, Balanced 70%, Fidelity 80%. Every step keeps at least one particle of each effect, so nothing vanishes at 25%. The fireball of a destroyed vehicle and bullet impacts are not thinned. Visual only: damage, sounds and the vehicles themselves never change. |
| Flashlight on objects | on / off | Off: the beam lights the world only. On: it lights characters and props too. |
| Flashlight sensitivity | 50%, 75%, 100%, 125%, 150%, 200% | How dark it must be before the flashlight and the Warthog headlights switch on by themselves. 100% is the original level; higher switches on sooner (in brighter places), lower later. Default 125%. A plain option on OBJECTS: QUALITY does not set it, and RESTORE DEFAULTS puts it back to 125%. |
| Moving beach surf (no menu row, QUALITY only) | 1 or 2 layers | The Silent Cartographer's surf band slides in: the wave picture drifts across a soft mask in two layers at 14 and 19 second speeds. Performance draws one layer (thinner foam), every other tier two. The clouds on that map drift too, once around the sky every 3 minutes. |
| Anti-aliasing | off, 2X | (Greyed and off at 768x480 WIDE.) Smoother, steadier near-vertical edges (poles, door frames, walls' sides), the HUD included. Horizontal only: flat, near-horizontal edges keep their steps. Performance off, 2X on the others. Applies after exiting to the menu and loading again. |
| Detail distance | off, 9, 18, 27, 37, 49, 73 m | How far Halo's fine grain detail maps draw on near walls; they fade over the last 30%. Water ripples and the sliding picture on a30's rivers and waterfalls and d20's coolant drain show out to 146 m (the draw distance when that is shorter) at every setting, even with this off. [docs/archive/graphics/DETAIL_MAPS.md](archive/graphics/DETAIL_MAPS.md), [docs/archive/campaign/MAPS.md](archive/campaign/MAPS.md) Water. |
| Object distance | 37, 49, 73, 110, 168 m, far clip | How far props (rocks, trees, crates, other scenery), vehicles, and friendly or neutral characters (marines and the like) are drawn, never past the draw distance's far clip. They fade in over the last 15% of the distance instead of popping. With FAR PROPS on, trees fade into simple crossed pictures and big rocks into simple low-detail rocks over the last 15% of this distance, and these stay out to 152 m (never past the far clip; only when the object distance is under 152 m), fading out over the last 15% of that; small rocks keep their own shape. With FAR PROPS off trees and rocks fade out at this distance like every other prop. Performance 49 m, Balanced 49 m, Fidelity 73 m, Xtreme far clip. Doors, panels and wall lights follow this distance too and fade the same way; a door that fills a doorway draws to 46 m x draw distance instead (a doorway door that vanished would leave an open hole); the weapons and equipment lying in the level draw to 91 m x draw distance and fade over their last 15% (27 m at 30%, Performance; 69 m at 75%, Fidelity; 82 m at 90%, Xtreme, and on DYNAMIC, Balanced, which counts its 90% start; 91 m at 100%): DYNAMIC shortening the distance, its 50% floor in a vehicle and a30's cave never draw them shorter than that, though at DYNAMIC's lowest distances the fog may thin the farthest few metres; anything the map editor gave its own draw distance keeps that distance and fades over its last 15% too. Enemies past it are hidden and your shots and aim assist pass through them, until one fights you: it fades in over half a second and stays until it dies or stops fighting, then fades out (explosions still reach hidden enemies, and any hurt one wakes up). Hidden enemies are still there for the mission. An enemy fighting your allies counts as fighting. Dead bodies fade out over a second. Not affected: snipers and anyone shooting at you, enemies riding a vehicle (they follow the vehicle), the world itself and cutscenes. A vehicle you ride, or one with a gunner or driver shooting at you, always draws to the far clip, and so does the Chief seated in a vehicle. Enemy ships (Banshee, Ghost, Wraith, Covenant dropship) ignore this slider and DRAW DISTANCE: they draw out to the map's full fog distance (a30 488 m, b40 610 m, most maps 274 m), and once one is under 32 pixels across it becomes a flat picture of itself. Allies past 37 m use their low model and keep animating. |
| Far props | Off, On | Trees and rocks past the object distance. **On** keeps simple far trees (crossed pictures) and rocks out to 152 m (never past the far clip), fading out over the last 15%; **Off** fades them out at the object distance like every other prop, and the simple shapes are not loaded at all. Takes effect at the next load. Only the campaign: OUTPOST and FIREFIGHT always show trees and rocks this way, whatever the setting says. |
| Wall + glass shine | off, low, medium, high, max | In play, MAX looks as HIGH and real glass as glass chrome (the real maps show in cutscenes and the ONI DATABASE). Shine on the level's metal walls, floors and pipes, and on every glass (windows, doors, cryo tubes, monitors, lifepods, vehicle windshields). OFF: no shine, glass only tinted. LOW (Balanced): the chrome picture on every glass, nothing on the walls. MEDIUM: a chrome picture slides over metal walls too, as you turn and move (the N64 look), on the nearest reflective walls. HIGH: the chrome tinted by each map's colour, on twice as many walls. MAX: Halo's own reflection maps over walls and glass. When the allowance runs out, the reach pulls in and fades. Glass shine stops at REFLECTION DISTANCE too. Performance off, Balanced low, Fidelity high, Xtreme max. |
| Reflection distance | 18, 27, 37, 49, 73, 98 m | How far wall and glass shine (and the near vehicles' real reflections) reach; they fade out over the last 30%. Looking through a scope multiplies it by the zoom (2x zoom: twice as far). Performance 18, Balanced 37, Fidelity 37, Xtreme 73 m. |
| Vehicle shine | off, chrome yours, real near, real all | In play, REAL NEAR and REAL ALL draw as chrome on the vehicle you ride (the real maps show in cutscenes and the ONI DATABASE). Shine on vehicle bodies (their glass follows WALL + GLASS SHINE). CHROME, YOURS: chrome on the metal of the vehicle you ride. REAL, NEAR: Halo's reflection maps on yours and every vehicle within REFLECTION DISTANCE. REAL, ALL: every vehicle (most). Performance off, Balanced chrome yours, Fidelity real near, Xtreme real all. |
| Character shine | off, light, finer + foes, finest + foes | How shiny the Master Chief's visor, 343 Guilty Spark and the enemies are. OFF: none of them (the Chief's armour glint stays on at every value, see below). LIGHT: the visor and Guilty Spark shine, enemies stay matte. FINE, FOES TOO: a 4x finer visor shine in cutscenes and the ONI DATABASE (in play the visor is always the plain one), and chrome on near enemies (Elites, Grunts, Jackals; up close only, Elites fade out between 30 and 37 m). FINEST, FOES TOO: the same with a 16x finer visor. Cutscenes always use the finest visor unless this is OFF. 343 Guilty Spark (c10, c20) shines like he does in the ONI DATABASE at every value but OFF. The Master Chief's armour glint is not a setting: it is always on, at every preset, and follows the light of the room he stands in. Performance light, Balanced/Fidelity/Xtreme finest + foes. |
| Object lighting | fixed sun, room light, room + lamps, room + all lamps | **Fixed sun**: one grey sun, the same in every room; each lamp's glow is baked into the walls. **Room light**: characters, vehicles, props and your gun take the colour and direction of the light on the floor under them, so they darken in dim rooms and pick up coloured light. **Room + lamps** adds the lights of placed objects: the red alarm lights of the Pillar of Autumn (6 m reach, on while the alarm is powered), the burning fires (4 to 5 m, flickering), the command displays (3 m blue), shield chargers, door and panel lights (a50 and d20 doors 8 to 15 m) and the like. Each character, vehicle or prop takes the two brightest lights that reach it, and the nearest walls within a light's reach are lit too (the 16 nearest lights, the nearest walls first). An Elite's energy sword carries its own cyan light from just above the grip (2.7 m reach, pulsing gently with the blade's glow, about once a second): at Room + lamps and up it lights the Elite, whoever is near and the nearest walls; at Room light it tints whoever stands within reach. With the foot cone shadows (Fairy, Rockfort) it also counts as one of the further lights: a faint cone under the feet of the Elite and anyone within about 6 m. **Room + all lamps** lights every wall in a lamp's reach, with no cap, as Halo does. Performance Fixed sun, Balanced Room light, Fidelity Room + lamps, Xtreme Room + all lamps. |
| Object shadows | off, Chao, Fairy (Performance), Rockfort (low) (Balanced), Rockfort (high) (Fidelity, Xtreme), Calibur, World Series, Yokosuka | Off: no shadows. **Chao** (after Sonic Adventure's round blob under every character): a soft round shadow under the 16 nearest characters and bodies. **Fairy** (a wink at Ocarina of Time's fairy light at your feet; the cone itself is ours; Performance): every character in view within 61 m of the camera (through a scope, 61 m times its zoom; at most 32 at once) gets a cone under each foot, pointing away from the nearest light, fading out between 55 and 61 m. Within 30 m (half that range), up to 3 further lights add a fainter cone each under each foot, pointing away from their own light, the farther the light the fainter: up to 8 cones a character; beyond 30 m one cone a foot. A character without feet gets a round blob, a vehicle a dark box. SH4DOW-DC Copyright (c) 2026 Jilted Valkyrie. **Rockfort (low)** (Balanced; after Code: Veronica, Dreamcast-first, soft shadows on the characters in a foggy island): Fairy's cones under every character in view up to 61 m, extra light cones included (up to 8 cones a character within 30 m, one a foot beyond), and in cutscenes up to 6 characters (nearest first, never Cortana) also shade their own bodies softly, full strength within 9 m of the camera and gone at 15 m. **Rockfort (high)** (Fidelity, Xtreme): Rockfort (low), and in gameplay too the 4 nearest characters, enemies included, shade their own bodies the same way: that is the only difference from low. The extra light cones (Fairy and both Rockfort values) need lamps: Object lighting Room light uses the level's lamps, Room + lamps and up the live lights, Fixed sun none (one cone a foot). SH4DOW-DC Copyright (c) 2026 Jilted Valkyrie. **Calibur** (after SoulCalibur's hard floor shadows under the fighters; in no preset): in cutscenes the heroes within 9 m of the camera (the Chief, Keyes, Johnson and the pilot, engineer and crew who speak in the scene), then any other friendly character, cast a dark, hard shadow of their whole body laid FLAT on the floor, leaning along the room's light; in gameplay the 6 nearest characters within 30 m do the same; every other character takes Fairy's cones. Up to 8 bodies a frame (World Series 4). A vehicle within 15 m of its hull casts the same dark shadow, in gameplay too. In cutscenes enemies get no volume; in gameplay every nearby character with a shadow body counts. In first-person play the Chief has a plain round blob under him. **World Series** (in no preset; after World Series Baseball 2K2's blue-grey shadow on the field. Used with permission by John Brooks.): in cutscenes the heroes near the camera cast a shadow of their whole body, and vehicles theirs, both leaning along the room's light (Brooks' original falls straight down the screen), a softer grey, and the shadowed floor and everything in it turn soft blue-grey; in gameplay a character takes Fairy's cones; a vehicle within 15 m of its hull casts a soft grey shadow. **Yokosuka** (experimental, in no preset; after Shenmue, a technical marvel on the system: its hero got a real shadow, the crowd a simpler one): in gameplay Calibur's hard floor shadow on the 3 nearest characters within 30 m, with no soft shade; in cutscenes Calibur's heroes and vehicles cast it and the characters also shade their own bodies softly, as on Rockfort (low); every other character takes Fairy's cones. Every value but off: vehicles ALWAYS get a dark box about their own size under them (the contact patch under a Calibur or World Series shadow), the 8 nearest vehicles; anyone riding casts none of their own. Blobs, boxes and cones fade out with distance, in bright light and as the object leaves the floor (a jumping character). Calibur, World Series and Yokosuka apply on the next level load. |
| Armour detail | off, on | Halo's fine corroded-metal grain on the Master Chief's armour, in gameplay and cutscenes. Up close it also darkens his metal; farther away (91 m) it fades to plain grey. The first-person hands get the grain too; with OBJECT DETAIL on DYNAMIC and frames running under 30 fps they lose it first, before any enemy or ally model is simplified, and get it back last. It does not follow DETAIL DISTANCE. Performance off, Balanced/Fidelity/Xtreme on. |

Which materials may reflect at all is chosen per object and per level in the map editor (Details panel, Reflections): an object's
shiny materials can be switched off. That choice is built into the game files and is not a QUALITY or VIDEO
setting; the presets above only decide how the materials that are left reflect. By default every shiny material reflects.
"Use on all maps" in that panel applies one choice to every map for materials with the same file name (a choice made on one map or object still wins); each map must be rebuilt to use it.
The list groups materials of the same name under one master checkbox, has a search box, and shows the material's texture when you hover its name.

Distance fog is always on: each map uses its sky's fog. On the Pillar of
Autumn the interior fades to black from 3 m to fully black at 366 m; on a30 the outdoors fades toward blue-grey up to
half density at 488 m, the interiors toward purple up to 80% at 366 m. Draw distance adds the fade to the far clip
described above, at 100% too, except where the map's own fog is already solid inside the far clip.
The thick smoke fog inside the Pillar of Autumn (the Covenant decks of a10a) is drawn at **Object detail
High and Super high only (Fidelity and Xtreme)**; Performance and Balanced keep just the distance fog.

## Saving (VMU)

Put a VMU with at least **35 free blocks** (36 once the friend list lands) in **port 1** (controller port A, the first slot) before you play: every save goes to the first memory card the console finds, and the game never asks which. With no card, settings and progress last until you switch off.

| save | file | blocks (max) | written when |
|---|---|---|---|
| Campaign checkpoint | HALOSAV | 30 | quit or win a level; CONTINUE / RESUME loads it |
| Settings (controls, video, audio, theme) | HALOCFG | 1 | leaving a settings page |
| FIREFIGHT high scores | HALOFIRE | 2 | a run changes the table |
| OUTPOST progress | HALOPOST | 2 | after each run, profile change, unlock |
| Friend list (multiplayer, planned) | HALOFRND | 1 | your saved friends, up to 16 (not in this build yet) |
| Total | | **35** today, 36 with the friend list | a VMU has 200 blocks |

Multiplayer saves nothing yet; the friend list is planned. A full card: the game plays on, the page that tried to save says so (campaign: the VIDEO page or the save prompt; FIREFIGHT / OUTPOST: "No VMU: ... not saved"), and the save is lost on power off. Free blocks on the Dreamcast's own file manager (the swirl screen with no disc) or delete old saves there; the game deletes nothing.

## ONI DATABASE (extras: model viewer)

MAIN MENU > EXTRAS > ONI DATABASE shows one model at a time on its own, outside any game. It is an extra, not part of Halo
(a departure from OpenCE): it changes no setting and writes nothing to the VMU's memory. While a campaign is in progress the
row is not listed (the main menu over a running game shows RESUME and SETTINGS only: the credits, the real roll, are the title's main menu only). The title music keeps looping the whole time, through every model load, and is still
playing when you go back to the menu.

- Tabs: HEROES (the Chief, Cortana's Halo 2 model, Keyes, Johnson, 343 Guilty Spark, the Halo ring), HUMANS, ENEMY
  (COVENANT / FLOOD / FORERUNNER), VEHICLES, WEAPONS, PROPS. 58 models; an entry from the other disc reads OTHER DISC.
- Its own video settings, whatever the VIDEO tabs say (yours are not changed): every option at its top value, 640x480,
  ANTI-ALIASING 2X, DRAW DISTANCE 100%, DETAIL 73 m, OBJECT DETAIL XTREME, every reflection at MAX,
  REFLECTION DISTANCE 98 m, ARMOUR DETAIL on, PARTICLES 256, no texture cap, plus the graphics chip's super-sampled
  texture filter. Only WIDESCREEN and HUD MARGIN are yours (they describe your TV). OBJECT LIGHTING and OBJECT SHADOWS
  use the viewer's lights and floor. CALIBUR and WORLD SERIES use each character's custom shadow shell when available.
- Quality: the HEROES, HUMANS and ENEMY tabs come from the viewer's own pak, gallery.pak (build it with `python tools/assets/build_gallery.py`, which
  reads the Xbox disc image and writes assets_build/gallery/disc1 and disc2; the disc build stages disc1's, or the one DISC_GALLERY names, in the
  disc root). Each model is Halo's own super high from the tag whole, every
  bitmap at its authored size (the Chief's base map 512 px as uncompressed 16 bit with all its mips), with its detail map and reflection;
  Cortana is the Halo 2 model at 512 px. Vehicles, weapons, props and the ring are still drawn from the maps on the disc as the game draws
  them at Xtreme (Halo's high cut, built-size maps, 256 px for almost all) until their turn comes; every model uses the largest picture
  available of each of its bitmaps.
- LIGHTS (LIGHT) has a third value, KEY SWEEP: the same key and fill, with the key light swinging slowly in a wide pattern about where you put it
  (LIGHT > KEY LIGHT sets the middle; the sweep pauses while you hold the light).
- LIGHTS (LIGHT): KEY + FILL (the default) lights the model with two fixed lights, a warm key from the front, left and above and a cool fill
  from the right, plus a little ambient; SUN is the single grey sun the viewer had. The lights stay where they are in the room, so the camera
  orbit does not move them and turning the model (STICKS: MODEL) moves the highlights across it. The walls and the backdrop are not lit by them.
- COLOUR (MODEL, shown when the model has colour variants): the Elites (also Spec Ops), Grunts, Jackals and Crewmen wear the colours the campaign
  gives each rank (an Elite minor is blue, a major red; up to 8 per model). LEFT / RIGHT steps through them; the armour is tinted exactly where
  the game tints it.
- The camera gets as close as you like: zoom stops about 5 cm from the surface in the middle of the screen,
  then narrows the lens from 70 to 5 degrees. The near plane follows the nearest surface (down to a few millimetres), so a
  surface in front of the camera is never cut away. The readout shows the lens, the pivot and surface distances.
- Animation: the model's own animations (the ones the game plays), from the HUD panel (START), as MONTAGES: ANIMATION lists FULL SUITE (every
  montage in turn, starting over after the last) and then each montage (that one, repeating); a character with no montages of its own has one, ALL, of its
  animations. Each animation blends in from the model's idle over about a third of a second, plays once, blends back to the idle and the idle carries on for
  about 2 seconds before the next one (the Master Chief and the Spartans idle with a rifle when they hold one). A caption over the panel names the montage, the
  animation's number in it and its name. PLAY / PAUSE, RESET (the montage from its start), STEP (one frame of the animation playing) and SPEED 1x, 0.5x, 0.25x (the panel has five tabs, PLAY, VIEW, LIGHT, MODEL and MORE, switched with LT / RT, or Q / E on a keyboard, so it stays short; with Cortana on show fourteen more, HALO, XYZ, INNER, HEAD, HXYZ, HIPS, PXYZ, HAND, HAXYZ, SHADE, BONE1, BONE2, BONE3 and FACE, hold test sliders for glows at her chest, head, hips and hands, a light inside her, her camera-facing glow and her face look; with an energy sword on show SWORD, TIP and TINT hold its glow's; on the torpedo bridge BRIDGE holds its energy deck's). The
  clip plays IN PLACE: nothing walks off camera (the game's walk, run and turn clips already stay put; vehicle enter / exit, dives
  and machine clips lose their root travel and net turn, keeping their height). A model with none reads NO ANIMATIONS FOR THIS
  MODEL. Orbit, move the pivot and zoom keep working while paused. STICKS: MODEL makes the sticks turn and slide the model
  instead of the camera.
  Lighting is the fixed sun.
- The HUD is small: the model's name, the playing animation and "START: MENU". Y (or a VMU button) hides all of it for a clean view;
  HELP in the panel lists every control by your bindings.
- Backdrops: PILLAR OF AUTUMN SPACE and the sky of every other map on the disc that has one (disc 1: HALO, TRUTH AND RECONCILIATION,
  SILENT CARTOGRAPHER; disc 2: KEYES, THE MAW), then nine gradients. Picking another map's sky loads that map under the model (a short
  loading screen after the choice rests 0.6 s). FLOOR: MATCHING (the backdrop's colour; the default), WHITE or OFF. Each model opens on the
  gradient that stands out most against its own main colour (a light model on a dark or coloured one, a dark model on a light one); Cortana
  always opens on DARK GREY. BACKDROP still changes it.
- B goes back to the model list, and B there leaves.
- VMU 1 reads PUSH Y TO TOGGLE HUD and any other VMU shows the Halo screen; the SWITCH WEAPON button (Y) hides or shows the HUD, and so does the VMU's own A or B button when you can reach it (not on a VMU docked in a standard pad). Each VMU shows what it
  showed before when you leave.
- Cost: no extra disc space (it reads the maps' own model and texture files); one model is in memory at a time.

Controls: [CONTROLS.md](CONTROLS.md#dreamcast-magic-controls).

## OUTPOST FIREFIGHT (extras: wave arena)

MAIN MENU > OUTPOST FIREFIGHT is a Halo: DCE extra that is **not in the original Halo** (a departure from OpenCE, which has no
Firefight). It is its own mode: no campaign map, no save is read or written, no saved setting changes. While a campaign is in
progress the row is not listed. This build has the arena, the waves and the high score table.

**OUTPOST** (departure, not in Halo): the main menu opens a hub in this order: **STORY, ROSTER, BASE, FIREFIGHT, CODEX, PROFILE, FIELD OPS (VMU)**. **STORY** is the 27 contracts of the story, one chain: **CONTINUE** opens the briefing of the next contract you have not cleared, **CONTRACTS** lists all 27 (CLEARED, OPEN, LOCKED, or DISC n when its map is on the other disc: START then asks you to insert that disc). A contract has a fixed place, a fixed enemy (COVENANT, FLOOD or QUARANTINE: the ring's sentinels, which fire on everyone; the story also puts the Flood and a Covenant remnant in those fights, but they are not in a QUARANTINE wave yet, and on a map with no sentinels the wave is COVENANT), a rating of one to four stars (the card shows it at its top right as Halo's own difficulty icon: one star the empty shield of EASY, two the one blade of NORMAL, three the two blades of HEROIC, four the skull of LEGENDARY; it is the contract's and never changes, whatever DIFFICULTY you pick) and one objective: hold the place for 10 waves (the last contract ends in MAYHEM). A contract opens when the one before it is cleared; the list is one chain across both discs, so a contract of the other disc reads DISC 2 (or DISC 1) and START asks for that disc. The one-image Emulator / GDemu build has every map, so it names no disc and never asks. A on a contract opens its **briefing**: the story's lines, then DIFFICULTY (EASY, NORMAL, HEROIC or LEGENDARY, the only thing you choose; the score is x0.50 to x1.50 of the wave's points and the stars set where the waves start) and START. The frame rate is the one saved on the FIREFIGHT page and the people who fly with you are exactly the ones seated on ROSTER (the FIREFIGHT PLAYERS row does not apply). A contract you cleared can be played again for a better score (the CONTRACTS card shows the best score and the difficulty it was made at; contract runs are not on the FIREFIGHT HIGH SCORES list); only the first clear unlocks things. When all 27 are cleared CONTINUE says ALL CONTRACTS CLEARED and opens the list; nothing starts by itself. **FIREFIGHT** is custom wave survival: choose its arena, enemy, difficulty, frame rate and players; the card's top right shows the Halo difficulty icon of the DIFFICULTY you set (shield EASY, one blade NORMAL, two blades HEROIC, skull LEGENDARY). It never clears a contract and unlocks no person or facility; its runs still pay SUPPLY and EARNED (they never raise your armour tier: the story does), and they keep their own HIGH SCORES list. **ROSTER** lists 21 people; REEF is there from the start, every other person comes with the first clear of one contract (a locked person's card says which). A recruits an unlocked person (free; BARRACKS caps recruits at 6 until upgraded); A again cycles team seats 1, 2, 3 and reserve. The seats are the bots that fly with you. After the 21 people the list shows the **friends** you imported (their name, a small figure icon before it, IN RESERVE), then **IMPORT**. On IMPORT you type a friend's FRIEND ID (8 case-sensitive symbols, for example mw++s4x/; A-Z and a-z differ, and digits, + and / also appear): the D-pad picks a symbol on the grid, A types it, B deletes the last one (B with nothing typed goes back), R clears the whole code. The eighth symbol checks the code by itself. A wrong or half-read code says so under the grid and stays editable; a code that is not valid, or has a callsign the game does not allow, just reads CODE NOT RECOGNISED. A good code shows a card: the friend's name (their callsign and -B, with a number when you already hold another friend with that callsign), the job their interests give them, what they like and the armour they wear. A keeps them, B goes back to the code. A friend starts as a stranger, and the same code cannot be kept twice. You can keep eight friends; when all eight are used, A on the card asks which friend goes home, and asks again before anything changes. L on a friend in the list sends that friend home, after the same question. Friends do not count against the BARRACKS limit. A on a friend in the list seats them in the team like any recruit: the first free seat, then each A moves them to the next seat and then out (they stay held), and PLAYERS on the FIREFIGHT page counts them. A friend flies with the job their interests give them (a DRIVER takes the wheel, a SNIPER snipes, and so on), in the swatch their friend wears; a friend in VOLUNTEER gear is a marine, and a MARK VI friend wears MARK V armour on the field. They answer to their name typed in chat (XK7Q-B can be called XK7Q; with two friends sharing a callsign, XK7Q B0 picks the second, and plain XK7Q the first). Trust with a friend grows from runs like with any recruit but stops at TRUSTED, and a friend never flirts. **PROFILE** holds your callsign (one to four letters or digits, with a hyphen allowed in the second or third place; a blank after the first makes it shorter), armour colour, gender, up to three interests, five background picks and ROMANCE FLAVOUR (on by default); it opens automatically on the first visit. A new profile has a RANDOMISE row that draws every choice again, the callsign too. DONE makes the profile: after that only the callsign can change, the other rows are shown dimmed, and the page shows your CHARACTER ID (4 hex digits, it stays when the callsign changes). Once the profile is made, your **FRIEND ID** appears under the callsign: a code of 8 case-sensitive symbols (A-Z, a-z, 0-9, + and /) that a friend types in at ROSTER, IMPORT to get a recruit called your callsign and -B (with a number when they already hold another friend with that callsign). The recruit wears your armour colour and your armour, and its job comes from your three interests. Nothing of your game or your progress is shared, and the code is read only. It changes when you change your callsign or earn new armour (a friend who types the new code gets a second recruit). A callsign that is not allowed has no code, shown as a dash. A callsign with a banned word, or a name reserved for the story, is not allowed: DONE stays off and says "Callsign not allowed" until it is changed. Every run pays SUPPLY (score / 100, +10 for a wave 10 clear, +25 for a contract's first clear) and the same amount of EARNED, which only goes up. Armour follows the story: the first clear of contract 5 (THE RUBBLE) earns MARK V armour and the first clear of contract 15 (THE SWAMP, the first contract of disc 2) MARK VI, announced on an ARMOUR UP page after the report. A save from before this rule keeps the armour it already had. MARK V and MARK VI are the Chief's armour looks, shown on the volunteers here as a liberty. Progress is kept in HALOPOST (2 blocks); without a card it lasts for the session. **FIELD OPS (VMU)** (a Halo: DCE extra, not in the original Halo; design in docs/archive/feature/VMU_MINIGAME.md): when the game starts it reads the FIELDCHR file of every VMU in a slot. A card that holds a newer session of this character merges into the save: each skill up to 2 levels, XP up to 300, never lowered. The merge pays 10 SUPPLY and the same EARNED for each new VMU day (plus 1 per level gained), at most 30 per check. The first visit to the hub after a merge opens the FIELD OPS report; the row keeps the report. The levels are kept and shown; their effect in the game is not wired yet.

POINTS are your score. SUPPLY is what you spend at the terminal and the base.

**BASE** (the hub's third row) opens when you clear contract 5, THE RUBBLE. Six facilities go from level 0 to 3 for SUPPLY (100, 250, then 500): the ARMOURY (a frag grenade more, then you pick your second weapon: rifle or plasma rifle, later shotgun or rocket launcher), the BARRACKS (6, 10, 15, 20 recruits kept), the MOTOR POOL (more vehicles at the start, a gun turret at level 3; an ENGINEER in your roster takes 10% off its price), the MED BAY (reviving 15, 30, 40% faster), COMMS (affinity grows 10, 20, 30% faster) and the SHOOTING RANGE (6, 10, 14 target dummies). PRACTICE starts a solo run on the range: no waves, no score, your records stay as they are.

**CODEX** has two sections, switched with LT and RT: PEOPLE and ARCHIVE. PEOPLE shows the card of each of the 21 people (rank and role, hometown, who they are to the others, how they drive, what they say, how they fight, their story). UP / DOWN pick a person, LEFT / RIGHT scroll the card (LT / RT a page), A talks to someone you have unlocked. **TALK** lists what that person can answer now, new topics first; a topic about someone, something you like or a place asks you to choose which. Their answers depend on how well they know you (the trust tiers STRANGER, ACQUAINTED, TRUSTED, CLOSE, BONDED), on what you told them in PROFILE and on what happened in your last missions. Talking earns trust, +1 the first time you use a topic with a person in a run, for at most three topics a person; a missing lines file on the disc leaves them speechless. While you fly, your seated team speaks in the chat in their own words.

**ARCHIVE** (the CODEX's second section) keeps the outpost's writing for you to read again: the opening (listed once it has played), THE CONTRACTS page that follows it, a report and a diary page for every contract you clear (27), THE DEEPER DEBRIS once contract 14 is cleared and THE LONG WATCH once contract 27 is; an entry you have not earned yet reads ???. A reads one in the reader: it scrolls by itself (a line about every 1.4 seconds), UP / DOWN scroll by hand (the D-pad, the stick, and on a DUAL STICK pad the right stick, faster the further you push it; holding repeats and the text stops at both ends) and pause the scroll, A pauses and resumes it, B leaves; reading one to the end the first time clears NEW and pays 25 SUPPLY, reading it again pays nothing, and leaving early keeps it NEW. Some reports play by themselves right after the first clear of their contract. The opening plays once, right after you finish PROFILE for the first time. **Music of the reader:** the opening plays her song A ROOM WITH A DOOR (looped under the whole
opening, fading out at its end); THE LONG WATCH plays her end theme of the same name, once; a few of the saddest pages play A ROOM WITH A DOOR, UNDER COVER OF NIGHT, THE MAW:
LONG ENCOUNTER or ENDING; every other page plays the reader's usual theme. A song that is not on the disc in the drive gives way to that usual theme, or to the menu's music. Clearing contract 27 the first time brings the simulator online and adds CHIEF (SIM) to the ROSTER, announced on a page before the ARMOUR UP page.

- **ARENA**: PURGATORY (the arena below) or **TERMINUS**, a second, tighter arena (departure, not in Halo): the barrier 43 m out (PURGATORY 18), enemies appear 34 m out, the pickup ring 12 m
  from the start, a dark slate floor fading to black, a red-violet barrier glow. Fewer props (the same models), the same waves and scoring; both discs offer both.
  **Real-level arenas** (departure): after the two flat ones, ARENA offers two pieces of the map that hosts your side, with that level's own ground, ramps, structures, scenery and
  lighting, the barrier **67 m** out round them and Halo's own gravity. On the Silent Cartographer (COVENANT on disc 1): **BEACHHEAD**, the landing beach under the Forerunner pylons
  and their stairs and decks, and **HIGH GROUND**, the plateau with its structure and slopes down to the shore. On Two Betrayals (disc 2, and FLOOD on disc 1): **ICEFALL**, the snow
  canyon with its cliffs and rock terraces, and **WHITEOUT**, the open snow bowl by a Forerunner door. BEACHHEAD and ICEFALL play like PURGATORY (its music), HIGH GROUND and
  WHITEOUT like TERMINUS (its music and MAYHEM wave 10, without the half gravity). The Warthog and the Ghost drive on their open ground. So a host offers four arenas, the Halo 2 war games (below), and the mission arenas.
  **LOCKOUT** (departure, from Halo 2): a war game on the Halo 2 multiplayer map of that name, converted for the port: a tight structure of stairs, decks and narrow lanes under the snow, the barrier 67 m out,
  PURGATORY's music and Halo's own gravity. Both discs offer it on the host that carries it. It shows the map's base colours and its lighting only, and its footsteps make no sound yet.
  **ZANZIBAR** (departure, from Halo 2): the war game on the sunlit beach map of that name, converted the same way: a seawall, a beach, ramps and decks, open enough for the Warthog and the Ghost; the barrier
  67 m out, PURGATORY's music, Halo's own gravity. Its big wheel, gate and crane are not in yet.
  **MIDSHIP** (departure, from Halo 2): the war game on the Halo 2 map of that name, converted the same way: a small hall round a central pillar, with ramps, panels of glass and light; the barrier 67 m out,
  PURGATORY's music, Halo's own gravity. A tight map: expect close fights.
  **IVORY TOWER** (departure, from Halo 2): the war game on the Halo 2 map of that name, converted the same way: a park of concrete blocks, a pool and glass; the barrier 67 m out,
  PURGATORY's music, Halo's own gravity. The biggest and heaviest of the war games: a lower frame rate than the others is likely, FRAME RATE 60 helps.
  Story contract locations are separate from the custom ARENA row. The old contract-only flat rooms (SALT PAN, KESTREL YARD, VARGA RING, LOW CAIRN, DEAD LIGHT and flat LANDFALL) are not listed here.
  **Half gravity**: the gravity is halved for you, the enemies, bullets with drop, grenades, shell casings, sparks and dust (Halo has one fixed gravity; this is a departure): you jump twice as high and stay
  up twice as long (about 1.8 m, 1.7 s against 0.9 m, 0.9 s), grenades throw twice as far, falls are gentler.
  **MAYHEM**: from wave 10 on (TERMINUS only) the wave goes wild: **48 enemies** instead of 36, one every 0.4 s in bursts of three, up to **16 alive** (12 in every other wave); about a fifth of them are
  **giants** (the side's smallest unit at 2.4 to 5 times its size, slow, four times the health, at most 4 at a time), up to 4 are carriers, the rest are a little bigger or smaller than usual. The screen says MAYHEM!
  Scoring is unchanged. High scores remember the arena.

- **FIGHT / START**: the row opens a page. FIGHT (LEFT / RIGHT) picks what the waves are made of: **FLOOD** (both discs),
  **COVENANT** or **QUARANTINE** (Covenant, Flood and a few sentinels together; both discs, on Two Betrayals, else the Maw; OUTPOST only); a side the inserted disc cannot host says which disc has it (On disc 2: START asks for it.), and START then asks for that disc (B: back to the page); a side no disc has says Not on this disc. START begins. The **host map** (its sky, floor, props, enemies, weapons, music): on disc 2 both sides fight on
  Two Betrayals (c40); on disc 1 FLOOD fights on Two Betrayals too (disc 1 carries only the Two Betrayals data OUTPOST FIREFIGHT reads; it is still a disc 2 campaign map) and COVENANT on the
  Silent Cartographer.
- **DIFFICULTY** (departure: Halo's four words, not Halo's difficulty code): **EASY**, **NORMAL** (the default), **HEROIC** or **LEGENDARY**, LEFT / RIGHT, remembered in HALOFIRE.
  **NORMAL** is the fight described below, number for number; on the other three a wave's enemy count is rounded to whole enemies and its threat (see Waves) grows or shrinks with the count, so the extra
  enemies are the wave's usual mix. The damage change is added to the wave's share (40 % in wave 1 ... full from wave 9). **EASY**: 10 % fewer enemies a wave, 10 % more time between them, you take 5 % of full
  damage less a hit (wave 1: 35 %; never under 25 %); points x 0.80. **HEROIC**: 15 % more enemies a wave, 10 % less time between them, you take an extra 5 % of full damage a hit (never over the full
  damage, so the same as NORMAL from wave 9), enemies have 10 % more health and shield, the stronger kinds and weapons come one wave sooner (stealth elites from wave 5); points x 1.15. **LEGENDARY**: 30 % more
  enemies a wave, 20 % less time between them, you take an extra 10 % of full damage a hit (never over the full damage, so the same as NORMAL from wave 9), enemies have 25 % more health and shield,
  the stronger kinds and weapons come two waves sooner, up to **14 alive** at once; points x 1.30. Your armour, the base and your squad never change the difficulty. Each wave's points (the one you die in too) are
  multiplied once, rounded to the nearest point. Custom FIREFIGHT always uses this setting. Story contracts are launched from STORY, never from this page.
- **FRAME RATE**: **60** (the default) or **30** (departure: Halo runs at 30). **60**: for that run only, every video option is the **PERFORMANCE**
  preset's (resolution 640x480, anti-aliasing off, and the rest of the Performance column of Presets in Video settings) and a frame is drawn every
  screen refresh, up to **60 fps**; screen shape and HUD margin stay yours. Changes made in the pause menu's VIDEO pages during that run last for the run
  only. Your saved settings are not changed and nothing is written to HALOCFG for it. 60 is the most it can show, not a promise: crowded waves (12 alive,
  14 on LEGENDARY, 16 in MAYHEM) cannot always keep it. Then the run does not jump between 60 and 30: after 3 late frames in half a second it holds a
  **steady 30**, and it tries 60 again only after **2 seconds** in which every frame had room to spare (if 60 fails again at once it waits 4, 8, up to
  **16 seconds**). The game runs at the same speed either way. The game itself still ticks 30 times a second, so 60 smooths the camera,
  aim, weapon and particles, not the enemies. **30**: your own video settings and FRAME RATE setting, as in the campaign. The choice is remembered in HALOFIRE.
  With DEBUG INFO on, a line under the score shows the mode (60, 60>30 while it holds 30, or 30), fps, the frame time in ms (and its busy part), the worst frame, enemies alive against the cap.
- **PLAYERS**: **1** to **4**, default **2** (remembered in HALOFIRE). The other players are your teammates: they are the recruited bots in your ROSTER seats, so the row never goes past 1 plus the bots you have seated (**1** only, alone, with none; a stored 4 shows as the bots you have), and its note names them ("2: you and 1 bot: REEF.", then REEF and KILN, then all three) and says to recruit or seat more on ROSTER while a seat is empty. Without OUTPOST the three companions are fixed: **2** adds REEF (Blue), **3** adds KILN
  (Red), **4** adds QUILL (White); **1** is you alone. A bot follows you (about 18 m), shoots what it sees with its own gun and cannot hurt you. When you die with a bot alive you are **DOWN for 30 seconds**
  (the countdown shows, the waves go on) and a bot comes to **revive** you: it crouches inside the glowing ring on the ground around you for 5 seconds, and you get up with half your health and shield and
  2 seconds of invulnerability. The countdown stops while someone is crouched in the ring. If the 30 seconds run out, or every bot is down or dead, the run ends as usual. You can revive a downed bot the same way: crouch inside its ring for 5 seconds.
- **Start and the SUPPLY TERMINAL** (departure, not in Halo): you start with the **pistol**, the **assault rifle** (both full) and **2 frag grenades**, nothing else (the ARMOURY can change the second
  weapon and add a third frag grenade). No weapon lies on the ring; it holds grenades, health packs and an ammo box for every gun the terminal sells. You start a few metres behind the **terminal**, the cryo bay's
  computer bank from the Pillar of Autumn, standing at the ring's centre. It is half the size of the cryo bay's bank, see-through (80 % opaque) and not solid: you, the enemies and every shot pass through it. A green glow, like a health pack's, lies on the floor under it
  all the time; before wave 1 and in the 12 seconds between waves a green light also stands over it. The terminal works in a wave too. Stand within **3 m** of it on foot (not in a vehicle or a turret) and
  press the button the prompt names (**X TO USE TERMINAL** on the default pad: the reload / pick up button) to open its menu. **The game is never paused** while the menu is open
  (so a friend playing with you is not stopped): the fight goes on and you can be hit. Three tabs, LT / RT (or LEFT / RIGHT): **WEAPONS** (pistol 5, assault rifle 10, plasma pistol 10, shotgun 20, plasma rifle 20,
  needler 20, sniper rifle 35, rocket launcher 60 SUPPLY; only the weapons that map has) **VEHICLES** (Warthog 40, and Ghost 50 on a COVENANT run whose map has one) and **GEAR** (the selected row's note under the list): **BIOFOAM** 250, at most 3 bought a run (on **Easy** every run starts with 1 more, free): when you die holding a charge you are down, friends alive or not, with the 30 second countdown; press the button the prompt names (**X  BIOFOAM  GET UP** on the default pad, with the charges left) to get up where you fell with half health and shield, 2 seconds safe and the overshield, or wait for a friend's revive and keep the charge (one charge each get-up; a fall into the void is no get-up); **OVERSHIELD** 150: the overshield now, refused while your shield is already over full or charging. UP / DOWN picks,
  A buys, B or START closes. The price is paid at once from your **BALANCE**: your saved SUPPLY plus the SUPPLY crates taken this run (the run's own SUPPLY, score / 100 and the clear bonuses, is paid
  only when the run ends). A row you cannot afford is grey; a weapon you carry reads CARRIED. A weapon comes full; with two carried, the one in your hand drops at your feet, as a swap. A vehicle
  appears on the nearest clear spot of the vehicle ring, facing out; one of each kind at a time and two bought vehicles at most. What you buy lasts for that run only.
- **Waves**: **30 seconds** after the start wave 1 comes (the clock is on the screen), then 10 waves. Wave *w* makes **2 + 2w**
  enemies and no more (4 in wave 1, 6, 8 ... 22 in wave 10), one every **3.95 s** in wave 1 down to one every **1.25 s** in wave 10 (two at a time from
  wave 6), never more than **12 alive at once**. A wave **ends when all its enemies are dead**: **12 seconds** of rest follow, with the ring of
  ammo, grenades and health put out again, then the next wave. (A wave not cleared in 150 seconds lets the next one in, so a stuck enemy cannot stop the run.)
  You take less damage early: **40 %** of it in wave 1, 50, 60, 70, 80, 85, 90, 95 %, the full damage from wave 9. Every enemy knows where you are from the moment it appears, in every wave, and comes for you or for the nearest of your team (they still shoot only when they can see you). Enemies appear on a circle at least **30 m** from you and at least **12 m** from where any of the last **8** appeared, so they come from all sides, never in a pile. The enemies are the campaign's own units, mixed per wave: waves 1-2 are grunts (or infection forms and unarmed Flood) with plasma pistols and pistols, jackals and minor elites from wave 3, heavier elites from
  5, stealth elites from 6, hunters (at most 2, never the first of a wave) from 7, the commander at 10; assault rifles and plasma rifles from wave 3, needlers from 5, shotguns, rocket launchers and fuel rods from 6.
  A wave's threat grows with it (14 points in wave 1, 68 in wave 10; a grunt costs 1, a hunter 8), the count stays 2 + 2w. A unit may carry a lighter weapon than its kind usually does (it fires at that weapon's
  rate). An enemy does not always drop its weapon: only **15 %** of kills drop anything, and then one item: its own
  weapon (**4 %** of kills), a grenade (**2 %**: its own kind, else frag or plasma by its side), an ammo pack with no weapon (**5 %**: for its weapon, else for the one in your hand), or a
  **SUPPLY** crate (**4 %**). What an enemy drops lies for **30 seconds**, blinks for the last 2, then is gone; your own drops, the ring and the health packs never vanish. At most **8** drops lie on
  the ground; a new one replaces the oldest enemy drop first. Flood: infection forms, combat forms with the guns the
  campaign gives them (pistol, plasma pistol, assault rifle, needler, plasma rifle, shotgun, rocket launcher), carriers.
  Covenant: grunts, jackals, elites, hunters (two at a time at most). From wave **8** a Covenant or QUARANTINE run also brings the **sword commander** (an elite with the energy sword) in place of a
  normal elite: up to 1 a wave on EASY and NORMAL, 2 on HEROIC, 3 on LEGENDARY (on a map without the commander, a Spec Ops elite instead). **QUARANTINE**: Covenant, Flood and sentinels in the same wave;
  in free play every wave mixes them differently (sentinels **10 to 25 %** of the wave, the Covenant **30 to 70 %** of the rest, the Flood the remainder); a contract has its own fixed mix. The Covenant and
  the Flood in it get stronger by wave just as in their own runs. Sentinels and sword commanders are **specials**: together, at most **1** alive at once on EASY and NORMAL, **2** on HEROIC, **3** on
  LEGENDARY; the others wait their turn. A sentinel kill counts **three kills** in the wave's score. Sentinels: sentinels (80 health), major sentinels (120) from wave 4, shielded sentinels (60 to 80 health and as much shield) from wave 6. They **fly**:
  each holds its own height, **3.7 to 8 m** over the floor (higher over you when you stand on something), keeps **15 to 24 m** from what it is shooting and slides **6 m** left and right between bursts,
  at up to **7 m/s**; their beam reaches **37 m**. One that lost you flies to where it last saw you. They drop nothing. The ring of pickups is full again at the start of every wave.
- **Score**: each wave scores **wave x kills in the wave (a sentinel counts 3) + health at its end (0 to 100) x style points x 0.14**, and the run is
  the sum (each wave's score times the DIFFICULTY's points factor, x 1.00 on NORMAL). Style: headshot 3, melee 2, grenade kill 2, airborne 2 (you or the enemy off the ground), a weapon taken from an
  enemy +1, a multikill (a kill within 3 s of the last) +1 each kill after the first, a wave with no damage taken +10 (the
  roadkill, 4, needs a vehicle and does not score here). The callouts (HEADSHOT +3, MULTIKILL +1, ...) show on the screen.
  Example: wave 3, 14 kills, 80 health, 12 style = 3 x 14 + 80 x 12 x 0.14 = 176.
- **CODEX > PEOPLE**: the three original companion cards (REEF, KILN, QUILL) are part of the hub's 21-person list, with trust and TALK. No separate CODEX row appears on the release FIREFIGHT page. Without OUTPOST, the standalone three-bot CODEX remains.
- **HIGH SCORES**: the OUTPOST FIREFIGHT page's last row lists your **best sixteen runs** by score (a tie ranks below the older run; the seventeenth best is dropped, so the list never grows). The list shows the score, the match's
  players (**1H 1B** = 1 human and 1 bot, as the match started), the wave reached (a star: all 10 waves cleared) and the difficulty's first letter (**E**, **N**, **H**, **L**; a run from
  before the DIFFICULTY row reads N); the card shows the side you fought, the difficulty in full, whether it went on into endless, the **time survived**, the kills and the
  **favourite weapon** (the one you fired most). A run is kept when you die, when you finish after the victory, or when you choose QUIT RUN in the START menu during a wave
  (that wave counts as it stands); a run that never reached wave 1 is not kept. The table is its own VMU file, **HALOFIRE** (492 bytes at most, two blocks, the same size however many runs it holds), written when
  a run changes it; settings and the campaign save are not touched. With no memory card the page says "No VMU: scores not saved" and the table lasts until you switch off.
- **End**: clearing wave 10 is **VICTORY**: A goes on (ENDLESS: wave 11 and up, the same rules), B finishes. Dying shows GAME
  OVER with the wave and the score for 2.5 seconds (when every player is down or dead, or the 30 seconds of being down run out). Both end on the **CARNAGE REPORT** (below). After a death the
  report has two buttons under it: **RETRY** starts a fresh run at once with the same side, arena and PLAYERS, **MAIN MENU** (or B) leaves to the OUTPOST FIREFIGHT page (LEFT / RIGHT choose, A
  selects, after half a second). After VICTORY, A or B leaves to the OUTPOST FIREFIGHT page as before.
- **CARNAGE REPORT**: the end-of-run screen, after GAME OVER or after VICTORY's finish (not after QUIT RUN in the START menu). It is the menus' own look (the same fonts, grey
  plates and colours as HIGH SCORES) drawn with flat quads and text only: **no picture, nothing on the disc**. The title says RUN SUMMARY, the arena, the side and VICTORY or
  GAME OVER, and NEW HIGH SCORE #n when the run made the list. **PLAYERS** (left, top): you and your allies in their armour colours, ranked by kills, with SCORE (yours), KILLS and DOWNS; the best KILLS is lit. **Under it**: WAVE (ENDLESS past 10), TIME, HEADSHOTS, MELEE KILLS, GRENADE KILLS, MULTIKILLS (chains of two or more kills each within 3 seconds), BEST CHAIN (the longest chain), ACCURACY (hits over shots fired, at most 100 %: a shotgun blast can hit more than once), DAMAGE TAKEN (percent of one full health and shield bar; a full bar lost is 100, healing is not subtracted), TOP WEAPON (the most kills) and your FAVOURITE (the most fired). **CHAT LOG** (right): the last 12 lines your allies said, newest at the bottom, in their armour colours; the chat goes on while the report is up (and in the pause menu's CARNAGE tab), and when the box is full the oldest line falls off the top (the pause menu's CHAT LOG tab keeps the last 24). A or B (Enter or Esc on the keyboard) continues, after half a second so a held button is no press.
  The original game's counterpart is the multiplayer-only postgame carnage report (place, name, score, kills, assists, deaths); a run here has one life and no assists.

- **PURGATORY**: an arena with no end inside its barrier. The barrier is a circle of **55 m** (about 55 m, ten seconds of
  running): a blue wall that only shows within 9 m of it and glows brighter the closer you are; you cannot pass it. The
  floor is a steel plate taken from the map that hosts the mode (one tiling picture of that map's own level: the Maw's "lt steel", the Silent Cartographer's and Two Betrayals' "metal plate floor"; one repeat
  every 9 m; a plain colour if the map lacks it); the sky is the sky of the map that hosts the mode (Two Betrayals', the Maw's or the Silent Cartographer's).
- **Props**: every prop is a real model of the host map, none is a flat box, and every one is solid. About **40** stand in the PURGATORY arena (about 29 in TERMINUS), made from a random **seed** (printed on the serial log,
  `FIREFIGHT PURGATORY seed`), so a seed always builds the same arena; none stands within 9 m of the start or on a pickup, none overlaps another, and a prop can be turned any way. About **17** of them are **cover**: 8 short walls of 2 or 3 low props of one kind, halfway out from the centre, bent round so you can crouch behind one and be hidden from the middle and the sides. Ten kinds on the Maw (the Pillar of Autumn's
  small and large barricades, the barricade with a visor and with a gap, an oxy tank, two computer banks, a gun rack and a field generator) and ten on the Silent Cartographer (a storage crate, two fallen trunks, two stumps,
  three boulders, an uplink and a field generator) and up to ten on Two Betrayals (a storage crate, three Covenant metal blocks, two boulders, a small
  snow pine, two snow bushes and a field generator; a kind that has no collision shape in the map's data is left out); the field generator and the uplink are at most 2 in an arena. The nearest props are drawn and solid, at most 28 of them
  (nearest first), with margin so a prop does not appear and vanish as you walk; everything within 12 m of you is always there. You cannot walk, jump or shoot through one, and if one comes up round you (or you or a bot spawn inside one) you are walked out of it in a few ticks, never stuck; a bullet meets the model's own collision shape (it passes through
  the gap of the barricade with a gap), a body meets the model's bounding box.
- **Ammo**: generous on purpose. You start with the pistol and the assault rifle, both full (pistol 12 + 108, rifle 60 + 540) and two frag grenades. A weapon lying on the floor carries a FULL reserve (the weapon's maximum: pistol 120, assault rifle 600, shotgun 60, rocket launcher 8, needler 80;
  the plasma weapons are batteries), an outer ring of **ammo boxes** gives half the maximum each (pistol 60, rifle 300, shotgun 30, rocket 4, needler 40), and the whole ring is put out again at the start of every wave. A weapon an enemy drops is full:
  its whole magazine and half its maximum in reserve (a battery weapon is fresh).
- **Weapons**: a ring of pickups lies 15 m from the start: the weapons the host map really has, 2 grenade kinds and 2 health
  packs. You start with the pistol and 2 frag grenades. Two Betrayals (host c40, disc 2): all eight (pistol, assault rifle, plasma pistol, plasma rifle,
  needler, shotgun, sniper rifle, rocket launcher), FLOOD on disc 1 too. The Maw (host d40, an older disc 1): pistol, assault rifle, plasma pistol, plasma rifle,
  needler, shotgun, rocket launcher (the Maw's data has no sniper rifle). The Silent Cartographer (host b30, COVENANT on disc 1): pistol, assault rifle, plasma
  pistol, plasma rifle, needler, rocket launcher (the Silent Cartographer's data has no shotgun and no sniper rifle). A weapon
  appears only when the host map's data holds both its model and its first person model.
- **Pickups, what they are**: every pickup lying in the arena (the ring, the drops of the dead, the wave-end loot) rests on the ground as in the campaign: the weapon's, the ammo box's, the health pack's or
  the grenade's own picture. A tall coloured **beam** marks each one until you take it, and a soft **glow** of the same colour lies on the floor under it: **green** health, **blue** shield, **orange** grenades,
  **white** weapons, **yellow** ammo, **violet** SUPPLY (the pause menu's ITEMS tab lists the other five colours and their icons). A **SUPPLY** crate is taken by walking over it: **+5 SUPPLY** for OUTPOST's base, paid at the end of the run with the run's own SUPPLY (a "SUPPLY +5" callout and an ammo pickup clack say you took it). When you are within **9 m** of a pickup a small **icon** floats just above it (a red cross for health, a shield, a grenade green
  or blue, the bullets, shells, rocket, battery or needles of the weapon an ammo box feeds, and for a weapon its own silhouette) with its name under the icon (HEALTH, AR AMMO, ROCKETS, SHELLS, PLASMA CELL, SHOTGUN ...); both fade in as
  you walk up. The small orange flecks that jump off a wall or the floor where a bullet lands are impact sparks, not pickups; in a run they are smaller (60 %) and redder than before.
- **Music**: through the campaign's sound, at the MUSIC setting; the same in a free FIREFIGHT run, an OUTPOST contract and PRACTICE on the SHOOTING RANGE. The enemy picks the song:
  **COVENANT** plays "HOLD THE DOOR", **FLOOD** plays "THE WELD GIVES WAY", **QUARANTINE** (the mix) plays the two in turn, one straight into the other. The song loops for the
  whole run without a gap and never starts again between waves. On **TERMINUS**, "No God Amongst Men" takes over from wave 8 (8, 9, 10 and the endless waves). Her songs are
  copied once on each disc for the fights (mono, 32000 Hz). A disc without that copy plays the map's own looping music instead.
- **Third person** (departure: Halo has no on-foot third person): the camera sits close over the right shoulder (as in Mass Effect 2), 1.7 m behind, 0.6 m beside and 0.3 m above your eye, and follows
  you: turning and looking up or down move it at once (no lag), standing still it stays put, running it trails a little (about 1.4 m at a run, never more) and
  catches up within half a second of a stop; while a zoom level is on (the ZOOM button) the camera moves onto the weapon's firing point, 0.3 m behind it, so the
  zoom is centred where the weapon fires from (the sniper rifle, the rocket launcher, the pistol), not on your shoulder. It goes to the left shoulder by itself when a wall or prop is close on the right, and is pulled in by the arena and its props. Your shots, grenades
  and melee go to what is under the reticle (the red reticle means that target), never bending more than 25 degrees from where you face. You see the Chief, not his hands: he faces
  where you aim, walks forward, back and sideways with the stick (when the map's data has those clips), steps when you turn fast standing still, and plays the grenade throw (the
  grenade leaves 0.27 s after the button, at the throw's release frame, as in Halo) and the melee swing when the data has them (the melee and turning clips are a small FIREFIGHT-only file, about 30 KB per host map,
  read only in OUTPOST FIREFIGHT). The zoom view of the sniper and the scope overlays are off in this view. START does not pause (see PAUSE below).

- **DRAW DISTANCE** and **OBJECT DISTANCE**: in FIREFIGHT the world's DRAW DISTANCE is fixed at **30%** whatever the quality, and everything in the arena (enemies, your allies, the vehicles)
  is drawn out to at least **122 m** at every quality (an arena is 85 to 110 m across), more when OBJECT DISTANCE asks for more. Every one of them fades in over the last 18 m of that
  distance, and out again, instead of popping (your own vehicle excepted). **Props are different: every prop of the arena is always drawn, whatever the distance, with no fade**, so a
  shot never stops on something you cannot see; so are the weapons, ammo and health lying on the floor, and neither they nor the vehicles are left out when the enemies and props fill the frame. **Props, weapons on the ground and vehicles are always drawn in their simplest version** in these modes, whatever OBJECT DETAIL says, and so are **the enemies** (your allies and your own body keep OBJECT DETAIL). Your saved settings are not changed.
- **VIDEO in a run**: the pause menu's main page has no **VIDEO** row while an OUTPOST contract or FIREFIGHT run is going (the row is not listed, not greyed). VIDEO stays on the title's main menu.
- **PAUSE**: START does **not** stop the game, as in Halo's multiplayer (departure: Halo pauses a solo game). It opens a menu over the running fight: the enemies,
  your allies, the waves, the clock and the music go on, and you stand still and can be hurt or downed while it is open. **LT / RT** change the tab: **CONTROLS** (what each
  button does in your control scheme), **CHAT LOG** (the last 24 chat lines), **WAVE** (the wave, enemies alive against the cap, seconds to the next wave, score, kills, time,
  side, arena, frame rate and your allies), **ITEMS** (every pickup icon, its light colour and the one line legend), **CARNAGE** (the run so far). **LEFT / RIGHT** and **A**: **RESUME**, **SETTINGS** (the usual settings pages, still over the
  running game; what you change is saved after the run, on the main menu), **QUIT RUN** (the run is kept on the list as it stands, then the OUTPOST FIREFIGHT page). **B** or **START** goes back to the fight.
- **ALLY CHAT**: your allies REEF (blue), KILN (red) and QUILL (white) talk to you in the bottom left: the last 5 lines, each shown for 8 seconds and fading over 1.5 (the pause menu's CHAT LOG
  tab keeps the last 24, the CARNAGE REPORT shows the last 12). They speak about the fight (your kills, headshots and multikills, a new wave, the last wave, big enemies and carriers, a weapon you
  pick up, low health, running dry, being downed or revived, victory and game over) and each keeps its own manner; a downed ally only cries for help. **Type to them** on a
  keyboard: **T** or **Enter** opens a line (up to 40 characters), **Enter** sends, **Esc** cancels; they understand plain words ("get close", "cover me", "hold here", "drive", "thanks") and answer
  in character. Start a line with a name to send it to one of them (a first name, surname, call sign, colour, or a short form such as "tam", "rez" or "sorr"), otherwise all three answer. **On the
  pad**, HOLD the chat button (**B** where B is only your melee button, as on DUAL STICK and CLASSIC: a quick tap of B is still the melee, a hold of a third of a second opens the wheel; on SOUTHPAW B walks, so there it is the first D-pad direction your scheme does not use, or START held for a third of a second, a quick START tap being the menu), pick one of eight
  orders with the stick (FOLLOW ME, COVER ME, ATTACK, HELP ME, HOLD, GO AWAY, THANKS, NICE), LEFT / RIGHT chooses who gets it, release sends it, **B** cancels. The orders are real: your allies
  stay closer or farther, take cover, hold, push or revive you first. The CONTROLS tab of the pause menu and the BUTTON GUIDE show the chat button for your scheme.
  The first three waves of a run also show a line low on the screen that names it ("HOLD B: CHAT WHEEL   (A QUICK TAP: MELEE)", "HOLD START: CHAT WHEEL   (A QUICK TAP: MENU)" or "HOLD D-PAD UP: CHAT WHEEL   (START: MENU)"), and while you hold B or START
  a small CHAT WHEEL bar fills for a third of a second: let go before it is full and B is the melee (START opens the menu) instead. With a keyboard beside the pad the same line adds
  "KEYBOARD ON PORT B: PRESS T TO CHAT" (the port it was found on): T or Enter then opens the typing line.
- **WAVE PLATE**: a dark plate at the top of the screen is always there: "WAVE 3 OF 10" and the enemies left, the score and the kills; before the first wave "GET READY  WAVE 1 IN 5"; between waves
  "WAVE 3 CLEARED  NEXT WAVE IN 8"; MAYHEM and ENDLESS say so. When **three enemies or fewer** are left and none is still to arrive, each gets an orange marker: a pointer over its head with the
  distance in metres when it is on the screen, an arrow on the screen edge when it is not (seen through walls, so the last ones are found fast).
- **NAME TAGS**: every ally's name floats over its head in its armour colour (REEF blue, KILN red, QUILL white, another player's callsign), with a drop shadow so it reads on any floor. A tag is at full strength up to 55 m,
  fades out by 91 m, and is left out when its owner is behind you or off the screen; a downed ally keeps a dim tag, a dead one has none, and your own tag is never shown (in third person it appears only while you
  type). At most 7 tags are drawn, the nearest. Tags are not hidden behind walls. Halo 2 floats names over allies; Halo: CE does not. **TYPING DOTS**: while an ally is typing, or about to answer (its line is queued),
  three dots walk over its tag (one, two, three lit, a step every quarter second) and stop the very frame its line appears or is dropped; over your own head they show while your chat line is open.
- **HIT DIRECTION**: when something hurts you, a red arrow appears on the screen edge at the direction the shot came from, all the way round (in front, behind, either side), in first and third
  person, and it turns with you as you turn. One arrow per direction (a second hit from about the same way refreshes it), up to four at once, full for one second and gone by one and a half.
  Halo: CE has four fixed arrows (top, left, bottom, right, one second) that the campaign keeps; here they are replaced by these. An **ENEMY MUZZLE FLASH** (a big bright flash, about five times the size of yours,
  orange for bullets and blue for plasma, a tenth of a second) shows at every enemy gun that fires within 45 world units, so you can see who is shooting.

Controls: [CONTROLS.md](CONTROLS.md#outpost-firefight-controls).

## MULTIPLAYER (disc 3: against bots)

MAIN MENU > MULTIPLAYER starts the multiplayer half: from disc 1 or 2 it asks for disc 3 (B goes back), on a single image of both it starts at once after a few seconds of black. CAMPAIGN or OUTPOST FIREFIGHT on the multiplayer main menu goes back the same way (disc 1). A single image without multiplayer says so. Halo's own multiplayer is a network game; here it is offline, you against bots
(a departure from OpenCE). Not over a running campaign. Your picks last until the console is switched off; your CUSTOMISE name and colour and the two CROSSPLAY choices are saved.

**MULTIPLAYER** lists the kinds of match, then your own rows (the cursor comes back to the row you left; B goes to the main menu):

| Row | What it does |
|---|---|
| FIND MATCH | internet matches: JOIN (the match list: REFRESH, DIRECT CONNECT, the open matches; a listed match shows no address), HOST (SET UP MATCH, no bots; lists your match, needs the online setup on a VMU) |
| LOCAL (LAN) | consoles on the same network: CROSSPLAY (NONE: Dreamcast consoles only, bots and every map; PC: no bots, only maps PC players have; saved, its own), JOIN (JOIN BY ADDRESS: type the other console's address), HOST (SET UP MATCH; the HOST page shows this console's address on your network) |
| HEAD-TO-HEAD (IP) | one other console by its address: ADDRESS, PORT, JOIN, HOST (SET UP MATCH; the HOST page asks your router, then a public address service, for your public address) |
| CUSTOMISE | opens your page: NAME (up to 8 characters, its own: your OUTPOST callsign is not changed; SPARTAN when empty), COLOUR (WHITE, BLACK, RED, BLUE, GRAY, YELLOW, GREEN, PINK, PURPLE, CYAN, COBALT, ORANGE, TEAL, SAGE, BROWN, TAN, MAROON, SALMON; team games use the team colour; default a random one of the first three), SEX (MALE, FEMALE: your voice and build; its own, change it any time; it starts as your OUTPOST profile's, which it never changes), DONE. The name and colour are saved |
| GAME OPTIONS | DEFAULT or CUSTOM: opens the hub (below) |

A faint row takes the cursor but A and LEFT / RIGHT do nothing on it. The multiplayer version is at the bottom right of every multiplayer page.

**SET UP MATCH** (HOST on FIND MATCH, LOCAL (LAN) or HEAD-TO-HEAD (IP); B goes back to HOST):

| Row | Values | Default |
|---|---|---|
| GAME TYPE | SLAYER (every player for themselves), TEAM SLAYER (Red against Blue) | SLAYER |
| MAP | BATTLE CREEK, SIDEWINDER, DAMNATION, RAT RACE, PRISONER, HANG 'EM HIGH, CHILL OUT, DERELICT, BOARDING ACTION, BLOOD GULCH, WIZARD, CHIRON TL34, LONGEST (Halo's own list order), then MIDSHIP, LOCKOUT, IVORY TOWER (from Halo 2: some weapons swapped for their closest match) | BLOOD GULCH |
| CROSSPLAY | NONE, PC (LOCAL (LAN) only: the same choice as on its page). PC: no bots, only the 13 Halo maps | NONE |
| BOTS | 0 to 7 (up to 8 players); 0 and faint with crossplay (your count is kept) | 3 |
| TEAM | RED, BLUE (TEAM SLAYER only; bots split across both teams) | RED |
| SCORE | 10, 15, 25, 50 kills to win; a new GAME TYPE takes its standard: SLAYER 15, TEAM SLAYER 50 | 15 |
| BOT SKILL | EASY (react in 0.8 s), NORMAL (0.5 s), HEROIC (0.33 s), LEGENDARY (0.23 s); faint with BOTS | NORMAL |
| VEHICLES | ON, OFF; faint on a map without vehicles. Same choice as GAME OPTIONS, VEHICLE SET. With a dial-up console in the match: ON holds 2 players, OFF holds 4, bots count | the game type's own |
| JOIN IN PROGRESS | ON (new players can join while the match runs), OFF; faint in a match with no network rules or with crossplay. A dropped player may come back within 120 s either way | ON |
| GAME OPTIONS | DEFAULT or CUSTOM: the same hub as on MULTIPLAYER | DEFAULT |
| START | opens the match on HOST and waits for a player | |

With crossplay (PC), MAP steps over MIDSHIP, LOCKOUT and IVORY TOWER (a PC does not have them); one already set shows faint, "Not available during crossplay.", and START does nothing until you pick another.

On HOST, START with nobody joined is a match against bots on this console ("Alone, it is you and the bots."; with crossplay, no bots: "Nobody has joined."): the connection closes first, then it asks for disc 3 if another disc is in the drive. With a player joined START is faint until both consoles have checked their game files, then it starts the two-console match.

A network match plays SLAYER, TEAM SLAYER, CTF, ODDBALL, KING, CRAZY KING or RACE, with a listed score, on any match map, with the standard rules (GAME OPTIONS apply to bot matches only). Any other setup: START on LOCAL (LAN) or HEAD-TO-HEAD (IP) goes straight to a match against bots; on FIND MATCH it is faint and says why.

**GAME OPTIONS** (kept until the console is switched off or the disc is changed; not saved): the hub lists the game type's rules (SLAYER), PLAYERS, ITEMS, INDICATORS, DREAMCAST and RESTORE DEFAULTS (A restores every page; each page has its own). A opens a page; LEFT / RIGHT change a row at once; B goes back to the row you left. A row shown faint with one value does nothing in a match and is skipped.
PLAYERS: LIVES (INFINITE, 1, 3, 5), HEALTH (50 to 400 %), RESPAWN TIME (INSTANT, 5, 10, 15 S), RESPAWN GROWTH, ODD MAN OUT, SUICIDE PENALTY (SHIELDS and INVISIBLE PLAYERS are faint). SLAYER: DEATH BONUS, KILL PENALTY, KILLS TO WIN (the same as SCORE) and TEAM PLAY (the same as GAME TYPE). ITEMS and INDICATORS are all faint. DREAMCAST: OBJECT DETAIL, DRAW DISTANCE, OBJECT DISTANCE, DETAIL DISTANCE, OBJECT SHADOWS, PARTICLES, VEHICLE PARTICLES: the SETTINGS > VIDEO rows, one value in two places.

**Network play (two consoles, a departure: Halo lists the games on the local network; here you type the host's address).** Needs a Broadband Adapter
or the modem (dial-up, through a DreamPi). START on SET UP MATCH starts the connection at once (dial-up: about 30 seconds). On HEAD-TO-HEAD (IP) the HOST page shows your public ADDRESS and the port (5150): it asks your router first, and if that fails sends one small request to a public address service (Cloudflare, then Google), which sees only your public address. On LOCAL (LAN) it shows this console's address on your network. A match listed on FIND MATCH shows no address. The other player types them on JOIN BY ADDRESS or HEAD-TO-HEAD (IP): ADDRESS and PORT are digits (A to edit, up/down the digit, left/right the next one, A or B when done), then
A on JOIN. The address typed lasts until the console is switched off (it is not saved). Over the internet the host's router must pass port 5150 to the host console. Two players, no bots; the game type, map and score are the
host's, and the JOIN page shows them once joined.

The dot at the top right while connected: green, amber or red with 1 to 3 bars is how good the connection is (BBA: under 80 ms green, under 200 ms
amber; dial-up: under 250 ms, under 450 ms), with the round trip in ms. It blinks while connecting or joining. CONNECTION LOST (red) when the line
drops or the other console goes silent for 15 seconds: nothing retries by itself, HOST or JOIN again. Every failure shows a box with the reason (CANNOT JOIN, NO NETWORK, CANNOT HOST or CONNECTION LOST: a wrong address or port, no answer, a refused join, a different version, no adapter, no dial tone, the port in use); A or B closes it. On the HOST page a plate per player: callsign
(your CUSTOMISE name, else your OUTPOST profile's, SPARTAN when there is none), colour (your team's in TEAM SLAYER), HOST, and the other player's ping.

B on HOST or JOIN ends that game but keeps the connection (no second dial). B on the MULTIPLAYER page with a connection open asks LEAVE MULTIPLAYER:
STAY CONNECTED, or DISCONNECT (hangs up; the other player's game ends too). While connected on dial-up the phone line is busy.

With CROSSPLAY on, FIND MATCH > JOIN lists public games, joinable first: left and right change page. Each row says why it cannot be joined. On a modem the title shows BROADBAND ONLY: the rows stay visible and none can be joined, the official one included. Crossplay needs a broadband adapter; modem players use DCE netcode (HOST and JOIN by address).

Private native test images built with `MP_OPENCE=1` include CROSSPLAY on FIND MATCH, initially OFF. ON connects to the entered native OpenCE PC host for game-file verification, admission and roster display. Shared gameplay is still pending; the page says so and cannot start a match. HOST requires OFF, and ordinary DC mode remains available in the same image. Disconnect before changing modes. B cancels a native connection; returning to MAIN waits for cleanup. This is not retail Halo PC or MCC compatibility, and no native gameplay, WAN or DreamPi acceptance is claimed.

In a match, a tap of START opens the pause menu over the running match: the match does not stop (as in Halo's own multiplayer), the bots keep moving and can still hit you, and you get no input while it is open. Rows: CARNAGE REPORT, RESUME GAME, SETTINGS, QUIT MATCH. B or START resumes. Hold START (or Tab on a keyboard) to see the scores while you play: every player's place, name and score, in TEAM SLAYER red on the left and blue on the right.

CARNAGE REPORT: every player's place, name, score, kills, assists and deaths so far, the best of each column in white (as Halo's postgame report). An assist: you hurt a player someone else killed, with more than 40 % of the killer's damage. In TEAM SLAYER the two team scores come first, the leading team on top, and each name is in its team's colour. A or B goes back to the pause rows. When a match ends, the scores show for 7 seconds with the result, then the report; after 5 seconds A picks the next game (SET UP MATCH) and B quits to the main menu. It waits as long as you like.

TEAM games: a small triangle in your team's colour floats over every teammate at any distance (FRIEND MARKERS on); it shrinks the farther they are, smallest from about 30 m. With RADAR OTHERS on, each teammate's name sits over it, dimmer from 45 m; enemies show no name. In a free for all there is no triangle and every player's name shows (RADAR OTHERS on). Hold your aim on any player within 60 m and their name (11 letters at most) fades in at the top of the screen.

Video in a match: draw distance fixed at 100%, whatever the preset (see [Video settings](#video-settings)).

## RECORDINGS (extras: scene replay)

MAIN MENU > EXTRAS > THEATRE (the RECORDINGS list) is a Halo: DCE extra that is **not in the original Halo** (a departure from OpenCE). The row is faint until you have seen your first cutscene in the campaign, and EXTRAS is not listed over a running game. A plays a scene, B goes back. A scene you have not seen shows as ?????; a scene counts as seen even if you skipped it. CREDITS joins the list after the last level's ending. A replay plays alone: scene changes in the world around it are those of the map's start, and it writes no save.

## ACHIEVEMENTS and SKULLS (extras: profile)

MAIN MENU > EXTRAS > ACHIEVEMENTS is a Halo: DCE extra that is **not in the original Halo** (a departure from OpenCE, which has neither). The page has three blocks, each with its own count at the right: the campaign block shows "n OF 24" (the ten missions, Finish the Fight, one per difficulty, one per skull, Headhunter, Time Paradox and It's Thinking), then **OUTPOST** "n OF 11" and **MULTIPLAYER** "n OF 11". A row you have not earned shows ??? with a line under the list that says what it asks; a finished row shows its name and DONE. Earning one shows a toast with its name and the count of its own block ("n / 24", "n / 11") for four seconds. Finishing a mission or the campaign counts on the difficulty you played; a higher difficulty also earns the lower ones.

**OUTPOST** (earned in OUTPOST only): *Suit Up* (earn your first armour), *Second Skin* (earn your second armour), *The Long Watch* (clear every contract), *Hold the Door* (win a firefight on Legendary), *The Weld Holds* (win every firefight on Legendary), *A Room with a Door* (open your first base), *Load Bearing* (fully upgrade a base), *Forward Outpost* (fully upgrade every base), *Millionaire* (earn a million supply), *Got to Know You* (reach full trust with a teammate) and *Crush Crush* (grow close to a teammate with romance on).

**MULTIPLAYER** (earned in a MULTIPLAYER match, bots count): *Lock and Load* (win a match), *Slayer*, *Capture the Flag*, *King of the Hill*, *Oddball* (win a match of that type) and *Race* (win a Race), *Killtacular* (kill four enemies in quick succession), *Running Riot* (kill ten enemies without dying), *Full House* (win a match of every game type), *Grand Tour* (win a match on every map) and *How Did We Get Here?* (play a match on a Halo 2 map: Midship, Lockout or Ivory Tower). A win counts for you or your team.

*It's Thinking* asks for every other campaign achievement only; the OUTPOST and MULTIPLAYER blocks do not count toward it.

MAIN MENU > EXTRAS > SKULLS lists the skulls found so far, a skull not found yet shows ?. A skull is found in a mission: a small skull, slowly turning, lies where it is found; stand next to it and press the action button (the reload button) to pick it up, and the find shows as a toast. A skull in your hand makes your melee blow three times as strong; it is carried beside your weapon, which stays usable. Hold the action button to put it down, or die and it drops where you fell; it lies there until you pick it up again, and it is only found once. With a skull in hand your gun is put away. Your melee blow hits much harder; grenades work as usual. The six skulls: **Bandanna** (no gun runs out of rounds and no grenade runs out; the magazine still empties and you still reload), **Famine** (what the enemies drop holds half the rounds and half the grenades), **Mythic** (Grunts, Jackals and Elites have twice the health and shield) **Boom** (explosions reach twice as far), **Grunt Birthday Party** (a Grunt you kill with a headshot bursts into confetti, with cheers) and **Piñata** (an enemy you kill with a melee blow drops a plasma grenade, and plasma grenades glow in changing colours). Turn a found skull ON or OFF with A (or left/right); the rest are not changeable here. Skulls apply to the single-player campaign only, and are OFF until you turn them on. **While any skull is ON, achievements are not earned** (finding a skull still counts, as does switching skulls); the page says "Skulls on, achievements off." under the title. The profile is saved to the first memory card (two files, HALOPROF and HALOPRF2, one block each); a corner note, SAVING, shows while it writes.

## DISCOGRAPHY (extras: music player)

MAIN MENU > EXTRAS > DISCOGRAPHY is a Halo: DCE extra that is **not in the original Halo** (a departure from OpenCE, which has no music player). It plays music from the
menu: nothing else is loaded, so it uses no extra video memory and no extra main RAM (the title music's own stream and 256 KB read-ahead are reused). With a campaign
in progress the row is not listed, like the other extras. Leaving the page stops the player and the title music comes back.

- **PLAY ALL** is the first row: every album, back to back, in the order below. Then the albums, one row each; A opens an album's track list, A on a track plays it
  (then NEXT and BACK walk that album only).
- **HALO** (artist Marty O'Donnell): the six whole pieces of Halo's music this port carries, in this order: TITLE THEME, PILLAR OF AUTUMN OPENING, UNDER COVER OF NIGHT,
  THE MAW: LONG ENCOUNTER, ENDING, CREDITS. They are the same files the title screen, ONI DATABASE and the credits already play (no extra disc space). Halo's
  other music exists in the game as loop layers its scripts mix, not as songs, so it is not listed.
- **DC EVOLVED** (one album, her four songs first, then the Grimfel song last). **No God Amongst Men** (Grimfel) is made from its WAV, tracked in `import/music`: run `python tools/import-discography.py`. It writes a 32000 Hz stereo file into
  `assets_build/menu` (24.9 MB, disc 2). To use another WAV, put its full path in `config/config.local` (git-ignored) as `DISCOGRAPHY_NO_GOD`
  (the empty key is in `config/paths.example.cfg`). A song with no WAV is simply not on the disc and not in the list.
  Her four songs (artist Jilted Valkyrie): A ROOM WITH A DOOR (the OUTPOST opening, 3:18), HOLD THE DOOR (the Covenant fights, 2:28), THE WELD GIVES WAY (the Flood
  fights, 2:33) and THE LONG WATCH (the end theme, 3:48). `python tools/assets/outpost_music.py` makes them from her four WAV files (in `import/music`, or the folder
  `OUTPOST_MUSIC_DIR` names) as 22050 Hz stereo files: 17.5, 13.1, 13.5 and 20.1 MB. A ROOM WITH A DOOR and THE LONG WATCH are on both discs; HOLD THE DOOR and
  THE WELD GIVES WAY are listed on disc 2 (the fights play their own copy on both discs).
- **The player** shows the title, the artist, the album, and the time as `M:SS / M:SS`. Five buttons, LEFT / RIGHT to pick, A to press: **BACK** (more than 3 seconds
  into a track it restarts the track, otherwise it goes to the one before), **PLAY / PAUSE**, **NEXT**, **LOOP 1** (repeat this track) and **LOOP ALL** (repeat the album,
  or all albums after PLAY ALL). Both loops are off when the page opens; LOOP 1 and LOOP ALL switch each other off. With no loop, the last track of the list stops and waits at 0:00.
  B goes back one step (the music keeps playing while you browse; B on the first list stops it). The keyboard + mouse scheme uses Enter, Esc and the arrow keys, drawn as key plates.
- Not booted yet: the clock is the stream's position minus what the sound chip has buffered, good to about 0.2 s.

Controls: [CONTROLS.md](CONTROLS.md#discography-controls).

## VMU screens (SETTINGS > CONSOLE > VMU SCREENS)

Two VMUs: VMU 1 is the first VMU found (port A first), VMU 2 the next. Each shows one screen while you play; LEFT / RIGHT or A picks it, RESTORE DEFAULTS puts back LEADERBOARD and CORTANA. Saved with the settings.

| Screen | What it shows |
|---|---|
| LOADOUT | Your guns, ammo and grenades: the gun in hand on a dark bar, the other gun under it, then your frag and plasma grenades (FG-3, PG-4; the type you throw on a dark cell). Ammo is all you carry for that gun (magazine and spare), with leading zeros (AR 459, SPNKR 08); a plasma gun shows its charge (PR 87%). In a vehicle seat without your gun, or while a cutscene camera runs, the gun lines are empty. Changes show within a quarter of a second. |
| CORTANA (VMU 2 default) | Cortana keeps you company. |
| FPS COUNTER | Frames a second, big digits. |

A third or fourth VMU stays dark in a level. Every VMU shows the Halo logo at the title, while loading and at INSERT DISC. With the title debug code the list also offers TRIS / VERTS, POSITION and FRAME TIME; a saved one of those shows the VMU's default on a normal boot and comes back with the code.

# Debug (dev images only)

There are no dev builds. SETTINGS > DEBUG (tabs INFO, RENDER, COMPARE, TOOLS, SKULLS; DEBUG INFO lives here) shows for one session only after the title code (UP UP DOWN DOWN UP UP UP UP on PRESS START); a normal boot has no DEBUG INFO: a saved panel reads OFF; the next boot hides it again, and its rows are off. Every row starts OFF and is saved with the other video settings, except the teleport pick, GODMODE and FREEZE AI (this session only; a small tag shows while those two are on).

| Row | What it does |
|---|---|
| DISABLE VEHICLE CARDS | Banshee, Ghost, Wraith and dropship never turn into a flat picture far away: they draw their simplest model out to the fog. Always so in every mission, and flat pictures (cards) are gone altogether since b11 (this row and DISABLE ALL CARDS change nothing). Takes effect after the next map load. |
| DISABLE ALL CARDS | No flat pictures at all (ships, far props and trees, weapons, characters): things draw their model up close and disappear where the picture used to stand in. Takes effect after the next map load. |
| MEMORY LOG | A screen of what each loading step left free (main, video and sound memory), the sound blocks that did not load, the player body check, the file names freed and the far props loaded. The next map load fills it. |
| LOG ON SCREEN | The last 100 serial log lines on screen, a page every 4 seconds, for screenshots. |
| FORCE RAM LADDER | OFF, L1, L1+L2 or L1+L2+L4: forces the tight-map steps on any map (L1 no character shadow stand-ins, L2 enemies on their Performance model, L4 no room lighting on objects). Takes effect after the next map load. |
| KEEP TAG NAMES | The map's file names stay loaded after the load, so every log line names its file. Takes effect after the next map load. |
| SERIAL LOG | QUIET sends errors and one line summaries, FULL sends every log line, and loads run slower. This session only. Takes effect after the next map load. |
| COMPARE: ENEMY HIDE/SLEEP OFF | Far enemies are drawn and can be shot again, and far idle ones keep thinking. At once. |
| COMPARE: CROSS-QUADS OFF / FAR ROCKS OFF | Far trees (crossed pictures) / far rocks and small props past the object distance are not drawn. At once. |
| COMPARE: BALANCED NEAR/FAR OFF | At Balanced every enemy gets the sharper model again. At once. |
| COMPARE: ENEMY EYES FROM TAGS | Off: every enemy notices you within one fixed range, all round. On: each kind sees as far and as wide as its own sight range and angle say, farther when it is already alert, and a far sighting takes its perception time (a few seconds when idle) to be noticed. Easy plays this way with the row off; Normal, Heroic and Legendary use the fixed range unless it is on. This session only. At once. |
| COMPARE: SPHERE CAP OFF | Real reflection maps in play on walls, glass and vehicles, as the setting says. On resume. |
| TOOLS: TELEPORT TO CLUSTER | LEFT / RIGHT picks a room of the map you are in, A moves you to its middle when you resume. |
| TOOLS: NEXT CLUSTER | A moves you to the middle of the next room of the map, in order, when you resume. |
| TOOLS: GODMODE | You take no damage. At once. Campaign only: never in OUTPOST or FIREFIGHT. |
| TOOLS: FREEZE AI | Every character stands still and does not think or shoot. At once. |
| SKULLS: GRUNT BIRTHDAY PARTY | Developer image only, and not saved. A shortcut that turns the Grunt Birthday Party skull on for the session without finding it: a Grunt you kill with a headshot bursts into a fountain of confetti from its head for about a second, with the party fanfare. Single-player campaign only; no effect in multiplayer, FIREFIGHT or OUTPOST. Players turn the skull on at EXTRAS > SKULLS once found. |
| UPFAILS | Lists every texture, picture, model, buffer or file that failed to load or upload: its name and size, the space left and the reason, on screen (pages turn every 3 seconds) and on the serial log. While it is on the names of the map's files stay loaded. |


### Multiplayer VMU leaderboard

SETTINGS > CONSOLE > VMU SCREENS offers LEADERBOARD. It rotates through
players in match ranking order every three seconds, showing rank, callsign,
kills, deaths and K/D. YOU marks your player. Zero deaths show a dash for
the ratio; long names end with a dash. Outside a match it shows LOADOUT.
LEADERBOARD and CORTANA are the defaults. Native OpenCE score
display is pending its statistics integration.
