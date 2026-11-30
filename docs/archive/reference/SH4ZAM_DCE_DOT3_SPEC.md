# F-SH4ZAM-DCE-DOT3: exact dot3 / mag_sqr3 for SH4ZAM-DCE (spec, OPEN)

Owner: lord-sh4zam (writes the routine). Spec: dc-halo-senior, 2026-11-28. Senior wires the call sites after Parity PASS.

## Why

SH4ZAM's `shz_dot6f`, `shz_vec3_dot`, `shz_mag_sqr3f` and `shz_vec3_magnitude_sqr` are FIPR on the SH-4 backend
(`third_party/sh4zam/include/sh4zam/inline/shz_scalar.inl.h`, `SHZ_BACKEND == SHZ_SH4`). FIPR is not IEEE: it rounds
once at the end, after an internal sum, and is not bit-identical to `x1*x2 + y1*y2 + z1*z2`. Its result can't be
reproduced on the host, so a call site that has to stay exact can't take it.

Seven of the ten 2026-11-28 allowance rows in `tests/sh4zam_allowed.json` stay hand-written for this reason (F-SH4ZAM-DCE-DOT3):

| file | line (2026-11-28) | kind | why exact |
|---|---|---|---|
| src/bipmove.c | 949, 958 | length_sq | F-AI-FAST-COLL entry gate: sphere inside the cached clear ball |
| src/bipmove.c | 961 | length_sq | F-AI-FAST-COLL recorded clearance, never larger than the true one |
| src/level.c | 25116 | length_sq | SH4DOW MAP vehicle ray retrace threshold (1 cm) |
| src/shadow_map.h | 55, 65, 74 | dot | SH4DOW MAP texel placement and grid basis (visible) |

The other rows (level.c 17156/17157 clamp, shadow_map.h 71 cross) are not FIPR (`shz_clampf` differs only on NaN;
`shz_vec3_cross` is plain C in the same order). They need a texel / input compare, not this routine.

## Routines

Header `third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_vector.h` (or a new `shz_dce_exact.h`), header-only, `shz_dce_` prefix, `SHZ_FORCE_INLINE`:

```c
float shz_dce_dot3(float x1, float y1, float z1, float x2, float y2, float z2);   /* (x1*x2 + y1*y2) + z1*z2 */
float shz_dce_mag_sqr3(float x, float y, float z);                                 /* (x*x + y*y) + z*z */
```

- Inputs: six (three) scalar floats by value. Any finite value; NaN / Inf propagate like the hand expression.
- Alignment: none needed. Scalars only, no pointer argument, no vector load. Call sites pass `p[0], p[1], p[2]`,
  never a cast `shz_vec3_t *` from a float array or blob (AGENTS.md alignment rule).
- Order: left to right, `(a + b) + c`, the order every call site writes today.
- Error bound: 0 ULP against the hand expression compiled with the same flags. Not a better dot product, the same one.
- Bit-identical: YES, required. That is the whole point.
- No FIPR, no FTRV, no inline asm.

## The trap: FMAC contraction

The game compiles with `-ffast-math -ffp-contract=fast` (Makefile `MATHFLAGS`). On SH-4 GCC may fuse `a*b + c`
into FMAC (one rounding), and how it fuses depends on the code around it. The hand expression and the routine only
give the same bits if the compiler sees the same tree. The routine therefore has to:

1. Be `SHZ_FORCE_INLINE` plain C with exactly the call sites' expression, so inlining gives the same tree; and
2. Say in its doc block whether it pins contraction. Recommended: leave contraction to the flags, same as the hand code
   (then "bit-identical to the hand expression under the same flags" holds). A `#pragma STDC FP_CONTRACT OFF` or
   `__attribute__((optimize("fp-contract=off")))` would make it differ from the hand code it replaces. Don't.

## Tests (both required before Parity)

- Host: `third_party/sh4zam-dce/tests/host/dot3_test.c`. 10,000,000 random cases (wide exponent range, signed
  zeros, denormals, Inf, NaN), routine vs the hand expression in `noinline` wrappers, `-O2 -ffast-math
  -ffp-contract=fast`, memcmp of the bits: 0 differ. (Senior's check for `shz_vec2_dot` in actor_mover.c used this
  form: 10,000,000 cases, 0 differ.)
- SH-4: `tests/sh4/dot3_check.c` + `dot3_kernels.c` like the existing `*_check.c` / `*_kernels.c` pairs: same
  comparison built with kos-cc and the game's MATHFLAGS, run under sh4run, 0 differ. Also compare the hand
  expression inlined into a loop against the routine inlined into the same loop (contraction case).

## Doc block (house format, see shz_dce_sqrt.h)

Inputs, alignment (none), error bound (0 ULP vs the hand expression, same flags), bit-identical yes, cost (cycles,
model only until a console measures it), host + SH-4 test names.

## Way out

Routine lands with both tests and Parity PASS -> Senior converts the FIPR-reason rows (bipmove.c 3, level.c 25116,
shadow_map.h 55/65/74), removes those allowance rows in the same change, reruns test_sh4zam_scan, a10 locks,
test_mp_guest (re-pin after the level.c commit), test_shadow_map, test_ai_fast_coll. Tracker row F-SH4ZAM-DCE-DOT3 -> DONE.

Review line for that change: "SH4ZAM-DCE: new routine shz_dce_dot3, shz_dce_mag_sqr3".
