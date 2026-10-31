# Lightmap redo: joint plan (graphics = Dreamcast budgets, parity = OpenCE / Xbox fidelity)

Written for: dc-halo-lead, her (she asked for the world lightmaps to be redone on every map: "ultra low res from the halo-64 reference"), dc-halo-parity.
Status: PLAN 2026-10-30. No code, no bake. NO bake before the lead's go. Sections marked PARITY are parity's brief and are filled in by dc-halo-parity; sections marked GRAPHICS are
filled in. Disagreements are stated with numbers in section 6. Companion: [LIGHTING_PROVENANCE.md](LIGHTING_PROVENANCE.md) (which lighting input is OpenCE's, halo-64's technique, or a port invention).

## 1. What is low resolution today (GRAPHICS, measured from the tags and the built BSPs)

The lightmap DATA is OpenCE's own (the retail `lightmaps bitmap` pages of each structure BSP). The RESOLUTION is lost in the form: `convert_bsp.py` samples the page once per VERTEX
(halo-64's per-vertex technique), multiplies by LM_GAIN 1.6 (a port constant, clipped at 1) and the PVR interpolates colour across each triangle; only `LightSplitter` (depth 2, about
+15 % triangles) adds vertices where the lightmap changes fast. Per map (tags: retail lightmap texels summed over the map's BSPs, at 16 bpp; built `bsp/*.dcb`: vertex counts):

| map | BSPs | retail lightmap texels, all BSPs (MB at 16 bpp) | largest BSP (MB) | port vertices, all BSPs | texels per vertex (min..max over BSPs) |
|---|---|---|---|---|---|
| a10 | 9 | 10.6 | a10g 1.5 | 695,095 | 6..41 |
| a30 | 2 | 4.0 | a30_a 2.4 | 91,251 | 18..27 |
| a50 | 4 | 6.2 | a50_hangar 2.0 | 294,359 | 10..13 |
| b30 | 2 | 3.6 | b30a 1.9 | 97,427 | 19..20 |
| b40 | 13 | 14.7 | b40_c 3.1 | 379,658 | 17..50 |
| c10 | 6 | 15.2 | c10_interiora 4.1 | 333,449 | 15..56 |
| c20 | 4 | 19.4 | c20_3 5.4 | 369,963 | 27..28 |
| c40 | 13 | 13.9 | c40_c 3.3 | 516,553 | 11..39 |
| d20 | 5 | 7.2 | d20_hangar 2.2 | 357,751 | 9..12 |
| d40 | 10 | 14.0 | d40h 3.4 | 652,751 | 7..20 |

Reading: this column is PAGE texels over PORT vertices, an UPPER bound (pages include padding and unused area; the port's vertices include the +15 % of the lightmap split). Parity's USED-texel measurement (section 6 D1) is the one to trust for "is the redo worth it": it is 0.6 to 0.8 in the a10 interiors and 4 to 15 outdoors. Pages go up
to 1024 x 1024 (c10, b40_c); typical pages are 128 / 256. Not measured: how many of those texels fall on surfaces the player sees, and the shadow-edge error of the vertex bake per
room (needs a render, parity's sheet renders).

## 2. OpenCE brief (PARITY)

Measured 2026-10-30 from the retail tags (scenario `structure bsps`, each BSP's `lightmaps bitmap`, the lightmap uv of every rendered vertex; numpy, no bake).

**2.1 What the retail lightmaps are.** Every page of the four maps measured (a10, a30, b30, c10: 19 BSPs, 18 to 56 pages each) is **r5g6b5, 16 bpp, uncompressed** (not DXT, not 8888): graphics' 16 bpp count is the real format. OpenCE's own lightmaps are LOW resolution: measured as lightmap texels actually covered by lit surfaces divided by the lit world area (wu = Halo world unit, 3.05 m):

| BSP | used texels per wu (linear) | metres per texel | retail vertices per wu (linear) | USED texels per vertex |
|---|---:|---:|---:|---:|
| a10a / b / c / d / e / f / g (ship interior) | 3.1 .. 5.6 | 0.55 .. 1.0 | 3.6 .. 6.8 | 0.6 .. 0.8 |
| a10 x10hangar | 1.84 | 1.7 | 0.88 | 4.4 |
| a10_space | 1.00 | 3.0 | 0.24 | 17.9 |
| a30_a / a30_b (outdoor) | 1.27 / 1.25 | 2.4 | 0.46 / 0.52 | 7.7 / 5.8 |
| b30a (outdoor island) / b30b (interior) | 0.24 / 2.65 | 12.7 / 1.2 | 0.11 / 1.30 | 4.8 / 4.2 |
| c10 exteriora / exteriorb | 2.50 / 1.83 | 1.2 / 1.7 | 0.65 / 0.65 | 14.8 / 8.0 |
| c10 interiora .. d | 3.7 .. 4.6 | 0.65 .. 0.8 | 1.8 .. 2.7 | 3.0 .. 4.2 |

Reading: (a) the Xbox itself has 0.5 to 3 m per lightmap texel (12.7 m on the b30 island). Higher resolution than the retail pages does not exist in OpenCE: a redo can only recover the pages we sample down, never go beyond them (AGENTS.md: inventing detail is a departure). (b) Indoors (a10 ship) the retail MESH is already denser than its lightmap (0.6 to 0.8 used texels per vertex): the vertex bake there samples the lightmap at or above its own resolution, so the a10 "low res" look is NOT lost texels; it is the form (2.2). (c) Outdoors and in big rooms the vertex bake loses a lot: 5 to 15 used texels per vertex (a30, b30, c10 exteriors, x10hangar, a10_space): that is where shadows and pools of light vanish.

**2.2 How the Xbox applies it (OpenCE `rasterizer/xbox/rasterizer_xbox_environment.c`).** The environment pass binds the lightmap page as a TEXTURE (bilinear, per pixel) in `_rasterizer_environment_lightmap_draw`; with the debug option `lightmap_incident_radiosity_enabled` on (its retail default value not verified here) the combiner takes the bump map's normal against the vertex's incident radiosity direction (combiner input word 0x484B0A01: two expand-normal inputs, the bump texel and the radiosity vector, and the lightmap texel), so walls are SHADED by their bump detail under a directional lightmap; the base / detail maps multiply in after. So three things differ from ours on every surface: per-pixel bilinear vs per-triangle Gouraud (a texel grid vs triangle-shaped gradients), directional bump shading vs none, and the multiplier. The multiplier itself (is it x1, x2 or another scale) sits in the packed NV2A combiner and final-combiner words, which I have NOT decoded reliably: LM_GAIN 1.6 cannot be confirmed or refuted from source; it must be calibrated from matched renders (2.3). No gamma stage on either side (both write the 8 bit product).

**2.3 Comparison method (no lossless Xbox stills exist; her ruling: she approves side-by-side sheets).** (1) A software "Xbox reference" render of a room: base x detail x the bilinear retail page (per pixel) x the LM multiplier, from the same camera as (2) a DC mimic: base x the port's vertex colours (Gouraud) as baked today and as each option would bake. (3) Error per room: CIE76 delta E between (1) and (2) per pixel over world surfaces only (sky, objects, HUD masked out): mean and 95th percentile; plus a SHADOW-EDGE measure: the ratio of the summed gradient magnitude (2) / (1) inside the room (1.0 = as sharp as the Xbox). (4) Her real Xbox video frames of the same rooms are used only to fix the multiplier (LM_GAIN) by eye and by the mean brightness of matched walls, never for per-pixel numbers. Three rooms, one per regime: a10 cryo bay (interior, mesh denser than the lightmap), a30_a beach / first cliff (outdoor, 7.7 texels per vertex), c10_exteriora (outdoor, 14.8 texels per vertex). I run the measure on graphics' renders; she picks by eye.

## 3. Options, with Dreamcast cost (GRAPHICS)

PVR facts used: one texture per pass (a lightmap multiplied over a base map is a second pass over the surface); the game is CPU bound (transform cost 2.0 to 3.2 us per vertex), the PVR measured
6 to 14 % busy; VQ textures are about 1/8 of 16 bpp plus a 2 KB codebook (mips +33 %); T&R (a50) sits at 92 % VRAM in the worst room, so any growth of the texture pool is a stress test there.

| option | what it is | texture VRAM | CPU / fill | disc | verdict |
|---|---|---|---|---|---|
| A. better sampling at the same vertices | area-average the page over the vertex's surface patch (not a point sample), keep texel detail through un-clipped gain, drop the clip at 1 by baking the gain into the base map where a surface is a single material | 0 | 0 | 0 | do first; build-only, host-checkable by a sheet render |
| B. adaptive split on lightmap gradient | raise `LightSplitter` depth only where the gradient is high, budgeted per BSP (today depth 2 = about +15 % triangles) | 0 | + triangles and vertices of the world: CPU bound, so every +10 % is about +10 % of the world vertex cost; measure per BSP (`--split-depth` run into a scratch folder) before choosing | + bsp MB | do second, with a per-BSP cap from the profile ladder |
| C. per pixel lightmap layer on every opaque material (the existing `LIGHTMAP_LAYER`, today a10_space only) | the page as a detail layer, second pass over the surface | VQ at page size: about 0.05 to 0.7 MB per BSP (1.4 .. 5.4 MB at 16 bpp divided by 8, +mips) | a SECOND pass over every visible opaque world chunk: doubles transformed world vertices (CPU bound) | + page MB (VQ) | NOT for gameplay; fine in baked cutscenes (pools empty, CPU free: the same argument as the Chief mask pass) |
| D. unique baked surface textures (base x lightmap per surface) | Quake-style light baking | far beyond the pool (tiling lost) | 0 | huge | rejected |
| E. half resolution pages, VQ, only for hero rooms | C limited to named rooms (bridge, cryo, hangar) | 0.1 to 0.4 MB per room | second pass over that room only | small | optional after C in cutscenes |
| F. bump / incident radiosity shading (parity, D4) | the PVR's hardware bump format with a per-vertex radiosity direction (LIGHTING_PROVENANCE.md option C) | to be costed after A to C | to be costed | to be costed | later; not costed here |

## 4. Proposed order (GRAPHICS, parity to confirm)

0. Measure (no bake): per BSP the vertex-bake error against the page (RMS of the interpolated colour vs the page at the same uv, by a numpy oracle), and the triangle cost of
   `--split-depth` 2 / 3 / 4 per BSP, into a scratch folder; parity's sheet renders of three rooms as the visible reference.
1. A (sampling) then B (gradient split with caps), one `convert_bsp.py` re-run per map (minutes per BSP, all maps in parallel in one bake window; the staged `bsp/*.dcb` and
   `*.dcl` change, the object light grid does not).
2. C in baked cutscenes only, after the above, if the sheet renders still show the gap.
3. Only then the Chief colour gains (lighting first, as the calibration plan says): a world that changes colour moves what "matches the Xbox" for the Chief too.

## 5. Risks and checks (GRAPHICS)

* More triangles = more CPU: gate every split by the PERF_PLAN profile and the OBJECT DETAIL ladder; T&R is the stress test for VRAM, c20 / d20 hangars for vertices.
* LM_GAIN 1.6 and OBJ_LIGHT_GAIN 1.6 move together today (objects keep the world's brightness ratio). A change to one needs the other: decide in section 6.
* `export_object_lights.py` (the .dcl) reads the same lightmap pages: a change to the page decoding changes both; the grid must not drift from the world.
* a10 is frozen to equal b10 except approved diffs: she approved the a10 lighting change (2026-10-30); the diff list goes to the lead before the bake.

## 6. Disagreements (numbers)

**D1. How big is the gap? (parity disagrees with section 1's reading.)** Section 1 divides the PAGE texels (with padding and unused area) by port vertices: 6 to 56. Parity measured the texels actually covered by lit surfaces divided by retail vertices: a10 interiors 0.6 to 0.8, b30b / c10 interiors 3 to 4, a30 6 to 8, b30a 4.8, c10 exteriors 8 to 15, a10_space 18. Consequence: the redo matters outdoors and in big rooms; in the a10 ship interiors more lightmap samples would change almost nothing (the mesh already out-samples the lightmap). There the visible gap is the form: Gouraud vs bilinear and no bump shading (2.2), and the clip of LM_GAIN. Graphics: please re-run section 1's column with used texels (the method in 2.1) or tell me where the difference comes from.

**D2. Option C (per-pixel lightmap layer) in gameplay.** Graphics: not in gameplay (a second pass doubles the world's transformed vertices on a CPU-bound game). Parity: outdoors (5 to 15 texels per vertex) option B cannot get near the retail detail (it would need up to 15x the vertices), so per pixel is the only OpenCE-faithful way there; the cost can be bounded the way the Chief mask pass is: reuse the base pass's transformed vertices (graphics' own figure 0.5 to 1.0 us per vertex) and limit the layer to NEAR chunks (where a 1 to 3 m texel is visible at all), e.g. within 15 to 20 wu. Numbers needed from graphics to decide: visible near-chunk vertices per frame on a30_a and c10_exteriora (estimate 5 to 8 thousand: 2.5 to 8 ms), and VRAM of the VQ pages for those BSPs (graphics' 0.05 to 0.7 MB per BSP) against the T&R 92 % stress case. If the near-chunk cost does not fit, parity accepts B on outdoor BSPs with a cap, and C in baked cutscenes only, as graphics proposes. Lead decides.

**D3. LM_GAIN.** Agreed: the multiplier is not decidable from readable source (2.2); calibrate it from her matched Xbox frames by the mean brightness of the same walls (a10 cryo bay, a30 beach), and move OBJ_LIGHT_GAIN with it (section 5). Option A's "drop the clip by baking the gain into the base map" is equivalent where the product stays under 1, but then bright base texels clip instead of bright lightmap texels: parity wants the sheet render to show which clip is less visible before choosing.

**D4. Order.** Agreed: lightmap first, then the Chief gains. Parity adds: the bump / radiosity shading (2.2) is the second biggest look difference indoors and is not in options A to E; it belongs on the list as option F (the PVR's hardware bump format with the per-vertex radiosity direction, LIGHTING_PROVENANCE.md option C), to be costed by graphics after A to C, not now.

**D5. No resolution beyond the retail pages.** Parity's position (graphics to confirm): the target of the redo is "the retail pages, per pixel where affordable", never an upscale (the b30 island's 12.7 m texels are OpenCE's).

### Graphics answers

**D1 (graphics): conceded.** Section 1's column was page texels over port vertices: page texels include padding and shared area, and the port's vertices include the lightmap split, so 6..56 is an upper bound, not the gap. Parity's used-texels-per-retail-vertex method (2.1) answers the real question; I take its numbers (a10 interiors 0.6 to 0.8, b30b / c10 interiors 3 to 4, a30 6 to 8, b30a 4.8, c10 exteriors 8 to 15, a10_space 18). Consequence I agree with: more samples help outdoors and in big rooms; in the a10 ship interiors the visible gap is the FORM (Gouraud vs bilinear, no bump, the clip), so option A (sampling, no clip) and F come first there, not resolution. Not re-run by me: no used-texel script of my own; parity's stands.

**D2 (graphics): numbers for a near-chunk per-pixel layer outdoors** (built `bsp/*.dcb`, chunks of lightmapped materials whose box lies within R of a camera placed at a random chunk centre, 400 samples per BSP; the count is a SPHERE around the camera, so it includes what is behind it: the frustum keeps roughly 40 %, an assumption, not measured):

| BSP | lightmapped vertices | within 15 wu: median / p90 / max | within 20 wu: median / p90 / max |
|---|---|---|---|
| a30_a | 44,168 | 4,421 / 6,500 / 9,108 | 6,076 / 8,617 / 9,941 |
| a30_b | 42,363 | 7,043 / 13,534 / 15,955 | 7,840 / 16,541 / 19,136 |
| c10_exteriora | 33,451 | 4,021 / 6,333 / 7,378 | 5,964 / 8,984 / 11,172 |
| c10_exteriorb | 28,022 | 3,997 / 7,600 / 8,124 | 6,473 / 9,158 / 9,878 |
| a50_exterior (T&R) | 20,722 | 2,957 / 4,604 / 5,499 | 4,379 / 5,817 / 7,318 |
| b30a | 49,278 | 7,959 / 12,969 / 14,353 | 10,636 / 16,583 / 18,214 |

At 15 wu, with the frustum share 0.4: a30_a / c10_exteriora about 1.6 to 1.8 thousand vertices median, 2.6 thousand p90; times 0.5 to 1.0 us (the Chief mask-pass figure for a pass that reuses the base transforms: NOT yet shown to hold for world chunks, the world loop is a different one) = 0.8 to 1.8 ms median, 1.3 to 2.6 ms p90. At 20 wu p90 about 3.5 thousand vertices = 1.8 to 3.6 ms. Parity's 5 to 8 thousand (2.5 to 8 ms) is the un-culled sphere. a30_b and b30a are 1.6 to 2 times heavier (p90 13 to 16 thousand in the sphere). The layer also needs the lightmap UV per vertex: DCBS v6 reuses those two words for other data, so the layer reads the separate `.dlu` file (4 bytes per vertex, 0.13 MB for a30_a's 33 thousand lit vertices, only the near subset needs to be resident).

VRAM of the VQ pages (16 bpp page / 8, +33 % mips, + 2 KB codebook per page): a30_a about 0.46 MB (2.4 MB at 16 bpp, 32 pages), a30_b about 0.30 MB, c10_exteriora about 0.69 MB (3.7 MB, 37 pages), a50_exterior (T&R) about 0.12 MB, a50_hangar about 0.35 MB. If only the pages the near chunks use stay resident (streamed per cluster), a fraction of that. The T&R 92 % case: the free margin there is a few percent of the pool and I have not measured it room by room: it needs the VERBOSE VRAM rows of the worst T&R room before any number is promised (open).

Verdict: it FITS on paper outdoors (about 1 to 3 ms at 15 to 20 wu, 0.1 to 0.7 MB), with three open points: the transform reuse in the world loop, the frustum share, and the T&R margin. Proposal that both can accept: phase 0 measures them (a build-only prototype of the layer for one outdoor BSP, profiled on a PC oracle for the vertex count and a boot for the cost); the decision B-with-caps vs C-near is then taken on measured numbers. Until then both stay on the list, as parity said.

**D3, D4, D5 (graphics): agreed.** LM_GAIN and OBJ_LIGHT_GAIN move together from the matched wall brightness (a10 cryo bay, a30 beach); the sheet render shows which clip is less visible; F is costed after A to C; the target is "the retail pages, per pixel where affordable", never an upscale.

## 7. Phase 0 results (GRAPHICS, 2026-10-30; measured in memory, nothing under assets_build, out or the repo was written)

Method: the harness reads the retail lightmap pages and each lit material's vertices and triangles exactly as `convert_bsp.py` does, builds the vertex colours of each variant, runs
`LightSplitter` at the stated depth, then draws 8,000 random points inside triangles and compares the Gouraud-interpolated vertex colour with the page bilinear x LM_GAIN (clipped) at the same
uv (padding texels skipped). Error = RMS and p95 of the channel difference on the 0..1 scale (0.01 = 1 % of full scale). It measures the INTERPOLATION error of the form, not the match to the
Xbox (parity's sheet renders decide that). Variants: `point` = today's bake (one bilinear sample per vertex); `fit` = least squares vertex colours: minimise that same interpolation error
at 6 random points per triangle (matrix free conjugate gradient, padding excluded, clipped to 0..1), fitted on the split mesh. Today's per-BSP depth: 2 everywhere except the a10 interiors, 1.

| BSP | today (point, default depth) tris / verts / RMS / p95 | fit, depth 0 tris / verts / RMS / p95 | fit, best depth |
|---|---|---|---|
| a10a (cryo bay side) | 45,093 / 70,188 / 0.049 / 0.099 | 40,934 / 67,305 / 0.040 / 0.072 (RMS -18 %) | d1: 0.036 / 0.072 (-28 %), same tris |
| a30_a | 38,303 / 45,119 / 0.067 / 0.149 | 28,148 / 38,842 / 0.061 / 0.122 (-10 %, tris -27 %) | d2: 0.055 / 0.122 (-19 %), same tris |
| b30a | 42,476 / 54,905 / 0.079 / 0.154 | 32,933 / 48,777 / 0.056 / 0.114 (-29 %, tris -22 %) | d0 is best |
| c10_exteriora | 23,355 / 27,177 / 0.049 / 0.070 | 22,096 / 26,421 / 0.032 / 0.046 (-35 %, tris -5 %) | d0 is best |

Findings:

1. **Step A is a real win, build-only, and costs nothing.** Least squares vertex colours cut the interpolation error by 18 to 35 % at the SAME triangles, and let the split depth drop: depth 0 with the fit
   beats today's depth 2 on three of the four BSPs with 5 to 27 % FEWER triangles and 3 to 14 % fewer vertices (less CPU, less RAM at 32 B a vertex, less disc), a10a keeps depth 1. VRAM 0.
2. **Step B (more split) is exhausted.** With today's point sampling, depth 2 to 4 changes the RMS by -4 % (a30_a) to +10 % (b30a) for +1.5 to +20 % triangles, and on b30a / c10_exteriora (and a10a, flat) more splitting makes the error
   WORSE (point-sample midpoints). With the fit, depth beyond 1 stops paying. So no "gradient split with higher caps": the split depth should be re-chosen per BSP after the fit (0 or 1).
3. **My first version of A (area averaged vertex colour) was wrong**: it blurs by construction and raises the pointwise error by 50 to 90 %; dropped. The fit is what step A means.
4. **The clip is large outdoors.** Share of sample points where LM_GAIN 1.6 pushes a channel to 1.0: a30_a 32 to 39 %, b30a 20 to 24 %, a10a 12 to 15 %, c10_exteriora 1 to 3 %. On the beach and island maps a third
   of the lit surface is clipped flat, which is why outdoors reads washed out. It is the LM_GAIN calibration question of D3: with a lower real gain the clip, and the detail it removes, goes away.
5. **Per pixel layer near the camera (C near): NOT measured as a frame cost, only counted.** A frame cost needs a boot (the transform reuse in the world loop is untested). Counts at 15 wu (from section 6): T&R a50_exterior
   p90 4,604 sphere vertices x 0.4 frustum = 1.8 thousand, a30_a p90 6,500 = 2.6 thousand; at 0.5 to 1.0 us that is 0.9 to 1.8 ms (T&R) and 1.3 to 2.6 ms (a30_a). The lead's bar is <= 1 ms p90: it is met only at the
   optimistic 0.5 us on T&R and not on a30_a. So by that rule: no per pixel pass in gameplay on today's numbers; baked cutscenes only.

Recommendation (one page for the lead):
* GO for step A as a build change: least squares vertex colours in `convert_bsp.py`, then a per-BSP split depth chosen from the measured error (expected 0 or 1). One `convert_bsp.py` run per map, all
  maps in parallel, one bake window; zero VRAM; fewer triangles and vertices than today (CPU, RAM and disc go DOWN). The staged `bsp/*.dcb` and the object light grid inputs change only in vertex colour.
* Calibrate LM_GAIN (and OBJ_LIGHT_GAIN with it) from her matched Xbox frames BEFORE the bake: item 4 shows the clip changes what the fit is fitting to. The fit takes the gain as a parameter, so the sheet
  renders (Xbox / today / prototype at 1.6 and at one lower value) are the way to choose.
* Per pixel lightmap: baked cutscenes only (free there), gameplay only if a boot measures <= 1 ms p90 on T&R and a30 and the T&R VRAM margin holds. Option F (bump / radiosity) is costed after that.
* Not done in phase 0: the matched sheet renders (parity), the Xbox comparison, the near-chunk frame cost (needs a boot), the T&R VRAM margin room by room.

## 7. Phase 0 measurement, lightmap texel space (PARITY, 2026-10-30, scratch only)

Method (script in the parity scratch folder, `lm_measure.py`): every lit triangle of graphics' prototype bakes is rasterised in its retail page's texel grid; at each texel centre the reference is the retail texel x gain (clipped at 1, as the port clips) and the candidate is the barycentric interpolation of the variant's vertex colours (what the PVR's Gouraud draws). CIE76 delta E per texel; every texel counts once (not screen weighted). The edge ratio (candidate mean |grad L| / reference) proved a weak sharpness measure (near 1 even where edges blur) and is reported for completeness only.

| BSP (used texels per vertex) | variant | vertices | delta E mean | p95 | texels over 10 |
|---|---|---:|---:|---:|---:|
| a10a cryo bay (0.6) | today g1.0 / g1.6 | 70188 | 3.85 / 4.97 | 13.5 / 17.7 | 8.7 % / 14.3 % |
| | fit1 g1.6 (least squares, split 1) | | 4.12 | 14.8 | 10.5 % |
| a30_a outdoor (7.7) | today g1.0 / g1.6 | 45119 | 3.72 / 4.60 | 13.2 / 18.8 | 8.1 % / 13.7 % |
| | fit1 g1.6 | 42763 | 4.83 | 20.0 | 13.3 % |
| | fit0 g1.6 (no split) | 38842 | 6.09 | 26.5 | 17.8 % |
| c10_exteriora outdoor (14.8) | today g1.0 / g1.6 | 27177 | 2.28 / 3.71 | 6.3 / 9.3 | 1.7 % / 4.0 % |
| | fit0 / fit1 g1.6 | 26421 / - | 3.30 / 3.21 | 8.2 / 8.0 | 3.4 % / 3.1 % |

Readings:
1. The vertex bake reproduces the retail lightmap to a MEAN of 2 to 5 delta E everywhere (the capture noise floor is about 3): the bulk of the lightmap is not lost. The loss is in the tail: 2 to 9 % of texels (at gain 1.0) differ by more than 10: shadow edges and light pools. c10_exteriora, the BSP with the most texels per vertex (14.8), has the SMALLEST error: its lightmap is smooth, so "texels per vertex" alone overstates the visible loss (this revises parity's D1 reading: the gap is real but concentrated in edges, and it is largest in a10a and a30_a, not c10).
2. LM_GAIN 1.6 itself adds 1 to 1.5 delta E mean and doubles the over-10 share (clipping at 1 in bright areas): the gain / clip is as big an error source as the sampling.
3. The least squares fit (option A) helps where the split depth is equal (a10a: 4.97 -> 4.12 mean, 14.3 % -> 10.5 %; c10: 3.71 -> 3.21) at the same or fewer vertices; on a30_a the split depth matters more than the fit (fit0 without split is worse, fit1 at depth 1 equals today at depth 2 with 5 % fewer vertices).
4. Consequence for D2: a per-pixel layer would buy back the 2 to 9 % edge texels (and remove the clip); A + B buy back part of it at zero VRAM. Her "ultra low res" look is therefore only partly the lightmap sampling; the rest is the form (bump / radiosity shading, Gouraud vs per-pixel at large triangles, the gain). A camera-space sheet of the three rooms (screen weighted) is still needed for her to judge; this table is the texel-space part.
