# SH4DER-DC: how to call it

This folder is the whole library, with one dependency: SH4DOW-DC (`../sh4dow-dc`, its `include` on the path), whose column feather every tube and blocker uses. No game header, no game data. Halo: Dreamcast Evolved is one client: it calls `sh4der_prepare` once per sword and `sh4der_argb` over the blade parts it chose by material group. Tune the game in the game, and change the maths here, once.

## Files

- `include/sh4der_dc.h` is the API. `sh4der_intensity` is inline in it.
- `src/sh4der_dc.c` is `sh4der_params_default`, `sh4der_params_valid`, `sh4der_prepare`, `sh4der_shade` and `sh4der_argb`.
- `test/sh4der_test.c` and `example/example.c` run with `make test`. `make test-shz SH4ZAM=...` runs the test on the SH4ZAM path. `make dc SH4ZAM=...` builds the Dreamcast library.
- `README.md` is the explanation. The shipped numbers live there and in the header's `SH4DER_*` macros. A test checks that the two agree.
- `LICENSE` is the license.

On the Dreamcast, the square roots, sines and cosines are FSRRA and FSCA inside [SH4ZAM](https://github.com/gyrovorbis/sh4zam) (0.10 or later). Compile without `SH4DER_DC_NO_SH4ZAM` and link SH4ZAM. Use SH4ZAM as a library; do not copy its files into this folder. Keep Falco Girgis's MIT notice with SH4ZAM.

`SH4DER_DC_NO_SH4ZAM` compiles the same steps as plain C, for a host tool or a game without SH4ZAM.

## Call order

1. Pick the vertices: the material groups (shaders) you chose, in the effect's space, with x along the axis.
2. Call `sh4der_prepare` once per instance per frame. Pass `tick` plus that instance's phase, and `fade` (1 − active camouflage, or 1).
3. Call `sh4der_argb` with the group's colour (its texture's average, brightest channel 1), or call `sh4der_intensity` per vertex in your own loop. Draw the group additively with that colour.
4. `frame.light` is the point-light intensity for that instance, fade included.

`turns`, `passes` and `pulses` are whole numbers so the period closes. `sh4der_params_valid` checks the rest. A frame that `sh4der_prepare` refused is dark: every intensity 0, light 0.
