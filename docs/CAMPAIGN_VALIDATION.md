# Campaign build validation — 2026-10-14

Code and local disc built. Physical campaign acceptance still open.

Outputs: `out/halo-dce.elf` and `out/halo-dce.cdi`.
CDI build completed with boot prerequisites checked by mkdcdisc.
No emulator launched during this work.

Implemented route: opening x10 -> cryo controls exercise -> bridge x20 ->
combat across a10a..a10g -> lifeboat escape x30 -> Thank You -> title.
New campaign, difficulty, pause/resume, checkpoint retry and abandon connected.
Hold Y crouches; tap Y swaps owned weapons. Standing blocked by low ceiling.

## Checks passed

- 42 Python-driven tests, including actual C runtime and renderer helper fixtures.
- Eight standalone C test executables: menu, settings, gameplay, devices,
  collision, weapon, animation and particles. Host builds use optimization and
  warnings as errors; relevant math tests also use fast-math.
- Actual source event route on Normal and Legendary: all seven gameplay BSPs,
  all three scenes exactly once, 22 checkpoint restores each, final win.
  Driver supplies trigger-center movement and completed combat; no manual
  stage/PC advancement.
- Actual level lifecycle helpers: watched/skipped opening produces identical
  handoff state. Checkpoint restores vitals, inventory/reload, RNG, doors,
  crouch height, falling speed and grounded state. Invalid restore leaves live
  values intact. Failed event handling retains pending event.
- Real x10/x20/x30 cinematic timeline traversal, camera interpolation,
  skip/restart and malformed-data rejection. Audio callback/lifecycle tests
  use a fake KOS backend.
- Crouch collision tests: low ceiling, step under ceiling, blocked uncrouch,
  standing clearance outside. Existing real a10 collision traces still pass.
- Staged model, animation, nine collision BSP and audio dependencies validated.
  Runtime package: 88,896 bytes; 28 tracks, 233 actor starts, 229 devices.
- Dreamcast compilation/link and CDI packaging pass.

Reproduce Python suite with host GCC on PATH:

```powershell
python -m unittest discover -s tests -p 'test_*.py'
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build-game.ps1 -MakeArgs disc
```

## Bounds and approximations

32 resident actors; 512 persistent actor/pickup records; eight grenades.
Combat state 35,772 bytes. Simulation 30 Hz, four catch-up steps maximum,
four senses and eight actor movement slots per tick. Door traces first reject
distant world bounds, then sweep expanded oriented boxes with signed SH4ZAM
reciprocals. Actor sorting uses current/persisted positions. Pause retains live
grenades and AI state. Dropped ammo survives area unloading.

Asset-only main-RAM floor peaks around 7.32 MiB. This excludes executable,
runtime allocations, scratch buffers and renderer buffers; **not measured peak
RAM**. Staging report: `assets_build/disc/a10/index.json`.

AI uses authored waypoints and local sidesteps. Covenant shots use hitscan.
Grenades settle on first world collision. Doors use model bounds and become
passable/hidden near fully open. Cinematic actors use static/idle poses;
compressed cinematic animation, attachments and full choreography absent.
No spoken subtitle transcript reconstructed. One voice plus one music/foley
stream; simultaneous background layers approximate each other.

Detailed scope: [runtime](CAMPAIGN_RUNTIME.md),
[presentation](CAMPAIGN_PRESENTATION.md), [phase gates](CAMPAIGN_IMPLEMENTATION_PLAN.md).

## Acceptance still needed

- Walk and fight entire route on rendered build, including crouch/tunnel doors.
- Watch and skip each scene; inspect camera composition and audio timing.
- Pause with grenade airborne and during reload; resume without losing state.
- Die/retry around BSP transitions, doors and crouched checkpoints.
- Finish, return to title, start another campaign without reboot.
- Measure worst encounter frame time and peak RAM/VRAM/AICA on Dreamcast.

Real-asset navigation probe found floor near 232 of 233 actor starts; all four
authored waypoint routes moved. Spawn 12 (`containment_1_anti/rear_elite`, BSP 0,
position -43.4534, -6.7591, 0.00124) had no nearby floor in that probe and needs
visual collision review. Probe success does not establish complete navigation.

RAM checkpoints survive pause and area loads. They do not survive executable
exit; VMU campaign saves remain absent. Missing VMU does not block campaign.
