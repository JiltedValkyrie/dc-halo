# SH4DER-CORE: how to call it

This folder is the whole library, with one dependency: SH4DOW-DC (`../sh4dow-dc`, its `include` on the path), whose column feather every effect uses. No game header, no game data. Halo: Dreamcast Evolved is one client: the blade effect on the energy sword's blades, the holo effect on Cortana's chest. Tune the game in the game, and change the maths here, once.

## Files

- `include/sh4der_core.h`: the shared parts:
  - the SH4ZAM switch and helpers (inline)
  - the feather (SH4DOW-DC's)
  - the tube and blocker shapes
  - the breath tracker and the glint
- `src/sh4der_core.c`: the breath tracker and the glint.
- `include/sh4der_blade.h`, `src/sh4der_blade.c`: the blade effect (tubes, blocker, pulse). `sh4der_blade_intensity` is inline.
- `include/sh4der_holo.h`, `src/sh4der_holo.c`: the holo effect (the breathing core table). `sh4der_holo_argb` is inline.
- `test/core_test.c`, `test/blade_test.c`, `test/holo_test.c` and `example/blade.c` run with `make test`. `make test-shz SH4ZAM=...` runs the tests on the SH4ZAM path. `make dc SH4ZAM=...` builds the Dreamcast library. Every target takes `SH4DOW=`.
- `README.md` is the explanation:
  - the effect table
  - how to add an effect
  - the tuning tables, which a test checks against every header's macros
- `LICENSE` is the license.

On the Dreamcast, the square roots, sines and cosines are FSRRA and FSCA inside [SH4ZAM](https://github.com/gyrovorbis/sh4zam) (0.10 or later). Compile without `SH4DER_CORE_NO_SH4ZAM` and link SH4ZAM. Use SH4ZAM and SH4DOW-DC as libraries; do not copy their files into this folder. Keep Falco Girgis's MIT notice with SH4ZAM.

`SH4DER_CORE_NO_SH4ZAM` compiles the same steps as plain C, for a host tool or a game without SH4ZAM. It also sets `SH4DOW_DC_NO_SH4ZAM`.

## Call order: blade

1. Pick the vertices: the material groups (shaders) you chose, in the effect's space, with x along the axis.
2. Call `sh4der_blade_prepare` once per instance per frame. Pass `tick` plus that instance's phase, and `fade` (1 − active camouflage, or 1).
3. Call `sh4der_blade_argb` with the group's colour (its texture's average, brightest channel 1), or call `sh4der_blade_intensity` per vertex in your own loop. Draw the group additively with that colour.
4. `frame.light` is the point-light intensity for that instance, fade included.

`turns`, `passes` and `pulses` are whole numbers so the period closes. A frame that `sh4der_blade_prepare` refused is dark.

## Call order: holo

1. At load, call `sh4der_holo_weights` on the body's bind positions: one byte a vertex.
2. Each frame, feed `sh4der_breath_push(sh4der_breath_raw(chest, pelvis, forward))`. Then call `sh4der_holo_prepare` with that breath and the fade.
3. Per vertex, `sh4der_holo_argb(frame, weight)`. Draw alpha blended, texture × colour.
