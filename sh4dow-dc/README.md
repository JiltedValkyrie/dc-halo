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
- [License](#license)
- [Package](#package)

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

- [SH4ZAM](https://github.com/gyrovorbis/sh4zam). `sh4dow_dc.c` includes `<sh4zam/shz_sh4zam.h>`. The Dreamcast build does not compile without it.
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

Each vertex is three dot products (one SH4ZAM `dot3`), then one subtract per column. Most columns reject on that subtract or on the squared radius. A survivor takes the square root only in the feather ring, and the end smoothstep only past the hold. The fade widths are reciprocals computed once per column, not once per vertex. On the Dreamcast those operations are SH4ZAM calls. See Credits.

Fourteen columns on one character is the original budget. The original also shades at most six characters a frame, nearest first. That six is a frame budget, not part of the shade math. Raise it, lower it, or drop it.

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

## License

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

## Package

`include/sh4dow_dc.h` and `src/sh4dow_dc.c` are the copy you can take to another game. `AGENTS.md` is how to call it. The Halo game still runs its own copy in `src/level.c`. Link [SH4ZAM](https://github.com/gyrovorbis/sh4zam). Its inline SH-4 asm is the dots, the cross, the square root, and the smoothstep, so this folder has no separate `.s` file. `SH4DOW_DC_NO_SH4ZAM` is only for a plain C tool. A game links SH4ZAM.
