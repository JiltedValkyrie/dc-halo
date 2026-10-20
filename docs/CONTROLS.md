# Title controls

- START or A: open menu; select highlighted item.
- D-pad or stick up/down: select Campaign, Settings, Video, Controls, Credits.
- Hold direction: repeat after 400 ms, then every 140 ms.
- Settings left/right: adjust music volume, toggle options, or cycle debug info.
- Settings GOD MODE: grants pistol and rifle with replenished ammo, full shields, and invulnerability in local campaign. Session-only; unavailable to any future multiplayer mode.
- A/START: toggle the selected setting or restore defaults.
- B: back. Credits/guide: A/START returns.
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
with two carried, a weapon lying within reach shows "Hold X to swap for <weapon>" (the reload button, hud icon 18): holding it for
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

# Level select

CAMPAIGN > LEVEL (LEFT/RIGHT) picks the map a new campaign loads: all ten, in OpenCE order. The nine maps other than a10 are Alpha
maps (walkable, no AI, scripts, vehicles or cutscenes yet); on them START POINT picks the BSP the map starts in. See docs/MAPS.md.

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

The page is five tabs (`menu.c video_tab_rows`, drawn from the same table in `main.c`), switched with the **L and R triggers** (`INPUT_TAB_PREV` / `INPUT_TAB_NEXT`, `controls_dc.c`; keyboard Q / PgUp and E / PgDn), wrapping at the ends. A tab starts at its top row. **QUALITY is the first row of every tab**, so the preset is always one press away. No tab scrolls (five rows at most). The tab you leave is remembered while the menu is open; it is not saved. B leaves to the main menu from any tab.

| Tab | Rows |
|---|---|
| DISPLAY | Quality, Widescreen, Resolution, HUD margin, Restore defaults |
| WORLD | Quality, Draw distance, Detail distance, Bump map |
| OBJECTS | Quality, Object detail, Object lighting, Object shadows |
| REFLECTIONS | Quality, Wall reflections, Reflection distance, Vehicle reflections, Armour reflections |
| EFFECTS | Quality, Particles, Flashlight on objects |

The rows below are described by what they do, not by tab.

- **Widescreen 16:9**: the picture is still 640x480, but 16:9 content is squeezed into it (wider field of view, narrower HUD and menu). Stretch it to fit on the TV or monitor. Intro movie and menu are centred at 4:3 proportions.
- **Quality** (first row): PERFORMANCE, BALANCED (default) or FIDELITY sets the resolution and every performance option at once (`menu.c video_presets`). The label reads CUSTOM whenever the options do not match a preset exactly (any one changed, or a saved combination that matches none); LEFT/RIGHT/A on CUSTOM gives Balanced, RESTORE DEFAULTS gives Balanced and also resets widescreen and HUD margin. Widescreen and HUD margin are the player's display and are never part of a preset. Nothing is stored for the label: it is derived from the options, so the saved format did not change.

  | Option | Performance | Balanced | Fidelity |
  |---|---|---|---|
  | Resolution | 320x240 | 640x480 | 640x480 |
  | Draw distance | 60% | 80% | 100% |
  | Object detail | PERFORMANCE | BALANCED | FIDELITY |
  | Particles | 32 | 64 | 128 |
  | Flashlight on objects | off | on | on |
  | Detail distance | off | 9 wu | 24 wu |
  | Bump map | off | 6 wu | 24 wu |
  | Wall reflections | OFF | MEDIUM | FULL |
  | Reflection distance | 6 wu | 12 wu | 16 wu |
  | Vehicle reflections | OFF | MEDIUM | FULL |
  | Armour reflections | BASIC | MEDIUM | FULL |
  | Object lighting | SIMPLE | LIGHTMAP | LIGHTMAP |
  | Object shadows | OFF | 8 | 16 |

- **Resolution**: 640x480 (default) or 320x240. This is the real video mode of levels and cutscenes (`level.c level_pvr_start`: `pvr_shutdown`, `vid_set_mode(DM_320x240 | DM_640x480, PM_RGB565)`, `pvr_init`); the video hardware doubles the pixels of 320x240, so world and HUD both render at the lower size (cheaper fill and tile work, a softer, chunkier HUD, about 1 MB more VRAM). Menus, the title and movies always run at 640x480. The mode changes the PVR set-up, so it applies when the next level or cutscene starts, not from the pause menu; the picture re-syncs on each switch. HUD code keeps 640x480 coordinates and scales them through `hud_scale` (`hud.h`).
- **HUD margin**: NONE, SMALL, MEDIUM (default) or LARGE: the HUD keeps 0, 12, 24 or 36 pixels from the left and right edges and 0, 9, 18 or 27 from the top and bottom (`hud_game_set_margin`), because a TV overscans. NONE is OpenCE's own edge placement.
- **Draw distance**: 60, 80 or 100 % (default). Scales the map's gameplay far clip and the model and card far distances. Cutscenes and per-placement editor distances are not scaled.
- **Restore defaults** (DISPLAY tab, last row): Balanced quality plus widescreen off and HUD margin medium, and every option on every tab (see the README preset table).

The options that used to be on the MORE page:

- **Object detail**: PERFORMANCE (old LOW), BALANCED (old MEDIUM) or FIDELITY (default; old HIGH, but LOD0 at any distance while the vertex budget allows, then far mesh, then cards). PERFORMANCE draws every actor that has a card as a card and every other model in its lowest LOD (never LOD0); actors without a card use the lowest LOD. Pixel sizes at which models switch to their far LOD and to cards, and the card distance (`impostor_detail_levels`: Performance 96 px / 6 px / 9 wu plus all-actor cards and lowest LOD only, Balanced 64 / 4 / 12, Fidelity ~0 / 3 / unlimited). Gameplay only; cutscenes keep the old High values. The Chief's visor mesh is no longer tied to it: ARMOUR REFLECTIONS sets it.
- **Particles**: 32, 64 or 128 live effect particles (`fx_set_cap`; the spawn ring wraps at the cap). The same index sets
  scorch marks (Performance 24 stamps / 8 s + 2 s fade, Balanced 64 / 22 s / 5 s, Fidelity 128 / 45 s / 10 s). Player table:
  [README.md Video settings](../README.md#video-settings).
- **Flashlight on objects**: ON (default) or OFF. OFF keeps the beam on the BSP only (actors and scenery stay unlit).
- **Detail distance**: OFF, 3, 6, 9, 12 (default), 16 or 24 world units: range of real OpenCE detail-map layers, which fade out over the last 30% ([DETAIL_MAPS.md](DETAIL_MAPS.md)).
- **Bump map**: OFF, 3, 6 (default), 9, 12, 16 or 24 world units: bump-relief range; it fades out over the last 30%. QUALITY picks OFF / 6 / 24 wu. This is a PVR hardware approximation of OpenCE bumped cube reflections, not a normal-map toggle ([DETAIL_MAPS.md](DETAIL_MAPS.md)).
- **Wall reflections**: OFF, BASIC, MEDIUM (default) or FULL, for the level's shiny walls, floors and pipes (OpenCE senv bumped cube shaders). FULL is OpenCE's reflection pass (the reflection map, baked to a sphere map, drawn additively over the surface: a second transform and submission of every reflective vertex, `draw_world_reflections`). BASIC and MEDIUM are a Dreamcast fake for the CPU budget: the same per vertex colour (tints, Fresnel) times the map's mean (BASIC) or a sample of a 32 px RAM copy of the map at the vertex's reflected direction (MEDIUM), added through the base pass's PVR offset colour, so there is no second pass (`env_probe.h`, `sheen_chunk`). The sheen is Gouraud: soft, no reflected image, no banding. The sheen colour depends only on where the camera is, so each chunk keeps it between frames (`sheen_chunk`): exact while you stand still, recomputed on every 3rd frame (staggered per chunk) or after 1 wu of movement. QUALITY picks OFF / MEDIUM / FULL.
- **Reflection distance**: 6, 9, 12 (default), 16, 24 or 32 world units: how far wall reflections, real or sheen, reach; they fade out over the last 30% like the detail maps. MEDIUM vehicle reflections use it too. QUALITY picks 6 / 12 / 16.
- **Vehicle reflections**: OFF, BASIC (the vehicle you ride, as a soft sheen with no second pass), MEDIUM (default; the real reflection, also on vehicles within the reflection distance) or FULL (the real reflection on every vehicle). QUALITY picks OFF / MEDIUM / FULL.
- **Armour reflections**: OFF, BASIC (the Chief's visor on its base mesh), MEDIUM (default; the visor on its 4x mesh) or FULL (the visor on its 16x mesh and the armour). Cutscenes always use the full level unless OFF. QUALITY picks BASIC / MEDIUM / FULL, the same visor levels OBJECT DETAIL used to pick. MEDIUM and FULL also give enemies (Elite, Grunt, Jackal soso shaders, `env_reflect.py SHEEN_MODELS`) a base pass sheen on their near mesh only: OpenCE's tints, brightness and falloff / cutoff with the per vertex multipurpose mask, times the reflection map's mean colour, one Fresnel cosine per vertex (`level.c sheen_part`). Needs a models.pak converted after 2026-10-19 (the records are level 4, ENV_LEVEL_SHEEN).
- **Object lighting**: LIGHTMAP (default) or SIMPLE. LIGHTMAP is OpenCE's object lighting: each character, vehicle, prop and the first person gun takes an ambient term and two coloured lights from the lightmap on the floor under it (`objlight.h`, `object_lights.c build_distant_lights`), so it darkens in dim rooms and takes the room's colour. SIMPLE is the old fixed grey sun, the same everywhere, one dot product per vertex instead of two. QUALITY picks SIMPLE / LIGHTMAP / LIGHTMAP.
- **Object shadows**: OFF, 4, 8 (default) or 16: how many of the nearest characters, bodies and vehicles cast a soft shadow on the level, away from the room's light, with OpenCE's fade (under 30 to 45 px on screen and in bright light the shadow fades out). QUALITY picks OFF / 8 / 16 (`shadow.h`).

Distance fog has no row: it is OpenCE's sky fog on the PVR fog table and costs nothing (`atmofog.h`).

LEFT/RIGHT stops at the ends of a list, A cycles and wraps. Changes made from the pause menu apply on resume; a resolution change waits for the next level or cutscene start. All of these are Dreamcast-only options (OpenCE has none of them). Canonical player table (every preset value, scorches, texture cap): [README.md Video settings](../README.md#video-settings).

Music, controls and video settings are saved to the first VMU (file `HALOCFG`, one block) when you leave the settings pages, and loaded at start-up. Without a VMU they apply to the current session only.

HALOCFG is version 9 (`src/settings.c`; 320 B blob, versions 2 to 9 share the size). Version 7 adds bytes 315-316 (object lighting, object shadows), version 8 byte 317 (reflection distance), version 9 turns bytes 310-312 into the wall, vehicle and armour reflection levels (313-314 unused); a version 6-8 save maps its old quality and toggles to levels, and one that matched a preset takes that preset's new values. Versions 1-3 stored a render scale index; on load 100% (index 5) becomes 640x480 and every lower scale 320x240; the old 66% default of versions 1-2 (index 3) becomes 640x480. Version 3 adds bytes 304-308: draw distance, object detail, particles, flashlight on objects, detail distance; version 5 adds byte 309: bump-map distance; version 6 adds bytes 310-314: reflection quality, selected target, environment, vehicles and armour enables (a static assert keeps the bindings, which end at 304, clear of them). Versions 1-9 load, 10 and later are refused. A version 1-2 save leaves the new options at their defaults.
