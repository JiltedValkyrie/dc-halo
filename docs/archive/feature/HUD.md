# HUD and aiming

The player HUD is OpenCE's own: the HUD tags in `tags.pak` (hudg, unhi, wphi, grhi, hud#, hmt, ustr) are walked by the same
logic OpenCE runs, and the bitmaps come from `bitmaps.pak`. Aim assist, the look curve, autocenter and zoom are OpenCE's too.
OpenCE source: `<OpenCE checkout>/source/` (paths below relative to it).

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
| `src/aim_tags.c,h` | Loads the `weap` tag of every `weapons.bin` weapon (by tag index; pistol and rifle required), the vehicle guns' too, and the globals player control from the current map's `tags.pak` (`map_root()`); `aim_tags_reset` on a map change. |
| `src/aim_line.h` | Portable. The reticle's line trace and the shot's turn toward its point (`player_aim_projectile`), "Where the shot goes" below. |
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
| `interface/hud_nav_points.c` :639 `hud_get_nav_point_render_type`, :678 `custom_render_nav_point`, :900 `hud_render_nav_points`, :975 update; `hud_definitions.h` :90; `hs/hs.c` :14672-14690; `render/render_cameras.c` `render_camera_view_to_screen` | Four nav slots per player (`activate_team_nav_point_flag` updates a slot with the same flag, else takes a free one; the object kind `activate_team_nav_point_object` the same for an object). Flag points sit at the cutscene flag plus the script's z offset; object points at the object's bounding sphere centre plus it. Occluded when a line-of-sight test from the head hits anything but the target. Arrow scale 0.5 beyond 15 wu, else `(1 - d/15)^0.7 + 0.5`. Projection in view space (x right, y up); behind the camera or outside the ellipse (`hudg` waypoint offsets inset the window) the arrow clamps to the ellipse and turns by `-atan2(x, y)` unless the arrow has `dont_rotate_offscreen`. Three sprite sequences per arrow (on screen, off screen, occluded); colour times `1 - fade`, alpha = opacity. Distance in metres (`d * 3.048`), 3 digits + 1 decimal + `m`, drawn by the arrow only while it is not off screen. | `campaign.c` `CAMP_NAV_ON/OFF`, `level.c`, `hud_nav_place`, `hud_nav_render` |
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

OpenCE has flags the level scripts set: `show_hud` (`hud.c:262`, default true), the crosshair flag (`hud_weapon.c:480`, default on), and
per unit panel a show and a blink flag (`hud_unit.c:320-386`). A hidden panel is not drawn at all, background included
(`hud_unit.c:932, 1038, 1129`); a blinking one draws with the flash colour. a10's own scripts (`campaign/scripts.json`):

| Script | HUD calls |
| --- | --- |
| `tutorial_setup` (60) | input off, `hud_show_crosshair/health/shield/motion_sensor false`, objective 28. Later `hud_show_crosshair true` after `mark_tutorial_action`. |
| `tutorial_hud_health` (36) | Cortana line, `hud_show_health true`, `hud_blink_health true`, health stepped up to max, blink off. Sets `mark_tutorial_hud_health`. |
| `tutorial_hud_shield` (49) | waits for volume `yellow_square`, input off, `hud_show_shield true`, `hud_blink_shield true`, shield max set, current 0, help text; later blink off. |
| `tutorial_motiontracker` (56) | waits for the player in volume `motiontracker_1` and a conversation, then `hud_show_motion_sensor true`. |
| `title_training/bridge/escape` | `show_hud false` then `true` around the title cards. |

The port now runs these scripts for real (docs/archive/campaign/CAMPAIGN_RUNTIME.md, "The opening"): `CAMP_PLAYER_HUD_SHOW/BLINK` flip the flags (`hud_hide` /
`hud_blink` in `level.c`, drawn by `hud_layout.c`/`hud_game.c`, saved in checkpoints), the marines' command lists and lines pace the steps, and the
health and shield are set through `unit_set_maximum_vitality` / `unit_set_current_vitality`. The old stage machine that stood in for them is gone.
Only on Normal difficulty (`tutorial_setup`); on the others nothing is hidden. `cinematic_start` hides the whole HUD (`hud.c` / `hud_unit.c` skip
their panels while a cinematic is in progress).

## Dreamcast adaptations

Each is the smallest change a Dreamcast constraint forces; what still differs from OpenCE is stated.

1. **Pitch on a one-stick pad.** OpenCE reads analog yaw and pitch. Any look bound to a stick feeds the look function its analog
   value: SOUTHPAW (STICK LOOKS) (stick looks both ways, the face buttons walk) and DUAL STICK give true analog pitch. A look
   bound to a button or key (CLASSIC (STICK MOVES) face buttons) gets a full-scale input that ramps 0.3 -> 1.0 over half a second held
   (`aim_pitch_input`), so a tap is a fine adjustment and a hold is full speed; the ramp constants are mine, not OpenCE's. OpenCE
   autocenter (walking forward with no pitch input and no magnetism) eases the view level, which takes load off the D-pad.
2. **Meters.** OpenCE's meter combiner (`hud_draw.c:1876 hud_draw_meter`, register words at `rasterizer_xbox_dynavobgeom.c:422-481`,
   decoded with the NV2A combiner layout) works per texel of the `a8y8` meter bitmap, with I = byte 0 (intensity) and C = byte 1
   (coverage):
   - **Lit test, stage 3 mux on `I + 0.5 - max_alpha`.** A texel is lit when I < max_alpha, else it is background. The intensity byte
     holds one threshold per round: the a10 rifle has exactly 60 (4*n) and the pistol 12 (20*n+10). With am/ab from the tag, one
     shot turns off one bullet.
   - **Lit colour, stages 0-2.** `lerp(gradient_min, gradient_max, I)`, so the gradient runs by intensity, not position. Stage 2 adds
     the flash colour scaled by `clamp(1 - 2*clamp(4*(min_alpha - I)))`: full at and above min_alpha, fading out 32 levels below it.
     Lit alpha is the tint alpha `fade`.
   - **Background colour.** `empty_color` rgb, with alpha 255 - empty alpha.
   - **Final combiner.** rgb x C; texels with C = 0 are killed.
   - **Blend.** `src*(1 - opacity) + dst*src.a`. So a lit round dims what is behind it to `fade` (a10 weapons 0.75).

   **The PVR cannot run this test per texel.** `export_hud_sprites.py` groups the texels of one threshold into pips and fits each pip
   with straight-edged bands:
   - neighbours within 1 count as DXT noise;
   - least squares per row edge, at most 1.2 px error; a sprite over 500 bands is retried at 1.8, 2.7 and a hard 4 px;
   - thresholds are never merged.
   A pip stores `alpha = I + 1`, so the runtime's `alpha <= lit` is OpenCE's strict `I < lit` and I = 0 stays a pip. It also stores the
   mean coverage of its texels. Texels with C < 64 are antialiasing fringe and are left out of the shape.

   `hud_game.c` draws each pip once, as a flat quad (`hud_meter_bands`, `hud_pip_range` in `hud_layout.c`), in three bands:
   below min_alpha, min..max (the flash band), and the background when it draws anything. The pip colour is the combiner evaluated at
   the pip's intensity and coverage (`hud_meter_pip_argb`). The blend is src ONE, dst SRCALPHA, which is OpenCE's blend with
   `1 - opacity` folded into the colour.

   **Differences from OpenCE:**
   - Pip edges are hard, not antialiased.
   - Coverage is one mean per pip, not per texel. This keeps the shield bar at its tag translucency: C ~ 145..192 throughout.
   - Flash glow and gradient are exact per threshold.

   **Fixed 2026-10-15.** The exporter used to threshold on byte 1 (coverage). The rifle got about 16 coverage classes instead of
   60 rounds, so firing switched off antialiasing edges across every bullet at once: no single bullet went out, and the whole meter
   faded. The gradient also ran by x, and the flash band dropped the gradient. The old note that "the shield lights nothing below
   71" came from the same bug.

   **Cost (TA bandwidth, not measured on hardware).** Pip counts on a10:
   | Meter | Pips | Before the fix |
   | --- | --- | --- |
   | Rifle | 90 | 1122 |
   | Pistol | 129 | |
   | Densest ammo meter (seq 3) | 495 | |
   | Shield | 754 | |
   | Health | 11 | |
   The worst frame is about 1260 pips, each four 32 byte vertices on the translucent list, with one polygon header per band and a
   binary search per band. `test_pip_budget` bounds the tables, and `tests/hud_test.c test_ammo_rounds` checks that every magazine
   count lights exactly that many rounds in one colour.

   **Rounding.** The shield, maximum shield and flashlight meter values round to nearest like OpenCE's `fast_ftol`
   (`hud_unit.c:1026`, `:1315`). Health truncates like `fast_ftol_C` (`hud_unit.c:1116`; its body is a stub in the OpenCE listing,
   so the truncation is assumed).

   The sprite size of a meter comes from `level_hud_size` (no texture upload): a meter never depends on its bitmap's VRAM copy.
3. **Colour alpha 0 means opaque.** `ui\hud\cyborg`, the pistol reticle etc. store colours like `0x002896ff` (alpha 0). Taken
   literally the pistol reticle would never show, so tag colours with alpha 0 are drawn with alpha 255 and non-zero alphas
   (backgrounds 0xdc, scope label 0x3c) are used as is. Unverified (the Xbox combiner was not decoded); one `hud_color_alpha` to change.
4. **Blending.** `alpha_multiply_add` is drawn as PVR source-alpha/one (`add` header of `level.c`), modulated with the vertex colour.
5. **Autoaim body.** Actors are capsules (gameplay.h), not biped pelvis/head nodes: the pill is 30%..85% of the actor height; its
   width is the biped tag's `autoaim_width` (`bipeds.c:1055`; elite/grunt .07, marine .06 read from a10, others fall back to the hit
   radius), not the hit radius (an earlier version used the radius, ~2.5x too wide). The line of sight tests the world only
   (`world_trace`), not other units. Magnetism follows OpenCE's `local_player_aim_assist` (`aim_assist.c:694`): the target's own
   velocity minus the player's, per tick (`dt * 30`), taken from the actor position, not from the autoaim point (that point rides the
   aim ray, so tracking it fed the view's own turn back: 1.33x input, running away below ~21 fps; `tests/aim_test.c`
   `test_magnetism_no_feedback`). The magnetism velocity is per tick, so it is frame-rate independent (`test_magnetism_rate_independent`);
   a frame in which the eye or the actor moved more than 0.25 wu per tick (teleport, stall; `level.c` clamps dt to 0.1 so dt cannot
   show it) counts as first sight. That reset is a Dreamcast adaptation: OpenCE reads the physics-step velocity and has no frame diff.
   Target filters (`aim_assist.c:362-366`, `:421-431`): ignored-by-autoaiming actors are skipped and the matg inconsequential scale
   multiplies the magnetism of flagged actors (`aim_find_c`, `gameplay_actor_t.aim_flags`, bits 21 and 19 of the biped tag's unit flags
   at 0x17c; the control block is passed in at both `level.c` call sites). Verified against the a10 tags with `tools/assets/halotags.py` (Biped "unit flags"): elite 0x440000, grunt 0x40000,
   marine_armored 0x1840000, cyborg 0x448008, crewman and pilot 0x40000; none sets either bit, so in a10 the flags are 0 for every
   actor and these filters change nothing there. Only the cinematic wounded marines (0x100200, "special") differ and they are not
   hostile. Hunters stay targets: OpenCE's biped mask includes them. Not applied: camouflage and invisible, since the port has no
   active-camouflage state and no a10 hostile unit uses it.
   Mouse aiming (`player_control.c:1299-1309`) zeroes `magnetism_level`: the look bend is skipped and the autocenter's magnetism
   gate stays open. OpenCE's `halo_linux_mouse_aiming` (`xinput_sdl.c:238-257`) is sticky, true once the mouse moved after the look stick
   last was deflected past 0.25 and until it is again; `level.c aim_mouse_last` does the same (D-pad and keys are not the stick). OpenCE's
   `input.mouse_aim_assist` option (default off) has no counterpart.
   The damage arrows' last shown `hit_serial` is resynced on level entry (`last_hit_serial`), so a checkpoint restore or a new campaign
   shows no stale arrow.
6. **Controls.** The pad has four face buttons and two triggers, OpenCE binds more. By default L is the zoom control (OpenCE
   `_button_scope_zoom`, toggle), melee button + L throws a grenade, melee button + R is the grenade type switch (the port counts plasma
   grenades on pickup, and the switch skips a type with none left, `gameplay_switch_grenade`), a melee tap fires on release so a chord does not strike, and R is ignored while the chord's
   modifier is held. Four schemes and a remap page change all of it: docs/CONTROLS.md, `controls.c`.
   **Requested but not done:** zoom on "every gun". OpenCE gives zoom only to weapons whose tag has zoom levels (pistol 2x;
   the assault rifle has none). Extending it to the rifle is a departure; it is one `aim_weapon_t.zoom_levels` value away if wanted.
7. **Field of view.** Fixed 70 degrees (the port's `focal`), divided by the zoom magnification like OpenCE. The port-only
   `render_fov_reticle_scale` of the PC build is not applied.
8. **Icons in messages.** The a10 tutorial messages name Xbox controls by icon number. They are read through the player's bindings
   (`expand_icon` in `hud_game.c`): the message and the icon together name an action pair (the left stick is "turn left and right" in
   `tutorial_looking_1l` and "move forward and backward" in `tutorial_moving_1l`), and what the current scheme binds to those
   actions is printed: "STICK" for a stick, "2ND STICK", "MOUSE", "D-PAD UP/DOWN" for a pair on the D-pad, "W A S D", "Y / A". An action
   bound to a pad button (A B X Y L R, Start) prints its letter in brackets, `[A]`, a chord two of them, `[L]+[X]`, in the message's
   font and colour (`button_label` in `draw_runs`; the icon's own colour when `_hud_icon_use_color_bit` is set). OpenCE draws the Xbox
   glyph from `messaging_icons` (`hud_messaging.c` `render_state_bitmap` :522); the Dreamcast pad has no such buttons, and the glyph
   sheets (`hud_msg_icons` 128 KB + `hud_msg_icons_sm` 64 KB of ARGB4444) are VRAM the world needs, so they are never uploaded
   (2026-10-20; the `_sm` sheet only from the 2026-10-24 stub, `hud_game_each_texture` skips just the globals' `hud_msg_icons`). The legacy layout messages (`*_1l`) are used because the pad has no right stick by default.
   Keyboard/mouse UI prompts use ENTER / BACKSPACE for accept / back (SPACE also accepts). The campaign tutorial now latches the
   same accept edge as cinematic skip, including keyboard input, rather than only raw pad A. OpenCE trace:
   `game/player_control.c` `player_control_action_test_check_reset_input_blob` calls `player_control_action_test_note`, then
   latches `input->accept` / `input->back` for the script tests; `player_control_action_test_accept` reads that latch.
   `interface/hud_messaging.c` `render_state_bitmap` resolves message icons from the messaging icon table.
   Dreamcast adaptation: use the selected input scheme's text labels instead of Xbox glyphs; tutorial gates stay unchanged.
   `hud_messaging.c` `enum hud_icon_type` defines 22 as Jump, 28 as Accept and 29 as Back: Accept always names the fixed UI key,
   even when Jump is remapped. `controls_ui.h` shares the icon mapping and input edges with host tests. Accept and Back edges
   are suppressed until release after pause/help screens and scene reloads. Escape remains the gameplay pause key; Backspace is
   tutorial Back, so opening pause cannot answer a tutorial question.
9. **Widescreen.** The video option squeezes x about the centre, as `rect()` does for everything else.
10. **Margin.** OpenCE's HUD sits at the tag offsets from the screen edge and I found no safe-area handling in the source I traced.
    A television overscans that, so VIDEO > HUD MARGIN (default MEDIUM) moves every corner-anchored element in by 0, 12, 24 or 36
    pixels (left and right) and 0, 9, 18 or 27 (top and bottom): `hud_layout_set_inset`, applied in `hud_calculate_point` and to the
    damage arrows. NONE is OpenCE's own placement. The crosshair at the centre is not moved.
11. **Player death (M4).** While the player is dead (`gameplay.player.dead`) the HUD panels, nav points and damage arrows are not
    drawn and the first person weapon is hidden; the HUD messages go on and the shield and health warning loops stop (`hud_game.c` draws the messages either way: OpenCE
    `interface/hud.c:1502-1526` draws the panels only while the player has a unit, `first_person_weapons.c:672` shows the viewmodel only in first
    person). The port's "YOU DIED - RETRYING" text and the red rectangle of the lethal hit are removed: OpenCE has neither (a non-lethal hit's
    flash stays). The dead camera, body and 92-tick revert are in docs/archive/feature/WEAPON_AUDIT.md "M4 (2026-10-16)".
12. **Player pools and shield recharge (2026-10-17).** The shield and health meters still show the percent of the player's SCALED maxima
    (`gameplay_player_t.health` / `shield`, 0..100). The maxima are the cyborg's 75 / 75 times the friend rows (60 / 75 / 90 / 105 on Easy ..
    Legendary; the a10 Normal tutorial script sets 100 / 75), `gameplay_player_pools`. The shield starts to recharge 6 s after the last hit
    (restarted by every hit and while it is 0; `hurt_delay` is `shield_stun / 30`, so `shield_charging` is true only after those 6 s) and fills in
    8 / 4 / 2.67 / 2 s. Before, the pools were 100 / 100 with a flat 25 per second recharge after 4 s. Source and numbers: docs/archive/feature/WEAPON_AUDIT.md
    "Difficulty, enemy fire and headshots (2026-10-17)". HYPOTHESIS: the meter and the 'shield low' sound thresholds look right with the new
    pools; not booted.
13. **Crosshairs as shapes (2026-10-20).** OpenCE draws each crosshair as a sprite of `hud_reticles` / `hud_reticle_warnings`
    (`hud_draw.c hud_draw_bitmap_internal`, from `crosshairs_draw`). Here `export_hud_sprites.py` traces every sprite of those two sheets
    into flat bands, as the meters (adaptation 2): texels with alpha >= 64, one class, alpha as coverage, edges fitted to 0.25 px
    (`SHAPE_TOLERANCE`; 1501 bands over both sheets on a10, at most 181 for one sprite). `sink_draw` draws a traced sprite in the
    crosshair's colour with the meter blend and never asks for its texture. Every state, flash, frame, zoom rule and placement of
    `hud_crosshairs_draw` is OpenCE's, unchanged. Why: the sheets are 152 KB of ARGB4444 in the HUD's resident VRAM (see "VRAM" below).
    What differs: hard edges where the art was antialiased, and texels under alpha 64 are dropped (the faint dark fill inside the
    assault rifle's ring). The sniper scope reticle (`hud_reticles_scope`, 8 KB) is a whole-bitmap draw and stays a texture.

## Port additions OpenCE does not have

* The objective line is a 120 tick help banner (`level.c`): the a10 `hudg` objective colour has zero up and fade ticks, so OpenCE would show
  no objective text; the pause screen carries the OBJECTIVE card (`ui_widget_game_data_input_functions.c:2060`).
* The tutorial prompts are the level's hmt messages the scripts name (`hud_set_help_text`), the normal or the legacy variant by
  `player0_joystick_set_is_normal` (true for the dual stick and keyboard schemes).
* Control prompts (2026-10-19, doors spec F1): a control the player looks at within reach shows `interface/hud.c hud_show_action_response` `_player_action_result_touch_device`: the hud message
  `custom_device` ("Press [action] to <custom name>.", a30's bridge control: "activate light bridge", a string of `levels\<map>\custom_object_names`) or, with no custom name, `touch_device` ("Press [action] to
  <the control tag's alternate icon text>."). Drawn through the vehicle prompt path of `hud_game.c` (`hud_game_vehicle_prompt` kinds 3 and 4), so it replaces the swap and enter-vehicle prompts and the help
  text while it is up, as the action results rank (touch_device 10 > enter_vehicle 8 > swap_for_weapon 6). The action icon is the same text-for-icon expansion as the other prompts. Not booted. Details:
  [docs/archive/campaign/CAMPAIGN_RUNTIME.md](../campaign/CAMPAIGN_RUNTIME.md) "Controls (F1)".

## Not implemented, or unverified

* **HUD warning sounds** are done for shield hit/charge/low/depleted and the low-health heartbeat (`play_hud_sounds`, `hud_game.c`;
  OpenCE `hud_unit.c:418`, `hud_sounds.c:55`; the five `snd!` tags are in the `common` sfx group). The tag numbers below are a10's
  (the built-in default in `hud_sound.c`); every map's own five come from `map.bin` (`hud_sounds`, set by `hud_sound_set_tags` in
  `level.c`), as do the HUD messages tag (docs/archive/campaign/MAPS.md). The flag word and the per-flag player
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
  counter limit, `level.c numeric_entry` picks the digit bitmap as `rasterizer_xbox_transparent_geometry.c:2459` does
  (`numeric_counter`, `aim.c`), from rounds loaded / maximum. The compass is `objects.c:2509-2521` (`_object_function_compass`):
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
* **Flashlight:** see docs/archive/campaign/CAMPAIGN_RUNTIME.md, "Flashlight". Its HUD meter shows (full) once the light power reaches 1 (`hud_unit.c:893`), not when the switch trips.
* Waypoints: the cutscene-flag kind (a10 `mission_tunnel`: flag `tunnel_flag_1`, arrow 1, z offset 0) and, since a30 work item C, the object
  kind (`activate/deactivate_team_nav_point_object`, hs.c:14815 -> `hud_nav_points.c` :506, :565; a30: the `jeep` of `objective_cave` at arrow 1
  z 0.5, `foehammer_cliff/rubble/river` of the extractions at arrow 1 z 1.0). Identity is (type, reference) as in OpenCE (:286, :383): the
  event word is `CAMP_NAV_OBJECT | object name`, so object 12 and flag 12 are two points. The point sits at the object's bounding sphere
  centre plus the z offset (:934-945, :961): `level.c nav_object_position` reads a scenario vehicle from the vehicle table
  (`vehicle_bounding_centre`, the volume tests' point), else a row of `campaign/objects.bin` (placement origin; departure: no bounding
  sphere for scenery, a30 has none) while `campaign_object_alive` says it exists. A team other than the player's (1, `players.c:1264`)
  reaches no player, so `convert_campaign.py` emits nothing for it (:331). The line of sight, the arrow scale, the clamp and the
  distance digits are the flag path unchanged (a hit on the referenced object does not occlude, :661-663; `coll_trace` sees the level
  and scenery, not vehicles, so one trace answers it). Departure: OpenCE deletes an object's nav point when the object is gone or dead
  (:1026-1031); here a point whose object is not in the vehicle table that frame is skipped and kept (an evicted vehicle, or one not
  yet recreated after a checkpoint restore, would otherwise lose its point for good). All four a30 object points are switched off by
  their own scripts. Not verified in game (nothing booted); the Pelican is a scripted ship whose recording moves it, so the arrow should
  follow it to the pickup.
  Only the player's team exists, so team variants are one list. The line-of-sight test has no target object for a flag and stops
  0.5% short of it so a flag lying on the floor does not occlude itself (hypothesis, OpenCE's `collision_test_vector` end tolerance
  was not traced). The HUD margin shrinks the clamp ellipse by its pixels (port addition, as for the damage arrows); OpenCE uses the
  tag offsets (20 px on a10) alone. `pow()` has no SH4ZAM equivalent. Weapon
  swap/pickup prompts (the port picks up automatically), plasma grenades, the scope screen effect (mask + convolution; the PVR has
  no screen convolution and the mask semantics were not verified), split screen and vehicle HUDs.
* Motion sensor sweep: OpenCE draws the blips into an offscreen texture, tints it with the sweeper bitmap and masks it with
  `hud_sweeper_mask` (`rasterizer_xbox_motion_sensor.c` `blip_end`). halo-64's N64 port, and this one, skip that: no render target,
  no sweep pass, no mask. The blips are range-limited to the panel, so only the sweep's blue wash and the circular clip of blips
  that overlap the panel edge are lost.
* VRAM, 2026-10-20: the resident HUD measured ~1.1 MB of raw ARGB4444 of a ~1.8 MB texture pool at 640x480 (both 2 MiB vertex
  buffers and the frame buffers sit below the pool), so world textures failed to upload and floors, doors, characters and the first
  person weapon went undrawn on every map. Three cuts: prompts are text (adaptation 8, -192 KB), crosshairs are traced shapes
  (adaptation 13, -152 KB), and `convert_bitmaps.py` VQ-compresses the big soft sheets (`VQ_INTERFACE`: pistol scope masks, damage
  arrows, unit and weapon backgrounds, waypoints; 64 px and up), about -480 KB. Their VQ is lossless on every background, arrow and
  panel sheet (under 256 distinct 2x2 blocks), at most a few 4-bit steps on the scope masks and waypoints. Counters and the ammo
  alphas, outlines and icons stay raw (thin lines). `texture_for_scope` now retries a failed upload once VRAM has grown enough
  to hold it, and a failure prints its tag; the SIMPLE overlay shows `UPFAIL` and VRAM % of the real pool.
* VRAM (before 2026-10-20): the HUD's sprite bitmaps (crosshairs, ammo and grenade counts, backgrounds, icons; about 0.8 MB, meters excluded because they
  are flat pips) upload in `load_assets` BEFORE any world texture (`hud_keep_build` / `hud_keep_upload` in `level.c`, list from
  `hud_game_each_texture`), and `trim_scene_textures` keeps them. Before this they uploaded on first use, after the world had filled
  VRAM, and a failed upload is final (`tried` stays set), so a full VRAM silently lost the crosshair and counters. Dreamcast resource
  adaptation, no OpenCE behaviour change: the world's textures are what run short now. Whole-bitmap draws (scope masks) are still lazy.
  The boot log prints `HUD textures: N wanted, M failed, K KB VRAM free`. Not measured on hardware: the emulator was not booted.
* Disc, 2026-10-24 (Emerald May's order, job 17): UI art the campaign never draws is no longer in any campaign `bitmaps.pak`. The converter
  has a map kind (`convert_bitmaps.py --kind campaign|mp`, `export_hud_sprites.py --kind`, default `campaign`): the campaign leaves out the shell
  screens `loading` (the loading screen is a drawn gradient, `loading.c`), `xdemos_wait`, `postgame_carnage_report` and `alert_bkd` (OpenCE: the
  backdrop of the error and quit alert boxes, `port/assets/menus/ce/error.xml`, `main_menu.quit_select.xml`: Xbox profile and save prompts, none here),
  plus the scope masks and the sweeper sheets (never uploaded, see above): 564 KB per map, 820 KB on the maps with a sniper, 6.76 MiB over the ten
  maps. Kind `mp` (a future multiplayer map, little to load) still exports all of them. VRAM unchanged: `hud_keep_mark` never uploaded them.
  `tests/test_ui_kind.py` pins both lists. A map needs a `bitmaps` + `hud-sprites` rebuild to drop them.
* Disc stubs, 2026-10-24 (job 17, campaign kind only): the sheets the runtime only measures, never uploads, keep their `bitmaps.pak` entry (pixel
  size, side, format) with no texels (size 0): `hud_unit_meters`, `hud_ammo_meters` (flat pips), `hud_reticles`, `hud_reticle_warnings` (traced
  shapes), `hud_msg_icons` (prompts are text), `hud_msg_icons_sm` (menu button glyphs, OpenCE `ui_widget.c` `draw_string_and_hack_in_icons`, referenced only by the
  globals `interface goo map2`; the port prints buttons as letters; it was in the sprite table, so `hud_keep_mark` uploaded its 27 sprites, 64 KB of VRAM on every
  map, until it became a stub). 600 KB per map, 5.9 MiB over ten. `level.c` `texture_for_scope` returns nothing for a size 0 entry and
  `hud_keep_mark` skips it, so a stub can never be drawn as a texture; `level_hud_size` still answers. `tests/test_ui_kind.py` checks on the built
  sprite tables that every sprite of a stubbed sheet is a meter or traced sprite (or the icon sheet). Kind `mp` keeps the texels. Rebuild `bitmaps` to apply.

## Scope pictures (sniper and pistol), Emerald May's picks, 2026-10-24
* OpenCE: `interface/interface.c` `interface_draw_screen` :567 takes the readied weapon's wphi `screen effect` [0]; zoomed (or the mask flag clear) the
  mask bitmap becomes the effect's convolution mask; `rasterizer/xbox/rasterizer_xbox_screen_effect.c` `_rasterizer_screen_effect` :462 blurs (warp
  radius by fov: sniper 0..11, pistol 0..15, 0 at 2x) and tints through it, the sniper also desaturating and lighting green through the mask (night
  vision, `units.c:2441`, zoomed with the sniper; the pistol's tint is (0,0,0)). Each mask is two channels: ALPHA the blur strength (a soft window
  of zero blur in the middle), RGB the picture of the window on grey: `sniper_scope_mask2` (512x256) a black rounded rectangle, texels 63,8 .. 449,248,
  corner radius 14; `pistol_scope_mask` (256x256) a black disc, radius 119; both with a 2 px white ring just outside the black. Mapped 1 texel to
  1 pixel, centred at 640x480 (set_texture_transforms uses the texel size). Hypothesis: the combiner words (not decoded), the exact dim and green levels.
* Dreamcast departure (no blur pass: it would need a render-to-texture copy, about 600 KB of VRAM and a second pass): `hud_scope.c` builds the window from
  the masks' numbers (`hud_scope_shapes`, checked against the real tags by `tests/test_hud_scope.py`) as flat triangles: the outside dimmed (62 %, a
  stand-in for the darker blurred outside, NOT an OpenCE value), the white ring, and for the sniper the green fill (30 %) inside. Sniper 112 triangles,
  148 with the green; pistol (16 segments per quarter) 72 + 136 = 208; no texture, zero VRAM; the dim covers 69 % (sniper) or 85 % (pistol) of the
  screen at constant alpha, fill cost not measured on hardware. `hud_game.c` `draw_scope`, under the crosshairs, only while zoomed with the sniper or
  the pistol. The scope lines, ticks and TARGET labels are the weapon's own HUD elements (see the next section); the zoom text 2x / 10x is its bitmap.

## Sniper scope bars and TARGET labels without bitmaps (her decision 2026-10-27; code only, nothing booted)
* OpenCE: the sniper's wphi (`weapons\sniper rifle\sniper rifle`) crosshairs, `interface/hud_weapon.c` `crosshairs_draw` :960 (item loop :1013-1322; map type gate
  :1034 with `hud_layout.c` MAP_TYPE_FLAGS 3; zoom gates :1048-1052; NOT_A_SPRITE :1065 / :1232-1234; FLASHES :1080-1094; ZOOM frame :1096-1114): [0] AIM circle reticle and
  [1] ZOOM "2x" / "10x" (`ui\hud\bitmaps\sniper\hud_reticles_scope`, 8 KB, kept); [2] AIM `sniper_scope_crosshairs2`, five NOT_A_SPRITE items zoomed only, tint
  0x78000000: two 64x256 tick bars at x -189 / +189, two 128x8 side lines at -93 / +93, an 8x128 stalk at y +57; [3] / [4] the split screen set (`_sm`, use 2: never
  drawn here); [5] `ui\hud\bitmaps\sniper\caption` at (63, 162): NOT a zoom caption but the readout labels "TARGET DISTANCE:" / "TARGET ELEVATION:", alpha 1
  (invisible) until an autoaim lock, then 0x782896ff.
* Dreamcast departure (VRAM, 125,440 B a sniper map: crosshairs2 71,680, `_sm` 20,992, caption 32,768): `hud_game.c` `sniper_bars_draw` draws [2]'s items as flat
  alpha-blended quads at the bitmaps' measured shapes (original texels: the slab cols 26..37 rows 36..219 with chamfered ends at alpha 136 and 17 two-row ticks at
  alpha 119, the side lines' row 3 line at 178 and cols 0..39 block at 78, the stalk's solid cols 1..5 rows 80..127 at 153 and faint col 3 at 19), alpha = tint alpha x
  texel alpha, same gates and placements; `sniper_caption_draw` writes the two labels with the HUD small font at the same place, colour and gate. `level.c
  hud_keep_mark` no longer uploads the three bitmaps. Not reproduced: the slab's white bevel, exact texel edges, the bitmap lettering.
* Not done: the blur, the sniper's desaturation, split screen (the split masks `_sm` / `split`). The night vision green follows the port's definition
  (zoomed with the sniper), there is no toggle control. The first sniper version put the ring inside the black box; it now sits outside it, as in the mask.

## Where the shot goes: the reticle's line trace (aim_line, 2026-10-25, coded, host tested, SH-4 compiled, not booted)

Her order (2026-10-25): shots must land where the screen-centre cursor is, on foot and in vehicles (the Warthog aim issue). `src/aim_line.h` is OpenCE's
`player_aim_projectile` camera trace; `tests/aim_line_test.c` / `tests/test_aim_line.py`.

**OpenCE trace (confirmed by reading the source).**

| Source | Establishes |
| --- | --- |
| `items/weapons.c` `trigger_create_projectiles` :2405-2481 | The shot starts at the weapon's `primary trigger` marker with its forward. A gunner seat's vehicle weapon keeps the marker's forward, the posed barrel (`use_aiming_vector` FALSE, :2440-2443); otherwise the unit's aiming vector. A player's shot then goes through `player_aim_projectile` (:2476). |
| `units/units.c` `unit_adjust_projectile_ray` :4974-5012, `unit_get_camera_position` :7377 | A unit with `fires from camera` (the cyborg: unit flags 0x448008, bit 3, read from the b40 bipd) moves the origin onto the line through its camera position along the aim: the eye on foot, the seat's camera marker seated. |
| `game/aim_assist.c` `player_aim_projectile` :542-638 | The camera is `director_camera_deterministic`; the trace starts on its ray at the camera-to-aiming-unit distance (:600-606; `units.c:4064` `unit_get_aiming_unit_index`: the vehicle for a gunner seat), runs 128 wu (:607) with the projectile flags (structure, media, objects) ignoring the player's unit; nothing struck: the far end (`physics/collisions.c` :692-697). The shot turns from its origin toward that point (:611-615), toward the autoaim target by its autoaim level (`fast_normals_interpolate`), pinned inside the deviation cone around the weapon's own direction (`pin_normal_to_cone3d`). The cone is max(deviation, autoaim angle) / zoom (`unit_get_aim_assist_parameters` :170-203); a weapon with no aim assist at this zoom is not bent (:563). |
| `camera/director.c` :1071, `camera/following_camera.c` `following_camera_deterministic` :152-189, `camera/observer.c` `observer_postcheck` :1183-1200 | On foot the camera is the eye along the aim; in a third person seat the seat's camera marker plus the camera track offset at the aim's pitch. The drawn camera sits on that same ray (focus - forward x distance; the wall pull moves it along the ray). |
| `interface/hud_weapon.c` `crosshairs_draw` :1018, `interface/hud_draw.c` `hud_calculate_bitmap_bounds` | The reticle is centre anchored at its tag offset, the sprite centred on the point. Every aim crosshair in the b40 wphi tags has offset (0, 0) (the Warthog gun's too). |
| `items/projectiles.c` :541 | A projectile ignores the ultimate parent of its owner: a gunner's or passenger's shot never strikes his own vehicle. |

b40 aim assist cones (weap 0x3e4-0x3f4): assault rifle 6 deg, pistol 3, plasma rifle / pistol 5, needler 6, rocket launcher 0 (never bent), sniper only zoomed
(1 deg / zoom); Warthog gun max(10, 6) = 10 deg, Scorpion cannon 20, c gun turret 10, Ghost and Banshee guns 45.

**What caused the mismatch (trace log).**
1. Warthog (and every player gunner): `vehweapon.c direction` fired along the posed barrel and stopped there; `player_aim_projectile` was not ported
   (docs/archive/feature/VEHICLES.md "Where the shots go" said so). The barrel aims along the camera's direction (`level.c vehicle_seated_input`: the desired aim is
   `fwd_axis`, `units.c:5626`) but hangs below and ahead of the chase camera, so its line runs parallel to the reticle's ray and lands below it by that
   offset at every range. CONFIRMED in code; the size, 1.04 wu in the host test's camera, is the test's geometry (the b40 track: 2.75 wu back, 0.68 up
   from the camera marker; where that marker sits is a HYPOTHESIS in the test).
2. Warthog passenger with his own weapon: the shot left the seat pose's hand along the clipped aim, bent only when an autoaim target was found: parallel to
   the ray, off by the hand's offset from the chase camera (0.84 wu at most in the test). CONFIRMED in code.
3. FIREFIGHT third person: the shot already left the eye toward what the reticle's ray struck (TP2), but the ray started at `chase_view_pos`, LAST frame's
   camera, whose shoulder offset still pointed the old way while turning (0.17 wu at 0.1 rad a frame); the trace started at the camera, so something
   between the camera and the body could be the point; the world trace skipped water and vehicle hulls. CONFIRMED in code.
4. On foot in first person nothing was wrong in the code: the shot leaves the eye along `fwd_axis`, the reticle's ray (the projection centre `scr_mid` /
   `240 * rscale` is the HUD centre in every mode, `tests/aim_line_test.c` section 1). The first person tracer starts at the gun's barrel tip
   (0.1 wu right, 0.06 down) and meets the hit point. If first person still looks off on the console it is not this code: a boot must say.
5. The player's own vehicle: a player-owned shot (owner -1) tested its own hull spheres (`gameplay.c find_hit` skipped only an actor shooter's vehicle).
   The player Banshee's bolt markers sit 0.04 wu inside its hull sphere 10 (b40 vehicles.json), so its bolts struck it at 0 wu. CONFIRMED by the data,
   not booted.

**Port.**
* `aim_line.h` (portable, SH4ZAM): `aim_line_segment` (:600-607), `aim_line_origin_on_camera` (units.c:5030-5040), `aim_line_converge` (:611-625; `aim.c
  aim_projectile` now calls it, one implementation). `gameplay.c gameplay_player_aim_point`: what one of the player's shots would strike on that segment
  (`find_hit`: world and doors, water, living bodies, hulls; the player, his vehicle and the units seated in it skipped). `aim_tags.c` also loads the vehicle
  guns' weap tags.
* `level.c player_view_ray`: where the reticle's ray starts this frame. Seated: `vehicle_view_position` (the unsmoothed chase camera = OpenCE's deterministic
  camera; the drawn one is on its ray once the observer settles). FIREFIGHT third person: the last pivot plus THIS frame's shoulder offset, scaled by last
  frame's wall pull. Else the eye.
* Gunner: `vehicle_gun_player_converge` (the trace point, the autoaim target from the camera, the weapon's cone) is `vehweapon_player_aim_t.resolve`:
  `vehweapon.c direction` calls it on the first round that fires in a frame and turns each round from its own marker toward the point. A trigger held
  through a cooldown, a chamber or an overheat traces nothing (v2, lead review item 4).
* Passenger: the hand's origin moves onto the seat camera marker's line (`player_seat_camera`), then always toward the point within the weapon's cone; the
  tracer still leaves the hand (`fire_player_shot`'s third argument).
* FIREFIGHT third person: `ff_tp_aim` traces `player_view_ray` from abreast of the body through `gameplay_player_aim_point`; the bend rule is TP2's
  (`fftp_converge`, 25 deg). The red reticle's target search uses the same ray.
* The trace's start (aim_assist.c:608-614: the camera-to-unit distance, to `unit->object.position`): `level.c player_unit_origin`. On foot the biped's origin,
  the sole (bipeds.c `biped_get_sight_position` :1013-1064: eye = origin + the standing / crouching camera height; the port's eye is the sole + 0.62 wu standing,
  0.35 crouched, `COLL_EYE_STAND` / `COLL_EYE_CROUCH`); seated the seat marker (the eye minus `VEHICLE_SEAT_EYE` 0.30 wu along the vehicle's up); a gunner
  the vehicle's `com` (physics.c `physics_instance_new` :562-571: object.position is the centre of mass). v1 measured from the eye: the start sat 0.62 /
  0.35 / 0.30 wu nearer the camera along the ray (the gunner was already right). Seated, `cam` is last frame's seat eye (vehicle_player_frame runs after the
  shot), so the start lags the vehicle's travel of one frame along the ray; the trace's point does not move with it.
* `gameplay.c find_hit(.., skip_vehicle, ..)` / `level.c vc_seat_of(-1)`: a player-owned (or an actor's) hitscan or projectile skips the shooter's vehicle
  (projectiles.c:544: `ignore_object_index = object_get_ultimate_parent(owner)`) and the units seated in it (physics/collisions.c `object_test_vector`
  :1686-1768 tests an object's children inside the test of the object itself, so the ignored parent takes its riders with it). A projectile keeps the vehicle
  from its creation (projectiles.c:543-544 sets it once): `gameplay_fire_projectile_from` stores it in `gameplay_projectile_t.skip_vehicle` (the old pad
  byte, no layout change); one made by `gameplay_fire_projectile` (no world: the grenade, an AI's bolt) takes it at its first step, the next tick, before it has moved. v1 read the
  seat live at every step, and its body test could strike the shooter's own riders (a Warthog gunner's round aimed low ahead crosses the driver's seat; not seen on a boot).

**Departures.**
* The camera trace skips the player's own vehicle and its riders (OpenCE's ignores only his biped, aim_assist.c:617): the port's hulls are solid spheres a
  ray starting inside strikes at 0 wu, OpenCE's are collision model surfaces; the shot itself skips that vehicle and its riders in both (projectiles.c:544),
  so a point on them could never be hit, and the converge would bend the round onto a friend it then passes.
* FIREFIGHT third person (no OpenCE counterpart): its own camera, and its 25 deg bend instead of the weapon's cone (a rocket's 0 deg cone would leave
  every rocket 0.45 wu beside the reticle, the shoulder offset).
* The first person origin stays the eye: `first_person_weapon_offset` (weapons.c:2517-2531) is not exported. The point and the direction are the same,
  only a projectile's first frame starts at the eye.

**What stays as OpenCE (expected, not bugs).** A point closer than the cone allows is not reached: the assault rifle's 6 deg from a Warthog passenger, the
Warthog gun's 10 deg at the hood (test: 0.81 wu off at 1.5 wu past the camera ray's start, 0.03 at 6 wu, 0 from 12 wu). The rocket launcher and the energy
sword never bend. The sniper unzoomed is not bent (aim assists only when zoomed). The barrel's own turn speed (pi rad/s) still lags a fast swing; the
cone covers it within 10 deg.

**Cost.** One `find_hit` (one world trace, the bodies and hulls) per frame a shot is taken seated or in FIREFIGHT third person (third person traced every
frame before too), plus one chase camera trace for a seated shot; counted in the VERBOSE TRACE `proj` column. First person on foot: no new trace. The gunner
(v2): one camera ray trace + one chase camera trace + one autoaim search per frame in which a round fires, never on a frame without one: the Warthog gun held
2 s fires 25 rounds on 25 frames, 25 traces (v1: 60, one every frame at 30 fps, 120 at 60 fps). At most the gun's rate (15 rounds a second at full spin),
however many ticks a slow frame runs (several rounds in one frame share one trace). The rider skip costs one `seat_of` call per seated actor per trace, only
when the shooter is seated.

**Not verified (needs a Dreamcast boot to feel).** The Warthog gunner: rounds and tracers meet the reticle from about 4 m out, at a target and against a
wall; the Ghost and Banshee bolts (45 deg cone) follow the reticle when the nose points away; a player Banshee's bolts no longer burst at its nose;
a Warthog passenger's rifle on the reticle; FIREFIGHT third person while turning fast and with a wall behind; the boarding second (the drawn camera eases,
the ray is already the settled one).

## Parity pass 2026-10-30 (campaign HUD vs OpenCE, code + tests, nothing booted)

Fixed (tests/test_hud_parity.py, tests/gameplay_test.c `powerups`): the over shield draws its extra bars (`hud_unit.c` :925-990, the HUD no
longer clamps at 100 %) and sets the shield-charging sound flag on every over charge tick (`damage.c` :2044-2062); ownerless damage (a fall,
a crush, a script, the swing's own response) shows no damage arrow (`player_effects.c` :1282, `gameplay_player_t.hit_ownerless`); the
motion sensor's moving test divides the displacement by the ticks since the last call (`motion_sensor.c` :1033 reads per tick); the grenade
HUD hides with no weapon, the sword (weapon flag bit 6), a reload and a driver or gunner seat (`hud_weapon.c` :581, `weapons.c` :803); the
"no grenade" crosshair flash counts every grenade type; a weapon swap keeps the crosshair latches and flash references (`hud_weapon.c`
:712-720, only a change to NO weapon clears them); START is ignored for 1 s after a revert or restart (`main.c` :1989, `ui_widget.c` :8213);
LEVEL SELECT preselects the saved game's difficulty on the saved game's map (`ui_widget_event_handler_functions.c` :3219).

Checked and matching: the 19 crosshair states and their latches, the scope pictures, the shield/health memory, flashes and the five sound flags, the damage
arrow geometry, blip ring/scan/fade/colour tables, the checkpoint message and sound, the lost map (92 ticks then a revert, no screen), the objective,
the pause rows (resume / restart checkpoint / quit saves first), the credits timeline. OpenCE has NO closed captions (the only dialogue text is the
chapter title, `cinematics.c` :263).

Batch 2 (same day): the motion sensor scans vehicles (a yellow blip, red when a hostile gunner or driver is aboard; dead ones are not tracked) and the player's own unit (orange, moving
or firing: `motion_sensor.c` :387, :829-897); an actor counts as firing while its AI burst is on (the trigger is held through it, `actor_combat.c` :2133-2233), not in the attack state;
a seat without a weapon in hand draws no default crosshair (`hud_weapon.c` :2010-2090); chapter titles run in four slots, each in its own layout (`cinematics.c` :263, :395-502), so c10's
x50 HALT / INCAPACITATION / TERMINATED draw left justified in their own colours (`hud_game_title`, build_cinematics TITLE layout values, DISC2_GAPS row 8 closed); the "remind
to switch weapons" prompt for a depleted weapon (`hud.c` :610-690); one held weapon swaps for the same kind with a fresher battery (`players.c` :4321-4362,
`weapon_drop_last`); a reload and the sword refuse a grenade throw (`units.c` :4516, `weapons.c` :803). Unit HUD sounds on media (`hud_unit.c` :430) only apply to units whose
`on_media` flag is set (vehicle and object physics, `physics.c` :1654, :2217), never a biped, so there is nothing to do for the Chief on foot.

Batch 3: a gunner seat shows the vehicle weapon's HUD (`hud_weapon.c` :1913-2090; `hud_game.c` loads the vehicle guns' wphi chains, `level.c vehicle_gun_hud` feeds rounds / heat / overheated);
the unit blip size comes from the tag (`campaign/blips.bin`, `convert_campaign.py blips_blob`: Hunter and the ships large, infection forms small, keyed by model tag) and an empty
`c_dropship` is red; the weapon put-away phase needs nothing (`units.c` :7639-7682, :3045, :3114, :5749 all call `unit_ready_desired_weapon(.., immediate TRUE)`: the swap is instant, then the
ready animation runs, as the port does); with a trigger held a weapon with the `must be readied` flag (weapon flag bit 3, already in weapons.bin) is neither picked up nor offered (`players.c` :4309);
the pause menu has RESTART LEVEL (`main.c main_reset_map`, level.c action 14) and DIFFICULTY shows OpenCE's four descriptions and its saved-progress warning
(`strings.xml` main_menu/difficulty_select/difficulty_descriptions, warning_message; preselect and warning from `ui_widget_game_data_input_functions.c` :3011).

Open, not done: an AI grenade throw does not exist in the port, so a thrower never lights up the sensor (`motion_sensor.c` :1019); the pelican / play_flash / ffw_flash c10 titles (no compiled script
reaches them).

## Checking

* `python -m unittest tests.test_hud` runs the layout, sensor and aim tests against `assets_build/a10/tags.pak`.
* `build/hud_test --dump pistol|rifle` prints each draw of a frame (bitmap, sequence, placement, colour); compositing those onto a
  screenshot shows the layout without hardware.
* Full suite (`python -m unittest discover -s tests`, Windows: Python 3.12 and MinGW `gcc` first in `PATH`; without `gcc` the
  compile-based tests skip): the command and the current count are in docs/ROADMAP.md, "How to build and test".

## Marines boarding (work item E, 2026-10-19)

The HUD is untouched. The marines that board a Pelican or a Warthog are not nav points and have no HUD element; the extraction waypoint above the Pelican (`activate_team_nav_point_object`, "Waypoints") stays on until the player boards, as
before, whether or not the marines have sat down. The seat prompts ("ride", "man the gun") are the player's and `W-gunner` is still offered to the player only while no marine holds it (the named biped `gunner` sits in it from the
creation of the jeep; the player takes the driver seat, which is what `objective_cave` waits for). Details: [docs/archive/feature/VEHICLES.md](VEHICLES.md) "Marines boarding".
