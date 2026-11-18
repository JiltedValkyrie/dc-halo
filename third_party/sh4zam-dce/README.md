# SH4ZAM-DCE

Based on SH4ZAM by Falco Girgis (https://github.com/gyrovorbis/sh4zam). Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors, MIT License (`LICENSE`).

A header-only sister include of SH4ZAM for the Dreamcast's SH-4: batch routines SH4ZAM does not have, and reworked versions of some of its routines under a `shz_dce_` name with the same signature. On the SH-4 they use FTRV, FIPR and FSRRA; anywhere else they are plain C on SH4ZAM's software back end. SH4ZAM is used as its own library: put its `include` on the path next to `include/` here, then `#include <sh4zam_dce/shz_dce.h>`. `KERNEL_GUIDE.md` says how a routine is written, tested and costed.

Checks, all hidden and one at a time (host tests, SH-4 compile checks, the SH-4 code run instruction by instruction in `tests/sh4run`, a cycle ESTIMATE table): `python tests/run_checks.py` with the repository's Python; `--only <topic>` for one header, `--hw-model off` to run without the third party's bit-exact FIPR / FTRV / FSRRA models (`tests/third_party/sh4_fpu_approx`, its own MIT notice, tests only). `tests/sh4run` stops a run on an unaligned load or store, a register a call must keep, a cache line allocated and not filled: a pass is the "alignment: checked" of every instruction a routine executed.

| Header | Routine | Bit-identical to the scalar form | Cycles E (before -> after) |
|---|---|---|---|
| `shz_dce_planes.h` | `shz_dce_planes4_dist`, `shz_dce_planes4_outcode`, `shz_dce_planes4_outcode_batch` (four planes against points, one FTRV) | NO: FTRV rounds once; error <= (P + abs R) x 2^-21 | 57 -> 18 a point |
| `shz_dce_planes.h` | `shz_dce_planes6_sphere`, `shz_dce_planes6_cull_batch` (a sphere against six planes, FTRV + 2 FIPR) | NO: the same bound | 89 -> 28 a sphere |
| `shz_dce_xform.h` | `shz_dce_xform_vertex32` (a stream of 32-byte vertices through XMTRX with their view-space clip codes, two vertices in flight) | YES: the same FTRV, compares against one product each | a vertex: positions 19 -> 14, + side bits 36 -> 22, + all seven bits 58 -> 33 |

Cycles E are estimates from a model of the SH7750 pipeline on the compiled code, every memory access a cache hit: for comparing two routines, not a console measurement. Code that must reproduce a result bit for bit takes only the routines that say YES.
