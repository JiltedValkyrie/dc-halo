# HUD and aiming

The player HUD is OpenCE's own: the HUD tags in `tags.pak` (hudg, unhi, wphi, grhi, hud#, hmt, ustr) are walked by the same
logic OpenCE runs, and the bitmaps come from `bitmaps.pak`. Aim assist, the look curve, autocenter and zoom are OpenCE's too.
OpenCE source: `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source/` (paths below relative to it).

Before this change the port had no crosshair at all (shots left the exact screen centre and nothing marked it), flat
rectangle bars for shield/health, a seven-segment grenade digit, 12 pips for any magazine, no autoaim, and pitch only from
the D-pad at one fixed speed. All of that is replaced.

## Modules

| File | Role |
| --- | --- |
| `src/hud_layout.c,h` | Portable (no KOS). OpenCE struct overlays (size-asserted), `hud_calculate_point`, flash colours, number layout, the 19 crosshair states, weapon/grenade/unit HUD walkers, damage arrows, hmt/ustr readers. Draws through a sink. |
| `src/hud_sensor.c,h` | Portable. Motion sensor history ring and blip placement. |
| `src/hud_game.c,h` | PVR sink: sprite lookup, meters, messages, item log, motion tracker and damage drawing, per-frame update. |
| `src/aim.c,h` | Portable. Autoaim/magnetism target selection, projectile bend, look function, yaw acceleration, autocenter, zoom, tag readers. |
| `src/aim_tags.c,h` | Loads the pistol/rifle `weap` tags and the globals player control from `tags.pak`. |
| `tools/assets/export_hud_sprites.py` | `hud_sprites.pak`: sprite rectangles and meter pip tables (see Adaptations). |
| `tests/hud_test.c`, `tests/aim_test.c`, `tests/test_hud.py` | Host tests against the real a10 tags. `build/hud_test --dump pistol` prints a frame's draws for compositing a preview. |

## OpenCE trace

| Source | Establishes | Here |
| --- | --- | --- |
| `interface/hud.c` `hud_draw_screen` :1400 | Draw order: crosshair, weapon HUD, grenade HUD, unit interface (shield, health, motion sensor), nav points, damage arrows, messages. HUD only while the unit lives and `show_hud`. | `hud_game_frame` |
| `interface/hud_weapon.c` `hud_update_weapon_local_player` :690, `crosshairs_draw` :960 | 19 crosshair states, parent chain, flash/latch timing. The crosshair is a fixed bitmap at the window centre (`_hud_anchor_center`, offset 0), not a projected aim point. `aim` is the target-lock state (`autoaim_level == 1.0`), `zoom` shows the scope label. | `hud_weapon_update`, `hud_crosshairs_draw` |
| `hud_weapon.c` `render_weapon_hud` :1356, `render_grenade_hud` :553 | Flash cutoffs per state, overlay flags, statics -> meters -> numbers -> overlays, numbers divided by clip size, range/height numbers. | `hud_weapon_render`, `hud_grenade_render` |
| `interface/hud_draw.c` :1004 `hud_calculate_point`, :1124 `get_flash_color`, :1740 `hud_calculate_bitmap_bounds`, :1863 `hud_draw_meter`, :1985 `hud_draw_numbers` | Placement from the window corners (scale always 1.0), bounds by anchor, flash curve, meter colour branches, digit layout (right to left, trailing zeros as the tag says). | `hud_layout.c` |
| `interface/hud_unit.c` :508, :785 | Shield memory and fade, overcharge colours, health colour cutoffs, shield and health flash, motion sensor panel. | `hud_unit_update`, `hud_unit_render` |
| `hud_unit.c` :614, `effects/player_effects.c` :1282 | Damage arrows: top/bottom when the attacker is more than 30 degrees above/below, left/right by the angle, shown while the tick counter is 1..29. | `hud_damage_hit`, `hud_damage_render` |
| `interface/motion_sensor.c` :292, :507, :637, :1011, :1050; halo-64 `rasterizer/xbox/rasterizer_xbox_motion_sensor.c` :134-:343 | History ring of 10, full scan every 15 ticks, moving or firing units in range, blip type colours, `distance^0.7` mapping, fading ripple. Blip position `p * -1/32` (x) and `p / 32` (y) in panel units, radius `size / 16` units, one unit = the 42 px panel radius, colour times intensity, additive. | `hud_sensor.c` |
| `interface/hud_messaging.c` :1361, :522, `interface/hud.c` :849 `hud_autosave` | Help text from the level hmt, icons from `messaging_icons`, item log: 4 lines, 2 s up, 2 s fade (`alpha * fade^1.9`), "Checkpoint... done". | `hud_game.c` `draw_messages` |
| `game/aim_assist.c` :142-:700 | Autoaim/magnetism levels (attenuation to half angle and half distance), target ordering, line of sight, projectile bend toward the target, pinned to the deviation cone. | `aim.c` |
| `game/player_control.c` :567, :1131-:1361, :762, :2067, :747 | Look function (matg), look rates 120/60 deg/s, yaw acceleration (x3 after 1 s pegged), zoom slows look, magnetism friction/adhesion, autocenter, zoom toggle. | `aim.c`, `level.c` |
| `items/weapons.c` :1200, :1218, :1241 | Zoom rotate, magnification, field of view divided by magnification. | `aim.c`, `level.c` |

Tag values read at runtime (a10, checked by the host tests): pistol autoaim 3 deg / 30 wu, magnetism 6 deg / 30 wu, zoom 2x;
assault rifle autoaim 6 deg / 25 wu, magnetism 12 deg / 25 wu, no zoom; magnetism friction 0.6, adhesion 0.7; look function
`0, .05, .1, .25, .58, 1`; yaw 120 deg/s, pitch 60 deg/s, acceleration scale 3 over 1 s above 0.85 deflection; autolevel 0.5;
motion sensor range 20 wu, scale 32 px, velocity sensitivity 0.0002.

The a10 HUD reads: ammo and grenades top left, shield and health top right, motion tracker bottom left, reticle at the centre.
Corners are exactly the tags' `absolute_placement.corner`.

## Script flags: what the a10 opening hides and when it shows each piece

OpenCE has flags the level scripts set: `show_hud` (`hud.c:260`, default true), the crosshair flag (`hud_weapon.c:477`, default on), and
per unit panel a show and a blink flag (`hud_unit.c:319-385`). A hidden panel is not drawn at all, background included
(`hud_unit.c:918, 1038, 1129`); a blinking one draws with the flash colour. a10's own scripts (`campaign/scripts.json`):

| Script | HUD calls |
| --- | --- |
| `tutorial_setup` (60) | input off, `hud_show_crosshair/health/shield/motion_sensor false`, objective 28. Later `hud_show_crosshair true` after `mark_tutorial_action`. |
| `tutorial_hud_health` (36) | Cortana line, `hud_show_health true`, `hud_blink_health true`, health stepped up to max, blink off. Sets `mark_tutorial_hud_health`. |
| `tutorial_hud_shield` (49) | waits for volume `yellow_square`, input off, `hud_show_shield true`, `hud_blink_shield true`, shield max set, current 0, help text; later blink off. |
| `tutorial_motiontracker` (56) | waits for the player in volume `motiontracker_1` and a conversation, then `hud_show_motion_sensor true`. |
| `title_training/bridge/escape` | `show_hud false` then `true` around the title cards. |

The port cannot run these: the steps wait on the marines (`ai_command_list` is omitted) and on player actions the port does not
script. So the flags are real (`hud_hide`/`hud_blink` in `level.c`, drawn by `hud_layout.c`/`hud_game.c`, saved in checkpoints) and the
tutorial stage machine in `level.c` flips them in the script's order of reveals, standing in for the missing scripts:

| Port stage | OpenCE equivalent | HUD hook |
| --- | --- | --- |
| 0 look up, 1 look down | `tutorial_looking` | everything hidden (`tutorial_setup`) |
| 2 health (3 s) | `tutorial_hud_health` | health shown and blinking; the 3 s is a port stand-in for Cortana's line, the health fill steps are not animated |
| 3 shield recharge | `tutorial_hud_shield` | shield shown and blinking, shield to 0 and recharging; blink off when charged |
| 4 move out of the tube | `tutorial_action` | after it the crosshair comes on (`hud_show_crosshair true`) |
| after the tutorial, walking into `motiontracker_1` | `tutorial_motiontracker` | motion tracker shown (the conversation wait is not reproduced) |

Only on Normal difficulty (the port's `tutorial` branch, `mark_tutorial_setup`); on the others nothing is hidden. Not done:
`show_hud` false for the title cards (the port has no title-card script), and the real step order past the tube (moving, looking
targeted, jump, crouch, ...) which has no counterpart in the port yet.

## Dreamcast adaptations

Each is the smallest change a Dreamcast constraint forces; what still differs from OpenCE is stated.

1. **Pitch on a one-stick pad.** OpenCE reads analog yaw and pitch. Any look bound to a stick feeds the look function its analog
   value: the FACE BUTTONS MOVE scheme (stick looks both ways, the face buttons walk) and DUAL STICK give true analog pitch. A look
   bound to a button or key (the CLASSIC scheme's D-pad) gets a full-scale input that ramps 0.3 -> 1.0 over half a second held
   (`aim_pitch_input`), so a tap is a fine adjustment and a hold is full speed; the ramp constants are mine, not OpenCE's. OpenCE
   autocenter (walking forward with no pitch input and no magnetism) eases the view level, which takes load off the D-pad.
2. **Meters.** OpenCE's pixel shader lights texels whose alpha is within the meter value; the PVR cannot test alpha per texel.
   The a10 meter bitmaps hold their pips as slanted stripes (and, for health, a snaking path), one texel alpha per pip, so a
   column or right-edge table cannot reproduce them (an earlier version did that and every meter read empty or full).
   `export_hud_sprites.py` groups the texels of one alpha (neighbours within 1 are DXT noise) into pips and fits each pip with
   straight-edged bands (least squares per row edge, <= 1.2 px error, retried at 1.8, 2.7 and a hard 4 px for a sprite over 500
   bands; thresholds are never merged, the runtime tests each pip's own alpha). `hud_game.c` draws the pips as flat additive quads
   (`level_hud_flat`) in three groups, each pip once (`hud_meter_bands`, `hud_pip_range` in `hud_layout.c`): alpha <= lit in the
   gradient colour (vertex colour min -> max across the sprite), lit < alpha <= flash in the flash colour, the rest in the empty colour.
   Flat, because the `add` header multiplies by texel alpha and the threshold alphas (21..255) would dim low pips. Differences: the exact
   shader combiner (`rasterizer_xbox_dynavobgeom.c`:447+) was not decoded, so the lit threshold (`alpha <= am*value+bias`) and the
   gradient direction are inferred and unverified; pip edges are not antialiased (the bitmap's own smoothing is gone).
   **Cost (TA bandwidth, not measured on hardware).** The tolerance retry cannot reach 500 on a10: a stripe profile is one pip per
   (stripe, alpha), so the count is the connected pieces, not the edge error (the a10 rifle ammo meter has 1122 pips at any tolerance,
   shield 219, health 435; the pak is unchanged by the 4 px cap). The worst frame is about 1776 pips, each four 32 byte vertices on the
   translucent list; the polygon header is submitted once per band, not per pip, and the range of a band is found by binary search
   (`test_pip_budget` bounds the tables). Profile with docs/PROFILING.md on the dev image before trusting the number; if it hurts, the
   lever is fewer pips for a meter whose reachable thresholds are sparser (not done: it would change which texels light).
   **Meter tint not applied.** OpenCE sets `tint_color = alpha_intensity(fade, 1-opacity)` (`hud_draw.c:1959`) and uses it as BLENDCOLOR
   (SRCBLEND=CONSTANTCOLOR, DESTBLEND=SRCALPHA) and `constant_1[3]` (`rasterizer_xbox_dynavobgeom.c:437,474`). With opacity 0 (a10) the
   source factor is 1, so only `fade` (a10 shield 0.5, health 0.75) could differ, through the stage 3 alpha (fade + empty alpha, partly
   decoded). The port ignores both `fade` and `opacity` (`hud_meter_t`); the effect is unverified, so the pip colour is not scaled.
   **Rounding.** The shield, maximum shield and flashlight meter values round to nearest like OpenCE's `fast_ftol` (`hud_unit.c:1012`,
   `:1315`); health truncates like `fast_ftol_C` (`hud_unit.c:1102`; its body is a stub in the OpenCE listing, the truncation is assumed).
   **Observation, unverified.** a10's shield sprite carries texel alphas only between 126 and 192 (`a8y8`), so with the inferred test the
   shield bar lights none of its area below value 71 of 198 and all of it from value 137: half shield lights about 14% of the area,
   health 50% lights about half. If the shield looks wrong in game, the combiner decode above is the place to look.
   The sprite size of a meter comes from `level_hud_size` (no texture upload): a meter never depends on its bitmap's VRAM copy.
3. **Colour alpha 0 means opaque.** `ui\hud\cyborg`, the pistol reticle etc. store colours like `0x002896ff` (alpha 0). Taken
   literally the pistol reticle would never show, so tag colours with alpha 0 are drawn with alpha 255 and non-zero alphas
   (backgrounds 0xdc, scope label 0x3c) are used as is. Unverified (the Xbox combiner was not decoded); one `hud_color_alpha` to change.
4. **Blending.** `alpha_multiply_add` is drawn as PVR source-alpha/one (`add` header of `level.c`), modulated with the vertex colour.
5. **Autoaim body.** Actors are capsules (gameplay.h), not biped pelvis/head nodes: the pill is 30%..85% of the actor height; its
   width is the biped tag's `autoaim_width` (`bipeds.c:1070`; elite/grunt .07, marine .06 read from a10, others fall back to the hit
   radius), not the hit radius (an earlier version used the radius, ~2.5x too wide). The line of sight tests the world only
   (`world_trace`), not other units. Magnetism follows OpenCE's `local_player_aim_assist` (`aim_assist.c:674`): the target's own
   velocity minus the player's, per tick (`dt * 30`), taken from the actor position, not from the autoaim point (that point rides the
   aim ray, so tracking it fed the view's own turn back: 1.33x input, running away below ~21 fps; `tests/aim_test.c`
   `test_magnetism_no_feedback`). The magnetism velocity is per tick, so it is frame-rate independent (`test_magnetism_rate_independent`);
   a frame in which the eye or the actor moved more than 0.25 wu per tick (teleport, stall; `level.c` clamps dt to 0.1 so dt cannot
   show it) counts as first sight. That reset is a Dreamcast adaptation: OpenCE reads the physics-step velocity and has no frame diff.
   Target filters (`aim_assist.c:359-363`, `:421-431`): ignored-by-autoaiming actors are skipped and the matg inconsequential scale
   multiplies the magnetism of flagged actors (`aim_find_c`, `gameplay_actor_t.aim_flags`, bits 21 and 19 of the biped tag's unit flags
   at 0x17c; the control block is passed in at both `level.c` call sites). Verified against the a10 tags with `tools/assets/halotags.py` (Biped "unit flags"): elite 0x440000, grunt 0x40000,
   marine_armored 0x1840000, cyborg 0x448008, crewman and pilot 0x40000; none sets either bit, so in a10 the flags are 0 for every
   actor and these filters change nothing there. Only the cinematic wounded marines (0x100200, "special") differ and they are not
   hostile. Hunters stay targets: OpenCE's biped mask includes them. Not applied: camouflage and invisible, since the port has no
   active-camouflage state and no a10 hostile unit uses it.
   Mouse aiming (`player_control.c:1283-1293`) zeroes `magnetism_level`: the look bend is skipped and the autocenter's magnetism
   gate stays open. OpenCE's `halo_linux_mouse_aiming` (`xinput_sdl.c:238-257`) is sticky, true once the mouse moved after the look stick
   last was deflected past 0.25 and until it is again; `level.c aim_mouse_last` does the same (D-pad and keys are not the stick). OpenCE's
   `input.mouse_aim_assist` option (default off) has no counterpart.
   The damage arrows' last shown `hit_serial` is resynced on level entry (`last_hit_serial`), so a checkpoint restore or a new campaign
   shows no stale arrow.
6. **Controls.** The pad has four face buttons and two triggers, OpenCE binds more. By default L is the zoom control (OpenCE
   `_button_scope_zoom`, toggle), melee button + L throws a grenade, melee button + R is the grenade type switch (the port has only frag
   grenades, so it does nothing yet), a melee tap fires on release so a chord does not strike, and R is ignored while the chord's
   modifier is held. Four schemes and a remap page change all of it: docs/CONTROLS.md, `controls.c`.
   **Requested but not done:** zoom on "every gun". OpenCE gives zoom only to weapons whose tag has zoom levels (pistol 2x;
   the assault rifle has none). Extending it to the rifle is a departure; it is one `aim_weapon_t.zoom_levels` value away if wanted.
7. **Field of view.** Fixed 70 degrees (the port's `focal`), divided by the zoom magnification like OpenCE. The port-only
   `render_fov_reticle_scale` of the PC build is not applied.
8. **Icons in messages.** The a10 tutorial messages name Xbox controls by icon number. They are read through the player's bindings
   (`expand_icon` in `hud_game.c`): the message and the icon together name an action pair (the left stick is "turn left and right" in
   `tutorial_looking_1l` and "move forward and backward" in `tutorial_moving_1l`), and what the current scheme binds to those
   actions is printed: "STICK" for a stick, "2ND STICK", "MOUSE", "D-PAD UP/DOWN" for a pair on the D-pad, "W A S D", "Y / A". An action
   bound to a pad button with an icon (A B X Y L R) draws that icon, a chord draws two icons. The legacy layout messages (`*_1l`) are
   used because the pad has no right stick by default.
9. **Widescreen.** The video option squeezes x about the centre, as `rect()` does for everything else.
10. **Margin.** OpenCE's HUD sits at the tag offsets from the screen edge and I found no safe-area handling in the source I traced.
    A television overscans that, so VIDEO > HUD MARGIN (default MEDIUM) moves every corner-anchored element in by 0, 12, 24 or 36
    pixels (left and right) and 0, 9, 18 or 27 (top and bottom): `hud_layout_set_inset`, applied in `hud_calculate_point` and to the
    damage arrows. NONE is OpenCE's own placement. The crosshair at the centre is not moved.

## Port additions OpenCE does not have

* The objective line (`campaign_objective`) stays as before, drawn at the messaging position. The a10 `hudg` objective colour has
  zero up and fade ticks, so OpenCE would show no objective text. Say if it should go.
* The tutorial prompts use the level's hmt messages `tutorial_looking_1l`, `tutorial_looking_2l`, `hud_shield_1`,
  `tutorial_moving_1l` for the port's existing four tutorial stages (before: invented "LOOK UP" etc. strings).

## Not implemented, or unverified

* **HUD warning sounds** are done for shield hit/charge/low/depleted and the low-health heartbeat (`play_hud_sounds`, `hud_game.c`;
  OpenCE `hud_unit.c:399`, `hud_sounds.c:55`; the five `snd!` tags are in the `common` sfx group). The flag word and the per-flag player
  are portable and host tested (`hud_sound.c`, `tests/hud_test.c`). Confirmed against OpenCE and a10's `ui\hud\cyborg` unhi sounds
  block: flags 1 shield charging -> 1418, 2 shield damage -> 1416 (impulse, once per rising edge), 4 shield low -> 1420, 8 shield empty
  -> 1422, 16 health low -> 1424 (loops); shield damage is `last_shield_vitality > shield_vitality`, the held memory of
  `hud_unit_update` (15 tick hold), so a burst of hits is one sound; the shield flags need the shield panel shown and a remembered
  shield, the health flag the health panel shown, all of them a living unit and `show_hud` (`HUD_PIECE_ALL` in `hide`); a loop is
  stopped when its flag clears (`hud_sounds.c:110`), a new shield_hit stops the previous one (`:93`). Dreamcast adaptations: `sfx.c`
  has no looping voice, so a loop re-triggers its clip every clip length while its flag is set, and its channel is stopped
  (`sfx_stop`) on flag clear, death, hide, `hud_game_reset` and `hud_game_release`, and everything on `sfx_shutdown`; a stop is only
  sent while the clip should still be running (the channel is reused after it ends), so a clip that ended early is never cut. The loop
  restarts every clip length with a gap of at most one tick instead of a seamless loop. `hud_game_silence` stops the loops when the pause menu
  opens (`resident_pause` in `level.c`). A checkpoint retry re-enters `level_view`, which runs `hud_game_reset` and resyncs the damage-arrow serial. **Volumes** 200 (hit), 180 (loops), 220 (heartbeat) are a Dreamcast mix
  choice, not tag data: each sound carries a `scale` (0.0 in a10, passed at `hud_sounds.c:97,104`) whose mapping to gain was not
  traced. Not done: the checkpoint sound (null in a10's `hudg`), pickup sounds (2101, 2111; belong to the pickup path), health empty
  and minor/major damage flags (a10's block has no entries for them).
* **Weapon-mounted ammo display** (the rifle's `numbers` and `compass` parts): `convert_models.py` exports the chicago numeric flag and
  counter limit, `level.c numeric_entry` picks the digit bitmap as `rasterizer_xbox_transparent_geometry.c:2453` does
  (`numeric_counter`, `aim.c`), from rounds loaded / maximum. The compass is `objects.c:2365-2377` (`_object_function_compass`):
  `0.5 + signed_angular_difference(scenario local_north, atan2(forward.i, forward.j)) / 2pi` pinned to 0..1 (`real_math.h:936,965`),
  the previous value kept while `|forward.k| >= 0.995`. `local_north` is read from the scenario blob in `tags.pak` (byte 76,
  `scenario_definitions.h:253`) once; a10's is 0.0. Departures: (1) OpenCE reads each object's own animation values, but the port
  keeps no rounds_loaded for a dropped or placed weapon, so only the held first-person gun and arms show the player's ammo and
  heading; every other model (a rifle on the floor, an actor's rifle) shows a full magazine and the compass at north (1.0 / 0.5).
  (2) The compass heading is the camera's forward, not the weapon object's node 0 forward (the first-person gun follows the aim).
  Dreamcast cost: the digit bitmaps are counted and checked contiguous once at model load (`num_first`, `num_frames`; a tag whose
  bitmaps are not in data index order falls back to its static bitmap), `trim_scene_textures` keeps them resident so showing a new
  digit never uploads mid-frame after a trim, and a failed digit upload draws the static bitmap. The pistol's display is not
  verified in game.
* **Flashlight:** see docs/CAMPAIGN_RUNTIME.md, "Flashlight". Its HUD meter shows (full) once the light power reaches 1 (`hud_unit.c:879`), not when the switch trips.
* Waypoints (whether a10 scripts use them was not checked), weapon
  swap/pickup prompts (the port picks up automatically), plasma grenades, the scope screen effect (mask + convolution; the PVR has
  no screen convolution and the mask semantics were not verified), split screen and vehicle HUDs.
* Motion sensor sweep: OpenCE draws the blips into an offscreen texture, tints it with the sweeper bitmap and masks it with
  `hud_sweeper_mask` (`rasterizer_xbox_motion_sensor.c` `blip_end`). halo-64's N64 port, and this one, skip that: no render target,
  no sweep pass, no mask. The blips are range-limited to the panel, so only the sweep's blue wash and the circular clip of blips
  that overlap the panel edge are lost.
* VRAM: the HUD bitmaps load on first use (about 1 MB when every element has been shown; `sys_usage` in the stats box shows it).
  Not measured on hardware: the emulator was not booted.

## Checking

* `python -m unittest tests.test_hud` runs the layout, sensor and aim tests against `assets_build/a10/tags.pak`.
* `build/hud_test --dump pistol|rifle` prints each draw of a frame (bitmap, sequence, placement, colour); compositing those onto a
  screenshot shows the layout without hardware.
* Full suite (`python -m unittest discover -s tests`, Windows: Python 3.12 and MinGW `gcc` first in `PATH`; without `gcc` the
  compile-based tests skip): 97 tests ran, 95 passed, 2 errored when this was written (the count grows with every test added). The two
  that do not, `test_level_regressions` and `test_cinematic_residency`, compile functions extracted from `level.c` whose harness does
  not define `leaf_clusters` / `cluster_at`, which `level.c` at HEAD already uses (the visibility work), not this change.
  `test_pause_residency` and `test_campaign_integration` also extract `level.c` text and pass (the latter gained HUD stubs).
