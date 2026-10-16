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

| Action | Classic (default) | Face buttons move | Dual stick | Keyboard + mouse |
| --- | --- | --- | --- | --- |
| Move forward / back | Stick up / down | Y / A | Left stick up / down | W / S |
| Strafe left / right | D-pad left / right | X / B | Left stick left / right, D-pad | A / D |
| Look left / right | Stick left / right | Stick | Second stick | Mouse |
| Look up / down | D-pad up / down | Stick | Second stick, D-pad | Mouse |
| Jump | A | D-pad down | A | Space |
| Reload | X | D-pad left | X | R |
| Swap weapon (tap) / crouch (hold) | Y | D-pad up | Y | Wheel or 1 / Left Ctrl or C |
| Melee (tap) | B | D-pad right | B | F or mouse side button |
| Fire | R trigger | R trigger | R trigger | Left mouse button |
| Zoom | L trigger | L trigger | L trigger | Z or middle mouse button |
| Throw grenade | melee button + L | melee button + L | melee button + L | Right mouse button or G |
| Grenade type | melee button + R | melee button + R | melee button + R | X |
| Pause | START | START | START | Escape |

* **Face buttons move** is the layout for a plain Dreamcast pad that wants the stick for aiming: the face buttons are a movement diamond
  (Y forward, A back, X left, B right), the stick looks in both axes (analog pitch), and the D-pad carries the actions A B X Y had.
* **Dual stick** needs a Maple adapter that reports the second stick.
* **Keyboard + mouse** uses OpenCE's own defaults (OpenCE `port/linux/README.md` "Controls"; its "Mouse Left" etc.). The first gamepad
  still plays beside it, with the classic layout, as OpenCE adds the first gamepad to the keyboard. Mouse look is direct, 0.0022 rad per
  pixel at LOOK SPEED 5 (OpenCE `halo_linux_mouse_look`), with no look curve and no magnetism, as OpenCE's mouse.
  A Dreamcast mouse reports its newest 1/60 s of motion each frame, so frames slower than that scale it up to make up the difference;
  the wheel direction (up or down) was not checked on hardware, which is why the default swap binding takes either way.
* A tap and a hold on one button: swap weapon fires when the button is released inside 0.3 s, crouch starts after 0.3 s. This is decided
  per input, over every map in use: with Keyboard + mouse the pad's Y (classic map) is paired, while the wheel, 1, Left Ctrl and C act at
  once. A melee tap fires
  on release too, so the melee button can also be the modifier of the grenade chords (grenade: melee button held + L).
* An action takes two bindings; REMAP shows slot 1 and slot 2 side by side. A press captures the new input (a button, a trigger, a stick
  pushed far, a key, a mouse button, the wheel or a firm mouse sweep). START or Escape clears the slot. Binding an input that another action
  already uses is allowed (both fire). RESTORE THIS SCHEME on the REMAP page and RESTORE DEFAULTS on CONTROLS bring back the defaults.
* Menus accept the pad and a keyboard (arrows, Enter or Space, Escape or Backspace).

Walking forward without pitch input eases the view back to level (OpenCE autocenter).
Enemies near the crosshair pull the view and the shots toward them (OpenCE magnetism and autoaim); a locked target turns the
crosshair red. The HUD is the OpenCE tag HUD: docs/HUD.md.

Pistol: 12-round magazine. Rifle: 60-round magazine. Ammo, health and grenades
collect nearby. Shield recharges after four seconds without damage. Death uses
checkpoint retry. Session checkpoints survive pause and BSP loading; no VMU
campaign save yet. Settings VMU save remains separate.

The a10 campaign uses in-engine opening, bridge and escape cinematic sequences. Skip and
watched paths keep same mission handoff. Hardware input/timing checks still needed.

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

- **Widescreen 16:9**: the picture is still 640x480, but 16:9 content is squeezed into it (wider field of view, narrower HUD and menu). Stretch it to fit on the TV or monitor. Intro movie and menu are centred at 4:3 proportions.
- **3D resolution**: 25, 33, 50, 66, 80 or 100 % (default); the help line under the list gives the approximate 3D size (50% is about 320x240) and says the HUD stays 640x480. Below 100% the level is drawn into a smaller texture and stretched to the screen; the HUD stays sharp. That world image is one frame behind (it renders while the next frame updates, [PROFILING.md](PROFILING.md)). 100% draws straight to the screen.
- **HUD margin**: NONE, SMALL, MEDIUM (default) or LARGE: the HUD keeps 0, 12, 24 or 36 pixels from the left and right edges and 0, 9, 18 or 27 from the top and bottom (`hud_game_set_margin`), because a TV overscans. NONE is OpenCE's own edge placement.
- **Draw distance**: 60, 80 or 100 % (default). Scales the map's gameplay far clip and the model and card far distances. Cutscenes and per-placement editor distances are not scaled.
- **MORE...**: opens MORE VIDEO SETTINGS (below). B or BACK returns.
- **Restore defaults**: every video option, the MORE page included: widescreen off, 100%, medium margin, draw 100%, detail High, 128 particles, flashlight on objects, detail 12.

MORE VIDEO SETTINGS:

- **Object detail**: LOW, MEDIUM or HIGH (default). Pixel sizes at which models switch to their far LOD and to cards, and the card distance (`impostor_detail_levels`: Low 96 px / 6 px / 9 wu, Medium 64 / 4 / 12, High 48 / 3 / 15, High = the old fixed values). Gameplay only; cutscenes keep High.
- **Particles**: 32, 64 or 128 (default) live effect particles (`fx_set_cap`; the spawn ring wraps at the cap).
- **Flashlight on objects**: ON (default) or OFF. OFF keeps the beam on the BSP only (actors and scenery stay unlit).
- **Detail distance**: OFF, 3, 6, 9, 12 (default), 16 or 24 world units: range of the detail map pass, which fades out over the last 30% ([DETAIL_MAPS.md](DETAIL_MAPS.md)).

LEFT/RIGHT stops at the ends of a list, A cycles and wraps. Changes made from the pause menu apply on resume; only a resolution change reallocates the render target. All of these are Dreamcast-only options (OpenCE has none of them); each default is the behaviour before the option existed, except resolution.

Music, controls and video settings are saved to the first VMU (file `HALOCFG`, one block) when you leave the settings pages, and loaded at start-up. Without a VMU they apply to the current session only.

HALOCFG is version 3 (`src/settings.c`; 320 B blob, versions 2 and 3 share the size). Version 3 adds bytes 304-308: draw distance, object detail, particles, flashlight on objects, detail distance (a static assert keeps the bindings, which end at 304, clear of them). Versions 1-3 load, 4 and later are refused. A version 1-2 save leaves the new options at their defaults, and a stored resolution index 3 (the old 66% default) loads as 100%; a version 3 save keeps 66% if chosen.
