# SH4DER-CORE: one effect library (merge plan)

**Status, 2026-10-26:** done: the moves, the module split, the renames, SH4ZAM items 1-6, the sh4dow-dc dependency, the merged tests, the level.c and Makefile pass. `third_party/sh4der-dc` is gone (its last README and `tests/test_sh4der_dc.py` by `git rm`, her yes; the empty folders to the Recycle Bin). sh4der-dc's Makefile and AGENTS were moved with `git mv` rather than removed.

**Her ruling:** sh4der-dc and sh4der-core become one top-level library, `third_party/sh4der-core`. It is built for several effects and packaged later for other games. It REQUIRES sh4dow-dc, which stays untouched and is referenced, not copied.

**Ownership:** the sword session owns the library. 4b contributes the hologram (Cortana) module.

**Order:** start only after the sword's lane A review is back and committed. The include paths in level.c and the Makefile change.

## Layout

| Path | Contents | From |
| --- | --- | --- |
| `include/sh4der_core.h` | Shared parts. See [The shared header](#the-shared-header). | new |
| `src/sh4der_core.c` | Breath tracker and glint (the shared non-inline parts) | split out of 4b's `src/sh4der_core.c` |
| `include/sh4der_blade.h`, `src/sh4der_blade.c` | The sword blade effect: tubes, blocker, pulse | `git mv` of sh4der-dc's `sh4der_dc.h` / `sh4der_dc.c` |
| `include/sh4der_holo.h`, `src/sh4der_holo.c` | The hologram body effect: core weights table, breath-driven colour table | `git mv` of 4b's `sh4der_core.h` / `sh4der_core.c` |
| `test/core_test.c` | Shared parts. See [Tests](#tests). | new |
| `test/blade_test.c` | Blade tests | `git mv` of sh4der-dc's `test/sh4der_test.c` |
| `test/holo_test.c` | Holo tests | `git mv` of 4b's `test/sh4der_core_test.c` |
| `example/blade.c` | Blade example | `git mv` of sh4der-dc's `example/example.c` |
| `README.md` | One README. See [README](#readme). | merged |
| `AGENTS.md` | One AGENTS | merged |
| `Makefile` | One Makefile. See [Makefile](#makefile). | merged |
| `LICENSE` | `SH4DER-CORE / Copyright (c) 2026 Jilted Valkyrie`, the same terms | `git mv` of sh4der-dc's LICENSE, name changed |

### The shared header

`include/sh4der_core.h` holds the shared parts:
- **Build switch.** `SH4DER_CORE_NO_SH4ZAM`. It also defines `SH4DOW_DC_NO_SH4ZAM` when unset, so the two libraries never disagree.
- **Dependency include.** `#include "sh4dow_dc.h"`, the dependency.
- **Inline helpers.**
  - `sh4der_finite_`: the bit test.
  - `sh4der_unit_`
  - `sh4der_sqrt_`
  - `sh4der_wrap01_`
  - `sh4der_sincos_`
  - `sh4der_falloff_`: `d2 <= inner²` returns 1 (the NaN guard), otherwise **SH4DOW-DC's `sh4dow_feather_in_`**. This is the real dependency: the column feather comes from sh4dow-dc, not a copy of it.
- **Shared shapes.** `sh4der_tube_t`, `sh4der_blocker_t`, `SH4DER_TUBE_MAX`, `SH4DER_BLOCKER_MAX`.
- **Shared API.**
  - breath tracker: `sh4der_breath_t`, `sh4der_breath_raw`, `sh4der_breath_reset`, `sh4der_breath_push`, `SH4DER_BREATH_*`
  - glint: `sh4der_glint`, `SH4DER_GLINT_*`

## Files removed by `git rm`

These are committed files, so history keeps them, but they still need her yes:

| File | Replaced by |
| --- | --- |
| `third_party/sh4der-dc/README.md` | merged README |
| `third_party/sh4der-dc/AGENTS.md` | merged AGENTS |
| `third_party/sh4der-dc/Makefile` | merged Makefile |
| `tests/test_sh4der_dc.py` | merged into `tests/test_sh4der_core.py` |

The `third_party/sh4der-dc/` folder is then empty.

## API renames

Each effect gets its own prefix. Shared names stay unprefixed.

| Now | After |
| --- | --- |
| `sh4der_params_t`, `sh4der_frame_t` | `sh4der_blade_params_t`, `sh4der_blade_frame_t` |
| `sh4der_params_default`, `sh4der_params_valid`, `sh4der_prepare`, `sh4der_shade`, `sh4der_argb`, `sh4der_intensity` | `sh4der_blade_params_default`, `sh4der_blade_params_valid`, `sh4der_blade_prepare`, `sh4der_blade_shade`, `sh4der_blade_argb`, `sh4der_blade_intensity` |
| `SH4DER_PERIOD`, `SH4DER_PULSES`, `SH4DER_GLOW_*`, `SH4DER_FLOOR`, `SH4DER_LIGHT_SWING`, `SH4DER_AXIS_Z`, `SH4DER_A_*`, `SH4DER_B_*`, `SH4DER_K_*` | `SH4DER_BLADE_` + the same suffix (for example `SH4DER_BLADE_PERIOD`, `SH4DER_BLADE_A_RHO`) |
| `SH4DER_DC_NO_SH4ZAM` | `SH4DER_CORE_NO_SH4ZAM` |
| 4b: `sh4der_core_params_t`, `sh4der_core_frame_t`, `sh4der_core_params_default`, `_valid`, `_weights`, `_prepare`, `_shade`, `sh4der_core_argb` | `sh4der_holo_*` |
| 4b: `SH4DER_CORE_LEVELS`, `_GLOW_*`, `_BASE`, `_AMP`, `_BODY`, `_ADD`, `_X`, `_Y`, `_Z`, `_INNER`, `_OUTER` | `SH4DER_HOLO_*` |
| 4b: `SH4DER_CORE_BREATH_*` | `SH4DER_BREATH_*` (shared) |
| `sh4der_breath_*`, `sh4der_glint`, `SH4DER_GLINT_*`, `sh4der_tube_t`, `sh4der_blocker_t`, `SH4DER_TUBE_MAX`, `SH4DER_BLOCKER_MAX` | unchanged (shared) |

None of 4b's names are in level.c yet, so its renames touch only its own library code, its tests and `tools/sh4der_cortana_storyboard.py` if that names them. They do not touch its uncommitted `tools/assets/h2_cortana.py` bake work.

## The game

### level.c

The line numbers are the current tree, lane A uncommitted. Every line is a rename and no logic changes.

| Line | Change |
| --- | --- |
| 162 | `#include "sh4der_dc.h"` → `#include "sh4der_blade.h"` (comment path → third_party/sh4der-core) |
| 578 | Comment path |
| 582 | `static sh4der_params_t sh4der_params;` → `sh4der_blade_params_t` |
| 1245 | `sh4der_params_default(` → `sh4der_blade_params_default(` (comment: `SH4DER_BLADE_*` in `sh4der_blade.h`) |
| 5056 | Comment path |
| 8371 | `static sh4der_frame_t sh4der_fr;` → `sh4der_blade_frame_t` |
| 8384 | `sh4der_intensity(` → `sh4der_blade_intensity(` |
| 9322 | Comment path |
| 9340 | `sh4der_frame_t f;` → `sh4der_blade_frame_t f;` |
| 9341 | `sh4der_prepare(` → `sh4der_blade_prepare(` |
| 10175 | `sh4der_prepare(` → `sh4der_blade_prepare(` |

### Makefile

Lines 31-34 and 100 change:
- `SH4DER_DC` becomes `SH4DER_CORE = third_party/sh4der-core`, and `MATHFLAGS += -I$(SH4DER_CORE)/include`.
- sh4dow-dc's include path is already there. `-DSH4DOW_COLUMN_MAX=16` is already passed to every object, so sh4dow_dc.h agrees everywhere.
- `OBJS += build/sh4der_core.o build/sh4der_blade.o build/sh4der_holo.o`. The holo object can wait for 4b's level.c piece; it is listed now so its integration needs no Makefile hunk.
- One pattern rule replaces the sh4der_dc.o rule: `build/sh4der_%.o: $(SH4DER_CORE)/src/sh4der_%.c`.

### Credits

- `src/credits_text.c`: the SH4DER-DC block becomes `N("SH4DER-CORE"), N("(Energy Sword/Hologram Glow)"), N("Copyright (c) 2026 Jilted Valkyrie"), B,`. It is the same 4 lines, after SH4DOW-DC.
- `tests/credits_test.c`: the pin's text changes, indices unchanged.

### Converter

`tools/assets/convert_models.py` changes only the comment path (`third_party/sh4der-core`). `SHADER_SH4DER` and the pak format are unchanged, so no rebake is needed.

## Tests

### Library tests

- **`test/core_test.c`**, new:
  - `sh4der_falloff_` equals `sh4dow_feather_` over a grid (the dependency check).
  - The NaN guard at d2 = 0, including inner 0.
  - The breath and glint tests that move from 4b's test.
- **`test/blade_test.c`**: unchanged checks; the API is renamed.
- **`test/holo_test.c`**: unchanged checks; the API is renamed.
- **Makefile.**
  - `make test`: plain C, all three tests plus the example.
  - `make test-shz SH4ZAM=...`: all three tests on the SH4ZAM path.
  - `make dc SH4ZAM=... SH4DOW=...`: `libsh4der_core.a`.
  - Every target takes `SH4DOW ?= ../sh4dow-dc` for `-I$(SH4DOW)/include`.

### `tests/test_sh4der_core.py`

It is 4b's file, merged; both test sets are kept:
- **`CoreTests`**: core_test on both paths; the `sh4dow_dc.h` dependency is present and sh4dow-dc is not copied (no `sh4dow` source in the folder).
- **`BladeTests`**: the current LibraryTests of `test_sh4der_dc.py`. They cover:
  - both paths and the example
  - C against `tools/sh4der_storyboard.py` on the 64×200 grid
  - storyboard constants against `SH4DER_BLADE_*`
  - README table against the header
- **`HoloTests`**: 4b's current tests, renamed:
  - core test on both paths
  - storyboard reference
  - real idle clip breath
  - constants
- **`ConverterTests`**: unchanged.
- **`ClientTests`**:
  - Makefile and level.c strings with the new names
  - the `dynlight_frame_push` host test
  - credit `SH4DER-CORE`
- **`ReadmeTests`**:
  - one README with the effect table
  - the dependency paragraph
  - every effect header in the table
  - "how to add an effect"
  - `SECRET_WORDS` digests
- **Standalone check.** Every `#include` in the folder is one of:
  - `sh4der_core.h`, `sh4der_blade.h`, `sh4der_holo.h`, `../include/*`
  - `sh4dow_dc.h`, only from `sh4der_core.h`
  - `sh4zam/shz_sh4zam.h`
  - std headers

  No game path and no sh4dow-dc file copied in.
- **Tools.** `tools/sh4der_storyboard.py` and `tools/sh4der_cortana_storyboard.py` keep their names; their docstrings name the new paths.

## README

One README:
- What the library is.
- **The dependency:** sh4dow-dc on the include path. The column feather is its `sh4dow_feather_in_`. Same SH4ZAM switch. Bundle the two together.
- **The effect table:**

  | Effect | Header | What it does | Shipped on |
  | --- | --- | --- | --- |
  | blade | `sh4der_blade.h` | Tubes, blocker, pulse: untextured additive | the energy sword |
  | holo | `sh4der_holo.h` | Breathing core table: alpha-blended body | the hologram |

- Shared parts: breath, glint, falloff, tube/blocker shapes.
- **How to add an effect:** a header and source named `sh4der_<name>`, a test, a README row, the Makefile SRC list, a test class.
- Each effect's tuning table, cost, build and test, credits and license.

## Docs

- `docs/archive/graphics/SH4DER_DC.md` and `docs/archive/graphics/SH4DER_CORTANA.md` stay. Each gets a first line pointing to `third_party/sh4der-core` and this plan, and its paths are updated.
- `docs/GAME_GUIDE.md`: no change.

## Checks

- kos-cc of level.c, sh4der_core.c, sh4der_blade.c, sh4der_holo.c and credits_text.c: exit code and .o check.
- The test suites: sh4der_core, sh4dow_dc, credits, held_weapons, dynlight.
- Diff scan.
- Dev image only.

## SH4ZAM audit (the lead's, 2026-10-26)

**When:** done as part of the merge, so nothing moves twice. The merge commit message says so.

**Builds:**
- The SH-4 build defines neither `SH4DER_CORE_NO_SH4ZAM` nor `SH4DOW_DC_NO_SH4ZAM`.
- The plain C mirror stays for the host tests.

| # | Where now | Becomes |
| --- | --- | --- |
| 1 | Blocker distance² per vertex, `sh4der_dc.h` (the hot path, first) | `shz_mag_sqr3f(x - blk_x, y - blk_y, z - blk_z)` |
| 2 | Falloff smoothstep, `sh4der_dc.h`, 4b's `sh4der_core.c` | `1 - x·x·shz_fmaf(x, -2, 3)` (the `sh4dow_smooth01` pattern; not `shz_smoothstepf`, which redoes 1/diff each call) |
| 3 | Tube distance² | `shz_vec2_magnitude_sqr(shz_vec2_init(dy, dz))` (style only) |
| 3 | Mask clamp | `shz_fminf` / `shz_saturatef` |
| 4 | `dynlight.c` `dynlight_frame_push` distance² | `shz_mag_sqr3f`, with `dd` computed after the room-left early return, in `dynlight_pick`'s style |
| 5 | `level.c` `sword_lights_update`: r × at | `shz_dot6f` per row |
| 5 | `level.c` `sword_lights_update`: luma | `shz_dot6f(c0, c1, c2, 0.299f, 0.587f, 0.114f)` |
| 6 | Per-frame scalars: `wrap01` | `shz_fractf` (x − floor x, also right for the negative tube B phase) |
| 6 | Per-frame scalars: blocker lerp | `shz_lerpf` |
| 6 | Per-frame scalars: u = tick / period | `shz_divf` (or `shz_invf_fsrra` × tick) |
| 6 | Per-frame scalars: fade clamp | `shz_saturatef` (NaN still caught by the bit test first) |

**The sh4dow-dc dependency.** The audit found no sh4dow-dc call in today's sh4der code. The claim in this plan describes the merged library, not the code now. The merge makes it real: the shared `sh4der_falloff_` is `d2 <= inner²` returns 1, otherwise `sh4dow_feather_in_(d2, inner, inv_feather)` from `sh4dow_dc.h`.
- That call carries item 2's smoothstep for the inner < d < outer case, so sh4dow-dc does it and no copy remains here.
- Without sh4dow-dc on the include path, the library does not build.
- `core_test` checks `sh4der_falloff_` against `sh4dow_feather_` over a grid.

**Checks after the replacements:**
- The pinned numbers (the blade and holo tests, the C-vs-Python grids) must still pass at the current tolerances on both paths.
- kos-cc with the game's flags: exit code and .o check.

## Sync with SH4DER-PVR 63e686b, SH4DOW-DC folded in (2026-11-27, F-SYNC-SH4DER-PVR)

third_party/sh4der-core is the public library at 63e686b. SH4DOW-DC is part of it since 2026-11-26 (include/sh4dow_dc.h, include/sh4dow_heightfield.h, src/sh4dow_dc.c, src/sh4dow_foot.c), so third_party/sh4dow-dc is gone and the game has one include directory for both. The SH4DOW code is byte-identical to the copy the game had (copyright holder and comments only); the SH4DOW_COLUMN_MAX 16 stamp and the build/sh4dow_dc.o rule stay, pointed at the library's src. What the library changed for the five linked objects and the DEBUG-row objects since d1704c1 / c30a215: the Taylor exp of the water and sss helpers (no shz_expf wobble, ocean glint up to 2.9% brighter), the bloom rings (uncalled), the CA guards and the banded-rows function (uncalled), the lens rebuilt on grain and vignette variations (first forms unchanged), new inline helpers in sh4der_core.h. Linked ELF cost in scratch: campaign text +2,400 B and bss +64 B, MP text +416 B. Every shz_ name it calls is in SH4ZAM v0.10.0 and in ff39547. Eight of its tests are not vendored (they need its demo and tools folders or the QR library).


## Sync with SH4DER-PVR ddce0ea (staging, 25 commits past 63e686b) (2026-11-30, F-SYNC-SH4DER-PVR)

Same method as the 63e686b sync: third_party/sh4der-core replaced from the library's include/ src/ test/ example/ bench/ and Makefile README AGENTS LICENSE (sh4dow-dc/{LICENSE,README.md,AGENTS.md} kept; the 8 tests that need the library's demo/tools are still not vendored). 140 files changed, 28 new (new headers: sh4der_normalmap.h, sh4der_viewcull.h and others; sh4der_bump.h is now a deprecated forwarder to sh4der_normalmap.h, the game does not include it). third_party/sh4zam-dce stays a tracked copy: the six new upstream headers (shz_dce_colour, pvr, shadow, sqsend, tri_row, xmtrx) and their tests are added UNTRACKED-then-staged by Lead; the tracked files (shz_dce_bsp.h, the wide gather block) are the game's own and were NOT overwritten.
- The library is SH4ZAM-only now (no -DSH4DER_CORE_NO_SH4ZAM / SH4DOW_DC_NO_SH4ZAM plain C path): tests/test_sh4der_core.py and test_sh4dow_dc.py build every host test on the SH4ZAM software back end with third_party/sh4zam-dce on the include path; README block compile is gnu17 (sh4der_viewcull.h pulls shz_dce_planes.h, which has an asm raw string); test_shade_test takes the 5e-4 bound the SH4ZAM path always needed; README pin follows the new wording; the sh4der_bump.h forwarder is exempt from the README-lists-every-header pin.
- Linked objects, SH-4 -O2 with the game flags, old (63e686b) vs new (ddce0ea) text bytes: sh4dow_dc 6128 = 6128, sh4der_core 824 = 824, blade 3440 = 3440, holo 1132 = 1132, bloom 4264 = 4264, torch 1864 = 1864, frame 740 = 740 (bss 36 = 36), glow 3332 = 3332, shafts 572 = 572, ca 3696 = 3696, focus 904 = 904, visor 1884 = 1884, lens 7619 -> 7611 (-8 B; bss 576 = 576). Nothing else in the image changes; level.c compiles clean against the synced headers (TORCH_BUMP 1, DCE_PVR_FX 1 and 2). Linked-image total: -8 B.
- Tests: test_sh4der_core, test_sh4dow_dc, a10 display lock / bridge isolation / frozen golden, no_local_paths, shadow map / names, torch_c palette: 116 OK.

## Re-sync to SH4DER-PVR 0a2f817 (ddce0ea + 4 commits, same day, F-SYNC-SH4DER-PVR-2)

- 21 files changed in the vendored paths (+3,044 / -8 lines): the aliasing fix (ade7042, include/sh4der_psm_raster.h line 698, shz_alias_uint32_t for the plane-texture row store, the header Route B uses) and, beyond it, prototype-only additions: new headers sh4der_boxfig / boxfur / chase / critter / music / skate (+ host tests), sh4der_fur_argb_rgb, the split sweep (sh4der_split.h), suite additions (sh4der_suite.h, suite_test.c), Makefile / README / AGENTS text. No src/ file changed. The game uses none of the additions.
- Linked objects, SH-4 -O2 with the game flags, text bytes ddce0ea vs 0a2f817: sh4dow_dc 6128 = 6128, sh4der_core 824 = 824, blade 3440 = 3440, holo 1132 = 1132, bloom 4264 = 4264, torch 1864 = 1864 (bss 0 = 0). Delta 0. level.o (release, TORCH_BUMP 1, PVR_FX 2) 1,229,960 text, 1,132,362 bss; the 20 B over the last Route B measure are the shortened-name edit, not isolated from the alias change.
- Tests: test_sh4der_core, test_sh4dow_dc, a10 frozen golden, a10 bridge isolation, shadow map, no_local_paths: OK.

## Sync with SH4DER-PVR 8dcfde3 (main), with KOSMOS Maths and SH4ZAM at its pins (2026-12-07, F-SYNC-SH4DER-PVR-3)

- Same method as the earlier syncs: third_party/sh4der-core replaced from the library's include/ src/ test/ example/ bench/ and Makefile README AGENTS LICENSE (sh4dow-dc/{LICENSE,README.md,AGENTS.md} kept; the same 8 tests that need the library's demo/, tools/ or the QR library are not vendored). 203 files: 93 changed, 24 added, none removed. New: the effects sh4der_depthfade, emit, fxbase, fxcam, impact (+ impact_rocket), puddle, shake, splash and their host tests. The game links none of them.
- SH4DER-PVR pins two submodules, and the game uses those commits, one copy each: KOSMOS Maths 6a16913 at third_party/kosmaths (flat include/: `#include <ksma_xform.h>`; the library's Makefile takes `KOSMATHS=` and `SH4ZAM=`, so the game's -I points it at these two folders) and SH4ZAM 60eda9e at third_party/sh4zam (fetched, checked by content: tools/fresh_deps.py SH4ZAM_TREE).
- What changed in the code the game links or includes (0a2f817 to 8dcfde3): sh4der_guard.h gains three strip helpers the game does not call; sh4der_shafts.h wraps its tuning defaults in #ifndef (same values); everything else is comments. sh4der_viewcull.h and sh4der_colour.h now call the ksma_ names, but the game includes neither. Each linked object (sh4dow_dc, sh4der_core, blade, holo, bloom, torch, frame, glow, shafts) and each game file that includes the headers (level.c, pvr_fx.c, jet_glow.c, ocean_water.c) compiles to the same SH-4 instructions from the old and the new sources with SH4ZAM 60eda9e: the sync itself changes no code and no look.
- Tests: test_sh4der_core accepts the flat KOSMOS Maths includes (`ksma*.h`) in place of the old sh4zam_dce/ folder.

## Sync with SH4DER-PVR 8ae4b4a, KOSMOS Maths 5866127, SH4ZAM 60eda9e (2026-12-08, F-SYNC-SH4DER-PVR-4)

- One pin move: tools/fresh_deps.py REPOS (SH4DER-PVR 8ae4b4a7c682060704e3c217db114c9329e0c475) and SUBMODULES (KOSMOS Maths 586612738eb4ab74766a3b4815ec3f24870f76af; SH4ZAM 60eda9e unchanged), tools/setup-repos.ps1 the same ref, docs/BUILD.md the short id. 8ae4b4a's one parent is 8dcfde3 (main) and it changes only the KOSMOS Maths pointer, so the library's own files are 8dcfde3's: its TREES digest is unchanged. KOSMOS Maths' digest is 6f63daa4fc1c...; SH4ZAM's is unchanged.
- KOSMOS Maths 6a16913 to 5866127: ksma_skin.h (two-bone skinning, new) and a faster ksma_sqsend_vtx_oargb (ksma_sqsend.h), plus wording in the checks, benches and docs. ksma_bsp.h and ksma_cdefs.h, the only KOSMOS Maths headers the bake probes reach, are unchanged, so no map is re-baked.
- The game already sends model vertices with ksma_sqsend_vtx_oargb (part_strips_fast), so the pin move alone changes that one function; every other function compiles to the same instructions (release campaign and MP ELFs from the old and the new pin, compared function by function with addresses masked).
