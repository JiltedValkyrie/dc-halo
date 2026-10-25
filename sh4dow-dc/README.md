# SH4DOW-DC

Soft self-shadow for a skinned character. This is the Foggy Hill self-shadow from [Halo: Dreamcast Evolved](https://github.com/JiltedValkyrie/dc-halo). It requires [SH4ZAM](https://github.com/gyrovorbis/sh4zam) by Falco Girgis. The dots, the cross, the square root, and the smoothstep are that library.

## Contents

- [In a nutshell](#in-a-nutshell)
- [Why it is this fast](#why-it-is-this-fast)
- [Credits](#credits)
- [What you need](#what-you-need)
- [Columns](#columns)
- [Per vertex](#per-vertex)
- [Cost](#cost)
- [Adjust it](#adjust-it)
- [API](#api)
- [Build](#build)
- [Example](#example)
- [Tests](#tests)
- [License](#license)

## In a nutshell

The light picks the direction. Each limb grows a dark tube on the far side, pointing away from the light. The head tube starts at the neck. The other tubes start at their joint.

A dot on the body inside a tube gets darker. The middle is darkest. The edge is only a little dark. Past the end of the tube, the color is normal. A dot on the bright side, between the limb and the light, stays normal.

The game does not shoot a ray to see if the light hits the tube. It puts the tube where the shadow falls and darkens the dots inside it.

If two tubes cover the same dot, the darker one wins. They do not add together and turn the spot black.

The arm tube does not paint dots whose main bone is that arm. The chest tube still paints those dots, so the arm still looks shadowed. The face works the same way. The head tube skips the head's own dots. An arm tube can still fall across the cheek and darken it.

The tube does not paint grey. The lights write their color first, and the tube multiplies red, green, and blue by the same amount. A red light stays red inside the shadow. It is only darker. A normal shadow volume throws that color away and leaves a flat dark shape. This one keeps it, and the multiply is the same work it was already doing.

No shadow map. No second draw. No video memory. Each dot only asks if it is inside a tube.

## Why it is this fast

A normal shadow volume builds a second mesh. It extrudes the character's outline away from the light, sends those extra triangles to the graphics chip, and asks every pixel "am I inside?" That test is yes or no, so the edge is hard. A soft edge means another pass, a blur, or a shadow map. The character has to be drawn again as the thing that receives the shadow. On the Dreamcast the cheap-shadow hardware also reserves a chunk of video memory just to hold that test.

SH4DOW-DC never builds that mesh. The SH-4 is already holding each vertex to transform it, because it has no vertex shader. While the vertex is in hand, the test is smaller: is this dot inside one of the limb tubes? Most tubes die on one subtract, because the dot is not past that limb. A tube that survives does a distance check and a fade. That darkness is multiplied into the color about to be sent. Nothing extra is drawn. Nothing is stored in video memory. The soft edge is the fade, so it costs the same as a hard one.

The tube is the trade. It is not the real outline of the arm. It is a radius around the bone. That is why the test can be a few dots instead of a silhouette.

The idea came on 21 October 2026, after the hard limb volumes were already in. Those cannot fade. Each pixel is inside or it is not. The question on the table was whether the planar fog trick could act as a soft volume. Fog already softens a vertex and does not submit a second mesh. The same idea works for a shadow: write the darkness into the vertex color and do not submit the body again. It started as one column under the head. The other limbs, darker centers, and tubes aimed along the room light came next. After a boot it was fast enough to become the shadow the presets use.

## Credits

SH4DOW-DC is by Emerald May, 2026, made for [Halo: Dreamcast Evolved](https://github.com/JiltedValkyrie/dc-halo).
GitHub: [JiltedValkyrie](https://github.com/JiltedValkyrie)

The package requires [SH4ZAM](https://github.com/gyrovorbis/sh4zam) by Falco Girgis. SH4ZAM is MIT, Copyright (c) 2025, 2026 Falco Girgis. Keep that notice with the library.

## What you need

- [SH4ZAM](https://github.com/gyrovorbis/sh4zam). `sh4dow_dc.h` includes `<sh4zam/shz_sh4zam.h>`. The Dreamcast build does not compile without it.
- Vertex positions in one space. View space or world space both work. Joints must use that same space.
- A position and a radius for each limb you want to cast. A joint plus a sphere around it is enough.
- The vertex's first bone id. A column skips a vertex whose first bone is that same bone. Every other column still shades it, so the limb still goes dark.
- One direction: the way the shadow falls. Point it from the light toward the dark, then normalize it. If you have no light, use straight down in that same space. Down is `(0, 0, -1)` when Z is up, and `(0, -1, 0)` when Y is up.

The original limb radius is the skeleton node's sphere radius times the character's scale.

## Columns

Use up to 14 columns. More than that still works. Fourteen is the cap the Dreamcast version spends. These are the numbers that shipped.

On the Halo hero skeleton the first columns are fixed, then the rest are the largest remaining joint spheres:

| Column | Halo node | Limb |
| --- | --- | --- |
| head | 12 | head |
| neck | 9 | neck |
| torso | 6 | torso |
| arm | 13 | one arm |
| arm | 14 | the other arm |
| the rest | largest spheres left | forearms, legs, hips, and so on |

Those node numbers are that skeleton only. In your game, name your own bones.

Build two axes across the light so a column has a center line and a radius. Pick the world axis least aligned with the light, cross it with the light, and cross again. That pair does not collapse when the light is almost along X, Y, or Z.

For each limb store:

- `lt`, `lu`, `lw`: the joint center on the light axis and on the two side axes
- `from`: how far along the light the column waits before it starts. `0` for every limb except the head
- `inner = 1.25 * radius`
- `outer = 1.35 * radius`
- `top = 1 / (0.1 * radius)`

The head column does not start at the head joint. It starts at the neck. With the neck center `neck_lt` and neck radius `neck_r`:

```
from = neck_lt + 0.8 * neck_r - head_lt
if from <= 0, use the head radius instead
```

`from <= 0` happens when the light comes up from under the head. The column then starts one head radius along the light, which keeps the head column off the face. A character with no neck joint uses that same head-radius start.

## Per vertex

Project the vertex onto the same three axes: `vt` along the light, `vu` and `vw` across it.

For each column:

```
t = vt - lt - from
```

`t` is how far the vertex sits past the start, along the light. Skip the column when any of these is true:

- `t <= 0` (the vertex is on the lit side of the start)
- `t >= 1.8` (the column is 1.8 units long)
- the vertex's first bone is this column's bone. The second bone is not checked. Other columns still shade that vertex, so the limb still goes dark.

If the vertex is farther than `outer` from the center line, skip it. The squared distance avoids the square root:

```
perp2 = (vu - lu)^2 + (vw - lw)^2
if perp2 >= outer * outer, skip
```

Otherwise the column's strength is:

```
core = 1 - smoothstep(inner, outer, sqrt(perp2))
s    = core
     * saturate(t * top)
     * (1 - smoothstep(1.44, 1.8, t))
```

`smoothstep(a, b, x)` is 0 at `x <= a`, 1 at `x >= b`, and the usual smooth curve between them. `saturate` clamps to 0..1.

That product does three things:

- Inside `1.25 * radius` of the center line, `core` is 1. It falls to 0 at `1.35 * radius`. The edge is thin.
- `saturate(t * top)` fades the column in over the first `0.1 * radius`. A vertex that wobbles across the start plane does not pop.
- Strength stays full until `t = 1.44` (`0.8 * 1.8`), then fades out and hits 0 at `t = 1.8`.

Keep the strongest column only:

```
dark = max(dark, s)
```

Columns do not multiply. Two limbs on the same vertex are not blacker than the darker one. Once `dark` is 1, later columns cannot win, so the search stops.

Inside `inner` the core is exactly 1, so that vertex skips the square root. Before the hold distance the end fade is exactly 1, so that vertex skips the second smoothstep. The feather still uses the square root and the same cubic curve. The edge is not a squared-distance approximation.

Then scale the vertex color:

```
rgb *= 1 - 0.65 * dark
```

At full strength the color is 35% of what it was. `dark == 0` leaves the color alone.

The limbs shade the body, including each other. An arm column darkens the chest, the other arm, and the face. A vertex whose first bone is the arm skips only the arm column, and the chest column still darkens it. The head column starts at the neck and skips vertices whose first bone is the head. Another limb still darkens the face. A blended vertex skips only bone 0's column.

## Cost

`sh4dow_prepare` sorts the columns by where they start along the light and builds the fast path tables (one 32 byte row per column). Two per-vertex loops exist.

**Simple loop** (`sh4dow_strength`, `sh4dow_shade`). Per vertex:

1. One dot product puts the vertex on the light axis. A vertex before the first column's start, or past the last column's end, is in no column. It stops there.
2. Otherwise two more dot products (one SH4ZAM `dot2`) put it across the light.
3. The columns run in order. The first one that starts at or past the vertex ends the search, because every later one starts further along. So a vertex only visits the columns above it.
4. Most of those reject on the length or on the squared radius. A survivor takes the square root only in the feather ring, and the end smoothstep only past the hold. The fade widths are reciprocals computed once per column, not once per vertex.

**Ball lists** (`sh4dow_ball_columns`, `sh4dow_capsule_columns`, `sh4dow_strength_list`). Skinned vertices come in groups that share a bone, and a game usually knows a sphere that holds every vertex of a bone (its posed node sphere). Once per bone per frame, `sh4dow_ball_columns` keeps only the columns that ball can touch: the columns whose disc the ball reaches, within its span along the light, less the bone's own column. A column whose full-strength span (past the fade-in, before the end fade) holds the whole ball is flagged FULL: for those the disc alone decides, no fade math per vertex. A vertex blended between two bones lies between its two bone images, inside the hull of the two balls: `sh4dow_capsule_columns` lists for that hull. Per vertex:

1. `frame->rows` puts the vertex on the light axis and the two side axes, relative to the frame's origin. On the Dreamcast that is the 3x4 in XMTRX: three loads and one FTRV.
2. Each listed column costs one 4-wide dot (FIPR) and one compare: the row c = (-2 lu', -2 lw', 1, lu'^2 + lw'^2 - outer^2) against (vu', vw', vu'^2 + vw'^2, 1) is perp^2 - outer^2. At or above 0: outside, next. At or below inner^2 - outer^2: the solid core, strength 1, and a FULL entry ends the search.
3. The feather ring recovers perp^2 with one add and takes the square root (FSRRA) and the cubic. A non-FULL entry adds the start test, the fade-in and the end fade, as the simple loop.

The list drops only columns that cannot touch the ball, so the darkest column is the same one. The two loops measure the distance to the axis differently (two products, or one expanded dot product relative to the frame's origin), so their strengths agree to float rounding, not to the bit: over the 1,063,664 skinned vertices of the client's shipped models, the largest difference is 0.000063, and a packed colour moves by one step on about one vertex in 75,000. The SH-4 FIPR rounds its own way, within the same margin. The expanded square does lose precision for a column much thinner than its distance from the mean joint (about one colour step at 1:100, wrong near 1:3000): keep tiny limbs out of the list loop.

Measured by the client, Halo: Dreamcast Evolved, on the Dreamcast, with the simple loop over every column, unsorted: 14.70 ms for 84 columns over 5406 vertices of six characters, 544 SH-4 cycles a vertex. The sorted loop and the ball lists are not measured on hardware yet. A cycle model fitted to that one number puts them near half and a fifth of it; the model counts instructions and leaves out the cache misses on the vertex stream, which the list loop still pays, so expect the hardware figure above the model's.

Fourteen columns on one character is the original budget. The original also shades at most six characters a frame, nearest first, and fades a character's shade out with distance: full to 3 units from the camera, nothing at 5, and only five columns past 4. Those are frame budgets, not part of the shade math. The library leaves them to you: pass fewer limbs, or scale the strength yourself.

## Adjust it

All distances use the same units as your joint positions. Change one number and look at one character in a close shot before you change the next.

| Number | Ships as | What it does | Raise it | Lower it |
| --- | --- | --- | --- | --- |
| column count | 14 | how many limbs cast | more of the body casts, more CPU | cheaper, holes in the shade |
| `inner / radius` | 1.25 | width of the solid core | fatter shade | thinner shade |
| `outer / radius` | 1.35 | where the shade hits zero | wider, softer edge | harder edge. Keep it above `inner` |
| length | 1.8 | how far the column runs along the light | shade reaches farther down the body | shade stops close to the limb |
| hold | 0.8 | fraction of the length that stays at full strength | the end stays dark longer | the column fades sooner and looks softer |
| dark | 0.65 | `rgb *= 1 - dark * strength` | darker. 1.0 leaves 0% at full strength | lighter. 0 leaves the color untouched |
| collar | 0.8 | neck radii past the neck center where the head column starts | the head column starts lower and misses more of the jaw | it starts higher and can stain the chin |
| fade-in | 0.1 | radii along the light before the column is at full strength | softer start, less flicker | sharper start, a vertex can flicker as it crosses the plane |
| first-bone skip | on | a column skips vertices whose first bone is that column | turn it off and a column also darkens its own bone, so the face can sit in the head column | leave it on. Other columns still shade that limb |
| blend | max | overlapping columns | a multiply makes overlaps much darker | max keeps one darkness |

Map the head and the neck yourself if you want the chin rule. Any other limb can start at its joint (`from = 0`).

If your radii are in a different unit from the vertices, the columns are the wrong size. Scale the radii into vertex space before you multiply by 1.25 and 1.35.

If the shade falls toward the light instead of away from it, flip the direction.

If the whole character darkens, `outer` is far bigger than the body. If nothing darkens, the direction is flipped, the radii are tiny, or the vertex position and the joint position are in different spaces.

Run this after the vertex already has its normal lighting. The multiply dims that color. It does not replace it.

## API

```c
#include "sh4dow_dc.h"

void sh4dow_params_default(sh4dow_params_t *params);
int  sh4dow_prepare(sh4dow_frame_t *frame, const sh4dow_params_t *params,   /* params NULL: the shipped numbers */
                    const sh4dow_limb_t *limbs, unsigned limb_count, const float direction[3]);
void sh4dow_shade(const sh4dow_frame_t *frame, const float *xyz, size_t xyz_stride,
                  const uint8_t *bone0, size_t bone_stride, float *rgb, size_t rgb_stride, unsigned count);

/* inline, for your own vertex loop: the simple loop */
sh4dow_axes_t sh4dow_axes(const sh4dow_frame_t *frame);
float sh4dow_strength(const sh4dow_frame_t *frame, const sh4dow_axes_t *axes, float x, float y, float z, unsigned own);

/* the ball lists: once per bone (or bone pair) per frame, then the fast loop per vertex */
void     sh4dow_project(const sh4dow_frame_t *frame, float x, float y, float z, float out[3]);   /* or frame->rows through XMTRX */
unsigned sh4dow_ball_columns(const sh4dow_frame_t *frame, float ct, float cu, float cw, float r, unsigned own, uint8_t out[SH4DOW_COLUMN_MAX]);
unsigned sh4dow_capsule_columns(const sh4dow_frame_t *frame, const float a[3], float ra, const float b[3], float rb, unsigned own, uint8_t out[SH4DOW_COLUMN_MAX]);
float    sh4dow_strength_list(const sh4dow_frame_t *frame, float vt, float vu, float vw, const uint8_t *list, unsigned n);
float    sh4dow_strength_rel(const sh4dow_frame_t *frame, float vt, float vu, float vw, unsigned own);   /* every column, from the projection */
```

- `sh4dow_prepare` once per character per frame. It returns the number of columns stored (0: nothing to shade, skip the character).
- `sh4dow_shade` multiplies float `rgb` triples by `1 - dark * strength`. Use it when your lit colours are floats.
- `sh4dow_axes` plus `sh4dow_strength` when you pack colours yourself or tint the shadow. Call `sh4dow_axes` once before the loop, then `sh4dow_strength` per vertex. It returns 0..1 and is inline, so there is no call per vertex. `own` is the vertex's first bone, or `SH4DOW_BONE_NONE`.
- The ball lists when your vertices come grouped by bone and you know a sphere that holds every vertex of a bone (grow it by anything that moves vertices after skinning). `sh4dow_project` the sphere's centre, `sh4dow_ball_columns` once per bone per frame (the list is at most `frame->count` bytes), then per vertex `sh4dow_project` (or `frame->rows` in XMTRX) and `sh4dow_strength_list`. A vertex blended between two bones takes `sh4dow_capsule_columns` of its two spheres, or `sh4dow_strength_rel`. Pass the ball a radius that really holds the vertices: the list is exact for points inside the ball and says nothing about points outside.
- `sh4dow_frame_t` is about 3 KB (32 columns and their fast path rows). One per character you are drawing, or one you reuse.

## Build

Two files: `include/sh4dow_dc.h` and `src/sh4dow_dc.c`. Add the `.c` to your build and `include/` to your include path, or build the library:

```sh
make test                       # host: plain C path, runs test/shade_test and example/example
make dc SH4ZAM=/path/to/sh4zam  # Dreamcast: build/libsh4dow_dc.a (KallistiOS environment sourced)
```

The Dreamcast build needs SH4ZAM's headers (`-I<sh4zam>/include`) and these flags, the ones SH4ZAM's fast paths expect: `-ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno`. Link SH4ZAM's library as you already do. The library itself needs no KallistiOS header.

`SH4DOW_DC_NO_SH4ZAM` builds the same steps in plain C, for a host tool or a test. It is not the Dreamcast path.

## Example

`example/example.c`: a head, a neck and a chest, the light straight down, four vertices. `make test` runs it:

```
chin         rgb 1.000 1.000 1.000
upper chest  rgb 0.350 0.350 0.350
belly        rgb 0.350 0.350 0.350
hand         rgb 1.000 1.000 1.000
```

The chin stays lit (the head column starts at the neck). The chest and belly sit under the neck and head columns. The hand is out to the side.

## Tests

`test/shade_test.c` (in `make test`): one column's core, feather, fade-out, lit side and own-bone skip; a grid and 50 random 14-limb frames against the formula above (every column, no early outs); ball lists (60 frames x 40 balls x 25 points inside each, some frames 10 units from the origin) and capsule lists (40 x 40 x 25 blended points) against `sh4dow_strength`, with a shrunk ball and a shrunk capsule that must be caught; and a hand-made figure under a straight-down and a leaning light: the shade falls away from the light, the chin stays lit, a mirrored figure mirrors.

## License

The same text is in [LICENSE](LICENSE).

SH4DOW-DC
Copyright (c) 2026 Emerald May

Originally developed for Halo: Dreamcast Evolved
https://github.com/JiltedValkyrie/dc-halo

Permission is granted, free of charge, to use, modify, and incorporate SH4DOW-DC into personal and commercial software, including games, engines, and applications.

Attribution to the original author is required in an accessible credits, acknowledgments, or third-party notices section. Redistributions of the source must retain the original copyright and license notices.

The original implementation, or substantially similar derivatives, may not be sold as standalone shadow-rendering source code, libraries, plugins, or software packages.

Commercial distribution of larger products incorporating this implementation is expressly permitted.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

A credits line you can copy:

> Soft self-shadow: SH4DOW-DC by Emerald May (JiltedValkyrie), from Halo: Dreamcast Evolved.

> Dreamcast math: SH4ZAM by Falco Girgis.
