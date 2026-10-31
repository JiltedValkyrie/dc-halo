# In-gameplay scripted sequences: audit (2026-10-30, read-only)

Scope: every hs script on the ten campaign maps that drives the camera, the letterbox, titles, fades, the HUD, player input, player
teleports or the player's seat, and that is NOT a baked scene (baked: `campaign_maps/<map>.py CINEMATIC_SCENES`, docs/archive/campaign/CUTSCENE_CENSUS.md).
A baked scene's `vm` statements (input, teleports, wakes around the movie) are listed only where they leave gameplay state behind.

Sources: script text from `tools/assets/hsc_census.py --map <m> --dump <script>`; skipped ops from `convert_campaign.py --map <m> --dry-run`
and `assets_build/<m>/campaign/runtime_audit.json`; OpenCE (OPENCE_SOURCE) `cutscene/cinematics.c`, `interface/hud.c`, `game/player_control.c`,
`render/render_objects.c`. CONFIRMED = read in both trees; HYPOTHESIS = not traced to the end or not booted.

## How the port handles each op (shared by all maps)

| op | compile (tools/assets/convert_campaign.py) | runtime (src/level.c) | vs OpenCE |
| --- | --- | --- | --- |
| `cinematic_start` / `cinematic_stop` | :1644-1647 CAMERA aux cinematic | CAMP_CAMERA ~:28588: `cinematic_on`, `player_input_off`, dialogue triggers off/on, letterbox, stop resets near clip | OpenCE cinematics.c:188-199 also `projectiles_delete_all()` (:196): MISSING in port (grep: no projectile purge). Stop :249 resets screen effects (port has none). Otherwise CONFIRMED match. |
| `camera_control` | :1648 | `scam.on = arg` only | `scam.have`/pose never cleared until map load (:30956): a `camera_control true` with no new pose shows the LAST pose (see a50 game_lost). |
| `camera_set` | :1653 | `script_camera_set` :4386 | :4388 rounds ticks down to whole seconds: faithful (OpenCE integer division, see gap 5, corrected). :4392 observer only for a30 `intro_*`; else ease from rest (user ruling 2026-10-21, labelled departure). |
| `camera_set_relative` | :1820 (only on simulated vehicles, else MapSkip) | `script_camera_set_relative` :21041 | ok where the object is simulated |
| `camera_set_first_person` | :1766 (only CAMERA_UNITS seated; a30 `chief`) | :21023 | other maps: x50 statics only (baked) |
| `camera_set_dead` | NO handler: rejected | - | a50 `game_lost_script` (below) |
| `player_enable_input` | :1583 | `player_input_off`; :29188 `controls_input_off` keeps free look | CONFIRMED (players.c:4856 gate) |
| `player_camera_control` | :1947 note only (STAGING_NOTES :82) | none | OpenCE player_control.c:445/:743 gates zoom only: no-op is CONFIRMED equivalent |
| `cinematic_show_letterbox` / `show_hud` / `cinematic_set_title` / `fade_*` | :1988-2004 SCREEN events | :28559 (show_hud = hud_hide all), `hud_game_screen` | ok. Title layout validated at compile (:1999). |
| HUD while `cinematic_on` | - | :18750 `f.visible = ... && !cinematic_on` | OpenCE hud.c:1433-1450 hides the unit HUD only on `show_hud false` or scripted perspective, NOT on cinematic_in_progress. Port hides more. |
| first-person weapon while `cinematic_on` | - | :14981 / :15951 hide viewmodel when `cinematic_on` | OpenCE render has no cinematic_in_progress gate on the FP weapon (grep of render/: only LOD movie star, render_objects.c:460). HYPOTHESIS: port hides the gun where OpenCE shows it. |
| `cinematic_screen_effect_*` | :1947 note only (:84-88) | none | Dreamcast departure (post pass cost), documented. |
| `unit_enter_vehicle` / `unit_exit_vehicle` on player | :1785 / :1737 (simulated vehicles), a10 cryo :1943/:1739 | vehicle events | player1 = no-op (single player). Non-simulated carrier = MapSkip (none found on player in these scripts). |
| `unit_set_enterable_by_player` | :1881 (simulated only) | vehicle event | ok |
| `object_teleport` of player | teleport event | CAMP_TELEPORT | player1 no-op; ok |

## Prioritized gap list

1. **CODED 2026-10-30 (CAMP_CAMERA_DEAD: deadcam from the scripted pose, focus on Keyes' spawn row; a50 rebaked).** **a50 `game_lost_script`: `camera_set_dead @captain_keyes` rejected** (dry run a50: 1 skipped). With `camera_control true` and `scam.have`
   never cleared, the view jumps to the last in-level camera point (insertion shot 13:3) instead of orbiting Keyes's body, for 4 s before
   `game_lost`. CONFIRMED skip, HYPOTHESIS for the stale pose. Fix: compile `camera_set_dead` (OpenCE camera/dead_camera.c) as a camera
   event on a named biped: orbit at the body; minimum fix: clear `scam.have` on `camera_control false` and fall back to player view.
2. **FIXED 2026-10-30 (gameplay_projectiles_delete_all in the cinematic-on branch).** **`projectiles_delete_all` on `cinematic_start` missing** (cinematics.c:196). A grenade or plasma bolt in flight survives into every
   in-level cutscene (a10 cryo, a30 intro/extractions, a50 insertion, b30 map/shaftb/insertion, c10 insertion, x50 entry). CONFIRMED missing.
   Fix: call the projectile purge in the CAMP_CAMERA cinematic-on branch.
3. **FIXED 2026-10-30 (OpenCE hud.c:1433-1450, first_person_weapons.c:657: only a scripted camera hides the gun and the HUD pieces; confirmed). Was: Viewmodel + HUD hidden by `cinematic_on`** (level.c:14981, :15951, :18750). Visible where a script returns the camera but keeps the
   cinematic running: a30 `mission_a30` (~5 s hold after the intro, input off), b30 `cutscene_shaftb_goal` (input ON, title, ~5 s with
   no gun), c10 `mission_control` after x50 (until `cinematic_stop`). HUD part is mostly masked by `show_hud false` in the scripts;
   the gun part is HYPOTHESIS (trace OpenCE first_person_weapons render path to confirm). Fix: gate viewmodel/HUD on `scam.on && scam.have`
   plus `hud_hide`, not on `cinematic_on`.
4. **CODED 2026-10-30: baked as the third b30 scene (campaign_maps/b30.py), 13.8 s, 4 camera keys; boot pending.** **b30 `cutscene_map` (in-level, not baked)**: `unit_custom_animation_at_frame @chief b30holomap 130` rejected (census b30: 1/1),
   `objects_attach @chief "right hand" @rifle` likely the rejected objects_attach (HYPOTHESIS). The stand-in Chief stands in a default pose
   without the holo-map pose. Fix: bake as a scene like a30 `cutscene_bridge` (C3: same b30holomap clip family) with `vm` for teleports.
5. **camera_set tick rounding** (level.c:4388): NOT A GAP (corrected 2026-10-30). OpenCE camera_scripting.c:283 `camera_time = (short)transition_time / TICKS_PER_SECOND` is an integer division (TICKS_PER_SECOND is an enum, cseries.h:34), so 250 ticks run 240; the port's rounding is the same and is documented at level.c:4375.
6. **`cinematic_stop` screen-effect reset** (cinematics.c:249): no port screen effects, so nothing to reset; a10 `tutorial_setup` /
   a50 `mission_gravity_room` blur/tint skipped (documented DC departure). No action.
7. **c10 `play_flash` / `ffw_flash` `cinematic_set_title 14:6` rejected** (dry run c10: 2): debug-only (`$test_ffw_flash`), never reached in
   play. No action; optional: skip-and-log reason in c10.py.
8. **Observer only on a30 intro** (level.c:4392): user ruling 2026-10-21, labelled departure. No action unless she reopens it.

## a10

| script | ops | port behaviour | gap | fix |
| --- | --- | --- | --- | --- |
| `tutorial_setup` | input off, hud_show_* off, cryo enter, title wake, screen_effect x5, fade_in | input/HUD pieces/cryo choreo/fade real; screen effects noted (:84-88) | blur/tint missing (DC departure) | none |
| `tutorial_action` (Normal) | input on, action test, fade_out, cinematic_start, camera_control, camera_set x2 (0, 250), unit_exit_vehicle player0, fade, teleport player0, camera_control false, cinematic_stop, player_camera_control | all real; exit = cryo choreo slot 8 (:1739); player_camera_control no-op (equivalent) | 250 -> 240 ticks (gap 5); projectiles (gap 2, moot: unarmed) | gap 5 |
| `fast_setup` (other difficulties) | same plus game_skip_ticks | same | same | gap 5 |
| `tutorial_hud_shield` | input off/on, hud_show/blink shield, damage_new | real (:1597 damage_new, :1585 hud pieces) | none | - |
| `title_training` / `title_bridge` / `title_escape` | letterbox on, show_hud off, title, letterbox off, show_hud on | real | none | - |
| `cinematic_x20` | fade, skip window, teleports, input off/on, player_camera_control x2, fade_in | skip body baked (x20), tail baked as `x20_handover` (locked) | none known (census C2) | - |
| `mission_a10`, `mission_final` | fade_out, skip windows around x10 / x30 | baked | none | - |
| `fade_out_in` | camera test script | not reached | - | - |

## a30

| script | ops | port behaviour | gap | fix |
| --- | --- | --- | --- | --- |
| `cutscene_intro` (in-level, skippable) | cinematic_start, camera_control, camera_set x3, camera_set_relative (pod), camera_set_first_person @chief, near clip, titles, fades, rumble | real; observer on `intro_*` (:4392); pilot attach + 3 custom_animation skipped (census C5) | C5 pilot; ends with `camera_control false` but no `cinematic_stop` (as OpenCE) | C5 |
| `mission_a30` | letterbox, player_camera_control, input off, show_hud off, conversation, then all back on, cinematic_stop; later title 14:1 with letterbox | real | gun hidden during the ~150-tick hold (gap 3) | gap 3 |
| `mission_extraction_{cliff,rubble,river}` | enterable on/off, input off, fade_out, vehicle_load_magic player0, skip window | real (C1) | none | - |
| `mission_extraction_*_skip` | ai false, camera_control, cinematic_start, camera_set x2 (0, 500), recording, fade | real in-level | 500 -> 480 ticks (gap 5) | gap 5 |
| `cutscene_bridge` | baked C3 | vm: ai, input, teleports | none | - |
| `gotohell_beatch` | input off in volume, on outside | real | none | - |
| `mission_first/cliff/rubble/river`, `temp`, `mission_lz_banshee`, `mission_mid_banshee` | enterable, enter/exit Warthog, teleports | real (SIMULATED_VEHICLES) | none on camera/input | - |

## a50

| script | ops | port behaviour | gap | fix |
| --- | --- | --- | --- | --- |
| `cutscene_insertion` (in-level, NOT baked, not skippable) | cinematic_start, show_hud off, camera_control, enter player0 Pelican, camera_set x3, title, shake, camera_control false, exit, enterable false, cinematic_stop, show_hud on | real (Pelican simulated) | projectiles (gap 2); seated so gun gap moot | gap 2 |
| `game_lost_script` | letterbox, input off, camera_control true, **camera_set_dead** | camera_set_dead rejected | **gap 1** | gap 1 |
| `mission_gravity_room` | fade_in tint, screen_effect x4, cinematic_stop | fade real, effects noted | DC departure | none |
| `cutscene_rescue`, `cutscene_extraction`, `cutscene_energy_lift` | baked | vm teleports | none | - |
| `pelican_*` | enterable, teleports, exits | real | none | - |

## b30

| script | ops | port behaviour | gap | fix |
| --- | --- | --- | --- | --- |
| `cutscene_insertion` (in-level) | cinematic_start, show_hud off, camera_control, enter player0 Pelican, camera_set x3, camera_set_relative, camera_control false, title, cinematic_stop, exit, enterable false | real | gap 2 | gap 2 |
| `cutscene_map` (in-level, skippable from `obj_shafta_goal`) | ai off, fade, switch_bsp, cinematic_start, camera_control, player teleports, @chief pose + rifle attach, camera_set x4 | camera/teleports real; holo pose rejected | **gap 4**, gap 5 | bake |
| `cutscene_shaftb_goal` | input off, cinematic_start, show_hud off, camera_set x2, camera_control false, input on, title, show_hud on, cinematic_stop | real | gun hidden ~180 ticks while player can move (gap 3) | gap 3 |
| `mission_shafta` | show_hud off, letterbox, title | real | none | - |
| `obj_shafta_goal` | skip windows, input off, teleports | real | none | - |
| `cutscene_ledge`, `cutscene_extraction_exit` | baked | vm | none | - |

## b40

| script | ops | port behaviour | gap | fix |
| --- | --- | --- | --- | --- |
| `cutscene_insertion_a` | baked (`insertion`) | vm: bsp, teleports, wake pelican_up | none | - |
| `cutscene_insertion_b` | fade_in, camera_control false, ride, exit player0, cinematic_stop, show_hud on, enterable false | real (Pelican simulated) | none (seated) | - |
| `pelican` | enter/exit player0, cinematic_stop, show_hud on | real | debug path | - |
| `title_intro/thunder/control` | letterbox, show_hud, title | real | none | - |
| `cutscene_extraction` | baked | - | none | - |

## c10

| script | ops | port behaviour | gap | fix |
| --- | --- | --- | --- | --- |
| `insertion` (in-level) | fade, cinematic_start, show_hud off, camera_control, enter player0 Pelican, enterable false, camera_set x3 (0, 400, 400), title, camera_control false, cinematic_stop, exit | real (Pelican simulated since 2026-10-30) | 400 -> 390 (gap 5); gap 2 | gaps 2, 5 |
| `mission_control` | input off, cinematic_start, skip x50, teleports, cinematic_stop, input on | real | gap 3 between x50 end and cinematic_stop (short) | gap 3 |
| `chapter_lost/flood/friends` | show_hud, letterbox, title (`chapter_flood` ends with cinematic_stop) | real | none | - |
| `play_flash`, `ffw_flash` | title 14:6 | rejected | gap 7 (debug) | none |
| `c10_cinematic_placeholder`, `cinematic_placeholder_endgame` | cinematic_start/stop | not reached | - | - |
| `x50`, `cutscene_extraction` | baked | - | none | - |

## c20

| script | ops | port behaviour | gap | fix |
| --- | --- | --- | --- | --- |
| `mission` | fade_out, skip window -> `cinematic_intro` | baked (`insertion`) | none | - |
| `chapter_c20_1..4` | show_hud, letterbox, titles (c20_3 three titles 30 ticks apart) | real | none | - |
| `cutscene_insertion`, `cutscene_extraction` | baked | - | none | - |

## c40

| script | ops | port behaviour | gap | fix |
| --- | --- | --- | --- | --- |
| `mission_c40`, `end` | fade, skip windows, damage_object | real / baked | none | - |
| `chapter_c40_1..4` | show_hud, letterbox, title | real | none | - |
| `e40_a`, `e46_a`, `e50_a`, `e60_a` | unit_set_enterable_by_player | real (simulated) | none | - |
| `cutscene_insertion`, `cutscene_extraction` (`return`, `handoff`, `chill_woman`, `revelation`) | baked | - | none | - |

## d20

| script | ops | port behaviour | gap | fix |
| --- | --- | --- | --- | --- |
| `mission` | fade, skip window -> `cinematic_intro` | baked | none | - |
| `chapter_d20_1..3` | show_hud, letterbox, title | real | none | - |
| `enc3_8`, `enc6_3`, `enc7_2`, `section1` | call baked lift / captain / outro / drop | baked, player1 teleport no-op | none | - |

## d40

| script | ops | port behaviour | gap | fix |
| --- | --- | --- | --- | --- |
| `mission`, `enc2_5` | fade, skip windows -> intro / bridge | baked | none | - |
| `chapter_d40_1..3` | show_hud, letterbox, titles | real | none | - |
| `endgame_cinematics`, `timer_begin` | HUD timer, -> x70 / lose | real timer (TIMER_OPS), baked x70 / lose | none | - |
| `bridge_1`, `chief_duck` Cortana effect | in-level effect | sound only, no sprite | see CUTSCENE_CENSUS "Cortana's holo flash" | - |
