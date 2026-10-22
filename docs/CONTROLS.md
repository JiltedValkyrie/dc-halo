# Title controls

- START or A: open menu; select highlighted item.
- D-pad or stick up/down: select Campaign, Settings, Video, Controls, Credits, DREAMCAST MAGIC.
- Hold direction: repeat after 400 ms, then every 140 ms.
- Settings left/right: adjust music volume, toggle options, or cycle debug info.
- Settings GOD MODE: grants pistol and rifle with replenished ammo, full shields, and invulnerability in local campaign. Session-only; unavailable to any future multiplayer mode.
- Settings VMU SCREENS: what each controller VMU LCD shows in a level (FPS, HALO LOGO, TRIS / VERTS, POSITION, FRAME TIME), one screen per VMU, VMU 1 = port A ([PROFILING.md](PROFILING.md)).
- A/START: toggle the selected setting or restore defaults.
- B: back. Credits/guide: A/START returns.
- The build version shows small at the bottom of the title screen and the pause menu, e.g. `v0.3.0 build 68 d68b288` (version, build number, commit; `-dirty` = a dev build with uncommitted changes). Quote it when reporting a bug. Rules: [VERSIONING.md](VERSIONING.md).
- Campaign: START (the chosen level), LEVEL (left/right, all ten maps), DIFFICULTY (left/right, Easy through Legendary) and START POINT.
- Active campaign adds RESUME, RESTART CHECKPOINT, NEW CAMPAIGN and ABANDON TO TITLE.
- Difficulty selection applies to new campaign. Resume keeps current difficulty.
- Controller may be connected after boot. Title stays running until reset.

# Campaign controls

CONTROLS > CONTROL SCHEME picks one of four layouts (LEFT/RIGHT or A to cycle). CONTROLS > REMAP CONTROLS changes any binding of the
scheme in use, BUTTON GUIDE lists what every action is bound to right now. Settings (scheme, speed, every binding) save to the VMU.

| Action | Classic (Stick Moves, default) | Southpaw (Stick Looks) | Dual stick | Keyboard + mouse |
| --- | --- | --- | --- | --- |
| Move forward / back | Stick up / down | Y / A | Left stick up / down | W / S |
| Strafe left / right | Stick left / right | X / B | Left stick left / right | A / D |
| Look left / right | X / B | Stick | Second stick | Mouse |
| Look up / down | Y / A | Stick | Second stick | Mouse |
| Jump | D-pad down | D-pad down | A | Space |
| Reload / action (use) | D-pad left | D-pad left | X | R |
| Crouch (tap) / swap weapon (hold) | D-pad up | D-pad up | D-pad down (crouch toggle) / Y (swap) | Left Ctrl or C / Wheel or 1 |
| Melee (tap) | D-pad right | D-pad right | B | F or mouse side button |
| Fire | R trigger | R trigger | R trigger | Left mouse button |
| Zoom | L trigger | L trigger | L trigger | Z or middle mouse button |
| Throw grenade | melee button + L | melee button + L | D-pad left | Right mouse button or G |
| Grenade type | melee button + R | melee button + R | D-pad right | X |
| Pause | START | START | START | Escape |

* **Classic (Stick Moves)** and **Southpaw (Stick Looks)** share every action except move vs look: Classic walks with the stick and looks with Y/A/X/B; Southpaw walks with the face diamond and looks with the stick. D-pad is the same action diamond on both (down jump, left reload/use, right melee, up tap crouch / hold swap).
* **Dual stick** needs a Maple adapter that reports the second stick. D-pad is grenades and crouch (up unused); no strafe or look on the D-pad. Crouch on D-pad down toggles; Y only swaps.
* **Action / use** is the reload button (OpenCE `_button_action_reload` / `_unit_control_action_bit`: D-pad left on Classic and Southpaw, X on Dual stick). Wall health and overshield kits prompt with that button (they sit above the walk-over band, so jump no longer collects them). Floor kits still pick up by walking over. Vehicles and weapon-swap holds use the same button, and so does a **device control** you look at from close by (a30's cave: "Press [action] to activate light bridge", once; OpenCE `player_examine_nearby_device` -> `device_touched`). A control on offer outranks a vehicle seat and a weapon swap, and the press that uses it does not also reload.
* **Keyboard + mouse** uses OpenCE's own defaults (OpenCE `port/linux/README.md` "Controls"; its "Mouse Left" etc.). The first gamepad
  still plays beside it, with the classic layout, as OpenCE adds the first gamepad to the keyboard. Mouse look is direct, 0.0022 rad per
  pixel at LOOK SPEED 5 (OpenCE `halo_linux_mouse_look`), with no look curve and no magnetism, as OpenCE's mouse.
  A Dreamcast mouse reports its newest 1/60 s of motion each frame, so frames slower than that scale it up to make up the difference;
  the wheel direction (up or down) was not checked on hardware, which is why the default swap binding takes either way.
* A tap and a hold on one button: crouch fires when the button is released inside 0.3 s (toggle), swap weapon starts after 0.3 s. This is decided
  per input, over every map in use: with Keyboard + mouse the pad's D-pad up (classic map) is paired, while the wheel, 1, Left Ctrl and C act at
  once. A melee tap fires
  on release too, so the melee button can also be the modifier of the grenade chords (grenade: melee button held + L).
  A melee tap starts the Chief's swing (OpenCE `bipeds.c:4355`): the hand animation plays, the blow lands on the animation's key frame,
  fire is ignored until the swing ends, a reload is cancelled, and it does nothing while zoomed or while the weapon forbids it
  ([WEAPON_AUDIT.md](WEAPON_AUDIT.md) Player melee).
* An action takes two bindings; REMAP shows slot 1 and slot 2 side by side. A press captures the new input (a button, a trigger, a stick
  pushed far, a key, a mouse button, the wheel or a firm mouse sweep). START or Escape clears the slot. Binding an input that another action
  already uses is allowed (both fire). RESTORE THIS SCHEME on the REMAP page and RESTORE DEFAULTS on CONTROLS bring back the defaults.
* Menus accept the pad and a keyboard (arrows, Enter or Space, Escape or Backspace).

Walking forward without pitch input eases the view back to level (OpenCE autocenter).
Enemies near the crosshair pull the view and the shots toward them (OpenCE magnetism and autoaim); a locked target turns the
crosshair red. The HUD is the OpenCE tag HUD: docs/HUD.md.

The player carries two weapons (OpenCE units.c MAXIMUM_WEAPONS_PER_UNIT). A weapon walked over is taken while a slot is free;
with two carried, a weapon lying within reach shows "Hold [X] to swap for <weapon>" (the reload button, hud icon 18; buttons in
prompts are their letter in brackets, never the Xbox glyph): holding it for
7 ticks drops the weapon in hand at your feet and readies the new one, a tap still reloads. The swap button switches between the
two. The grenade type button cycles fragmentation / plasma (the HUD count follows the selected type; an empty type switches by
itself). Zoom ends on a reload, a hit, a grenade throw, a pickup or swap and a weapon switch. The sniper zooms 2x then 8x.

In a vehicle (a30 Warthogs, [VEHICLES.md](VEHICLES.md) "Driver mode"): walk to a seat (within about 1 wu of its door) and the hud message `enter_vehicle` ("Press <reload button> to <seat word> the <vehicle>", the words from the tag strings) replaces the weapon swap prompt; the
press takes the seat (the reload button is OpenCE's action button; D-pad left on Classic and Southpaw, X on Dual stick, R on Keyboard + mouse). Wall health kits use that same press. Seated, the same physical controls read like this
(`controls_vehicle_map`, `tests/controls_test.c`):

| Action | In the driver's seat |
| --- | --- |
| Move forward / back | Throttle, -1..1: analog on a stick, +-1 on a button or key (both cancel). The value is the target speed in wu/tick, so more than about 0.255 is full throttle and a light stick gives a slower steady speed |
| Look left / right (and the mouse) | Turns the facing at the seat's rate (60 deg/s for the Warthog driver); the truck **steers toward the facing**, so holding the look stick right turns it right |
| Look up / down | Pitch of the facing, held to the seat's range (-30 to +15 degrees) and eased toward -18 degrees while the truck moves; it moves the camera along the seat's camera track |
| Jump | Handbrake (held) |
| Strafe | Slide, which the Warthog ignores; crouch is passed on and unused |
| Reload button (press) | Get out (not while climbing in or out) |
| Fire, grenade, melee, zoom, swap weapon, grenade type | Nothing (the driver has no weapon in v1) |

The view is the third-person chase camera while seated; START pauses as always.

Pistol: 12-round magazine. Rifle: 60-round magazine. Ammo, health and grenades
collect nearby. Shield recharges after four seconds without damage. Death uses
checkpoint retry. Session checkpoints survive pause and BSP loading; the last one is saved to the VMU on quit and win, and the CAMPAIGN page's
CONTINUE loads it ([SAVEGAME.md](SAVEGAME.md)). Settings VMU save remains separate.

The a10 campaign uses in-engine opening, bridge and escape cinematic sequences. Skip and
watched paths keep same mission handoff. Hardware input/timing checks still needed.

Skipping a cutscene: a30's opening can be skipped with A (pad), Enter or Space (keyboard) once the game has saved its first checkpoint (a second or two into it); the button must be pressed, not held from the title screen. OpenCE's accept button (`player_control.c` :1804) reverts to the save the cutscene's script made; the Dreamcast reloads the BSP for it, so there is a loading screen. The three ending cutscenes of a30 cannot be skipped yet. START still pauses.

Compatible second stick needs adapter exposing Maple second-stick axes.

# DREAMCAST MAGIC controls

The extras model viewer (MAIN MENU > DREAMCAST MAGIC, README "DREAMCAST MAGIC"). The model list is a menu; the viewer
uses your CONTROL SCHEME and REMAP bindings, so the buttons are whatever drives those actions in a level (the on-screen
text lists your own bindings):

- Model list: L / R triggers change the tab, LEFT / RIGHT the ENEMY sub-tab (COVENANT, FLOOD, FORERUNNER), UP / DOWN the
  model, A or START views it, B goes back to the main menu.
- Orbit the camera around the pivot (the cross in the middle of the screen): the look controls (the right stick on DUAL
  STICK, the face buttons on CLASSIC). INVERT LOOK Y applies. A full turn comes back to the same view.
- Move the pivot: the move controls (the left stick), in the screen's plane, kept inside the model's box.
- Zoom in: the FIRE control; zoom out: the ZOOM control (R and L, RT / LT, on every pad scheme; digital, so a steady rate).
  The zoom slows as the surface gets near, stops about 5 cm from it, then narrows the lens to 5 degrees; zooming out
  widens the lens first.
- Focus on the surface under the cross: the RELOAD control (X on DUAL STICK). Back to the model's centre: the MELEE
  control (B on DUAL STICK). Both glide in a quarter second without moving the camera.
- Backdrop: the GRENADE / SWITCH GRENADE controls (D-pad LEFT / RIGHT on DUAL STICK; L+B / R+B on CLASSIC and FACE MOVE):
  GREY, PILLAR OF AUTUMN SPACE, MAP SKY (only the ones that model's map has).
- Hide or show the HUD (the model's name, the panel and the cross, all of it): the SWITCH WEAPON control (Y on DUAL STICK; D-pad up held
  on CLASSIC and FACE MOVE), or the VMU's own A or B button. VMU 1 reads PUSH Y TO TOGGLE HUD; any other VMU shows the Halo screen. A VMU docked in a
  standard pad has its buttons under the shell: use SWITCH WEAPON there.
- START: opens the HUD panel (it shows the HUD first when it is hidden) and moves the controls into it; the camera rests while the panel has them.
  B or START gives them back to the camera, and the panel stays. The panel: UP / DOWN picks a row, LEFT / RIGHT changes a value, A selects.
  - ANIMATION: A opens the list of the model's animations (the first entry is the bind pose, then every animation it has); UP / DOWN picks,
    A plays it, B closes. The list scrolls under a fade where there are more.
  - PLAY / PAUSE and RESET (the animation from frame 0, the model back where it stood).
  - MORE opens STEP (LEFT / RIGHT one frame back / on), SPEED (1x, 0.5x, 0.25x), STICKS, BACKDROP, MUSIC (when there is a second track),
    RESET CAMERA and HELP.
  - STICKS: CAMERA (the sticks move the camera) or MODEL (the right stick turns the model about its vertical axis and the left stick slides it
    on the ground, bounded, easing back to the centre; the camera holds still). That moves Cortana's chest without any animation.
  - HELP: every control by your own bindings and the lens readout. A or B closes it.
  - MODELS: back to the model list. The list's tabs scroll when they do not fit, with a fade and an arrow at the edge where more are hidden.
- There is no button combination to hold: the animation controls are all in the panel. Every animation plays in place.

# Level select

CAMPAIGN > LEVEL (LEFT/RIGHT) picks the map a new campaign loads: all ten, in OpenCE order. The nine maps other than a10 are Alpha
maps (walkable, no AI, scripts, vehicles or cutscenes yet); on them, and on the compiled a30, a50, b30 and b40, START POINT picks the BSP the map starts in. See docs/MAPS.md.

**Two discs.** Every map is selectable on both discs (for now; later a save game will unlock them). A map on the other disc asks for it before
anything loads: the screen reads **INSERT DISC 1** (or 2) with the map's name. Open the lid, change the disc, close it; the game looks by itself and loads
the map when it finds that map's files. A disc that is not the right one (the other game disc, or any other CD) keeps the prompt on screen with
"NOT DISC N". **B** goes back to the menu and nothing has changed. This covers NEW CAMPAIGN / LEVEL, CONTINUE (also after a power-off: the save names its map),
and the map after a win: winning b40 saves, then asks for disc 2 before c10 loads. The title music stops while the screen waits and comes back with the menu.
The single development image holds all ten maps and never asks.

On a10, CAMPAIGN > START POINT (below DIFFICULTY, LEFT/RIGHT) picks where a NEW CAMPAIGN begins: BEGINNING, BRIDGE, AIRLOCK, LIFEPOD,
TUNNEL or FINAL. The points are a10's own developer teleports, the `cheat_bridge_flag`, `cheat_airlock_1_flag`, `cheat_lifepod_1_flag`,
`cheat_tunnel_flag_1` and `cheat_final_flag` cutscene flags. The player arrives armed (pistol, and the rifle from AIRLOCK on) with
grenades and the full HUD, the cryo tutorial and the bridge scripts counted as done, and the later mission scripts running. Retrying
before the first checkpoint restarts at the same point. Scripts that depend on flags set earlier in the mission (an encounter that was
meant to be triggered in a part you skipped) may behave differently from a full playthrough; this is a shortcut, not a save.

# Debug viewer controls

Levels start in walk mode (green box). Fly mode is hidden: enter D-pad up up down down left right left right, B, A, START; START in fly mode returns to walk. Walk mode has collision (`src/collision.c`) and the first-person pistol (`src/weapon.c`).
- Stick up/down: move forward/back. Stick left/right: turn.
- D-pad left/right: strafe. D-pad up/down: look up/down.
- A: jump (~0.9 m). R trigger: fire. X: reload.
- START: pause and open menu. Resume keeps weapon, health, actors and mission progress.
- Menu > Controls: CONTROL SCHEME (four layouts, table above; Dual stick needs the second stick of a Maple/USB4Maple pad), INVERT LOOK Y, LOOK SPEED 1-10, REMAP CONTROLS, BUTTON GUIDE, RESTORE DEFAULTS.
- Fly mode (free camera, no collision): stick as above, D-pad look all round, A/B up/down, L run, X lighting,
  R held + D-pad up/down brightness, R + D-pad left stats box, R + A random sound effect.
- Campaign shots test collision BSP and actor bodies. Allied bodies block bullets;
  friendly fire disabled by default. AI uses bounded sensing, waypoints and local
  sidesteps; Covenant shots use hitscan approximation.


## Video settings (main menu > VIDEO)

The page is five tabs (`menu.c video_tab_rows`, drawn from the same table in `main.c`), switched with the **L and R triggers** (`INPUT_TAB_PREV` / `INPUT_TAB_NEXT`, `controls_dc.c`; keyboard Q / PgUp and E / PgDn), wrapping at the ends. A tab starts at its top row. **QUALITY is only in DISPLAY**; other tabs start on their own first setting. No tab scrolls (five rows at most). The tab you leave is remembered while the menu is open; it is not saved. B leaves to the main menu from any tab.

| Tab | Rows |
|---|---|
| DISPLAY | Quality, Widescreen, Resolution, HUD margin, Restore defaults |
| WORLD | Draw distance, Detail distance, Bump map, Object distance |
| OBJECTS | Object detail, Object lighting, Object shadows, Armour detail, Chest motion |
| REFLECTIONS | Wall reflections, Reflection distance, Vehicle reflections, Armour reflections |
| EFFECTS | Particles, Flashlight on objects, Anti-aliasing |

The rows below are described by what they do, not by tab.

- **Widescreen 16:9**: the picture is still 640x480, but 16:9 content is squeezed into it (wider field of view, narrower HUD and menu). Stretch it to fit on the TV or monitor. Intro movie and menu are centred at 4:3 proportions.
- **Quality** (DISPLAY tab): PERFORMANCE, BALANCED (default), FIDELITY or XTREME sets the resolution, anti-aliasing and every performance option at once (`menu.c video_presets`). XTREME recommends 320x240 and asks whether to use it or keep the current resolution. The label reads CUSTOM whenever the options do not match a preset exactly (any one changed, or a saved combination that matches none); LEFT/RIGHT/A on CUSTOM gives Balanced, RESTORE DEFAULTS gives Balanced and also resets widescreen and HUD margin. Widescreen and HUD margin are the player's display and are never part of a preset. Nothing is stored for the label: it is derived from the options. Settings version 11: a saved preset from before QUALITY set anti-aliasing (anti-aliasing OFF) loads as that preset with its anti-aliasing. Settings version 12: a saved Performance preset (it stored OFF) loads as Performance with 2X. OFF chosen by hand stays OFF. Settings version 13: a saved Balanced preset (12 wu detail, bump off) loads as Balanced with both at 6 wu. A hand-picked mix stays as saved.

  Since HALOCFG v25 (the user's ruling 2026-10-21) every row climbs from its cheapest value at Performance to its most expensive at Xtreme, every value name
  says what it does, and each value's hint names its cost. WALL + GLASS SHINE stores GLASS ONLY as value 4 (appended, so no saved index moved) and steps
  OFF, GLASS ONLY, CHROME, TINTED CHROME, REAL MAP (`menu.c video_wall_order`); every glass, vehicle glass included, follows it (`video_wall_glass`).

  | Option | Performance | Balanced | Fidelity | Xtreme |
  |---|---|---|---|---|
  | Resolution | 640x480 | 640x480 | 640x480 | 320x240 recommended |
  | Draw distance | 50% | 40% | 75% | 90% |
  | Object detail | LOW | MEDIUM | HIGH | SUPER HIGH |
  | Particles | 32 | 64 | 128 | 256, ALL EMITTERS |
  | Flashlight on objects | off | on | on | on |
  | Detail distance | 3 wu | 16 wu | 16 wu | 24 wu |
  | Bump map | off | 3 wu | 12 wu | 24 wu |
  | Object distance | 24 wu | 24 wu | 55 wu | far clip |
  | Wall + glass shine | OFF | GLASS ONLY | REAL MAP | REAL MAP |
  | Reflection distance | 6 wu | 24 wu | 16 wu | 24 wu |
  | Vehicle shine | OFF | CHROME, YOURS | REAL, NEAR | REAL, ALL |
  | Armour shine | VISOR | FULL ARMOUR | FULL ARMOUR | FULL ARMOUR |
  | Object lighting | FIXED SUN | ROOM LIGHT | ROOM + LAMPS | ROOM + ALL LAMPS |
  | Object shadows | 16 + SOFT LIMBS | 16 + LIGHT LIMBS | 16 + LIGHT LIMBS | 16 + LIGHT LIMBS |
  | Armour detail | OFF | ON | ON | ON |
  | Anti-aliasing | OFF | 2X | 2X | 2X |
  | Moving beach surf (b30, no menu row) | 1 wave layer | 2 | 2 | 2 |

- **Resolution**: 640x480 (default) or 320x240. This is the real video mode of levels and cutscenes (`level.c level_pvr_start`: `pvr_shutdown`, `vid_set_mode(DM_320x240 | DM_640x480, PM_RGB565)`, `pvr_init`); the video hardware doubles the pixels of 320x240, so world and HUD both render at the lower size (cheaper fill and tile work, a softer, chunkier HUD, about 1 MB more VRAM). Menus, the title and movies always run at 640x480. The mode changes the PVR set-up, so game resolution does not change until you exit to the menu and reload. HUD code keeps 640x480 coordinates and scales them through `hud_scale` (`hud.h`).
- **HUD margin**: NONE, SMALL, MEDIUM (default) or LARGE: the HUD keeps 0, 12, 24 or 36 pixels from the left and right edges and 0, 9, 18 or 27 from the top and bottom (`hud_game_set_margin`), because a TV overscans. NONE is OpenCE's own edge placement.
- **Draw distance**: 30 to 100 % in 5 % steps (presets: 50 / 40 / 75 / 90 %, default 40 since HALOCFG v28; v27: an older preset save takes its preset's new value). Scales the map's gameplay far clip and the model and card far distances. Under 100 % the fog thickens from 60 % to 90 % of that far clip and is fully opaque from 90 % on, so geometry drawing in at the clip is already hidden in fog; 100 % keeps the map's own fog. Cutscenes and per-placement editor distances are not scaled.
- **Restore defaults** (DISPLAY tab, last row): Balanced quality (anti-aliasing 2X included) plus widescreen off and HUD margin medium, and every option on every tab (see the README preset table).

The options that used to be on the MORE page:

- **Object detail**: PERFORMANCE (old LOW), BALANCED (old MEDIUM), FIDELITY (old HIGH, but LOD0 at any distance while the vertex budget allows, then far mesh, then cards) or XTREME (FIDELITY's rules, the Chief's super high model). PERFORMANCE draws every actor that has a card as a card and every other model in its lowest LOD (never LOD0); actors without a card use the lowest LOD. Props (scenery, doors, devices) are Halo's own meshes: most have one model, so their lowest LOD is the same whole mesh at every setting; the few too heavy for the Dreamcast are cut by hand ([PROP_REDUCTIONS.md](PROP_REDUCTIONS.md)). Pixel sizes at which models switch to their far LOD and to cards, and the card distance (`impostor_detail_levels`: Performance 96 px / 6 px / 9 wu plus all-actor cards and lowest LOD only, Balanced 64 / 4 / 12, Fidelity and Xtreme ~0 / 3 / unlimited). These card/threshold rules are gameplay-only. The Chief's model tier and first-person arms apply everywhere, except the Chief in a cutscene at BALANCED and up: OpenCE's own pick there, never above the setting (`model_tier.h model_tier_cinematic`, the user's rulings 2026-10-21 and 2026-10-22): the cutscene's movie star the highest tier the setting allows (`render_objects.c:454-465` REAL_MAX, capped), any other cutscene Chief the `detail_cutoff_pixels` ladder (`models.c:1046-1050`: super high 400, high 250, medium 120, low 50 px, stored in the DCMD tier head with `TIER_LADDER`), also capped: BALANCED stops at medium (1134), FIDELITY at high (1605), only XTREME reaches super high; PERFORMANCE keeps low there too, and gameplay (a Warthog seat included) keeps the setting. The Chief is Halo's own models (`convert_models.py HALO_LODS`, `src/model_tier.h`): PERFORMANCE Halo's low (653 triangles), BALANCED medium (1134), FIDELITY high (1605), XTREME super high cut by hand (1767 triangles / 1982 vertices against 2023 / 2256; the user, 2026-10-22: "Don't need super high anymore. This will be the new benchmark."; `tools/assets/blender_cut_chief.py`, [PROP_REDUCTIONS.md](PROP_REDUCTIONS.md)); at every setting he switches to Halo's super low (313) once his projected diameter is under the tag's 50 px cutoff (about 8 wu at the default field of view; OpenCE `models.c render_model`), except in a cutscene that makes him its movie star (`object_beautify`). Vehicles use the same slots (Halo's own models, `HALO_LODS`; Warthog 588 / 924 / 1772 / 2798), far = super low below the tag's cutoff; the dropship, its gun, turret, Wraith and Longsword have one model at every setting; the lifepod keeps its far-only conversion. Characters with hand cuts (the user's rulings 2026-10-22: no super high on the Dreamcast; today the armoured marines, `convert_models.py CHARACTER_TIERS`, [PROP_REDUCTIONS.md](PROP_REDUCTIONS.md) "Character cuts"): PERFORMANCE Halo's low cut by hand (570 triangles), BALANCED medium (834), FIDELITY and XTREME high (1017), far Halo's super low cut by hand (at most 256); their setting is read when the models load (one model per character in memory, `level.c model_row`; every `level_view`), so an OBJECT DETAIL change on the pause menu reaches them at the next load (the next area of the map, the next map or a new game), while the Chief, the first-person arms and Cortana change at once. First-person arms: PERFORMANCE 990, BALANCED 1300, FIDELITY and XTREME 1618 triangles. The Chief's visor mesh is set by ARMOUR REFLECTIONS. Cortana (the Halo 2 swap, `h2_cortana.py`) uses Halo 2's own levels of detail: PERFORMANCE 1135 triangles (H2 low; also her far LOD in every mode), BALANCED 1738 (H2 high), FIDELITY 2551 (H2 hollywood), each less the hidden teeth, eyeball backs and mouth inside; she is never a card. BALANCED and FIDELITY also slide the code rain over her (a second additive layer, x5 tile every 3 s, as Halo's own shader does); PERFORMANCE and her far LOD leave it still. The Pillar of Autumn hull (a10_space, the opening's space shots): FIDELITY and XTREME draw Halo's lightmap per pixel over it (`src/lmlayer.h`: white base, then one multiply pass with the 7 lightmap pages, at most 18,000 TR-list vertices a frame, nearest chunks first, 167 KB VRAM in that BSP only); PERFORMANCE and BALANCED keep the lightmap baked per vertex ([SPACE_RENDERING.md](SPACE_RENDERING.md) "Autumn hull lighting"). Cutscene-only 512 px base maps (user rulings 2026-10-22; `src/hero512.h`, `level.c hero512_*`): at Balanced and up the Chief's armour map and Cortana's body map come from a second 512 px VQ entry of their bitmap (`HERO512_DATA_INDEX` 0xB0, ~89 KB with mips; the 256 px Chief and 128 px Cortana gameplay entries are byte for byte unchanged) while the camera is within 1.0 wu of the character's surface (distance to its centre less its bounding radius), kept through 1.5 wu and let go after 20 frames beyond; resident only with 32 KB (a baked cutscene) or 192 KB (an in-level cutscene) of video memory left over; Performance and every non-cutscene frame keep the usual maps.
- **Particles**: 32, 64, 128 or XTREME (256) live effect particles (`fx_set_cap`; the spawn ring wraps at the cap). The same index sets
  scorch marks (Performance 24 stamps / 8 s + 2 s fade, Balanced 64 / 22 s / 5 s, Fidelity and Xtreme 128 / 45 s / 10 s) and the
  attachment emitters (OpenCE object attachments: steam, fire, smoke, sparks, spray; `level.c att_update`, [CAMPAIGN_PRESENTATION.md](CAMPAIGN_PRESENTATION.md)
  "Attachment emitters"): 32 the 4 nearest in a visible cluster within 15 wu at half the tag's creation rate and counts, 64 the 8 nearest
  within 25 wu at 3/4, 128 the 16 nearest within 40 wu at the tag's rate, XTREME every one in a visible cluster at the tag's rate (OpenCE).
  An emitter not picked pauses (its timers freeze) until it is picked again. The index also
  picks who makes material effects (`src/matfx.c` `matfx_set_tier`, OpenCE `material_effect_new` effect half: foot splashes in water,
  vehicle tyre slip; no foot dust, Halo CE has none): 32 the player's feet, count x 0.25; 64 + the ridden vehicle's tyres, x 0.34;
  128 + actors' feet and vehicles within 10 wu, x 0.5; Xtreme every vehicle, OpenCE counts. Player table:
  [README.md Video settings](../README.md#video-settings).
- **Flashlight on objects**: ON (default) or OFF. OFF keeps the beam on the BSP only (actors and scenery stay unlit).
- **Moving beach surf** (no menu row; QUALITY sets it, `level.c surf_layers`): b30's surf band (`levels\b30\shaders\waves`) draws OpenCE's two sliding wave layers (14 s and 19 s per repeat), each one more pass over about 1,100 vertices; Performance draws layer A only, every other tier and any custom mix both. The cover mask is sampled into the strip's vertices at conversion (`convert_bsp.py surf_scroll`); OpenCE's fine ripple detail is not drawn. b30's clouds drift once round every 180 s (`sky_composite_period`).
- **Anti-aliasing** (EFFECTS tab): OFF or 2X; QUALITY sets 2X on every preset, Performance included (the user's ruling 2026-10-20; OpenCE's `display.anti_aliasing` default is OFF, the Xbox drew without any). 2X is the PVR's horizontal supersample (KOS `fsaa_enabled`, `level.c level_pvr_fsaa`): the frame is drawn 1280 wide (640 at 320x240) and the video scaler averages each pixel pair into the 640 wide frame buffer. Horizontal only, HUD included; about 2x PVR fill time, no CPU, no texture memory (the OPB bins drop to 16 / 16 to keep their VRAM size). Like the resolution it sets up the PVR, so it applies after exiting to the menu and loading again (a QUALITY change in the pause menu too).
- **Detail distance**: OFF, 3, 6 (default), 9, 12, 16 or 24 world units: range of real OpenCE detail-map layers, which fade out over the last 30% ([DETAIL_MAPS.md](DETAIL_MAPS.md)). Flowing water does not follow it (2026-10-22): the ripples of the sea, rivers and coolant (swat) and the sliding picture of a30's rivers and waterfalls and d20's coolant drain (`level.c FLOW_REACH`, `flow_row`) draw out to 48 wu or the draw distance, fading over the last 30%, at every value including OFF.
- **Object distance** (WORLD tab, `menu.c video_object_distance`): 12, 16, 24, 36 (default), 55 wu or FAR (the scaled far clip). How far props (static scenery), vehicles and friendly or neutral bipeds draw (`level.c object_reach_rule`), capped by the draw distance's far clip; they fade in over the last 15%. Live hostile enemies skip it (`placement_enemy`: lowest authored mesh past MODEL_FAR on every preset, plus PVR vertex fog); shooters and snipers, `.pl` draw distances, cutscenes, the world and bodies are not affected. A vehicle the player rides, one whose driver or gunner shoots at the player, and the Chief seated in a vehicle keep the far clip; AI riders follow their vehicle. Enemy ships (`level.c ENEMY_SHIP_MODELS`: banshee, ghost, wraith, c_dropship as gameplay vehicles, crewed or empty; user ruling 2026-10-21) skip the slider and DRAW DISTANCE: reach `map_far` (OpenCE's z_far, `render.c:473-487`), faded over its last 15%, no far-plane vertex cut (`draw_no_far`), and OpenCE's per object model fog at their centre as PVR VERTEX fog (`enemy_ship_fog`, `prim_world`) instead of the clipped table that is opaque at the shortened clip. Their riders keep the vehicle rule. Doors, panels and light fixtures (machine, control and light fixture rows) do not take the slider: they keep MODEL_FAR (15 wu x the draw distance scale: 7.5 / 9 / 11.25 / 13.5 wu for the four presets) and fade over its last 15% instead of popping. Dreamcast departure: OpenCE has no object draw distance (the Xbox skins and lights in the vertex shader; the PVR has none, so each object vertex is CPU work), see docs/PERF_NOTES.md. QUALITY picks 24 / 36 / 55 wu / FAR.
- **Bump map**: OFF, 3, 6 (default), 9, 12, 16 or 24 world units: real PVR bump lighting on supported walls, from a moving camera-side light. Fades over the last 30%; native maps up to 64x64, one extra surface pass. OFF skips bump uploads and releases their VRAM on resume. QUALITY picks OFF / 6 wu / OFF / 24 wu. Dreamcast lighting approximation, separate from wall reflections ([DETAIL_MAPS.md](DETAIL_MAPS.md)).
- **Wall reflections**: OFF, BASIC, MEDIUM or FULL, for the level's shiny walls, floors and pipes (OpenCE senv bumped cube shaders). FULL is OpenCE's reflection pass (the reflection map, baked to a sphere map, drawn additively over the surface: a second transform and submission of every reflective vertex, `draw_world_reflections`). BASIC and MEDIUM are a Dreamcast fake for VRAM and CPU (`src/matcap.h`): the same walk draws one shared 64x64 grey chrome picture (8 KB VRAM, made at first use) as the additive pass, its uv the view space reflection (the N64 style matcap: it slides as the camera turns and moves), its colour OpenCE's per vertex tints and Fresnel times a 32 px RAM copy of the map: the mean (BASIC) or the map at the reflected world direction (MEDIUM). Per frame BASIC transforms at most 3000 reflective vertices, MEDIUM 6000 (`MATCAP_BUDGET_*`); a cut pulls the reach in to that chunk and the 30% fade hides it. Glass (the level's, and every non-vehicle object's: cryo tubes, doors, monitors, lifepods) gets its reflection from MEDIUM up (user ruling 2026-10-21: OFF and BASIC draw its tint pass only, no reflection pass); MEDIUM draws it with the chrome picture (its colour OpenCE's glass tints lerped by max(N . -forward, 0)^2 times the map's mean), FULL with its baked reflection map, after OpenCE's tint pass (the frame times the glass's background tint colour); up to REFLECTION DISTANCE (fading over its last 30%, a departure: OpenCE glass has no cutoff; shine at every range cost frames), at most 3000 glass vertices a frame shared with vehicle glass (`GLASS_VERTEX_BUDGET`; docs/CAMPAIGN_PRESENTATION.md "Glass"). QUALITY picks OFF / BASIC / FULL / FULL.
- **Reflection distance**: 6 (default), 9, 12, 16, 24 or 32 world units: how far wall reflections, real or chrome, reach; they fade out over the last 30% like the detail maps. MEDIUM vehicle reflections use it too. While the player looks through a scope it is multiplied by the zoom magnification (`reflection_zoom`; never in cutscenes or the chase / dead / scripted cameras). QUALITY picks 6 / 6 / 16 / 24.
- **Vehicle reflections**: OFF, BASIC (the vehicle you ride, in chrome: the matcap pass masked by the multipurpose RED, no sphere map VRAM), MEDIUM (the real reflection, also on vehicles within the reflection distance) or FULL (the real reflection on every vehicle). A vehicle's glass (Warthog windshield, Pelican, Longsword) is drawn on every vehicle at every value: FULL its baked reflection map, MEDIUM the chrome picture, OFF / BASIC its tint only. QUALITY picks OFF / BASIC / FULL / FULL.
- **Armour reflections**: OFF, BASIC (the Chief's visor on its base mesh), MEDIUM (default; the visor on its 4x mesh) or FULL (the visor on its 16x mesh and the armour). Cutscenes always use the full level unless OFF. QUALITY picks BASIC / MEDIUM / FULL / FULL. MEDIUM and FULL also give enemies (Elite, Grunt, Jackal soso shaders, `env_reflect.py SHEEN_MODELS`) the chrome matcap pass on their near mesh only: OpenCE's tints, brightness and falloff / cutoff with the per vertex multipurpose mask, times the reflection map's mean colour (`level.c draw_matcap_part`, at most 4000 vertices a frame (`MATCAP_MODEL_BUDGET`) shared with the ridden vehicle's BASIC chrome, which draws first; the translucent pass reuses the opaque pass's pose). Needs a models.pak converted after 2026-10-19 (the records are level 4, ENV_LEVEL_SHEEN).
- **Object lighting**: LIGHTMAP (default) or SIMPLE. LIGHTMAP is OpenCE's object lighting: each character, vehicle, prop and the first person gun takes an ambient term and two coloured lights from the lightmap on the floor under it (`objlight.h`, `object_lights.c build_distant_lights`), so it darkens in dim rooms and takes the room's colour. SIMPLE is the old fixed grey sun, the same everywhere, one dot product per vertex instead of two. LIGHTMAP + LIGHTS adds OpenCE's dynamic lights of the placed objects (alarm lights, fires, command displays, shield chargers, door and panel lights; `dynlight.h`): two per character / vehicle / prop (the brightest that reach it), the walls in a light's radius per vertex (`DYN_WORLD_BUDGET` 1500 wall vertices a frame, the user's ruling 2026-10-21, was 3000), 16 lights a frame. ROOM + ALL LAMPS (`VIDEO_LIGHTING_LIGHTS_FULL`, value 3) is the same with no wall cap, as OpenCE (every wall in the radius). FIXED SUN and ROOM LIGHT bake the lamps instead (`level.c lamp_bake`, the user's ruling 2026-10-21, a Dreamcast departure: OpenCE lights with them only live): at BSP load every present lamp, fully on (`dynlight_full`), is added once into the wall bytes with `dyn_chunk`'s own per vertex term, and ROOM LIGHT folds the two brightest lamps reaching an object into its lighting's ambient at half (`lamp_glow_object`). A switch to ROOM + LAMPS on resume restores the walls' bytes. QUALITY picks FIXED SUN / ROOM LIGHT / ROOM + LAMPS / ROOM + ALL LAMPS (HALOCFG v22: an older Fidelity / Xtreme save takes LIGHTMAP + LIGHTS; v26: an older Xtreme save takes ROOM + ALL LAMPS, a hand-picked ROOM + LAMPS stays).
- **Object shadows**: OFF, 4, 8, 16, 16 CAST, 4 VOLUME, 8 VOLUME, 16 VOLUME, 16 + SOFT LIMBS (the Performance preset's), 16 + FULL LIMBS, 16 + LIGHT LIMBS (the default, and Fidelity's and Xtreme's) or WORLD SERIES (the top value, in no preset): how many of the nearest characters, bodies and vehicles cast a soft round shadow on the level, with OpenCE's fade (under 30 to 45 px on screen and in bright light the shadow fades out); vehicles get a dark feathered box their size, straight down, never a volume (`shadow_box_texture`, the user's ruling 2026-10-21 after the boot); riders (seated, AI in a vehicle) cast none; a volume hero's blob is straight down at 1.7 x. 4 / 8 / 16 put it straight under the object (a departure: OpenCE leans it along the room's light); 16 CAST, 8 VOLUME and 16 VOLUME lean it along OpenCE's shadow vector. The VOLUME values add PVR cheap-shadow modifier volumes for the heroes (the Chief, Keyes, Johnson; 16 VOLUME also every speaking cutscene character; never Cortana): 4 VOLUME at most 4 heroes and 8 VOLUME at most 8, in cutscenes only; 16 VOLUME at most 16 plus every speaking character, and every other caster as a round (octagonal) hard prism. Every VOLUME value draws volumes in cutscenes only (baked or in-level scripted, the user's ruling 2026-10-21); gameplay keeps the round shadows. A hero past the frame's modifier triangle budget, or a prism that draws nothing, falls back to the round shadow. The modifier list costs VRAM (70 / 131 / 262 KB, `level.c level_pvr_start`) and applies on the next level load. QUALITY picks OFF / 4 VOLUME / 8 VOLUME / 16 VOLUME (`shadow.h`, `shadow_volume.h`, `menu.c video_shadow_*`). Soft self-shadow (`level.c head_ss_part_vertices`, per vertex CPU, no modifier list, no VRAM; `menu.h video_shadow_soft`): in cutscenes every value but OFF (so every preset) darkens each character (up to 6 a frame, the nearest first, never Cortana or a body) under its own limbs: five columns straight down (a hero's head, neck, torso, both arms; another character's five largest body parts), 1.8 wu long, full strength to 0.9 wu, the core darkened to 35%, a narrow edge, the head's column starting at the base of the neck (user 2026-10-21: "cannot see the soft shadows barely", then "more defined, not at the chin, a little less dark"). Last, after 16 + 16 HARD: 16 + SOFT LIMBS (`VIDEO_SHADOW_SOFT` 8, Balanced's in v28, Performance's since v29): 16 leaning blobs and exactly that. 16 + FULL LIMBS (`VIDEO_SHADOW_SOFT_FULL` 9): up to 14 columns, the legs, forearms and hips too. 16 + LIGHT LIMBS (`VIDEO_SHADOW_SOFT_LIGHT` 10, the top value, the Balanced, Fidelity and Xtreme presets' since v29, a Dreamcast feature: OpenCE objects never receive object shadows, only the BSP does): the same 14 columns along OpenCE's shadow vector (the room's light, `objlight.c shadow_dir`, `object_lights.c:2354-2368`) instead of straight down. A soft character's floor blob in a cutscene is straight down from the middle of its posed limb spheres, 1.9 x its round shadow's radius, 85% darkness (`SOFT_BLOB_SCALE`, `SOFT_BLOB_INTENSITY`); gameplay blobs are unchanged. Values 9 and 10 are appended, so no saved index moved; HALOCFG v29 moves the presets onto them (below); an older build clamps them to its last value. QUALITY no longer draws the hard 8 / 16 VOLUME shadows or opens the modifier list: they stay selectable by hand. WORLD SERIES (`VIDEO_SHADOW_WORLD_SERIES` 11, user 2026-10-22, appended: no saved index moved, no HALOCFG version step; `menu.c video_shadow_mesh`): as 16 VOLUME (16 heroes, every speaking cutscene character, cutscenes only, volumes along OpenCE's shadow vector, the modifier list's VRAM, applies on the next level load) but each hero's volume is its own posed far mesh (`src/shadow_mesh.c`, `level.c ws_capture` / `ws_send`) instead of limb prisms: the triangles facing the light, one volume per skeleton node, dropped to the floor plane the shadow ray hit, so the shadow has the body's outline and falls on the body. The 16 + LIGHT LIMBS soft shade stays on. Up to 4 heroes a frame; the rest, a mesh that outgrows the limits, a camera inside the volume (a corner behind the near plane) or a frame out of modifier triangles keep the limb prisms. Idea credit: John Brooks (World Series Baseball 2K2); his source is not in this repository.
- **Chest motion** (OBJECTS tab): ON (default) or OFF. Cortana's Halo 2 model (a10, d40, b40, c40) has a chest spring (`src/secondary_motion.h`, `level.c jig_prepare`; DEPARTURE, not OpenCE: the user's request 2026-10-22, "Go full DOA2"). A damped spring in the chest's own frame, driven only by the model's own movement: the pose of her spine1 node in world space, so the camera (orbiting in DREAMCAST MAGIC, turning, cutting) never moves it. Starting, stopping, a step's bob and a turn start or stop push it; steady walking or a steady turn do not. About 3.5 Hz, damping ratio 0.15 (3 to 5 visible bounces), settling in about a second, capped at 4 to 5 % of her height on each axis; it is measured in body heights so Cortana at the c40 cutscene's scale 5 moves as at scale 1. Paused, no time passes and the spring stays where it is; a cut, a teleport, a long hitch, a clock that goes back or a NaN restarts it at rest without a push. The weights live in the vertex pad byte of her mesh (`tools/assets/jiggle_weights.py`: about 70-95 vertices per tier, 0..255, a smooth bump over the bust on the front of the torso; Performance, Balanced and Fidelity alike): no new memory, the model file keeps its size. Cost: the spring is a few flops a frame and the weighted vertices add a byte test and three multiply-adds; under 0.02 ms a frame. Not a QUALITY knob (QUALITY leaves it and changing it never reads CUSTOM); RESTORE DEFAULTS turns it on. Tuning is all named constants in `secondary_motion.h` (`JIG_*`), kill switch `CORTANA_JIGGLE`. In DREAMCAST MAGIC the viewer draws the bind pose with no clip yet, so nothing moves her there until a clip does.
- **Armour detail** (OBJECTS tab): ON (default) or OFF. The Chief's OpenCE detail map: the armour shader's `detail corroded metal light` (2ab, scale 10, masked by the multipurpose RED as OpenCE's `reflection mask`; the PVR has no second texture, so the mask is the per vertex fit the armour reflection uses) and the first person hands' rubber and armour shaders, drawn by `level.c draw_hero_detail` ahead of the scenery and BSP detail in its own 4000 vertex share (`HERO_DETAIL_VERTEX_BUDGET`). Not tied to DETAIL DISTANCE: OpenCE has no distance cut, so the layer draws until its converter far (where Halo's grey-faded mips are fully grey) with no runtime fade; the map averages 26% grey, so under 2ab it darkens the metal up close as on Xbox. VERBOSE DRAW `chief` counts its vertices. QUALITY picks OFF / ON / ON / ON (the user's ruling 2026-10-21). [DETAIL_MAPS.md](DETAIL_MAPS.md) "The Chief".

Distance fog has no row: it is OpenCE's sky fog on the PVR fog table and costs nothing (`atmofog.h`).

LEFT/RIGHT stops at the ends of a list, A cycles and wraps. Changes made from the pause menu apply on resume; a resolution change applies after exiting to the menu and reloading. All of these are Dreamcast-only options (OpenCE has none of them). Canonical player table (every preset value, scorches, texture cap): [README.md Video settings](../README.md#video-settings).

Music, debug info, VMU screens, controls and video settings are saved to the first VMU (file `HALOCFG`, one block) when you leave the settings pages, and loaded at start-up. Without a VMU they apply to the current session only.

HALOCFG is version 30 (`src/settings.c`; 320 B blob, versions 2 to 30 share the size). Version 30 (user 2026-10-22) adds CHEST MOTION as bit 1 of byte 319 (bit 0 is ARMOUR DETAIL): a version 19-29 save has no such bit and loads with CHEST MOTION ON, no preset changes (QUALITY never sets it). Version 29 (user 2026-10-21) makes OBJECT SHADOWS Performance 16 + SOFT LIMBS (was OFF) and Balanced, Fidelity and Xtreme 16 + LIGHT LIMBS (were 16 + SOFT LIMBS, 8 VOLUME, 16 VOLUME); a version 28 or older preset save loads as its preset, a hand-picked mix keeps its shadows (`old_preset_values`, `shadows28`). Version 28 makes Balanced the user's framerate picks (2026-10-21): 40% draw, 16 wu detail, 3 wu bump, 24 wu objects, 16 + SOFT LIMBS, 24 wu reflections, FULL ARMOUR (was 60% / 6 / 6 / 36 / 8 BLOBS / 9 / FINE VISOR, FOES); a version 27 or older Balanced save loads as the new Balanced, a hand-picked mix keeps its values (`old_preset_values`). Version 27 is the 30-100 % DRAW DISTANCE and version 26 the ROOM + ALL LAMPS object lighting value, both described above). Version 25 reorders the presets cheapest to most expensive and adds WALL + GLASS SHINE value 4, GLASS ONLY (no new byte): a version 24 or older preset save loads as that preset's version 25 values (Performance anti-aliasing OFF and 3 wu detail; Balanced GLASS ONLY, 8 BLOBS, 9 wu reflection distance; Fidelity 12 wu bump and REAL, NEAR vehicles); a hand-picked mix keeps its values (`old_preset_values`). Version 24 makes OBJECT SHADOWS 4 / 8 / 16 VOLUME values 5 / 6 / 7 (no new byte): a version 23 or older Balanced save (8) loads as Balanced with 4 VOLUME, a Fidelity save (16 CAST) with 8 VOLUME, a version 23 16 VOLUME (stored as 5) becomes 7; hand-picked values stay. Version 21 adds PARTICLES value 3, XTREME (no new byte): a version 20 or older Xtreme save, which stored 128, loads as Xtreme with XTREME; a hand-picked 128 stays. Version 23 adds OBJECT SHADOWS value 5, 16 VOLUME (no new byte): a version 20-22 Xtreme save, which stored 16 CAST (or a version 19 or older one, which stored 16), loads as Xtreme with 16 VOLUME; a hand-picked 16 CAST stays (`old_preset_values`). Version 20 adds OBJECT SHADOWS value 4, 16 CAST (no new byte): a version 19 or older Fidelity or Xtreme save, which stored 16, loads as its preset with 16 CAST; a hand-picked 16 stays straight down. Version 19 adds byte 319: ARMOUR DETAIL (a save from before takes its preset's value, Performance OFF and the others ON, or ON for a hand-picked mix). Version 18 adds bytes 313-314: the VMU SCREENS choice of each of the four VMUs, a nibble each (a save from before shows the defaults). Version 17 turns Performance WALL and VEHICLE REFLECTIONS OFF (a saved Performance preset, which stored BASIC / BASIC, loads as Performance with OFF / OFF) and puts Balanced walls back to BASIC (a version 16 Balanced save, which stored MEDIUM, loads as Balanced with BASIC); hand-picked mixes stay. Version 16 had made Balanced walls MEDIUM. Version 15 adds OBJECT DETAIL XTREME (3): a saved Xtreme preset (it stored FIDELITY) loads as Xtreme with XTREME; a hand-picked FIDELITY stays. Version 14 adds byte 318: the object distance index (a save from before takes its preset's distance, or FAR for a hand-picked mix, which is what it drew to before). Version 7 adds bytes 315-316 (object lighting, object shadows), version 8 byte 317 (reflection distance), version 9 turns bytes 310-312 into the wall, vehicle and armour reflection levels (313-314 unused until version 18); a version 6-8 save maps its old quality and toggles to levels. Version 10 changes the preset table: an exact version-9 Performance or Balanced preset migrates to its new preset, and old Fidelity migrates to Xtreme; custom mixes stay unchanged. Versions 1-3 stored a render scale index; on load 100% (index 5) becomes 640x480 and every lower scale 320x240; the old 66% default of versions 1-2 (index 3) becomes 640x480. Byte 304 holds the draw distance percent (50-100); saves from before the 5 % steps held 0 / 1 / 2 for 60 / 80 / 100 % and load as those (no version step). Version 3 adds bytes 304-308: draw distance, object detail, particles, flashlight on objects, detail distance; version 5 adds byte 309: bump-map distance; version 6 adds bytes 310-314: reflection quality, selected target, environment, vehicles and armour enables (a static assert keeps the bindings, which end at 304, clear of them). Version 13 moves an exact older Balanced preset from 12 wu detail and bump off to 6 wu detail and 6 wu bump; a hand-picked mix stays. Versions 1-30 load, 31 and later are refused. A version 1-2 save leaves the new options at their defaults.

Weapon feedback / far enemies: battery percentage and heat follow held weapon; empty counts show zero, ammo/grenade counters use Halo's own size with a dark shadow. Plasma pistol hold keeps hum and glow; overheating vents until recovery. PARTICLES Fidelity/Xtreme adds floor light under up to two plasma bolts within 12 wu (1.5 wu downward reach). Every preset keeps live enemies' lowest authored mesh beyond normal model distance; walls, portals and natural fog still apply.
