# Chief armour and Spark: how Xbox shades them (parity side, written WITHOUT reading the graphics write-up)

Written for: dc-halo-lead and her (the pick), dc-halo-graphics (to argue budgets against). Analysis only, nothing implemented. Tracker: docs/plans/FEATURE_GAPS.md F60 (rows 1-4, 15). Independence: this was written before opening docs/archive/graphics/CHIEF_ARMOUR_GRAPHICS.md, per the lead's protocol; the argument starts after both are frozen.

## 1. What OpenCE does (the model shader path)

Source: the OpenCE checkout (OPENCE_SOURCE), `rasterizer/xbox/rasterizer_xbox_models.c` (the soso path: `rasterizer_model_draw_environment_shader` drawing a shader_model) and the shader tags of c40 read with tools/assets/halotags.py.

| step | what OpenCE does | where |
| --- | --- | --- |
| textures | stage 0 base map, 1 detail map, 2 multipurpose map, 3 reflection CUBE map; all linear, wrap (cube clamp) | rasterizer_xbox_models.c:1850-1930 |
| multipurpose channels | combiner 0 dot products pick channel R (-> R1, the reflection mask) and G (-> R0, the self illumination mask); alpha / the change colour mask feed combiner 2 (the HEK name for the change colour mask is the blue channel; the c40 bitmap has alpha 255 everywhere and blue = the plate mask, so blue it is in practice) | :912-960 |
| diffuse | `V0 = vertex light + self illumination mask x self illumination colour`, then x change colour (lerp 1 -> change colour by the mask); base map x V0 | :929-985, :1000-1010 |
| reflection | the cube colour (T3) x V1 (the vertex shader's perpendicular / parallel mix: `specular_constants[0] = perp - parallel`, `[1] = parallel`) x (reflection mask R x V1 alpha); added to the lit diffuse | :2082-2112, combiner 4 / 7 |
| reflection amount | `reflection_fraction` (distance falloff; the armour's falloff / cutoff are 0, so 1) x perpendicular / parallel brightness (armour: 1.0 and 1.0, tints white) x the LIGHTING reflection tint (alpha, rgb: sampled from the lightmap under the object, default (0.5, 1, 1, 1)) | :2082-2100 |
| the cutscene op | hs `rasterizer_model_ambient_reflection_tint a r g b`: while any component is above 0, EVERY model shader gets `specular_constants[0] = 0`, `[1] = (a, r, g, b)`: no perpendicular / parallel mix, no reflection_fraction, no lighting tint: the reflection is the flat constant (c40 sets 1,1,1,1 at tick 0 and 0 at 6847) | :2155-2175 |
| detail | `detail function double biased multiply`, `detail mask = reflection mask`, scale 10 (tiles), flag "detail after reflection": the combiner computes (base x lit + reflection) FIRST and then 2 x detail x that, the detail masked by the reflection mask | :729-895 (set_environment_shader_pixel_shader) |
| no bump | models have no bump map in this path: the cube lookup uses the interpolated vertex normal's reflection vector, per pixel from the vertex values | vertex shader permutation reflection |

## 2. The data (c40 tags and bitmaps)

- `characters\cyborg\shaders\armor` (soso): perpendicular 1.0 / white, parallel 1.0 / white, cube `cyborg reflection armor` (64 x 64, soft greenish blur with a few white blobs: a low frequency sheen, not a mirror), detail `detail corroded metal light` 128 x 128 (x10), detail mask reflection mask, material metal thin.
- The base map `cyborg` (512 x 512) is the armour in SILVER-WHITE and black; the olive colour is the change colour: the biped's change colour 2 has one permutation (0.341, 0.404, 0.145) (weight 1): armour = base x lit x (0.34, 0.40, 0.15). That is the "forest green".
- The multipurpose map (c40 copy): R = reflection mask, graded, mean 0.17 (plates bright, undersuit black = non-reflective: her "black spots"); G = self illumination, mean 0.003 (the visor strip and a few lights); B = plate / change colour mask (mean 0.34); A = 1.
- Visor (`characters\cyborg\shaders\visor`, soso glass): cube `cubemap mirror surface`, parallel tint (0.45, 0.44, 0.56).
- Spark (`characters\monitor\shaders\monitor`): base + multipurpose + detail, perpendicular 1.0 white, parallel 1.0 tint (0, 0.73, 0.94), cube `cube map monitor`; self illumination animated (cosine 2 s, 0.95 .. cyan).

## 3. What the two shots measure (indicative: crops of captures, different poses and lights)

| | Xbox (36.png) | ours (37.png) |
| --- | --- | --- |
| armour mean colour | rgb 0.31 / 0.35 / 0.30, hue 107, saturation 0.15, value 0.35 | rgb 0.27 / 0.35 / 0.27, hue 119, saturation 0.24, value 0.35 |
| bright pixels (lum > 0.7) | 1.2 % | 0.1 % |
| luminance std | 0.174 | 0.146 |
| Spark body (eye excluded) mean | rgb 0.12 / 0.15 / 0.28, lum 0.18 (p90 0.28) | rgb 0.17 / 0.33 / 0.35, lum 0.28 (p90 0.46) |

Reading: equal overall brightness, but ours is more saturated and greener, with a tenth of the highlight pixels; Xbox has twelve times the glints. Ours Spark is 1.5 to 1.65 times brighter and more cyan-green than Xbox's dark blue-grey steel. (The green in ours is in part the vortex light and the lightmap: a vortex-free tick would settle that.)

## 4. Findings (confirmed from source vs hypotheses)

CONFIRMED (read in the source / data):
1. In the c40 opening the reflection is the flat constant 1.0 because the scene sets the ambient reflection tint to (1,1,1,1) (cutscene table c40_insertion, tick 0). In gameplay the lighting tint is typically 0.5 alpha: the cutscene reflection is DOUBLE the gameplay's, view independent in amount. That is why the cutscene Chief reads as chrome. graphics' F56 (env_light_update takes cinematic_frame()->model_tint) matches this read: confirmed. Remaining difference: OpenCE also zeroes the perpendicular - parallel difference, so Spark's white-to-cyan rim goes flat white in the op: Spark must NOT show a cyan rim in the opening, which the Xbox shot agrees with (dark body, no rim except from the vortex).
2. The sheen is the cube's low frequency content times the plate mask: sparse, soft, view dependent through the reflection vector (the glint moves as he turns), not a uniform sheen.
3. Reflection is masked: black parts do not reflect; self illumination is a separate tiny mask.
4. Detail after reflection: the corroded grain darkens glints too (pitted plates).
5. Armour colour is base (silver) x change colour (0.341, 0.404, 0.145) x light, not a baked green.

HYPOTHESIS (not checked): our armour tint copy bakes a different colour or adds the lightmap green (the measured hue 119 vs 107); our shine is a matcap sphere chrome (the "glassy" read): the matcap is one tinted chrome picture, no mask, no cube content. Whether the cutscene Chief draws the detail at all in the baked scene.

## 5. Recommendation (Xbox fidelity side; Dreamcast budget is graphics' to refuse with numbers)

Keep from OpenCE: (a) diffuse = silver base x change colour (0.341, 0.404, 0.145) x lighting; no hand picked green; (b) reflection = cube x reflection mask R x reflection tint (the op value in cutscenes, the lightmap tint in gameplay), additive on the plates only; (c) detail grain masked by the same mask, after the reflection; (d) self illumination from G.
Drop: the glassy matcap sphere on the armour (uniform, unmasked, wrong frequency).

Dreamcast form (smallest adaptation, to cost with graphics):
- Option P (per vertex cube, mask texture, second additive pass): pass 1 the diffuse atlas as now (retargeted to the exact colour); pass 2 additive over the plates: texture = the mask R baked into an alpha / luminance atlas in the same uv layout, vertex colour = the cube map sampled at each vertex's reflection vector (CPU, 64 x 64 cube, a few table reads per vertex) x the reflection tint. Cost: one extra pass over the armour parts, the vertex cube lookup per vertex (about 4 flops + 1 texture read), 8 KB for the mask atlas at 128 px (VQ ~7 KB): the Xbox's own product, sampled at vertex rate instead of pixel rate (the cube is a 64 px blur: vertex rate is enough on 3k-vertex armour).
- Option B (baked sheen): bake the mask x cube sheen from a fixed light direction into the diffuse atlas (the existing tint copies already exist): zero runtime cost, but the glints do not move with the camera: the "fixed sparse sheen" look. Cheaper, loses the thing the Xbox does (the glint moves).
- Spark: dark base, the same product with the monitor cube and the op's flat white: its brightness must come down to the Xbox's lum 0.18; the cube 128 base size is not the lever (do not raise F59); first check the monitor cube's own luminance and the strength our env pass applies (ours measures 1.6 x).

My pick: P for the cutscene Chief (cutscene pool has the headroom, the glint moves as in the Xbox opening), B for gameplay hands / third person where the pass budget is tight, if graphics shows the numbers; and in both: the diffuse retarget and the detail after reflection. Open questions for graphics: vertices of the Chief's armour parts at each OBJECT DETAIL tier, the current cost of the armour shine pass, whether the cube map is still available at bake time (it is in c40 bitmaps).

## 6. Unverified

Nothing booted. The shot statistics are indicative (different camera, pose, vortex light, video compression). The cutscene vs gameplay doubling (finding 1) assumes the lightmap tint alpha is about 0.5 under the Chief in gameplay (the OpenCE default; the port's `objlight_reflection_tint` samples the real value).
