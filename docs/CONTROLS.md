# Title controls

- START or A: open menu; select highlighted item.
- D-pad or stick up/down: select Campaign, Settings, Video, Controls, Credits.
- Hold direction: repeat after 400 ms, then every 140 ms.
- Settings left/right: adjust music volume or toggle music/menu sounds.
- A/START: toggle the selected setting or restore defaults.
- B: back. Credits/guide: A/START returns.
- Campaign: NEW CAMPAIGN plus difficulty (left/right, Easy through Legendary).
- Active campaign adds RESUME, RESTART CHECKPOINT, NEW CAMPAIGN and ABANDON.
- Difficulty selection applies to new campaign. Resume keeps current difficulty.
- Controller may be connected after boot. Title stays running until reset.

# Campaign controls

| Input | Action |
| --- | --- |
| Stick up/down | Move forward/back |
| Stick left/right | Turn; dual-stick mode changes this to strafe |
| D-pad left/right | Strafe |
| D-pad up/down | Look up/down |
| Second stick | Look, with DUAL STICK enabled and compatible Maple adapter |
| A | Jump |
| R trigger | Fire current weapon |
| X | Reload |
| Tap Y | Switch owned pistol/rifle |
| Hold Y | Crouch; release stands when ceiling permits |
| B | Melee |
| L trigger | Throw grenade, if carried |
| START | Pause; campaign menu offers resume/retry/abandon |

Pistol: 12-round magazine. Rifle: 60-round magazine. Ammo, health and grenades
collect nearby. Shield recharges after four seconds without damage. Death uses
checkpoint retry. Session checkpoints survive pause and BSP loading; no VMU
campaign save yet. Settings VMU save remains separate.

Campaign uses in-engine opening, bridge and escape cinematic sequences. Skip and
watched paths keep same mission handoff. Hardware input/timing checks still needed.

Mouse/keyboard gameplay and full remapping remain unimplemented. Compatible second
stick needs adapter exposing Maple second-stick axes.

# Debug viewer controls

Levels start in walk mode (green box). Fly mode is hidden: enter D-pad up up down down left right left right, B, A, START; START in fly mode returns to walk. Walk mode has collision (`src/collision.c`) and the first-person pistol (`src/weapon.c`).
- Stick up/down: move forward/back. Stick left/right: turn.
- D-pad left/right: strafe. D-pad up/down: look up/down.
- A: jump (~0.9 m). R trigger: fire. X: reload.
- START: pause and open menu. Resume keeps weapon, health, actors and mission progress.
- Menu > Controls (has a BUTTON GUIDE page): DUAL STICK (left stick moves + strafes, second stick of a Maple/USB4Maple pad looks; D-pad strafe/look still work), INVERT LOOK Y, LOOK SPEED 1-10.
- Fly mode (free camera, no collision): stick as above, D-pad look all round, A/B up/down, L run, X lighting,
  R held + D-pad up/down brightness, R + D-pad left stats box, R + A random sound effect.
- Campaign shots test collision BSP and actor bodies. Allied bodies block bullets;
  friendly fire disabled by default. AI uses bounded sensing, waypoints and local
  sidesteps; Covenant shots use hitscan approximation.


## Video settings (main menu > VIDEO)

- **Widescreen 16:9**: the picture is still 640x480, but 16:9 content is squeezed into it (wider field of view, narrower HUD and menu). Stretch it to fit on the TV or monitor. Intro movie and menu are centred at 4:3 proportions.
- **3D resolution**: 25, 33, 50, 66 (default), 80 or 100 %. The level is drawn into a smaller texture and stretched to the screen; the HUD stays sharp. 100% draws straight to the screen.

Music, controls and video settings are saved to the first VMU (file `HALOCFG`, one block) when you leave the settings pages, and loaded at start-up. Without a VMU they apply to the current session only.
