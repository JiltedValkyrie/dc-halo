# Handoff: dc-halo-powervr, overnight 2026-10-31

Written for: the lead and the user, reading in the morning. Truth lives in [FEATURE_GAPS.md](../../plans/FEATURE_GAPS.md) (rows F21, F67, F68, F78, F80, F82, F84-F88); this page is the short map and the boot checks. Nothing below was booted: everything is CODED or host-checked.

## Done (host-checked, committed unless noted)

| Piece | Row | What |
|---|---|---|
| Banding / palette | F67 | Alpha-locked VQ with ordered dither for smooth non-sky textures (planets, gradients); gate in `convert_bitmaps.py` (RMSE rule, sky gate, exclusions for decals, alpha-tested, flowing and animated maps). PAL8 loader PARKED. |
| Holo screens | F78 | Command display shaders are multiplied-only (no 7 added layers). |
| World base maps | F80 | 256 px cap for world textures (was 128); a10 grew +784 KB of textures. |
| NAV sheen | F82 | Self-illumination adds to the light, the texture multiplies it. |
| a30 mover | F84 | Mover loads first of the optional loads; retries only for a RAM failure. |
| RAM | F68, F85 | RAM priority table + `RAM STEP` serial rows, MODEL SLIM, one-shot plan cache. |
| d40 x70 | F87 | Scene word bit 9 suppresses BSP object creation (OpenCE `cinematic_suppress_bsp_object_creation`). Baked in window 4 (d40 cinematics.bin), boot pending. |
| Perception stage 1 | F21 | weapons.bin v14 perception rows (baked on all ten maps), `src/perception.h`, `sense()` behind a flag, acquisition delay for partial sightings. Flag OFF by default. |

## Open

- F21: hearing, lighting/fog factors, camouflage, swarm / use-maximum-distance; the decision to turn the flag on.
- F67: PAL8 loader (parked).
- F68: piece 1 steps 2-4 wait for boot rows (FP reserve, hole sizing, retry list).
- F88: `vehicle_hover` in baked scenes is a DEPARTURE (documented).
- SH-4 full codegen of `level.c` at -O2 is the build's job; a local -O2 compile hits a GCC 15 ICE (same at HEAD), `-fsyntax-only` passes.

## Boot checks (b10)

1. **Perception, flag OFF (default):** behaviour must be identical to b9: enemies notice at the flat range, all round. Serial: `PERCEPTION: off, rows N (weapons.bin v14)` at each load.
2. **Perception, flag ON** (VIDEO > COMPARE > ENEMY EYES FROM TAGS, dev images, session only): idle enemies see shorter than alert ones, not behind their back, and a far sighting takes a moment to be noticed (idle: about 2 s). Marines notice at once. Watch a30 / a10 for enemies that never notice you (too strict) or all notice at once (flag not applied). Serial row says `on`.
3. **World textures (F80):** a10 walls and floors look sharper; no new texture-RAM failures (`TEX` rows in VERBOSE, `RAM STEP` rows).
4. **Banding (F67):** a10 opening frame, planets over the galaxy backdrop: no visible bands; sky unchanged.
5. **d40 x70 finale (F87):** the d40 x70 finale shows its full cast (no BSP placed objects drawn over it); already baked in window 4, no further bake.
6. **a30 mover (F84):** no "OpenCE mover off" on a30a; check the `RAM STEP` rows.
7. **NAV screens (F82):** a10 bridge wall screens no longer pale baby blue.

## Rules that bit me tonight

- Python strings written through a shell heredoc turn `\n` into a real newline: a C string literal broke `level.c` once (caught in review). Edit with the Edit tool or check with `cat -A`, and always compile.
- Local SH-4 syntax check: run `sh-elf-gcc` from the msys toolchain through PowerShell; git bash cannot see it.
- The wounded marine's tag has a degree value in its central vision angle: the reader does not check angle order on purpose.

## Late additions (b11)

- F80 detail-slot fix: a bitmap a shader uses as a detail map (a30 `detail ground`, d20 `detail_crackedmud`, b40/c40 `tech dense circuits`) stays 128 px; window 5 rebaked a30, b40, c10, c40, d20, d40 and the pak numbers were checked (7,510 B each). Boot check: ground detail grain on a30/d20 unchanged from b9.
- All `model_row_t` literals in `level.c` use designated initializers (no `-Wmissing-field-initializers`).
- Test pins moved to v14 (weapons.bin), scene flags 775 on the d40 x70 scenes, and the a30 texture size policy (levels base maps up to 256 px, detail 128 px).
