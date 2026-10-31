# Overnight report, 2026-10-31

Written for: the project owner, reading this in the morning. Everything below is on the local branch `feature/campaign-wiring`; `main` is untouched since the b9 push (tag `v0.5.0-b9`). Nothing was pushed overnight, nothing deleted, no emulator booted.

## The image to boot

`out/halo-dce-v0.5.0-b11.cdi`, built from commit `e99cfcb` (clean tree, version 0.5.0, build 11). It supersedes b10 (b10 has detail maps at 256 px on six maps by mistake). The older `b5` is marked dirty in `docs/BUILDS.md`: do not boot it. Test images (`chieftune-2.cdi`) are separate and unnumbered.

Test status: the full suite ran on b10 (490 modules); the only failures were stale pins, all fixed, plus one real bug (detail-slot bitmaps grown to 256 px) which b11 fixes. A last full run was not repeated after those fixes: the touched modules pass.

## What landed overnight (tracker rows in FEATURE_GAPS.md)

| Row | What | Status |
| --- | --- | --- |
| F80 | World base maps back to 256 px (were capped at 128), detail-slot maps stay 128 | baked, boot pending |
| F82 | a10 wall nav screens: self-illumination multiplies instead of adding (no more baby-blue sheen) | coded, boot pending |
| F78 | a10 command display: extra layer rows dropped (white cloudy screens, scrolling pass) | baked, boot pending |
| F83 / F85 | Chief low path in gameplay and in-level scenes (x30), glint always on, CHARACTER SHINE wording, Chief and first-person hands low-only slice (about 285 KiB RAM per map) | coded, boot pending |
| F84 | a30a: the OpenCE mover takes the player body's hole back first (cause not proven, read the MOVER / RAM PRIORITY serial rows) | coded, boot pending |
| F79 | a10 BSP arena (the a10d to a10e load failure) | coded, boot pending |
| F68 | RAM priority table + RAM STEP serial rows (VERBOSE) | coded; first-person reserve and retry list NOT done |
| F87 | d40 x70 suppress BSP object creation (OpenCE cinematic flag) | baked, boot pending |
| F21 | Enemy perception from the actor tags, stage 1: flag `ENEMY EYES FROM TAGS` on the COMPARE tab, DEFAULT OFF; weapons.bin v14 with the perception rows | baked data, boot pending |
| F67 | Banding: alpha-locked dither for blended sky / glow textures (planets) | baked, boot pending |
| F81 | Cutscene point lights on characters (CHLIT POINT LIGHTS, off) | coded, off |

## Decisions that are yours

1. **Perception flag** (`ENEMY EYES FROM TAGS`, COMPARE tab, session only): it ships OFF. Try it on a30 and decide whether OpenCE's sight ranges should be the default. It changes enemy behaviour and costs CPU on a CPU-bound game.
2. **Screen filters** (about 100 `cinematic_screen_effect_*` rows): not implemented. They are new visible looks; parked for your say-so.
3. **Alternate-swap music crossfade**: needs an audio format step and a rebake of seven maps' dialogue index (the list of tracks is in F25).
4. **T&R collision cost**: the swept-box prefix is the only exact win. The prune was tested against six real maps and withdrawn (235 to 2358 mismatches per map). F62 stays open.
5. **First-person reserve and retry pass** (F68): not built on purpose. Read the RAM STEP rows from a T&R boot first (read the first run with VERBOSE on and confirm the failing map also fails without it: the probe can perturb the heap).
6. **BSP arena on other maps**: on for a10 only. Waste if enabled: a30 0.03 MB, d20 start 1.43 MB. Your call after a boot.
7. **Merging to main**: nothing merged. Boot b11, then tell the lead which pieces to merge and push.
8. **Clean Xbox captures** for the light-gain calibration (six spots, in the earlier message and docs/archive/graphics/WORLD_LOOK.md), original Xbox only, not the PC version.

## Boot checks for b11 (highest value first)

1. a10: the whole run through a10d to a10e: look for `BSP ARENA` rows, no `BSP hold: ... of the wanted`.
2. T&R: the arms and weapon animations, `MODEL SLIM` rows, `RAM STEP` rows (VERBOSE).
3. a30a: `MOVER` / `RAM PRIORITY` rows: does the OpenCE movement (run, jump, stun) hold?
4. a10 bridge: nav wall screens dark navy, no white cloudy interiors, no scrolling pass over the round display.
5. Chief in cutscenes (x20, a30 energy bridge): glint at REFLECTION X 1.35, visor colour.
6. a10 opening frame: the planet's dark side smooth, not blocky.
7. d40 x70 finale: full cast. 
8. Perception: `PERCEPTION: on|off, rows N (weapons.bin v14)` at load; try the flag on a30.

## Process notes

- Reviews: dc-halo-reviewer read every piece; powervr ran a behaviour-neutral cleanup pass; the reviewer caught a real compile blocker (a newline inside a printf string) that string-pin tests could not see.
- Parity argued and refused two ideas: dropping an enemy model so the arms fit (both are gameplay), and the collision prune (not exact).
- Handoff notes: `docs/archive/graphics/HANDOFF_GRAPHICS.md`, `docs/archive/graphics/HANDOFF_POWERVR.md`, queue `docs/archive/reference/OVERNIGHT_QUEUE.md`.
