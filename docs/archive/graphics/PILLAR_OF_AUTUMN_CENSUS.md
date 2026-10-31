# The Pillar of Autumn's hull: census, what OpenCE draws, what the port draws, and what a better one would cost (2026-10-22, f2, no code yet)

User report: "Currently the Autumn looks like dogshit. I need to see windows and stuff when we are close in cutscenes and flyby. It might be missing a detail layer
too but I'm not sure. Compare to OpenCE / Halo CE", then "fading in a 512x512 of the Pillar of Autumn too when the camera is within 5 wu (it is huge) with mips",
"see if Xbox has obvious tags or data about windows, small details when close, etc, if we can 'fake' any of it if VRAM is too much", "it has to actually look good though".

This document is read-only evidence plus images for the user to judge. Nothing in the engine changed.

## 1. What the Autumn is in the port

* The exterior hull is **not an object**. It is the `a10_space` BSP (`assets_build/a10/bsp/a10_space.dcb`, DCBS v7): 55 materials, 279 chunks, **10,395 triangles, 15,863
  vertices**. It exists only in cutscenes: the x10 opening flyby and the x30 exterior shots (see `docs/archive/graphics/SPACE_RENDERING.md`; the x30 Covenant bolts hit this BSP's collision,
  `docs/archive/campaign/CAMPAIGN_PRESENTATION.md`). x20 is the bridge interior and does not show it. There is no gameplay map on `a10_space`.
* The Autumn's own exterior textures live in the a10 `bitmaps.pak`. `poa-a`, `poa-b`, `poa-c`, `poa-d`, `poa-marathon` and `poa-registry` are used by `a10_space` and **by no
  other BSP** (checked on all a10 BSPs: only `poa-tile` is also on a10b, c, d, e, g). Raising their resolution therefore touches no gameplay frame.
* Other passes on that BSP today: the **per pixel lightmap layer** (OBJECT DETAIL Fidelity and Xtreme only, `docs/archive/graphics/SPACE_RENDERING.md` "Autumn hull lighting"), the
  **self-illumination (glow) pass** `draw_self_illum` (18 rows in `a10_space.dyl`, every quality), the native PVR **bump layer** (only inside BUMP DISTANCE: 3 wu at
  Balanced) and the **reflection** pass (WALL + GLASS SHINE: matcap at BASIC / MEDIUM, real map at FULL).

## 2. The hull's shaders and bitmaps (census of `a10_space`, from the converted pak and the Xbox tags)

Authored sizes read from the Xbox `bitm` tags; "port" is what `assets_build/a10/bitmaps.pak` holds (VQ = vector quantised, mips = full chain).

| Shader (senv) | Base map: authored -> port | Verts of it | Glow (self-illumination `map`) | Bump (`bump map`) | Reflection cube | detail maps |
| --- | --- | ---: | --- | --- | --- | --- |
| `poa-a` | 512x512 DXT5 -> **128 VQ** 7.3 KB | 4,702 | `poa-a glow` 512 DXT1, primary on white | 512 p8 bump -> 64 raw | `cube map space` 64 | none |
| `poa-b` | 512x512 DXT5 -> **128 VQ** | 2,035 | `poa-b glow` 512 | 512 -> 64 | `cube map space` | none |
| `poa-tile` | 512x512 DXT5 -> **128 VQ** | 1,429 | none | 512 -> 64 | `cube map space` | none |
| `poa-d` | 512x512 DXT5 -> **128 VQ** | 1,214 | `poa-d glow` 512 (the engine nozzles) | 512 -> 64 | `cube map space` | none |
| `poa-c` | 512x512 DXT5 -> **128 VQ** | 967 | `poa-c glow` 512 (the window dashes) | 512 -> 64 | `cube map space` | none |
| `panel generic` | 512x512 DXT3 -> 256 VQ (HIRES list) | 1,172 | none | 512 -> 64 | `cube map pillar controls` | none |
| `panel scuff`, `tech rack plate` | 256x256 -> 256 VQ | 1,363 / 689 | none | 256 -> 64 | `pillar controls` | none |
| `panel strip` | 1024x256 -> 1024x128 VQ, no mips | 673 | none | 1024x256 -> 64 | `pillar controls` | none |
| `poa-marathon`, `poa-registry`, `detail strips`, `steel`, `tech rack mount`, `monitors` | 128 to 1024 -> 128 VQ | small | `monitors glow`, `tech rack mount glow` | 64 | `pillar controls` | none |
| `light`, `light fixture vol` | 16 to 32 | 150 | self-lit | none | none | none |
| `cryo glass` x11, `monitor glass` x2 | 256 -> 128 VQ | 210 | none | none | `cube map glass` | n/a (sotr glass) |

**The hull's main maps are baked at 128 px from 512 px sources: a sixteenth of the texels.** The converter's default limit (`convert_bitmaps.py LIMIT["default"] = 128`) is
the cause, not the 256 px cap of `texcap.h` (that cap never comes into play: the files are already smaller). Only `panel generic`, `panel scuff`, `tech rack plate` and
`panel strip` are on the HIRES list (256 px / 1024x128).

## 3. Is a detail layer missing? (OpenCE data)

**No hull shader has a detail map.** In all 19 senv shaders of the hull's materials (and the three transparent ones have none by type) `primary detail map`, `secondary detail map` and `micro detail map` are null
(dump: tag fields of `scenery\vehicles\poa\shaders\poa-*` and `levels\a10\shaders\*`). So there is no OpenCE detail layer the port forgot for the Autumn: the layer in
the converted file's "detail 0" slot is the **bump map** (flag 0x800000) and "detail 1" is the port's own **lightmap layer** (flag 0x400000). The "detail" the
user expects up close is simply the **base map's own resolution**, which the 128 px bake throws away.

What OpenCE draws per senv hull shader (`source/rasterizer/xbox/rasterizer_xbox_environment.c`) and what the port does:

| OpenCE pass (file:line) | The data on the Autumn | Port today | Dropped / reduced |
| --- | --- | --- | --- |
| diffuse texture x lightmap (`_rasterizer_environment_diffuse_texture_draw` :1469-1755; lightmap per pixel `_rasterizer_environment_lightmap_draw` :510-1033) | base map 512 (DXT5 / DXT3), lightmap pages | base 128 (or 256) VQ x the baked per vertex colour; the per pixel lightmap layer at Fidelity+ (7 pages x 256 px, VQ) | **base 4x narrower** (16x fewer texels); lightmap page 2 is 512 on Xbox, 256 here |
| self-illumination (inside the lightmap draw, :725-900): RED x primary colour + GREEN x secondary + BLUE plasma, a per pixel map | `poa-a/b/c/d glow` 512: RED only, primary white; they hold the **window dashes**, the engine nozzle discs and the red marker lights | `draw_self_illum` (`level.c`): the **RED** channel as a **128 px** mask, one additive pass, tinted by the primary colour, **SI_VERTEX_BUDGET 1,500 vertices a frame, nearest chunks first** | mask 4x narrower (a 6x2 texel dash is gone at 128); secondary and plasma channels (none used here); the budget: the glow materials have 8,918 hull vertices, so at most ~17% can glow in one frame. Host mock of a close poa-b view: **28 of 100** glow chunks drawn |
| specular light / specular lightmap (:1756-2330), `perpendicular / parallel colour` 0.75 / 0.5, brightness | every hull senv | **not drawn** (no pass in `level.c`) | the specular sheen |
| bumped cube map reflection (`_rasterizer_environment_reflection_draw` :2760-3059), `cube map space` 64, perpendicular brightness 1.0, parallel 0.75 | every hull senv | matcap (BASIC / MEDIUM) or the real reflection pass from the stored normal (FULL), per WALL + GLASS SHINE | the bump map's per pixel normal (the PVR native bump layer only runs inside BUMP DISTANCE, 3 wu at Balanced, so never at flyby range) |
| detail maps (primary, secondary, micro: :1447-1462 in the port's comments) | **none** | n/a | nothing |
| glass (`sotr` cryo glass, monitor glass: transparent geometry :3075-3233) | 13 glass quads | glass pass, 128 px | resolution only |

## 4. The windows

Two things draw the Autumn's windows, and both are lost:

1. the **dark dashes in the base map** (poa-a's rows at the lower middle, poa-c's rows), 4 to 8 texels wide, 2 high at 512: at 128 px they are 1 to 2 texels and smear;
2. the **lit dashes**: the RED channel of the `glow` maps: the same dashes at 512 on black. The port rebuilds it as a 128 px grey mask and draws it for at most 1,500
   vertices a frame.

Images (all in `docs/images/autumn/`):

* `tex_poa-c.png`: the authored 512 map and the port's 128 bake of the same area (the pair of window dashes at the right).
* `tex_poa-a.png`: poa-a's window rows.
* `mask_poa-c.png`, `mask_poa-a.png`: the authored glow RED at 512 against the port's 128 px mask.

![poa-c window dashes: authored 512 against the port's 128 bake](../../images/autumn/tex_poa-c.png)

![poa-a window rows](../../images/autumn/tex_poa-a.png)

![poa-c glow mask: authored 512 against the port's 128 px mask](../../images/autumn/mask_poa-c.png)

![poa-a glow mask](../../images/autumn/mask_poa-a.png)

## 5. The comparison (host mock, for you to judge)

`hull_poa-c_near3.png`, `hull_poa-c_near5.png`, `hull_poa-b_near3.png`, `hull_poa-b_near5.png`: the real `a10_space` geometry and baked per vertex lighting, a camera 3 wu
and 5 wu off the hull surface (the 5 wu is the distance you named), 70 degrees, 640x480, textured three ways and with the glow pass:

1. **CURRENT**: the textures read back from the built `bitmaps.pak` (128 px VQ, the 128 px derived glow mask) with the 1,500 vertex glow budget;
2. 128 px with a **luma-only VQ** (the bake described in section 6);
3. **256 px** luma-only VQ and a 256 px window mask;
4. **512 px** luma-only VQ and a 512 px window mask;
5. 512 px with the converter's **plain VQ** (what `encode_hero512` would produce unchanged);
6. the **authored Xbox bitmaps**, no compression (the target).

![poa-c, 3 wu from the hull: current, luma VQ at 128 / 256 / 512, plain VQ 512, authored](../../images/autumn/hull_poa-c_near3.png)

![poa-c, 5 wu](../../images/autumn/hull_poa-c_near5.png)

![poa-b, 3 wu (the glow budget drops most of its chunks today)](../../images/autumn/hull_poa-b_near3.png)

![poa-b, 5 wu](../../images/autumn/hull_poa-b_near5.png)

What this mock is and is not: a Python software rasteriser over the engine's own vertex data (positions, uv, the baked vertex colour), perspective correct,
bilinear, a mip level picked per triangle from its texel density. It has **no** lightmap layer, reflection, bump, fog or shield, so the hull is as dark as the per vertex
lighting makes it; the glow is added at 0.58 (the screen glow constant, a guess for the white primary colour). It is a review aid, not the Dreamcast renderer; the final
judgement is a boot.

What it shows:

* The current hull is a green and brown **camouflage blur**: the VQ at 128 px spends its 256 codes on chroma noise on a nearly grey texture. Seams, panel lines, bolts and
  windows are gone.
* **A plain 512 VQ keeps the camouflage speckle** (the same chroma noise at a finer grain) but shows the seams and the windows.
* **A luma-only VQ is the big win**: the hull maps are near neutral (desaturated olive grey), so the 256 codes should describe structure, not colour. The map's own
  mean colour multiplies a luma-only VQ. At 512 it is almost indistinguishable from the authored bitmaps; at 256 it is softer but the seams, the housings and every window
  survive; at 128 it is a clean blur.
* The windows come back with the 256 px mask already (the dashes are 3x1 texels there) and are crisp at 512.

## 6. The options and what they cost

Sizes of one VQ map with its full mip chain (2,048 B codebook + indices; the figures `docs/archive/reference/ASSETS.md` uses): **128 px 7.3 KB (7,510 B), 256 px 23.3 KB (23,894 B), 512 px
87.3 KB (89,430 B)**. The Dreamcast pool is about 1.8 MB at 640x480 (HUD reserve, BSP maps, lightmap pages, sky and planets share it; the cutscene's real free number is
unknown here, read it at the boot from VERBOSE TEX `free`).

Hull set: base maps poa-a, poa-b, poa-c, poa-d, poa-tile (5) and window masks poa-a, poa-b, poa-c, poa-d (4), plus poa-marathon / poa-registry (minor).

| Option | Look (images above) | VRAM | Machinery | Risk |
| --- | --- | --- | --- | --- |
| **0. today** | camouflage blur, windows missing | base 5 x 7.3 + masks 4 x 7.3 = **~66 KB** | none | none |
| **A. luma-VQ re-bake at 256, always resident** (no distance logic: `a10_space` is a cutscene-only BSP; poa-tile also used by a10b-g stays as is or gets the same bake) + 256 px window masks | seams, housings, windows visible; soft up close | 5 x 23.3 + 4 x 23.3 = **~210 KB** (+144 KB) | converter only (a new encoder mode), no runtime code | the Performance preset's 128 px landscape cap still applies there (VRAM / fill rule) |
| **B. luma-VQ 512 near, 256 far** (the "fade in within 5 wu" you asked for): a second pak entry per map, resident only while the surface is within 5 wu, swapped at a mip-aligned distance (see below) | the authored look | A's 210 KB always + **87.3 KB per 512 map and 87.3 KB per 512 mask while near**; worst case all nine near +786 KB, a typical flyby 1 to 3 materials +175 to +525 KB | the hero512 residency (once a frame, hysteresis, RAM copy or a disc read) extended to BSP materials, with an eviction order (farthest first) when the pool is short | the RAM copy: 87 KB per map, so only the nearest two or three may be held |
| **C. emissive windows only** (glow masks at 256, budget raised for `a10_space` cutscenes, base left at 128) | lit windows only | masks 4 x 23.3 = ~93 KB | `SI_VERTEX_BUDGET` for a10_space cutscenes (1,500 -> about 9,000 vertices, one additive redraw of the glow materials), converter change | the redraw cost: the TR list gets up to ~9,000 more vertices in the opening shots; the camouflage stays |
| **D. detail map substitute** (a tiny tiled map over the hull) | not applicable: the Xbox shaders have **no detail map** to take the numbers from, and the hull's detail is large scale panel structure, not a repeated grain | n/a | n/a | would be an invention, not OpenCE data |

**Ranking (my recommendation, to be judged on the images): A first (cheap, permanent, converter only, fixes the camouflage and brings the windows back), B on top of it
as the near-field upgrade, C only if the budget is the whole problem.** Hybrid = A + a raised glow budget (C's runtime half) + B for the two or three nearest materials.

"Fading in": a real alpha cross-fade of two textures on the PVR is a second textured pass over the chunk (the same vertices again in the TR list, like the detail layers),
roughly doubling the cost of every hull chunk near the camera for the length of the fade. Not cheap. The alternative costs nothing: the 512 chain contains the 256 chain,
and the PVR picks the mip level per polygon from its on-screen size; at the distance where the polygon's texel density first needs the 512 level, the swap is invisible
(the lower levels of both entries come from the same source, so they match). So the swap happens at that mip-aligned distance and there is no pop. This is a HYPOTHESIS to
confirm on the boot (z-fight shimmer is not a risk: it is one texture per material, swapped whole).

What is dropped to make room when the pool is short (the existing mechanisms): `fit_shrink_one` / `fit_room` shrink the largest landscape or model base map a mip level
at a time, but only during a load and never for a sky, rectangle or HUD map; a cutscene BSP loads lazily without it. For the near-field 512 maps the rule would be the
hero512 rule: the upgrade happens only if the pool keeps a reserve (32 KB in a baked cutscene) after it, the farthest 512 map is let go first, and a failed upload leaves
the 256 map. Nothing already resident is shrunk or dropped at runtime.

## 7. Other facts the user asked for ("can we fake it")

* No Xbox tag holds a procedural description of the windows: they are pixels in the glow bitmaps. There is no window lattice formula, no secondary detail scale and no
  vertex-colour window in the BSP. The data that can drive the substitutes: the glow maps' RED channel (window mask), the base maps themselves (panel structure), the 64
  px native bump maps (only useful inside BUMP DISTANCE), and the primary colour constants (white for all four glow shaders).
* Lightmap-only windows: not checked here. The 7 lightmap pages (`levels\a10\a10_space`) are 256 px VQ in the port; if the user sees a window glow baked in the lightmap
  rather than in the glow maps, that is the lightmap's resolution (page 2: 512 on Xbox).
* The engine nozzles (poa-d) are the large white discs of the base map; the glow map holds them as RED discs, so the nozzle glow also comes back with the mask.

## 8. What I need decided before code

1. Option A (luma VQ re-bake) as the base, yes or no. It is the cheapest and the largest improvement in the images.
2. B (512 within 5 wu): the Performance preset rule (the Chief and Cortana stay low there; same for the Autumn?) and whether RAM copies of up to three 87 KB maps are
   acceptable, or the 512 map comes straight from the disc once per scene (a short hitch at the first close approach).
3. C: raise `SI_VERTEX_BUDGET` for `a10_space` cutscenes (and to what: the cost is TR-list vertices).
4. Boot to read: VERBOSE TEX `free` in the x10 opening, the VTX peak, and frame ms in the Autumn flyby.
