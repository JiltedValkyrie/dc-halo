# SH4ZAM review: fork changes on integration/staging (a206fe95)

> Copy of the fork's SH4ZAM scan, 2026-11-09: a read-only review of the fork's integration branch at a206fe95 against staging c9ea6fce. Local paths, machine names and a token prefix are removed; findings and numbers are unchanged. Line numbers point at a206fe95. Where each finding stands in the PR series: [CROSSPLAY_PR_GUIDE_20261109.md](../CROSSPLAY_PR_GUIDE_20261109.md).

Scope: `git diff origin/staging...HEAD -- src mk` (50 files, +2987/-314). Read only; nothing edited, built or run on hardware.
Bar: AGENTS.md "Math and perf" (SH4ZAM first; hand form only with a stated reason) and upstream's sweep (6023a9f0, 9a15535f):
approximations allowed with safety rules, exact forms kept where thresholds, NaN handling or bit identity matter, integer clamps refused.
SH4ZAM headers: the build's `third_party/sh4zam/include` (not tracked in the repository).

**Findings: 6** (should-fix 2, consider 4). **Fine as is: 9 rows** (listed after the table).

## Summary

Almost all new float math is in two files. `src/net/dce_compact.c` (new, 1454 lines) is a copy of the OpenCE server's codec
(`port/linux/game/dce_compact.c`, header lines 2-5). The host tests use it as the server's encoder (`tests/opence_compact_test.c:2`).
The DC links only its decoders: `sh-elf-nm` on `out/halo-dce-mp.elf` of a fork modem-profile build lists
`axes_unpack`, `dce_axes_unpack` and `dce_unit_decode`; every encoder is dropped by section GC. That build's `dce_compact.c`
differs from this one only by a trailing newline. Its hand math (17 scanner hits) should stay as the server has it. Changing it
would fork the oracle and the server's quantisation, and the gain is a few cycles per received object.
`src/net/opence_distributed.c` has the two real items:
- a hand `x*x+y*y+z*z` in new code that upstream's sweep would have converted;
- a comment that calls the fsrra normalise "exact, as OpenCE's normalize3d". It is exact only in host tests (SH4ZAM's SW backend
  is `1.0f / sqrtf`), not on SH-4.

Everything else we added is integer math: tick counts, the calendar, alignment, varints and packing. SH4ZAM has no integer
functions for these. Upstream's own scanner (`tools/sh4zam_scan.py:141`) only globs `src/*.[ch]`, so none of `src/net` is ratcheted.

## Findings

| Severity | file:line | Hand-written math | SH4ZAM equivalent | Exact / approximate, safe here? | Why |
|---|---|---|---|---|---|
| should-fix | src/net/opence_distributed.c:317 (comment), :319 and :793 (code) | Comment: "Exact normalise, as OpenCE's normalize3d". Code: `s = shz_inv_sqrtf(m)` | Already SH4ZAM; the issue is the claim | `shz_inv_sqrtf` is `fsrra` on SH-4 (`inline/sh4/shz_scalar_sh4.inl.h:77-80`): an approximation, not IEEE. In host builds it is `1.0f / sqrtf(fabsf(x))` (`inline/sw/shz_scalar_sw.inl.h:23-25`), so the bit-exact native-oracle test (`tests/test_opence_distributed.py`, changed in 715c4c6d) cannot see the console's result. The approximation itself is safe: m is 0.5..1.5, the result is DC-local orientation and is never hashed or sent back. | Upstream asks to state approximate versus exact honestly. Fix the comment ("approximate (fsrra), DC-local"); keep the code. Exact on SH-4 is not cheap: under `-ffast-math -mfsrra`, GCC turns `1/sqrtf` into fsrra anyway. |
| should-fix | src/net/opence_distributed.c:790 | `m = vectors[i][0]*vectors[i][0] + vectors[i][1]*vectors[i][1] + vectors[i][2]*vectors[i][2]` (new compact-object path) | `shz_mag_sqr3f(vectors[i][0], vectors[i][1], vectors[i][2])` | Exact: the same fmac chain while `SHZ_SH4_DOT_FIPR` stays off (`src/bsp_xform.h:48`). The SW backend has the identical expression, so the host tests are unchanged. | The same class upstream converted in 9a15535f (`x*x+y*y+z*z` -> `shz_mag_sqr3f`). The scanner misses it (its `length_sq` regex does not match `a[i][0]*a[i][0]`). The twin at :315 is upstream's line, but convert both together. |
| consider | src/net/opence_distributed.c:314-321 and :789-795 | Two identical copies: hand mag-sqr, band check on m (0.5..1.5), per-axis scale; up is not orthogonalised | One helper built from `opence_prediction.c:17-31` `axes()` (`shz_sqrtf`, `shz_vec3_dot`, `shz_divf`, `shz_vec3_scale`, `shz_vec3_sub`) | Approximate (fsrra-based). Safe: same DC-local use. | Closes the rest of review item S3-30 (docs/archive/multiplayer/PR55_REVIEW.md:625): OpenCE `distributed_axes_make_valid` checks the length (not m) in 0.5..1.5 and makes up square to forward. 715c4c6d only swapped the Newton step. Also removes the duplicate. Inside it, `shz_inv_sqrtf_fsrra` is enough: m >= 0.5 already, so `shz_inv_sqrtf`'s zero test is dead (one fcmp + branch per axis). |
| consider | src/net/dce_compact.c:62-63 (`clamp_round`), :127 and :145 (`axes_pack`) | NaN guards written as `!(v - v == 0.0f)` and `!(length - length == 0.0f)` | None (not a SH4ZAM matter). Use a bit test like `finite32` (`opence_distributed.c:67-73`, "Bit checks remain effective under the game's -ffast-math") | `-ffast-math` (Makefile:17; the rule is mk/mp.mk:211-213) folds `v - v == 0` to true. Disassembly of `.text.clamp_round` in the b15 build has no NaN test: `fmul`, two `fcmp/gt` clamps, `jsr` floorf, `ftrc`. A NaN reaches `ftrc`, then `a[k] << 20` and the index bits. | Only encoders use these, and the DC does not link them today, so the risk is latent. If the DC ever encodes, it sends garbage axes or positions. Fix it in the server tree first, then copy it here. |
| consider | src/net/dce_compact.c:66 | `(int32_t)floorf(v + 0.5f)` (a libm `jsr`, seen in the disassembly) | `shz_floorf(v + 0.5f)` | Exact here: v is clamped to +-8388607, inside shz_floorf's INT32 range (`shz_scalar.h:75-83`); trunc-then-adjust gives the same integer. | Encoder only (absent from the DC ELF) and a server copy. Convert only if the server tree takes it or the DC starts encoding. Otherwise list it as an allowance (next row). |
| consider | tools/sh4zam_scan.py:141 (upstream tool, not our change) | n/a | n/a | n/a | `scan_tree` globs `src/*.[ch]`, so `src/net/**` and `*.inc` escape the ratchet (`tests/test_sh4zam_scan.py`). Our 17 `dce_compact.c` hits are invisible. Suggest scanning `src/net` too, with `tests/sh4zam_allowed.json` rows for `dce_compact.c` (reason: "byte copy of the server codec, the host test's encoder oracle; encoders not linked on DC"). |

## Places correctly hand-written

| file:line | Hand form | Why it stays |
|---|---|---|
| src/net/dce_compact.c:115-118 `vlength`, :120-224 `axes_pack` (sqrtf, fabsf, dots, cross, per-axis divide, matrix->quaternion, smallest-three) | Equivalents exist (`shz_vec3_magnitude`, `shz_vec3_dot`, `shz_vec3_cross`, `shz_vec3_orthonormalize`, `shz_quat_from_look_axis`), but all are approximate | Wire encoder. It must emit the same 10-bit integers as the server's encoder (the server copy is the source of truth; the host test uses it as the oracle). Not linked on DC. Deliberately exact: libm `sqrtf` compiles to `fsqrt` and the divides stay `fdiv` (disassembly). |
| src/net/dce_compact.c:226-262 `axes_unpack` | `sqrtf(1 - sum)` (`fsqrt` at +0x64) and 6 quaternion->matrix terms | Runs once per received compact object state, so `shz_sqrtf` saves a few cycles per object. Exact decode keeps `c_axis`'s int16 output equal to what the server's own expand makes. The argument is in [0,1], so `shz_sqrtf` would be safe if ever wanted. `shz_quat_transform_vec3` x2 is the general form; the hand form computes only the 2 columns it needs and is cheaper. |
| src/net/dce_compact.c:239, :435, :446, :501, :507, :666 | int->float dequantise: `/ QUAT_SCALE`, `/ 256`, `/ 1024`, `/ 4096`, `/ 255` | Powers of two are exact multiplies. The others become constant-reciprocal multiplies under `-freciprocal-math`. `shz_divf` would be slower and approximate. Fixed-point scale from the server's format. |
| src/net/dce_compact.c:58-67, :268-273, :340 (`clamp_round`, `quantize_colors`, position put24) | Clamp, round-half-up, truncate to int | Integer fixed-point packing that must match the server's integers bit for bit. Encoder only (but see the NaN row above). |
| src/net/dce_compact.c:150, :209 | `fabsf` | Same instruction as `shz_fabsf` (`__builtin_fabsf`). Kept for byte identity with the server copy. |
| src/net/dce_compact.c:35-112, :669-750 | put/get 16/24/32, sign extension, varint | Byte and bit packing; no SH4ZAM domain. |
| src/net/opence_distributed.c:874-878 `c_axis` | `x*32767 +-0.5`, saturate to +-32767, `(int16_t)` | Deliberate symmetric round-half-away into the legacy 44 B object-state layout, which `opence_dist_object_state` then checks. `shz_roundf` + `shz_clampf` give the same integers for these finite inputs (`axes_unpack` output is finite by construction). Upstream kept the same `(int)(x + 0.5f)` form in 9a15535f (energy core colour, sensor metres). |
| src/level.c:43546 | `(elapsed > 20000u ? 20000u : elapsed) * 30u / 1000u` | Integer ms->tick clamp. `shz_clampf` is float-only; upstream's allowlist refuses integer clamps the same way. |
| src/menu_draw.c:1810-1814 | Hinnant civil_from_days | Integer calendar arithmetic; nothing in SH4ZAM. |

Not ours, noted for context: `src/gameplay.c:4150`, `damage_scale > 0.0f ? damage_scale : 1.0e-6f`. We removed only the POC
`#if` branch around it; this baseline line is upstream's.

## Evidence

- Scanner on added lines only: `tools/sh4zam_scan.py` `scan_text` over each changed file, filtered to `git diff -U0` added lines.
  It found 17 hits, all in `src/net/dce_compact.c`. The manual pass found :790 (and :315) in `opence_distributed.c`.
- Compile flags: `Makefile:17` `MATHFLAGS = ... -ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno`. `mk/mp.mk:211-213`
  builds `dce_compact.o` with MATHFLAGS and `-Os`.
- Disassembly and symbols: `build/mp/dce_compact.o` and `out/halo-dce-mp.elf` of a fork modem-profile build, read with
  `sh-elf-objdump` and `sh-elf-nm`. They come from
  `dce_compact.c`, which is identical to a206fe95's apart from the final newline. This build is not from a206fe95 itself, so
  re-check the symbol list on the merge build.
- Perf: every item here is per received network record (tens per tick at most), not per vertex or pixel. No item has a
  measurable frame cost; the reasons are rule compliance and honest exactness, not speed.
