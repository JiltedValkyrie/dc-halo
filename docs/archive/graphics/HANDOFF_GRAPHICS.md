# Handoff: graphics session (2026-10-31)

Written for: dc-halo-parity and dc-halo-powervr, the overnight sessions, and the lead who commits.
The graphics session ended here. Nothing is committed by it; the lead commits on `feature/world-look-textures`.
Tracker rows: [FEATURE_GAPS.md](../../plans/FEATURE_GAPS.md) F85 (this bundle), F83 (note added), F81 / F80 earlier. Source only, no bake, nothing booted.

## What is done (F85, coded, compiles, host-tested, NOT booted)

1. **The Chief's glint is always on.** `level.c cine_armour_mask_on` no longer needs `cinema_mode` or `draw_env_on`.
   Every Chief (play, in-level scenes such as x30, body, corpse, bots, baked cutscenes, viewer) takes the per pixel mask pass at
   `draw_env_light alpha x REFLECTION X (1.35) - 0.5` wherever his lighting reflects. No reflection setting, QUALITY preset, OBJECT DETAIL tier
   or DYNDIST / FRAME FAR step gates it. `draw_env_base_missing` (the opaque pass drew no mesh) is the only skip.
   The visor alpha stays 1.0 outside baked cutscenes (F83); the glint takes REFLECTION X through `chief_glint_gain`.
   Cost: the low armour part is 560 vertices, about 1.1 to 2.2 ms (estimate), only while his body is on screen and the room reflects.
   DYNDIST and FRAME FAR never counted the pass (they read total frame time); its vertices use the normal TA list room (`verts_left`).
2. **The REFLECTIONS row is CHARACTER SHINE** (was ARMOUR SHINE). Values: OFF, LIGHT, FINE + FOES, FINEST + FOES. Stored byte, field
   `reflection_armour` and enum `VROW_ARMOUR_REFLECTIONS` are unchanged, so **no HALOCFG version bump**. It still sets: the Chief's visor reflection
   (4x / 16x mesh only in baked cutscenes and the viewer), 343 Guilty Spark's reflection, and the enemies' chrome from FINE up.
   Texts updated together: `menu_draw.c`, `GAME_GUIDE.md` (preset table, tab list, row, meter list, OBJECT DETAIL, CUTSCENE DETAIL), `CONTROLS.md`, `docs/archive/ui/MENU_LAYOUT.md`.
3. **The Chief loads low-only outside baked cutscenes and the viewer** (`src/model_slim.h`, `level.c model_row` / `load_model`).
   The blob is sliced at load: tables, lod0 + lod1 geometry, tail; tier rows set to none; visor 4x / 16x dropped. No rebake needed
   (lod0 / lod1 are the first parts of the vertex and index blocks). Falls back to the whole blob on a failed read or no room.
   The tier is also forced to Halo's low in `draw_models` for that Chief. Motion-card `model_crc` of a slice is 0 (the card is rejected).
4. **First person arms are Halo's low at every preset.** The hands blob is sliced the same way, `fp_arms_tier` is always Performance,
   FRAME FAR gets `arms_drawn 0` (its last drop is already taken). Weapons and rigs untouched. Hand detail pass and its S1 shed unchanged.

RAM freed per map (real blob sizes, identical in all ten maps): Chief 246,234 to 36,410 B, hands 115,236 to 33,220 B, together 291,840 B (285 KiB).
Player body need: a10a 1008.6 to 803.7 KB, a30a 563.4 to 358.5 KB. The rest of the body is the anim graph + damage rows (768 KB a10a, 323 KB a30a): not
skippable without an anim rebake (open, see below). hero 512 is not resident in play, nothing to skip.
CPU (estimates): Chief body at High / Super high 1605 / 1767 to 653 tris (2 to 5 ms), hands Balanced 1300 to 990 tris (0.4 to 0.8 ms), Fidelity 1618 to 990 (0.8 to 1.6 ms).

## Serial rows a boot should read

- `MODEL SLIM: characters\cyborg\cyborg 246234 -> 36410 bytes (204 KB freed, low tier only)` and the same for `characters\cyborg\fp\fp 115236 -> 33220` on every gameplay map.
  **None** on a baked cutscene load (a30 energy bridge, a10 x10 / x20): there he must be the whole High blob.
- `Player body: ... needs N KB` smaller by about 205 KB where the Chief is not already a placement.
- Look checks: glint on the Chief's body in lit rooms at Performance and with CHARACTER SHINE OFF; x30 in-level scene (low Chief with glint, plain gold visor);
  first person hands (low, detail map, bright glove light); REFLECTIONS tab shows CHARACTER SHINE.

## Files (this bundle)

Source: `src/model_slim.h` (new), `src/level.c`, `src/model_tier.h` (`model_row_t` slim + tag), `src/menu_draw.c`, `src/menu.c`, `src/menu.h`, `src/video_costs.c`, `src/gallery.h`.
Docs: `docs/plans/FEATURE_GAPS.md`, `docs/GAME_GUIDE.md`, `docs/CONTROLS.md`, `docs/archive/ui/MENU_LAYOUT.md`, this file.
Tests: `tests/model_slim_test.c` (new), `tests/test_model_slim.py` (new), `tests/test_chief_cine_tier.py`, `tests/test_armour_reflect.py`, `tests/test_model_tier.py`, `tests/test_character_tiers.py`, `tests/test_frame_far.py`.
`docs/archive/reference/OVERNIGHT_QUEUE.md` in the tree is another session's file, not mine.

Checks run: SH-4 `-O2` compile of `level.c` (X10PERF 0 and 1), `menu_draw.c`, `menu.c`, `video_costs.c`: rc 0, no warnings. The eight suspect python modules pass.
The full python suite ran in four parallel shards in the graphics scratch folder (shard0..3.log there); its result is in the lead message.

## What powervr / parity must know

- Do not bring tiers back for the gameplay Chief through `play_tier` or `hero_tier`: `draw_models` pins Performance for `m->chief && !cinema_mode && !gallery_on && !m->alt_campaign`,
  and a sliced blob has no other geometry (tier rows are none). A baked cutscene or viewer feature that needs the High Chief must load with `cinema_mode` or `gallery_on` set before `load_models`.
- Anything that reads the Chief's 4x / 16x visor alternatives or `m->model_crc` in play gets nothing / 0 now (cutscenes and the viewer are unchanged).
- The H2 Chief (alt campaign Chief) is not sliced and keeps `CHIEF2_TIER_MAX`.
- Texture banding / palette work is powervr's since the earlier handover; the 256 colour map and mask entry 0xF0 are already in every map, so the glint needs no bake.

## Open (not done by this session)

- **Boot** of everything above (nothing was booted; the user boots).
- **Anim graph slice for the body** (768 KB a10a / 323 KB a30a): needs an anim rebake that keeps only the clips gameplay plays; separate piece.
- **F84, a30a mover** (worktree on branch `feature/a30-regressions`): the body's 1 MiB hole yields to the OpenCE mover (`campaign_additions_yield`); the worktree showed a clean status when this was written, so check whether the lead already merged or committed it.
  Her exact a30a log line (`MOVER:` / `RAM PRIORITY:` rows) is still wanted. With the Chief now 205 KB lighter, the body hole competes less; re-read the a30a rows before more RAM work.
- Option C, a tagged allocator to name the leaked small blocks (+400 to 700 KB per level): not started.
- `CHLIT POINT LIGHTS` (F81) stays default off until she sees a30 / x20.
- Possible follow-up: drop the Chief's far (lod1) 14 KB if the far mesh is never wanted for him; kept because FIREFIGHT bots can take it past 12.2 wu.
