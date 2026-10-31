# SH4ZAM review, 2026-10-28

Current working changes reviewed by two Luna reviewers, then a separate fixer.
Scope: added runtime math, new OUTPOST headers, changed tooling, image overwrite safety.

## Fixes

- `firefight_tp.h`: socket offset uses `shz_vec3_sub` / `shz_vec3_scale`; camera blend uses `shz_vec3_lerp`.
  `shz_lerpf` expands to `t * (b - a) + a`: same interpolation as the previous blend.
  Fast-math may reassociate finite operations; comparisons allow four float epsilons scaled by input magnitudes (including cancellation near zero).
  Signed positions, non-axis-aligned directions, blend endpoints and aliasing covered by host comparisons against old expressions.
- `level.c`: placement halo transform uses SH4ZAM column scaling and addition, keeping the original left-associated sum.
  No XMTRX load or FIPR reduction introduced; shared model-pass matrix state remains intact.
  Halo depth pull uses vector scaling; camera ray uses vector addition and the shared blend helper.
  Sniper trail clamps use `shz_fminf` / `shz_fmaxf`, whose implementations forward to the compiler's matching builtins.
- `Makefile`: disc recipe refuses an existing final image before writing; shell regression executes the actual guard with absent and existing outputs.
- Old FIREFIGHT source pin updated from the superseded 32-byte placement stride to `PL_ROW_BYTES`.

## OpenCE trace and limits

Source root: `OPENCE_SOURCE` in `config/config.local`.

- `render/render.c::render_window` calls `render_objects`; `render/render_objects.c::render_objects` calls
  `process_rendered_objects`, which reaches `render_object_list`. Object rendering takes the object's node matrices and model effects.
  This cleanup retains the existing port placement glow, culling, brightness and draw order. It adds no new departure or OpenCE fidelity claim.
- `camera/director.c::director_rotate_cameras` installs `first_person_camera_update` or `following_camera_update` for the selected mode.
  The existing FIREFIGHT on-foot shoulder/socket camera remains a documented port departure; its offsets, timing and collision rules stay unchanged.
- `items/projectiles.c::projectile_new` finds contrail attachments; `effects/contrails.c::contrails_update` calls
  `contrail_update_points`, which advances point states and transitions. Existing bounded Dreamcast ribbon adaptation remains as recorded in `docs/archive/bug/SNIPER_MARINE_FIX.md`.
  This pass changes only the clamp API names.

SH4ZAM checked in `third_party/sh4zam/include/sh4zam`: scalar, vector and matrix declarations plus inline implementations.
No equivalent packed 3x4 point-transform API preserves the original scalar sum and leaves XMTRX untouched; vector scale/add does both.
New share/callsign/input/icon headers use integer serialization, tables and input state; no floating vector math to migrate.
Python asset/editor math runs on the host and remains NumPy/Python. Integer CRC, palette distance and bit packing remain exact integer operations.
Existing spring integration loops retained: SH4ZAM has no matching critically damped semi-implicit integrator.

## Validation

Host camera equivalence tests and image guard added. Fast-math camera comparison: maximum absolute delta `1.14440918e-05`
over positions spanning -137 to 137, maximum input-scaled delta `1.30544933e-07` (about 1.1 float epsilons).
Existing 30/60 fps motion, drift, trail and settling checks pass.
Focused runtime/menu/share/body/font/version suites: 111 tests, 110 passed; the existing callsign header/list mismatch is the sole failure.
Python editor/tool suite: 570 tests, 569 passed, one skipped. Sandbox-blocked Qt subprocess tests passed in focused retries outside the sandbox.
Full discovery interrupted during heavy real-asset packaging; no full-suite pass claimed.
No numbered image made and no emulator boot performed. Dreamcast visual validation remains unverified.
Existing callsign JSON and generated header disagree (`tests.test_outpost_lists`); regeneration would change profile behavior and is outside this cleanup.

## Follow-up readability pass

- Expanded dense codec, save-import and menu-state branches; kept serialized fields, error precedence,
  random draw order and confirmation steps unchanged. Comments now explain buffer contracts and state ownership.
- Replaced the BIO's local append macro with an inline bounded append function. Both import cards share BIO
  assembly, using the stored length rather than `snprintf`'s potentially larger required length.
- Save slots and code previews share the same inline recruit-name formatter.
- Cached the badge's three faded colours once per draw; rectangle order and count stay unchanged.
- The opening's response picker stops when its selected field ends. Text and trimming rules stay unchanged.
- Callsign parsing uses a membership set alongside the ordered output list. Generated text and category order
  stay unchanged; the existing JSON/header mismatch remains visible.

These are maintenance changes to the existing OUTPOST port departure; OpenCE has no roster-sharing UI or codec.
No gameplay, camera, audio, render-matrix or resource-lifecycle behavior added or changed by this follow-up.
Existing edited files preserved under `build/beautify-baseline/` before modification.
Validation after the final edits: 49 focused tests, 48 passed; the sole failure remains the pre-existing callsign
JSON/header mismatch. Host codec, save, menu, intro and font/layout programs compiled with `-Wall -Wextra -Werror`.
Callsign parser results and generated text compared equal to the saved pre-cleanup generator output.
`git diff --check` passed. No image built or emulator booted.
