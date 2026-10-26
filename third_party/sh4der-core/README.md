# SH4DER-CORE

An SH4DER-DC effect: a light inside a translucent body (a hologram's chest) that follows the body's own breathing. There is no clock and no flicker term, and it moves no vertex; the alpha it writes is constant, so the body stays filled. The output is the vertex colour you were already going to write: no extra polygons, no video memory.

It sits beside [SH4DER-DC](../sh4der-dc) and uses the same falloff, SH4DOW-DC's column feather: 1 within `inner`, then `1 - smoothstep((d - inner) / (outer - inner))` out to `outer`.

## The model

- **Breath, once per frame.** The animation already breathes: in the idle loop the chest moves forward of the pelvis and back. `sh4der_breath_raw(chest, pelvis_origin, pelvis_forward)` reads that from the pose you skin with. `sh4der_breath_push` remembers the last 90 frames and returns 0 (breath out) .. 1 (breath in): (raw − middle) / span + ½, span = their range, at least 0.0013, clamped.
- **Weight, once at load.** `sh4der_core_weights` gives each vertex a byte 0..63 from its bind position: the falloff around `center`. The core rides the body, so the bind position is enough.
- **Table, once per frame.** `sh4der_core_prepare(frame, params, breath, fade)` fills 64 colours:
  - level(w) = min(1, (`glow_base` + `glow_amp`·breath)·`body` + (`core_base` + `core_amp`·breath)·`add`·w / 63)
  - grey in r, g and b; the fade (0..1) in alpha.
- **Per vertex.** `sh4der_core_argb(frame, weight)`: one table load.
- **Draw.** Alpha blended, the body's texture modulated by that colour. Bake the texture 1 / `body` brighter so the body away from the core shows it as painted.

The core never goes out: at breath out it is still 0.60 of its strength.

**The glint.** The original game's lens flare on the same light: a soft additive quad at the chest marker, half size 0.10 x 0.15 (radius 0.025 x scale 4, 6), brightness 0.4 within 3 units of the camera, fading to nothing at 6.5 (`sh4der_glint(depth, fade)`). Draw it 0.0075 toward the viewer, depth tested, no depth write: the world in front of it hides it per pixel. The texture and tint are your data.

## Calls

```c
void sh4der_core_params_default(sh4der_core_params_t *params);
int sh4der_core_params_valid(const sh4der_core_params_t *params);
void sh4der_core_weights(const sh4der_core_params_t *params, const float *xyz, size_t xyz_stride, uint8_t *out, unsigned count);
int sh4der_core_prepare(sh4der_core_frame_t *frame, const sh4der_core_params_t *params, float breath, float fade);
void sh4der_core_shade(const sh4der_core_frame_t *frame, const uint8_t *weight, uint32_t *out, size_t out_stride, unsigned count);
float sh4der_breath_raw(const float chest[3], const float pelvis_origin[3], const float pelvis_forward[3]);
void sh4der_breath_reset(sh4der_breath_t *breath);
float sh4der_breath_push(sh4der_breath_t *breath, float raw);
float sh4der_glint(float depth, float fade);
static inline uint32_t sh4der_core_argb(const sh4der_core_frame_t *frame, uint8_t weight);
```

On bad params `sh4der_core_prepare` returns 0 and leaves a clear table (every entry 0), and `sh4der_core_weights` gives 0 everywhere. A NaN breath is the middle (0.5); a NaN raw is not remembered.

## Tuning

The shipped values, from `sh4der_core_params_default` and the tracker. Lengths are in vertex units (the bind model's world units).

| Name | Default | Meaning |
| --- | --- | --- |
| SH4DER_CORE_LEVELS | 64 | Weight steps (table entries) |
| SH4DER_CORE_BREATH_WINDOW | 90 | Frames the tracker remembers (one 3.0 s idle loop) |
| SH4DER_CORE_BREATH_SPAN | 0.0013 | Least chest travel that counts as a full breath |
| SH4DER_CORE_GLOW_BASE | 0.90 | Body factor at breath out |
| SH4DER_CORE_GLOW_AMP | 0.10 | Body factor added at breath in (0.90..1.00) |
| SH4DER_CORE_BASE | 0.60 | Core strength at breath out |
| SH4DER_CORE_AMP | 0.40 | Core strength added at breath in (0.60..1.00) |
| SH4DER_CORE_BODY | 0.62 | Vertex level away from the core |
| SH4DER_CORE_ADD | 0.40 | Level the core adds at its centre |
| SH4DER_CORE_X | -0.00642 | Core centre x (a chest marker, bind model space) |
| SH4DER_CORE_Y | 0.0 | Core centre y |
| SH4DER_CORE_Z | 0.13477 | Core centre z |
| SH4DER_CORE_INNER | 0.010 | Full core within this distance |
| SH4DER_CORE_OUTER | 0.055 | No core from this distance |
| SH4DER_GLINT_RADIUS | 0.025 | Glint quad radius before the scale |
| SH4DER_GLINT_SCALE_X | 4.0 | Horizontal scale (half width 0.10) |
| SH4DER_GLINT_SCALE_Y | 6.0 | Vertical scale (half height 0.15) |
| SH4DER_GLINT_BRIGHTNESS | 0.4 | Glint brightness at full |
| SH4DER_GLINT_NEAR | 3.0 | Full glint within this camera depth |
| SH4DER_GLINT_FAR | 6.5 | No glint from this camera depth |
| SH4DER_GLINT_OFFSET | 0.0075 | Glint quad moved this far toward the viewer |

So the vertex level is 0.558 (out) .. 0.620 (in) away from the core and 0.798 .. 1.000 at its centre.

## Cost

- **Memory.** No allocation, no globals. A frame is 272 bytes (the table is 256 of them), params 44 bytes, a breath tracker 364 bytes. The caller keeps one byte a vertex for the weights.
- **Time.** A frame: the raw (a dot product), the tracker (90 compares), the table (64 multiply-adds). A vertex: one load. The weights cost one distance test a vertex, once, at load.

## Build and test

```sh
cc -std=c99 -DSH4DER_CORE_NO_SH4ZAM -Iinclude test/sh4der_core_test.c src/sh4der_core.c -lm   # host, plain C
```

On the Dreamcast build `src/sh4der_core.c` with SH4ZAM's include path and `-ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno`, as SH4DER-DC.

`test/sh4der_core_test.c` checks the shipped weights and table entries, the breath tracker over a breathing chest that then leans, that the table never gets darker with more weight or more breath, the fade (alpha only, clamped, NaN), bad params, the glint's brightness by depth, and the loop.

## Credits and license

By Jilted Valkyrie, 2026, on SH4DER-DC's and SH4DOW-DC's terms: [LICENSE](../sh4der-dc/LICENSE). The line the game shows: `SH4DER-DC Copyright (c) 2026 Jilted Valkyrie`.

Dreamcast math: [SH4ZAM](https://github.com/gyrovorbis/sh4zam), Copyright (c) 2025, 2026 Falco Girgis, MIT.
