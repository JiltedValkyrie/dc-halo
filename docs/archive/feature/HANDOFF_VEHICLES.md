# Handoff: the vehicles lane (written 2026-10-30 by the retiring vehicles session)

Read `docs/plans/FEATURE_GAPS.md` first (the one living tracker; edit your own rows in every change). OpenCE is the authority for behaviour (`OPENCE_SOURCE` in `config\config.local`).
Nothing below is booted: every row says CODED / host tested unless the tracker says otherwise.

## What this lane owns

| Area | Where | Tracker |
|---|---|---|
| Elevator carry (a body on a lift rides it) | `src/elevator.h`; `src/level.c` `lift_contact`, `lift_carry`, `devices_refresh_poses` | F16 |
| A lift / machine in every BSP its travel reaches | `tools/assets/convert_placements.py` `elevator_travels` | F17 |
| Lift / bridge model vanishing when it leaves its rest pose | `src/level.c` `device_posed_bounds`, `draw_models` `moved_away` | F50 |
| Machine collision by tag data (doors, lifts, energy bridge, c20 platforms) | `tools/assets/convert_campaign.py` `machine_tag_collides`, `convert_door_collision.py` | F40 |
| Vehicle seats: enter / exit / unload / load / hijack rules | `src/vehicle.c` (`vehicle_ride_load`, `vehicle_find_seat_for`, `vehicle_player_request_exit`), `src/level.c` `CAMP_VEH_*` | F47 |
| Vehicle knock-back | `src/vehicle.c` `vehicle_accelerate`, `src/gameplay.c` `vehicle_cause_damage`, `level.c` `vc_accelerate`; scale in `dcvh_type_t.accel_milli` (`tools/assets/export_vehicles.py`) | F55 |
| Hull damage and rider pass-through | `src/vehicle.c` `vehicle_hittable`, `src/gameplay.c` `vehicle_cause_damage`, `level.c` `vc_info` (`player_aboard`) | F56 |
| Player climb / jump / strafe checks | `tests/climb_test.c`, `tests/strafe_test.c` over `src/actor_mover.c`, `src/bipmove.c` | F51, F54 |
| Balanced cutscene Chief High under 5 wu | `src/level.c` `chief_balanced_pick` | F57 |
| Heap / BSP-load hold | `src/level.c` `campaign_bsp_hold_size / _early / _named`, `HEAPLEAK` rows | F58 |
| Allegiance incidents, `ai_prefer_target`, `ai_berserk`, save v8 | `src/gameplay.c`, `src/ai.c`, `src/savegame.c` | F9, F12, F34 |

## How to run things

All host tests run from PowerShell in the repo root with the build venv (`tools\bin\cc-venv\Scripts\python.exe`), the MinGW64 `bin` directory FIRST on PATH, `PYTHONPATH=tests`,
and a private `TEMP`/`TMP` per run. Bash `python` has no environment for these: use PowerShell.

    $env:PATH = "<mingw64 bin>;" + $env:PATH
    $env:PYTHONPATH = "tests"; $env:TEMP = "<your scratch dir>"; $env:TMP = $env:TEMP
    tools\bin\cc-venv\Scripts\python.exe -W ignore -m unittest tests.test_climb tests.test_lift_draw tests.test_elevator tests.test_bsp_hold ...

- Redirect output to a file when running many modules (`cmd /c "... > log.txt 2>&1"`) and read it with Select-String; PowerShell prints Python warnings as errors.
- The full suite: ten shards (round robin of `tests\test_*.py`, one process each, own TEMP, hidden, output to files), about 25 minutes. Without `PYTHONPATH=tests` four modules error on import (`test_depth_cues`, `opence_path`): not real failures.
- C host harness recipe (what the Python wrappers run; `-Werror` is on, a missing initializer in a ops struct fails the build):
  `gcc -std=gnu17 -O2 -Wall -Wextra -Werror "-Dmemalign(a,n)=malloc(n)" -I src -I third_party/sh4zam/include tests/<name>_test.c <the src files the wrapper lists> -lm -o <exe>`
- The SH-4 `-O2` compile was NEVER run by this session (no cross compiler in the agent shell): the image build must do it. Everything in `src/` I touched uses plain C and SH4ZAM (`shz_sqrtf`, `shz_vec3_*`).
- `src/level.c` cannot be compiled on the host; its tests slice blocks of it (`tests/test_elevator.py`, `test_lift_draw.py`, `test_chief_cine_tier.py`, `test_campaign_integration.py`, `test_vehicle_scripts.py`) and compile them over stubs. A new
  function that a sliced function calls needs a stub in that test's prefix (`conv_gate_dest`, `heap_leak_row`, `campaign_bsp_hold_early` are examples).
- Real-data harnesses: `tests/strafe_test.c` (c10 floors), `tests/climb_test.c` (hand-built rooms from `tests/bipmove_fixtures.py` plus the player rows of a built map's tags), `tests/vehicle_test.c` (a30 `vehicles.bin`),
  `tests/vehicle_damage_test.c` (a30 `weapons.bin`). They skip when the baked file is missing.

## Rules and traps that cost time

- a10 is FROZEN (`campaign_maps/a10.py` is STRICT): never let a generalisation change a10's package; gate on `getattr(module, "STRICT", False)`.
- Bakes: no `build_map.py` / staging / `assets_build` writes during a bake window the lead announces; a shared converter edit marks every bake stale: tell the lead first. `vehicles.bin` is rebaked per map with
  `export_vehicles.py --map <m>` (a30 a50 b30 b40 c10 c40 d20 d40), all in one parallel run.
- The bash tool mangles backslash escapes in heredocs (`\n` becomes a real newline inside a C string, `\b`, `\0`): write C / Python files with the Write tool, or build escapes with `chr(92)`; check CRLF before a scripted edit.
- Shard logs written by Windows PowerShell redirection can be UTF-16: read with PowerShell or convert with iconv.
- Stale bake records: a test that reads `assets_build/<map>` fails after another session rebakes with a changed pin; compare the baked value with the tag before blaming the code.
- Never commit; the lead commits. Never boot the emulator. Nothing is deleted (Recycle Bin and ask).
- Tell dc-halo-graphics before touching `src/player_motion.h`, the model tier code, or `level.c` draw paths beyond a small helper.

## OPEN, with evidence

1. **AI / script exit-clip timing (F47 (b))**. `CAMP_VEH_UNLOAD` places units at the exit spot at once (`level.c`, vehicle_ride_unload then `vehicle_actor_place_at_seat(..., 1)`). OpenCE (`units.c` :4912-4947
   `vehicle_scripting_unload` -> `unit_try_and_exit_seat`) plays the seat's exit clip first. The AI's own exit already does (`vehicle_actor_try_exit`, `rider_exit_clip`). Switching the script path to it changes the timing
   of every dropship / hog drop and the a50 / b30 / dropship route pins (`tests/a50_ship_route_test.c`, `b30_ship_route_test.c`, `dropship_route_test.c`): do it only after her boot confirms the current drops.
2. **Warthog turret drawn inside out (her report, not reproduced)**. Ruled out from the data: all 18 Warthog model nodes have scale 1.0 and a world bind determinant of +1 (no mirrored node); the converter's
   per-triangle `orient()` agrees with the source strip winding for every part of all 20 geometries (uniform, 94-100 percent on the three small barrel far LODs); the runtime culls per SHADER (`m->cull[shader]`, `back_facing`),
   not per node. Suspects not testable without a screenshot: the gunner aim-overlay clip that moves the gun node matrices, the `chain gun_blur` shader, z-ladder rung scaling inside one model. She must say: near or far gun,
   first or third person, aimed or firing, spinning barrels or still parts.
3. **What survives a level exit (F58)**. The HEAPLEAK rows are in; her next boot of the steps in the F58 row shows the growth per level. Then find the allocations (candidates: per-map static caches re-allocated at a new size,
   dialogue index, cinematics.bin on a10, sfx / ambient banks, cutscene-card and holo paks) and free them at level exit or allocate them once at boot.
4. Hull damage: no vehicle shield (all maxima are 0), hijack / enemy takeover not audited; a body-0 hull does not wake its crew on a hit; a reserved driver seat reports faction NEUTRAL until the unit is resident.
5. Knock-back reaches only vehicles the combat glue treats as hittable AND not kinematic: the Ghost and Wraith class today (the Warthog / Scorpion are hittable now but only pass damage; their `accel_milli` is set, so a blast shoves them).

## Boot checks this lane needs (nothing here is booted)

Ride c10 `lift_a` down and look back up, and in `c10_interiora`; the extraction and energy-bridge walks; leave and re-enter a Banshee (canopy) and a Pelican ride that unloads with the player aboard; jump onto a c10 crate
(0.6-0.7 wu) from standing and running; plasma stun feel; shoot a turret gunner and drive a Warthog under fire (hull absorbs, 18 / 45 percent reaches the unit); shoot a Ghost with a rocket (shoved); Balanced cutscene Chief
(High within 5 wu, no pop at 5.5); the a10b cutscene sequence of F58; hog and turret squad loads (a scripted load whose mask has a driver or gunner bit now seats the unit there: the compiled campaign has none, only future scripts).

## Measurements worth keeping

- Climb (tag feel, 30 Hz): walking climbs a 0.10 wu lip only; a standing or running jump lands on a box up to 0.70 wu, not 0.80 (`tests/test_climb.py`).
- Stun: plasma pistol / rifle / Banshee / Ghost bolts each stun 1.0, max 1.0, 0.15 s, matg min 0 s / max 1.25 s, movement penalty 0.8: sustained fire holds the Chief at 20 percent speed (OpenCE, no cap added).
- x20 (a10): the Chief is 0.29 to 2.45 wu from the camera in every shot (all inside 5 wu); ten shots show him.
- BSP sizes vs the 3,582 KB hole of her serial: a10g, c20_3, d20_muster exceed it; a50_muster and d40c are within 110 KB (`tests/test_bsp_hold.py` prints the table).
