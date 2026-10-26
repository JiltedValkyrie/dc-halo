# SH4DER-DC

A moving glow for one material group of a model on the Dreamcast. You get light that orbits, a dark knot that runs through it, and a pulse over both. The output is one intensity per vertex, written into the vertex colour you were already going to write. It draws nothing extra and needs no video memory.

SH4DER-DC is built on [SH4DOW-DC](../sh4dow-dc)'s column and reuses it in two ways:
- SH4DOW-DC's column is a soft cylinder that **darkens** what it covers. Here the same soft cylinder is a **tube of light** that orbits the effect's axis.
- SH4DOW-DC's limb ball becomes a **blocker**: a soft ball that slides along the axis on a helix and masks the light it passes through.

One period closes exactly, so the effect loops with no seam.

**SH4DER-DC requires [SH4DOW-DC](../sh4dow-dc).** The soft edge of every tube and blocker is SH4DOW-DC's own column feather (`sh4dow_feather_in_`), called from `sh4dow_dc.h`, not copied. Put SH4DOW-DC's `include` directory on the include path next to this one, and ship the two together. `SH4DER_DC_NO_SH4ZAM` also sets `SH4DOW_DC_NO_SH4ZAM`, so both take the same path.

It was made for Halo: Dreamcast Evolved's energy sword. The two blade parts (two additive material groups of one model) get the effect, coloured with their texture's average colour. The sword has no animated bone of its own, so the effect runs in the blade node's space: x along the blade.

## The model

- **Axis.** The line x, at (y, z) = `axis`. Pass vertices in that space.
- **Tube.**
  - Its line is parallel to the axis, at radius `rho` and angle 2π(`turns`·u + `phase`), where u = (tick mod `period`) / `period`.
  - Light from it is 1 within `inner` of its line, then falls smoothly to 0 at `outer`: SH4DOW-DC's feather, `1 - smoothstep((d - inner) / (outer - inner))`. That is scaled by `weight`.
  - The brightest tube wins, as SH4DOW-DC's darkest column wins.
- **Blocker.**
  - A ball whose centre goes from `x0` to `x1` along the axis `passes` times a period, while turning `turns` times on a helix of radius `rho`.
  - It takes `depth` of the light at its core and fades out to `outer`. Blockers multiply.
- **Pulse and glow.**
  - pulse = ½(1 − cos 2π·`pulses`·u)
  - glow = `glow_base` + `glow_amp`·pulse
- **Intensity.**
  - intensity = min(1, glow·(`floor` + (1 − `floor`)·tube)·mask)·fade
  - `floor` is what a vertex gets with no tube near.
  - fade is your 0..1, for example 1 − active camouflage.
- **Point light.** `frame->light` = (1 − `light_swing`·(1 − pulse))·fade. Use it for a point light that breathes with the glow, or set `light_swing` to 0 for a constant light.

`turns`, `passes` and `pulses` are whole numbers, so the period closes.

## Quick start

```c
/* SH4DER-DC

   example/example.c
   Copyright (c) 2026 Jilted Valkyrie

   One sword blade, one frame: the shipped tuning at the top of a pulse,
   three vertices and their packed colours.
*/

#include <stdio.h>
#include "sh4der_dc.h"

int main(void) {
    /* blade vertices in the blade node's space: x along the blade */
    static const float blade[3][3] = {{0.20f, 0.0f, 0.06f}, {0.20f, 0.0f, -0.05f}, {0.33f, 0.0f, 0.01f}};
    static const float cyan[3] = {0.35f, 0.82f, 1.0f};   /* the blade texture's average, brightest channel 1 */
    sh4der_params_t params;
    sh4der_frame_t frame;
    uint32_t argb[3];
    unsigned i;

    sh4der_params_default(&params);
    /* tick 48 + this sword's phase (0 here); fade = 1 - active camouflage */
    if (!sh4der_prepare(&frame, &params, 48, 1.0f))
        return 1;
    sh4der_argb(&frame, cyan, 0xff, blade[0], sizeof blade[0], argb, sizeof argb[0], 3);
    for (i = 0; i < 3; i++)
        printf("vertex %u: intensity %.4f argb %08lx\n", i, sh4der_intensity(&frame, blade[i][0], blade[i][1], blade[i][2]),
               (unsigned long)argb[i]);
    printf("point light %.4f\n", frame.light);
    return 0;
}
```

It prints intensity 1.0000, 0.6099 and 0.4000, then point light 1.0000. At tick 48 tube A lies on the top prong.

## Calls

```c
void sh4der_params_default(sh4der_params_t *params);
int sh4der_params_valid(const sh4der_params_t *params);
int sh4der_prepare(sh4der_frame_t *frame, const sh4der_params_t *params, uint32_t tick, float fade);
void sh4der_shade(const sh4der_frame_t *frame, const float *xyz, size_t xyz_stride, float *out, unsigned count);
void sh4der_argb(const sh4der_frame_t *frame, const float rgb[3], uint8_t a, const float *xyz, size_t xyz_stride,
                 uint32_t *out, size_t out_stride, unsigned count);
static inline float sh4der_intensity(const sh4der_frame_t *frame, float x, float y, float z);
```

1. Call `sh4der_prepare` once per instance per frame, with the game tick plus the instance's phase. The game uses 57 × the object's index, as the original game offsets object functions, so a squad's swords do not pulse together.
   - It costs one sine/cosine (FSCA) for the pulse and one per tube and blocker.
   - On bad params it returns 0 and leaves a dark frame: every intensity 0, light 0.
2. Then call `sh4der_intensity` per vertex, or `sh4der_shade` / `sh4der_argb` over a run. Strides are byte steps.
3. Draw the group's triangles additively with that colour. The library does not touch your texture or your draw.

Which parts get the effect is your choice, made once at load: for example a mask of the model's shader indices whose shader names you listed. The library only sees the vertices you give it.

## Tuning

These are the shipped sword values, from `sh4der_params_default`. Lengths are in vertex units (the original game's world units on the sword's node). The period is in ticks (30 a second).

| Name | Default | Meaning |
| --- | --- | --- |
| SH4DER_PERIOD | 192 | Ticks a period: one turn of tube A, 6.4 s. The original glow widget turns at 1 radian a second, 188.5 ticks a turn |
| SH4DER_PULSES | 2 | Glow pulses a period. They peak when tube A crosses a prong |
| SH4DER_GLOW_BASE | 0.55 | Glow at the bottom of a pulse |
| SH4DER_GLOW_AMP | 0.45 | Glow added at the top |
| SH4DER_FLOOR | 0.40 | Share of the glow with no tube near |
| SH4DER_LIGHT_SWING | 0.15 | Point light dip at the bottom of a pulse (0 = constant) |
| SH4DER_AXIS_Z | 0.008 | Axis height |
| SH4DER_A_RHO | 0.055 | Tube A orbit radius (1 turn a period) |
| SH4DER_A_INNER | 0.012 | Tube A core |
| SH4DER_A_OUTER | 0.035 | Tube A edge |
| SH4DER_B_RHO | 0.040 | Tube B orbit radius (2 turns back a period) |
| SH4DER_B_INNER | 0.010 | Tube B core |
| SH4DER_B_OUTER | 0.028 | Tube B edge |
| SH4DER_B_WEIGHT | 0.6 | Tube B brightness |
| SH4DER_B_PHASE | 0.25 | Tube B start, in turns |
| SH4DER_K_X0 | -0.10 | Blocker pass start (behind the hilt) |
| SH4DER_K_X1 | 0.40 | Blocker pass end (past the tips) |
| SH4DER_K_RHO | 0.030 | Blocker helix radius |
| SH4DER_K_INNER | 0.020 | Blocker core |
| SH4DER_K_OUTER | 0.055 | Blocker edge |
| SH4DER_K_DEPTH | 0.85 | Light the blocker core takes |
| SH4DER_K_PASSES | 2 | Blocker passes a period (and helix turns) |

## Cost

- **Memory.** No allocation, no globals, no state kept between frames. A frame is 144 bytes and can live on the stack. Params are 136 bytes, one table per effect (both sizes on the SH-4).
- **Per vertex.** Two 2D distance tests, one 3D distance test, and a square root and smoothstep only where a vertex is inside a tube or the blocker. The rest is a few multiplies.
- **Why it is cheap.** The SH-4 already holds every vertex to transform it. The effect replaces the colour write of the same triangles. The draw is untextured, which costs the PVR less than the textured draw it replaces.

## Build and test

```sh
make test                        # host, plain C: test/sh4der_test, example/example
make test-shz SH4ZAM=/path/to/sh4zam   # host, the SH4ZAM path on SH4ZAM's software back-end (every target takes SH4DOW=, default ../sh4dow-dc)
make dc SH4ZAM=/path/to/sh4zam   # Dreamcast: build/libsh4der_dc.a (KallistiOS environment sourced)
make test-dc SH4ZAM=/path/to/sh4zam  # Dreamcast: build/sh4der_test.elf
```

The Dreamcast build wants SH4ZAM's include path and these flags: `-ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno`. The library needs no KallistiOS header. Use SH4ZAM as a library, 0.10 or later.

`test/sh4der_test.c` checks:
- the shipped numbers at fixed ticks and points
- every early-out against a plain formula with none, over 200,000 random vertices, ticks and fades, with zero, one and two tubes and blockers
- that the period closes and the loop has no seam
- the fade (0, half, clamped, NaN)
- that bad params are refused with a dark frame
- the shade and packed-colour loops against the per-vertex call

## Credits and license

SH4DER-DC is by Jilted Valkyrie, 2026. GitHub: [JiltedValkyrie](https://github.com/JiltedValkyrie). The line the game shows: `SH4DER-DC Copyright (c) 2026 Jilted Valkyrie`.

It is built on SH4DOW-DC, by the same author.

Dreamcast math: [SH4ZAM](https://github.com/gyrovorbis/sh4zam), Copyright (c) 2025, 2026 Falco Girgis, MIT. Keep that notice with the library.

The license is in [LICENSE](LICENSE). It uses the same terms as SH4DOW-DC.
