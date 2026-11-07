# World look vs OpenCE / the Xbox build: ranked differences (READ-ONLY study, parity + powervr)

Written for: her (she decides what goes ahead), dc-halo-lead, dc-halo-powervr (writes section 5, the shader passes against PVR2), dc-halo-graphics (budgets).
Status: FIRST VERSION 2026-10-31 (parity). No bake, no code. Her word: the characters look great; "the rest of it with the lighting and shaders... no". Evidence rule: OpenCE source and known-Xbox captures only; PC captures are not evidence (docs/archive/graphics/CHIEF_COLOUR_CALIBRATION.md section 9).

## Why the characters look right and the world does not (the one-line answer)

The characters got the Xbox's own texture size back (her 512 rulings: `HERO512` / `HIRES512` entries, up to 512 x 512) and the OpenCE shader path (reflection, detail, change colour, OpenCE lighting form). The world did not: every world base map is capped at 128 px (`convert_bitmaps.py` LIMIT "default": 128), lit per vertex with a clipped gain, without the bump / radiosity form. Item 1 below is, by the numbers, the largest single difference.

## 1. World base textures are 4 to 16 times smaller than the Xbox's (NEW finding, measured)

- OpenCE: uploads the source size (the senv base maps are 256 to 1024 px in the retail tags; the comment in convert_bitmaps.py says so: "OpenCE uploads the source size").
- Ours: LIMIT "default" 128 for every world bitmap (only the a10 command display and four a10 panels have exceptions). Measured in the built `bitmaps.json` (source size vs our side) for the world (`levels\`) bitmaps:

| map | world bitmaps | downscaled | sources 512+ | typical 512+ result |
|---|---:|---:|---:|---|
| a10 | 118 | 75 (64 %) | 42 | 512 -> 128 (19), 512 -> 64 (8), 1024 -> 128 (7), 1024 -> 64 (5) |
| a30 | 75 | 62 (83 %) | 37 | 512 -> 128 (18), 1024 -> 128 (11) |
| a50 | 78 | 58 (74 %) | 21 | 512 -> 128 (14), 1024 -> 128 (5) |
| b30 | 76 | 56 (74 %) | 28 | 512 -> 128 (13), 1024 -> 128 (7) |
| c10 | 98 | 71 (72 %) | 32 | 512 -> 128 (15), 1024 -> 128 (8) |
| c20 | 61 | 39 (64 %) | 20 | 1024 -> 128 (7), 512 -> 128 (6) |
| d20 | 79 | 59 (75 %) | 21 | 512 -> 128 (14), 1024 -> 128 (5) |

  A 512 source at 128 keeps 1/16 of its texels; a 1024 source at 128 keeps 1/64. This is exactly the "ultra low res" she sees, and it is NOT the lightmap (docs/archive/graphics/LIGHTMAP_REDO.md section 7 showed the lightmap bake within 1 to 4 dE on screen).
- Cost to restore (whole map's world default bitmaps, VQ + mips; 128 = 7.5 KB, 256 = 23.9 KB, 512 = 89.4 KB):

| map | now | cap 256 | cap 512 |
|---|---:|---:|---:|
| a10 | 0.67 MB | 1.52 (+0.85) | 3.38 (+2.71) |
| a30 | 0.34 | 1.03 (+0.69) | 2.82 (+2.48) |
| a50 (T&R, 92 % worst room) | 0.36 | 1.00 (+0.64) | 2.22 (+1.86) |
| b30 | 0.28 | 0.79 (+0.51) | 2.01 (+1.73) |
| b40 | 0.40 | 1.03 (+0.62) | 2.31 (+1.90) |
| c10 | 0.47 | 1.25 (+0.78) | 2.65 (+2.18) |
| c20 | 0.22 | 0.60 (+0.37) | 1.43 (+1.20) |
| c40 | 0.42 | 1.04 (+0.62) | 2.32 (+1.90) |
| d20 | 0.33 | 0.95 (+0.62) | 2.17 (+1.84) |
| d40 | 0.58 | 1.41 (+0.83) | 3.65 (+3.07) |

  (Whole map; the resident share per BSP is lower. VRAM is 8 MB; graphics owns the resident budget per room.)
- Cheapest faithful fix: raise the world cap to 256 (the Xbox's own pixels, 4x the texels of today), keep the existing load-time FIT shrink / texture cap (`src/texcap.h`) as the safety under VRAM pressure (it shrinks back toward 128 where a room cannot hold it, never fails a load), and give 512 to the few highest-coverage materials per BSP (the a10 panel list is the precedent). CPU cost: none (texture size is GPU fill / VRAM only; the PVR is 6 to 14 % busy). Disc: +0.4 to 0.85 MB per map at 256.
- Risk: VRAM in T&R and the biggest a10 / d40 rooms (graphics to measure per room with the serial VRAM rows); disc 2 is already 1,983 sectors over CD-R (the GDemu / emulator profiles have room). Departure today: the 128 cap is a Dreamcast budget adaptation; going to 256 reduces the departure.

## 2. Lightmap gain clip (LM_GAIN 1.6)

- OpenCE: the lightmap texel multiplies the base per pixel; the multiplier sits in packed combiner words not decoded (docs/archive/graphics/LIGHTMAP_REDO.md 2.2).
- Ours: vertex colour = lightmap x 1.6, clipped at 1: graphics measured 32 to 39 % of a30_a's lit surface clipped, b30a 20 to 24 %, a10a 12 to 15 %. Texel-space error: the gain / clip adds 1 to 1.5 dE mean and doubles the over-10 share (docs/archive/graphics/LIGHTMAP_REDO.md section 7).
- Fix: calibrate the gain by a matched brightness test on KNOWN-Xbox frames (same wall, same moment), then rebake with option A (already approved). Cost: a convert_bsp rerun per map, nothing at run time. Risk: a lower gain darkens the world unless the base maps carry it; moves together with OBJ_LIGHT_GAIN (objects).

## 3. Flat interiors: per vertex vs per pixel lightmap + bump / radiosity

- OpenCE: per pixel lightmap texture with the bump normal against the incident radiosity direction (the walls are shaded by their bump detail).
- Ours: per vertex colour, no bump shading of the world.
- Gap: the a10 interiors' "flat" look (where the mesh already out-samples the lightmap) is this form, not resolution.
- Fix options (docs/archive/graphics/LIGHTING_PROVENANCE.md option C / docs/archive/graphics/LIGHTMAP_REDO.md option F): the PVR's hardware bump format with the per-vertex radiosity direction as the light. Cost: a second pass over bumped world materials (CPU bound: graphics measured 0.8 to 2.6 ms for a near-chunk pass), bump bitmaps in VRAM. Risk: high (new pass, per-material bump bake); do after 1 and 2.

## 4. Scene object lighting

- a10 cryo: the Chief's light scalar 0.03 (dark) with a grid sample that is not the cause (all five rays hit, ambient 0.16 to 0.27); a30 bridge: the sample column has no floor (the torpedo bridge is a device), default lighting; x30: OpenCE's orange is not in the grid. OpenCE adds the DYNAMIC half (`lights_prepare_for_object_dynamic`, object_lights.c:2311; render_objects.c:335 / :956): every point light in every cluster the object touches. Lead's note: Balanced runs no point lights on objects: that alone would explain the dark cryo and the missing orange.
- Fix: run the object point lights in cutscenes at every preset (cutscene pools are empty, the cost is per vertex for a handful of lights); in gameplay by preset. Evidence needed: the CHIEF LIGHT log line (tuning image) listing the point lights reaching him.
- Risk: low in cutscenes; CPU in gameplay.

## 5. Shader passes against PVR2 (dc-halo-powervr, reviewed by parity)

> STATUS (powervr, 2026-10-31): DRAFT for parity's review against OpenCE. Built by reading code and docs; every row says CONFIRMED / HYPOTHESIS / NOT MEASURED.
> Several OpenCE line cites are marked `approx.` and must be checked against the source. There is NO Xbox-capture 'measured gap' column: this study has no Xbox captures, only code and docs (parity owns the
> captures). Item 1 of the study (the 128 px world base-map cap) is NOT counted here; where a pass needs the larger base map to read, it is named below: senv detail mix (5a, the secondary map
> is sized against the base map), bump and specular (per-texel terms read against a base map's detail), water ripples / flow shapes (5c, 5f: the shape mask is a base map). Cheapest faithful fix and risk are in the shortlist.

### World look study, section 5: Shaders (OpenCE pipeline vs our PVR2 passes)

Scope: read-only study. No code, bake or repo edits. Scratch output only.
Cites: `OpenCE rasterizer_xbox_X.c:N` = `<OpenCE checkout>/source/rasterizer/xbox/rasterizer_xbox_X.c` line N.
`render_sky.c:N` = `<OpenCE checkout>/source/render/render_sky.c`. Repo paths are relative to the DC Halo repo root.
Labels: CONFIRMED = read in source or doc this session. HYPOTHESIS = inferred, not checked on hardware or in source.
NOT MEASURED = no number in docs/PERF_NOTES.md or elsewhere in repo.

Mechanism summary (confirmed): OpenCE runs multitexture combiner programs (Xbox NV2A, up to 8 stages, 4 texture stages).
The PVR2 has one texture per pass, texture env = REPLACE / MODULATE / DECAL / MODULATEALPHA only
(KOS `kernel/arch/dreamcast/include/dc/pvr/pvr_header.h:125-128`). Every OpenCE multi-stage term therefore becomes
one extra TR-list pass in our port (or is baked, or is dropped). The table rows below say which.

---

### 5a. Environment (senv): base map, primary / secondary detail, micro detail, bump, self-illum, specular, reflection, fog

| Term | 1. OpenCE pipeline | 2. Our PVR2 pass | 3. Where we drop / approximate | 4. Visual consequence |
|---|---|---|---|---|
| Base map | `_rasterizer_environment_diffuse_texture_draw` `rasterizer_xbox_environment.c:1469-1754`, stage 0 texel 0 with WRAP, LINEAR MIN/MAG/MIP (`:1500-1504`) = trilinear | Opaque list, VQ/RGB565 texture, filter `PVR_FILTER_BILINEAR` (`src/level.c:1426`); no mip bias set anywhere (only `gallery_bias`, `level.c:904`) | Filter is bilinear, OpenCE asks trilinear. KOS `PVR_FILTER_TRILINEAR1/2` exists (`pvr_header.h:135-136`) but needs two passes (HYPOTHESIS: double fill on those passes, NOT MEASURED) | Texture softer / mip shimmer differs slightly at distance. Small. |
| Primary + secondary detail mix | Stage 0 `rgb_inputs[0]` = 0x3A0A1A09 (normal, mix by secondary alpha) or 0x380A1809 (blended, by base alpha) `:1600-1640` (approx.) | ONE of primary / secondary per material, picked by mean alpha of the mix weight (`tools/assets/convert_bsp.py detail_layers` 635-683, `w >= 0.5`) | The per-texel mix is replaced by a per-material choice. The other map is lost on every material it does not win | Surfaces that OpenCE mixes per texel (painted panels with dirt in one map and scratches in the other) show one map only. Flatter. CONFIRMED in code, visual not compared on screen. |
| Detail function (2ab, ab, 2a+b-1) | Stage 1, `detail_map_function` table `:1652-1672`; function enum `:253-255` | Layer function 0 = DESTCOLOR/SRCCOLOR (2ab), 1 = DESTCOLOR/ZERO (ab) (`convert_bsp.py` 45-47, `level.c:586-587`). Double biased add: no PVR blend, layer stored as NONE (`convert_bsp.py` 641) | Add-type detail dropped entirely | Materials whose detail is 2a+b-1 (rare in senv) lose their detail. Not counted. |
| Micro detail | Stage 2, `:1680-1700` | Second layer (`detail_layers[1]`), same blend rules; always drawn if present | None beyond the far cut (below) | Close. |
| Detail rescale | `:1567-1611`: detail scale = base size / detail size per axis when `rescale detail maps` | Baked into `scale_u/v` (`convert_bsp.py` 661-663) | None | Same texel density. |
| Detail reach | None. OpenCE has no detail distance (`src/detail_fade.h` header says so) | `draw_detail` stops at `far_sq` (the grey-mip distance, `level.c:18002`), fade over last 30% of D (`detail_fade.h`). D per preset: 9 m / 49 m / 49 m / 73 m (`docs/GAME_GUIDE.md` line 51) | Dropped beyond D. Performance: beyond 9 m | Fine surface breakup disappears by 9 m on Performance, by 49 m on Balanced / Fidelity. CONFIRMED by code and guide. |
| Bump | senv bump map: `_rasterizer_environment_bump_*` `:760-830`, dot-product shading against the light (`_rasterizer_drawing_mode_*bump*`) | Not ported for senv. Only the native PVR bump fallback for Pillar of Autumn (`convert_bsp.py` ~640-700, `DETAIL_LAYER_BUMP` `level.c:583`), format `PVR_TXRFMT_BUMP` (`dc/pvr.h:310`). Bump map off on Performance; 9 m Balanced; 37 m Fidelity; 73 m Xtreme (`GAME_GUIDE.md` line 52) | senv bump is dropped except PoA. Ripple bump on water is separate (5c) | Most senv surfaces have no bump shading. Flatter wall and floor relief. CONFIRMED. |
| Self-illumination | Model soso self-illum (`rasterizer_xbox_models.c` self-illum records); senv has none | `draw_self_illum` (`level.c`, `docs/archive/campaign/CAMPAIGN_PRESENTATION.md` 1279-1280) on the dynamic-light objects only | senv has no self-illum | Neutral. |
| Specular | `_rasterizer_environment_specular_light_begin/draw` `:1810-1922`, `:1922-2063`; specular brightness `:1947`; specular lightmap `:2166-2330` (DESTALPHA / ONE, `:1796-1798`) | No senv specular pass located in `src/level.c`. Grep hits for `specular` are glass, decals, cinematic only (`level.c:1435,1471,11314,15764`). `level.c:11314` says the port "draws no per object specular" | senv specular dropped (not located; confirm with a grep before quoting) | Wet / metal highlights missing on world surfaces. HYPOTHESIS: this is the largest single "flat" cause on Xbox-era metal. NOT MEASURED. |
| Lightmap | `_rasterizer_environment_lightmap_draw` `:510-1034`; blend DESTCOLOR (`:1447-1456`) = frame x lightmap | Vertex colour baked (`LM_GAIN`) for all tiers; per-pixel lightmap TR layer only at Fidelity / Xtreme (`src/lmlayer.h` 1-15; `level.c:4076` `lm_layer_on`, `hero_tier >= FIDELITY`); budget 18000 TR vertices (`lmlayer.h:23`); VRAM 167 KB, Pillar of Autumn only (`docs/PERF_NOTES.md` 287) | Balanced and Performance keep per-vertex lightmap. Shadow edges between vertices lost | Hard shadow edges on hulls soften at Balanced. CONFIRMED. |
| Reflection (bumped cube / flat cube) | `_rasterizer_environment_reflection_draw` `:2760-3060`; dot product `:2880-2930`, cube CUBEMAP `:2895-2905`; blend DESTALPHA / ONE `:2867-2868` | Per vertex sphere-map uv + mask from vertex pad (`src/env_reflect.h` 1-40; `src/env_levels.h`); BSP: `draw_world_reflections` `level.c:18132`, budget 6000 TR vertices (`level.c:3498`); BASIC / MEDIUM = chrome matcap (`src/matcap.h:24-25`: 3000 / 6000 vertices). Reach 18 / 37 / 49 / 73 m (`GAME_GUIDE.md` 58) | Per-pixel cube lookup becomes a per-vertex sphere uv. Walls at BASIC / MEDIUM have no real reflection, only a matcap. Budget cuts past the vertex budget | Walls shine only near the camera on Performance / Balanced. The real sphere reflection is Fidelity / Xtreme only. CONFIRMED in doc and code. |
| Fog on senv | Atmospheric / planar per-pixel fog pass, `rasterizer_xbox_environment_fog.c:569-734` (see 5e) | PVR fog table (`atmofog.c`, `level.c:1183-1189`); planar fog REMOVED from a10 on 2026-10-25 (`docs/archive/campaign/CAMPAIGN_PRESENTATION.md` "Planar fog ... REMOVED") | Planar smoke pass dropped (her ruling) | Deep corners lose smoke. Ruled, not a bug. |

---

### 5b. Glass (sgla): tint, diffuse, reflection, bump

| Term | 1. OpenCE pipeline | 2. Our PVR2 pass | 3. Where we drop / approximate | 4. Visual consequence |
|---|---|---|---|---|
| Tint | Glass tint pass, gated on tint map or non-black `tint_color`, SRCBLEND ZERO / DESTBLEND SRCCOLOR; pixel = tint colour x tint map (`rasterizer_xbox_transparent_geometry.c` 2868-2944; summarised in `docs/archive/campaign/CAMPAIGN_PRESENTATION.md` "Glass") | Vertex colour as the tint, blend DESTCOLOR / ZERO (`level.c:1487-1488`, `draw_glass_chunk` `level.c:18213`); tint is RGB only (`convert_bsp.py glass_env_row`, flags bit 4 GLASS_TINT_ROW) | Tint MAP is not sampled (the converter stores rgb only). HYPOTHESIS: a tinted map pattern (screen grid, frame lines) is lost. Not verified against each sgla | Glass reads as a flat colour wash. Screen panes got their own feather path (`docs/archive/campaign/CAMPAIGN_PRESENTATION.md` "Screen panes", `screen_feather_part`). |
| Diffuse | Diffuse x detail x lightmap, alpha blended (`transparent_geometry.c` 3158-3290) | Glass diffuse is not drawn as a separate pass; the BSP glass material is in the base pass with its own texture | Diffuse-as-alpha on glass flattened (HYPOTHESIS, not verified per shader) | Minor. |
| Reflection | Reflection pass, SRCALPHA / ONE, dot(T2, C0) with C0 = 0.5 - forward/2, cube^8 Fresnel-like mix of parallel / perpendicular tints (`transparent_geometry.c` 2958-3156, the stage list in `docs/archive/campaign/CAMPAIGN_PRESENTATION.md` "Glass") | `draw_glass_chunk` (`level.c:18213`): sphere map (gmode 3) or chrome matcap (gmode 4, `xform_glass_chunk` `level.c:3648`). Budget 3000 glass vertices (`level.c:3640`). Balanced = glass only, chrome; Performance = off (glass tint only); Fidelity = real map in cutscenes, tinted chrome in play (`GAME_GUIDE.md` 57) | No per-pixel Fresnel. Parallel / perpendicular tints are per vertex (`glass_shade_set` `level.c:3633`). Cube map is a sphere map (128 px) | Windows read as chrome, not as sky reflection. CONFIRMED. |
| Bump | Glass bump map or specular mask (`_shader_transparent_glass_flag_bump_map_is_specular_mask_bit`, `transparent_geometry.c:335`) | Not ported | Dropped | Little visible on glass in the tags read (docs table 1121-1127: "bump map not drawn"). |
| Dynamic mirror | Draws nothing unless a mirror exists in frame (`transparent_geometry.c` 2848-2853) | Not ported as mirror | Treated as no reflection | Equivalent to OpenCE when no mirror exists. |

---

### 5c. Water (swat): base colour, reflection, ripples, flow

| Term | 1. OpenCE pipeline | 2. Our PVR2 pass | 3. Where we drop / approximate | 4. Visual consequence |
|---|---|---|---|---|
| Alpha / tint pass | Destination alpha = base map alpha x view tints' alphas (perp = looking down, parallel = grazing), `rasterizer_xbox_water.c` 671-790 (texture_modes 0x61, combiner 2 at ~772) | ONE alpha blended PVR pass: mask texture, vertex colour = tint x (0.35 + 0.65 sky), vertex alpha >= 0.55 (`src/level.c:3817-3818`, `docs/archive/campaign/MAPS.md` "Water") | View-tint alpha is a per vertex angle, not per pixel (`docs/archive/campaign/MAPS.md` Water) | Water reads as a flat sheet with a Fresnel-ish edge per triangle. CONFIRMED. |
| Reflection | ADDITIVE reflection of the reflection cube map, `rasterizer_xbox_water.c` 880-1027; blend :925-931: DESTBLEND ONE, SRCBLEND DESTALPHA only with the `base map alpha modulates reflection` flag (else the unmodulated source blend; parity-checked) | No reflection map. The sky's MEAN colour from the water row's flags bits 8..31 (`water_sky[]` in `draw_chunk`, `level.c:4301-4335` approx.) replaces it | Reflection cube (`water_def.reflection_map`, offset 0x9C) is not sampled. OpenCE reflection is per pixel, offset by ripple normals | Water has no sky picture in it. Biggest single water departure. |
| Tint by pitch | `reflection_amount` lerp of parallel / perpendicular tint, `:997-1006` | Per vertex (1 - cos)^2 blend (`docs/archive/campaign/MAPS.md` Water) | Per vertex, not per camera pitch | Edges of a lake brighten per triangle. |
| Ripples | Bump of up to 4 ripple maps built into a target (`rasterizer_water_build_bumpmap` 226-590, target 6), scrolled by angle x velocity (`:345-362`) | One grey shading layer from the ripple maps (`convert_bsp.py water_ripple_layers`), multiplied, scrolled (`level.c` `draw_detail`), drawn out to FLOW_REACH 48 wu at every detail setting (`level.c:640`) | Normal-offset of the reflection is gone; ripples only shade | Ripples read as light / dark streaks, not as refraction. |
| Atmospheric fog bit | `_shader_transparent_water_atmospheric_fog_bit` `:969-970` | Fog table applied (`level.c` water passes) | Fog colour per PVR table, not per OpenCE water pass | Close. |
| Rivers / waterfall flow | Chicago two maps, one pass, combiner table 0x080c080c double multiply (`docs/archive/campaign/MAPS.md` 137-147, `rasterizer_xbox_transparent_geometry.c` 2397-2620) | One pass per sheet: picture is map 1, drawn as a surf row (`level.c` `surf_slide`); `convert_bsp.py flow_base` / `flow_vertices` | The static shape mask (map 0) is dropped on flow sheets; the picture is the texture | Rivers read as sliding pictures with no shape detail. Stated in `docs/archive/campaign/MAPS.md`. |

---

### 5d. Sky: sky layers, cloud composites, planets

| Term | 1. OpenCE pipeline | 2. Our PVR2 pass | 3. Where we drop / approximate | 4. Visual consequence |
|---|---|---|---|---|
| Sky model | `render_sky()` `render_sky.c:88`; visible sky model drawn at camera with its own shaders, lighting from sky lights (`render_sky.c:102-115`) | `gsky_load` / `gsky_draw` (`level.c:20400`, `20510`): every region's best geometry, unit radius, base map (`docs/archive/campaign/MAPS.md` "Sky") | Sky light / animation values not verified in this study | HYPOTHESIS: sky animation (sky `animations` block, `render_sky.c` struct at 54-70) not drawn. Not checked. |
| Clouds | Cloud picture under a cover mask, shader layers (sky shaders) | Baked composite (cover mask x tiled picture), slide along u, period in base tag bits 24..31 (`level.c:20452-20459`; `docs/PERF_NOTES.md` ~1821) | Departure: whole composite drifts, not the picture under a fixed mask (PVR one texture per pass) | Clouds move as a block. Intentional. |
| Sun | Sun corona from sky lens tag | Additive disc (`src/sun_glow.h`), 20 degree cutoff per lens tag (`docs/archive/campaign/MAPS.md` "Sky") | Not an OpenCE pass as such; OpenCE direction and cutoff kept | Matches lens cutoff. |
| Planets / ring sheen | Ring water sheen is an invented OpenCE-less pass | `ENV_LEVEL_SKY_RING` sheen (`src/env_levels.h`, `docs/archive/campaign/MAPS.md` "Sky ring sheen (not OpenCE, user request)") | Labelled departure | None to check here. |
| Depth | Sky first, world after (render order) | 1/w 2e-7 .. 1e-4, `pvr_set_zclip(1e-9)` (`docs/archive/campaign/MAPS.md` "Sky" depth bullet; `src/sky_depth.h`) | Emulator-depth workaround | None on hardware. |

---

### 5e. Fog: atmospheric + planar

| Term | 1. OpenCE pipeline | 2. Our PVR2 pass | 3. Where we drop / approximate | 4. Visual consequence |
|---|---|---|---|---|
| Atmospheric, world | Fog ramp bitmap pass (curve not in source; port uses linear) `docs/archive/campaign/CAMPAIGN_PRESENTATION.md` 643-660; `rasterizer_xbox_environment_fog.c` 573-691 | PVR TABLE fog on BSP, model and card headers; additive headers, sky, FX, decals, detail, reflection layers unfogged (`docs/archive/campaign/CAMPAIGN_PRESENTATION.md` "Atmospheric fog", `src/atmofog.c`) | Curve from a 256-entry KOS table, not OpenCE's ramp. Additive and sky stay unfogged (OpenCE fogs additive? not checked) | Fog silhouette may differ at mid range. Not compared on screen. |
| Atmospheric, models | Linear term per object (`rasterizer_xbox_models.c` ~1381-1460, per vertex program 17 at 689-705) | Per pixel table fog, finer than OpenCE (`docs/archive/campaign/CAMPAIGN_PRESENTATION.md`) | None | Better than OpenCE. |
| Planar, world | Per pixel density from bitmap, p = Pmax((1-Pe) g(u) g(v) + Pe g(u)), ONE / INVSRCALPHA, ZFUNC EQUAL (`rasterizer_xbox_environment_fog.c` 573-738, blend 650-660) | a10 only, per vertex `pfog_fill` (`level.c:4135`), second pass `draw_planar_fog` (`level.c:18254`). REMOVED 2026-10-25 by her ruling (`level.c PLANAR_FOG_ENABLED` 0) | Dropped on all maps | a10 smoke gone, dark corners clear. Ruled. |
| Planar, models | Per vertex in model shader (`rasterizer_xbox_models.c:689-705`, program 17; blend SRCALPHA / INVSRCALPHA `:1155-1170`) | Queued model pass (`pfog_model`, cap PFOG_MODEL_MAX 24, `level.c:277`) | Gone with planar ruling | As above. |
| Fog screen (layers) | `rasterizer_xbox_environment_fog.c` 957+ (`_rasterizer_environment_fog_screen_begin`) | Not ported (`docs/archive/campaign/CAMPAIGN_PRESENTATION.md` 1025-1030 "not done: indoor fog screen") | Dropped | Indoor fog screen missing. |

---

### 5f. Detail maps (cross-cutting; used by 5a, 5c, 5g)

| Term | 1. OpenCE | 2. Ours | 3. Drops | 4. Consequence |
|---|---|---|---|---|
| World detail layer | Three-stage combiner, see 5a | Two layers per material, one chosen primary/secondary (`convert_bsp.py` 635-683); pass `draw_detail` `level.c:18002` | Mix, double biased add, per-texel mix | See 5a. |
| Model detail | `set_environment_shader_pixel_shader` `rasterizer_xbox_models.c:729-1064`; mask table (`detail_mask_alpha_inputs`) 741-760, function table 762-772 (approx.); 9 masks, 3 functions | Detail pass `draw_detail` (`level.c:18002`) with mask in vertex pad byte (`level.c:3491`, `convert_models.py` 633-672, `DETAIL_MASKS`); armour detail on Balanced+ (`GAME_GUIDE.md` 66) | Mask per pixel becomes per vertex (`convert_models.py` 643, VERTEX_MASKS); multipurpose map sampled per vertex only | Armour edge detail softer. `docs/archive/campaign/CAMPAIGN_PRESENTATION.md` 321: "the mask is most of the remaining error". |
| Detail budget | none | `DETAIL_VERTEX_BUDGET` 8000 TR vertices (`level.c:579`), `DETAIL_RESERVE` 2000 (`level.c:578`) | Detail stops when the TR list is full | Far detail drops first. |
| Detail fade | none in OpenCE (`src/detail_fade.h` header) | Fade to neutral over last 30% of D (`detail_fade.h`) | Departure | No seam, no OpenCE equivalent. |

---

### 5g. Model shaders: soso (multipurpose, change colour, detail, reflection) and transparent chicago / generic (sotr, schi, scex)

| Term | 1. OpenCE pipeline | 2. Our PVR2 pass | 3. Where we drop / approximate | 4. Visual consequence |
|---|---|---|---|---|
| Soso base | `_rasterizer_model_draw` `rasterizer_xbox_models.c:1599`; environment shader `:1065` | Opaque model pass, per vertex lit (`draw_part`, `level.c`); LOD tiers per OBJECT DETAIL (`level.c:3703`, `model_tier.h`) | Lighting per vertex | Smooth lit faces, no per pixel light. |
| Multipurpose / reflection mask | Vertex mask and per pixel RED of multipurpose map (`rasterizer_xbox_models.c` 729+, `docs/archive/campaign/CAMPAIGN_PRESENTATION.md` 321) | Per vertex from pad byte (`src/env_reflect.h`) | Per pixel to per vertex | Visor / armour reflection mask coarse. Tessellation fixes it at Fidelity (`src/env_levels.h` levels 1-3). |
| Change colour | `diffuse_change_color` `rasterizer_xbox_models.c:1994-2016` (multipurpose masked) | Step 1 vertex mask (`convert_models.py` 390-431), step 2 tinted base copies per palette row (`convert_bitmaps.py cc_copies`, data index CC_COPY_DATA_INDEX) | Step 2 covers Elite / Grunt only (`convert_models.py` 399-401); others per their own step | Not checked for every model. |
| Reflection (soso cube) | Per pixel cube with per vertex oT3 and oD1 (`rasterizer_xbox_models.c:1748-1800` tint; env program 9) | Sphere map per vertex; BSP walls matcap at BASIC / MEDIUM; enemies matcap on the near mesh only (`level.c:3694` env_mode 3) | Per pixel to per vertex; far enemies get the sheen record only | Enemies look plasticky at range. |
| Transparent chicago (schi / scex) | `rasterizer_xbox_transparent_geometry.c` 2397-2620 (chicago stages), blend table `rasterizer_xbox.c:2132-2190` | Additive / multiply via PVR blend per framebuffer blend function (`src/level.c` 1846-1880 effect switch, 1485-1496 glass / additive) | Multi-map chicago: only the first map plus one slide (`docs/archive/campaign/MAPS.md` Water) | Two-map effects (flows) approximated. |
| Transparent generic (sotr) | `rasterizer_xbox_transparent_geometry.c` 1897-2300 (stage switch 2259-2300) | Per-map passes, first map alpha or additive (`level.c` 15725-15767) | Multi-stage combiners reduced to one pass per map | Animated effects lose the second stage. |
| Framebuffer multiply | DESTCOLOR / ZERO (`rasterizer_xbox.c` 2132+ table, multiply index 1) | `DESTCOLOR / ZERO` (`level.c:1472-1475`) | None | Same. |
| Double multiply | SRCCOLOR-like double (table `0x0C00A000`, `transparent_geometry.c` 2267-2271) | Via layer function 0 (2ab) only | No double-multiply framebuffer pass outside detail | Rare in our assets. |

---

### 5h. PVR2 features we do not use yet (KOS headers, measured cost where it exists)

| Feature | KOS source | Used now | Notes |
|---|---|---|---|
| Blend DESTCOLOR, SRCCOLOR (= DESTCOLOR as destination), DESTALPHA, INVDESTCOLOR, INVDESTALPHA | `dc/pvr/pvr_header.h:158-165` (names), `src/level.c:586-587` (SRCCOLOR caveat) | DESTCOLOR, ZERO, ONE, SRCALPHA, INVSRCALPHA, INVDESTCOLOR (shadow `level.c:17420`) | DESTALPHA-additive (OpenCE reflection / water, `rasterizer_xbox_water.c:929-931`) not used. A DESTALPHA-add pass is possible only if the destination alpha holds the mask, which our TR list does not keep. HYPOTHESIS, not checked. |
| Offset colour (specular / fade) | `dc/pvr.h` oargb (436), `dc/pvr/pvr_header.h:121, 238` (oargb_en) | Yes: detail fade offset, decal fade (`level.c:1435, 1471, 15764`) | Could carry a per vertex specular term at no extra pass if gen.specular set on world base. Not used for world specular. NOT MEASURED. |
| Bump-map texture format | `dc/pvr.h:310` PVR_TXRFMT_BUMP | Only PoA fallback (`convert_bsp.py` `DETAIL_LAYER_BUMP`, `level.c:583`, `level.c:1417`) | Hardware bump is per pixel against a stored normal map. HYPOTHESIS: usable for senv bump with a per texel normal bake. VRAM and fill NOT MEASURED. |
| Palette 4 / 8 bpp | `dc/pvr.h:311-312, 329, 334`; `dc/pvr/pvr_pal.h:52-55`; `pvr_palette.c` | Not used (grep of src: none) | docs/archive/graphics/PALETTE_TEXTURES.md section 3 and 6: 4 banks of 256 (8 bpp), 1024 entries, one entry format per frame. Window 2 (B6) planned. Fill halves with ARGB8888 + bilinear (KOS warning, doc section 3). NOT MEASURED on hardware. |
| Mip bias | `dc/pvr.h:90-107`; `dc/pvr/pvr_header.h:276` | Not set except gallery | Free (header bits). Sharper or softer base map at distance. NOT MEASURED. |
| Trilinear | `pvr_header.h:135-136` TRILINEAR1/2 | Not used | Two passes. OpenCE base uses trilinear (`rasterizer_xbox_environment.c:1500-1504`). HYPOTHESIS: second pass costs a full extra fill on that layer. |
| Fog modes TABLE / VERTEX / TABLE2 | `dc/pvr/pvr_header.h:146-149`; `pvr_fog.h`, `pvr_fog_tables.h` | TABLE (BSP, models, cards), VERTEX (enemy ships, `level.c:1188`) | TABLE2 not used. Per polygon fog table: finer than vertex, free. Already used. |
| Modifier volumes (two-volume) | `dc/pvr.h:170-198` (modifier, specular, alpha2, fog_type2) | Shadows (`level.c:17718-17750`), WORLD SERIES two-volume (`level.c:852-881`) | Could carry a second texture-free effect; no current use beyond shadows. |
| Dual / multi texture | None (one texture per TA polygon, `pvr_header.h:125-128` env list) | Two-pass only | The reason every OpenCE combiner is an extra pass. |
| YUV422 | `pvr_header.h` (YUV422 enum) | Video (`tools/assets/convert_video.py`) | Not a shader tool. |

Measured costs in repo (PERF_NOTES.md, quoted):
- BSP vertex transform: "about 1.4-1.7 us per transformed vertex" (`docs/PERF_NOTES.md` line 89, Phase 0 section); Boot A 1.2-2.1 us, Boot B 0.86-1.5 us (lines 159, Boot B section).
- Model vertex loop: "about 1.8 us per vertex" (line 266, Character LOD section); "2.0-3.2 us per vertex", after Boot D (line 220); "about 2.3 us a vertex" (line 1760, cutscene census).
- A10 bridge frame, Boot G1 (line 1064, G2a section): 78 ms = BSP 27, models 25, detail 15 ms, 145 detail chunks; VRAM 96-100 %, UPFAIL 2 -> 28 over a session.
- Anti-aliasing 2X: "about 2x PVR fill time" (line 2453). A doc expectation, NOT MEASURED.
- Fill rate per pass: NOT MEASURED anywhere in repo. Line 897: emulator GPU timing may not model fill.
- Matcap / glass / water / sky / lightmap per pass ms: NOT MEASURED (matcap cost line 1589 "about the FULL pass's per vertex cost", estimate).
- Budgets (not measurements): WORLD_ENV 6000 (`level.c:3498`), MATCAP 3000 / 6000 (`src/matcap.h:24-25`), GLASS 3000 (`level.c:3640`), DETAIL 8000 (`level.c:579`), LMLAYER 18000 (`src/lmlayer.h:23`), LIST 30000 (`level.c:334`).

---

### 5 shortlist (prioritised; expected visual gain, cost class, OpenCE term restored)

| # | Candidate | Expected visual gain | Cost class | OpenCE term restored | Notes |
|---|---|---|---|---|---|
| 1 | Bake the senv primary / secondary mix into one detail map per material (the stage 0 mix, `rasterizer_xbox_environment.c:1613-1640`) | Medium-high on painted and dirty senv surfaces: the second map returns. Removes the per-material choice in `convert_bsp.py detail_layers` | BAKE + VRAM (one extra map per material, small; no extra pass) | Stage 0 mix | Free at runtime. Check VRAM per map (`docs/PERF_NOTES.md` VRAM rows). |
| 2 | Water reflection from the baked sphere map instead of the sky mean colour (reflection cube, `rasterizer_xbox_water.c:880-1027`; `water_def.reflection_map` 0x9C) | High on b30 / c10 / a30 water: a reflected sky, not a flat colour | VERTICES (one extra TR pass on water chunks) + FILL. Reuses the sphere map already baked for walls (`ENV_SPHERE_SIDE` 128, `src/env_reflect.h`) | Water reflection pass, additive | Mirror the existing matcap code path (`src/matcap.c`). Budget like WORLD_ENV (6000). NOT MEASURED. |
| 3 | Senv specular / gloss via PVR offset colour on the base pass (`oargb_en`, `pvr_header.h:238`) | Medium: wet / metal highlights on senv (5a Specular row) | VERTICES (offset colour rides the vertex the detail path already writes; HYPOTHESIS, not checked). FILL: no extra pass expected (HYPOTHESIS) | Specular light pass `rasterizer_xbox_environment.c:1810-2063` | Needs the specular term per vertex, baked from tag specular brightness. First confirm no senv specular exists in level.c (grep, 5a). |
| 4 | Raise bump-map reach: senv normal bake to PVR bump texture at Balanced (`PVR_TXRFMT_BUMP`, `dc/pvr.h:310`) for materials with a bump map | Medium on walls and floors (relief). Only where senv has a bump map | VRAM (bump texels, size not checked) + FILL (one pass where bump is on). HYPOTHESIS: needs a bake test | Senv bump `rasterizer_xbox_environment.c:760-830` | PoA already has the native fallback (`convert_bsp.py`). Reuse that path. NOT MEASURED. |
| 5 | Trilinear base map on the opaque base pass for near surfaces (`PVR_FILTER_TRILINEAR1/2`, `pvr_header.h:135-136`) or a mip bias (`PVR_MIPBIAS`, `dc/pvr.h:90-107`) | Low-medium: less mip shimmer on floors at distance; a sharper base at Balanced | FILL (trilinear = two passes; mip bias = header only, zero cost) | Base texture trilinear, `rasterizer_xbox_environment.c:1500-1504` | Mip bias first (free). Trilinear only after a fill measurement on hardware. |
| 6 | 8 bpp palettes for hero and wall textures (`PVR_TXRFMT_PAL8BPP`, `dc/pvr.h:312`; `dc/pvr/pvr_pal.h`), one shared palette per map | Medium on gradients (sky, glows, wall paint), banding gone; VQ artefacts gone on paletted sets | BAKE + loader (palette RAM 1024 entries, 4 banks), VRAM smaller than RGB565 for the same texels. FILL: ARGB8888 entries halve speed when bilinear (KOS warning) | Texture source (not an OpenCE combiner term); the "flat" look of banded gradients | Already planned as Window 2 (`docs/archive/graphics/PALETTE_TEXTURES.md` section 6). Keep ARGB4444 entries for cost. |
| 7 | Glass tint map sampled per vertex or by a baked tint texture (`rasterizer_xbox_transparent_geometry.c:2874-2950`) | Low-medium: glass frames and pattern read as glass, not a flat wash | BAKE (tint map colours baked to vertex colour where the map is low-frequency) + VERTICES. No extra pass | Glass tint pass with tint map | Converter currently stores RGB only (`convert_bsp.py glass_env_row`). |
| 8 | Lightmap per-pixel layer at Balanced for hulls (`src/lmlayer.h`, `level.c:4076` lm_layer_on at Fidelity only) | Medium on hull shadow edges at Balanced | VERTICES (up to 18000 TR, `lmlayer.h:23`) + VRAM (167 KB on PoA). Only a budget change, no new code path | Lightmap pass `rasterizer_xbox_environment.c:510-1034` (DESTCOLOR) | Gate on the detail budget first; measure at Balanced before enabling. NOT MEASURED. |

Order of work suggested: 5 (mip bias, free), 1 (bake, no runtime cost), 2 (water reflection, biggest single water departure), 6 (palette, already planned), 3 and 4 after a boot check of the senv specular gap.

---

### Gaps and things this study did NOT verify

- Did not read `rasterizer_xbox_transparent_geometry.c` 2840-3290 (glass) line by line. Glass citations rely on `docs/archive/campaign/CAMPAIGN_PRESENTATION.md` "Glass", which cites those lines.
- Did not read `rasterizer_xbox_environment.c` 760-830 (bump) or 2194-2330 (specular lightmap) in full.
- Did not read `pvr_prim.c` (no PVR2 fill or triangle cost data beyond the headers).
- No senv specular pass located in `src/level.c`; confirm with a wider grep before quoting it as missing.
- Sky animation (`render_sky.c` sky animations, struct at 54-70) not checked against gsky.
- No hardware or emulator measurement of any pass beyond the PERF_NOTES numbers quoted above.
- Two-map chicago and generic effect stage behaviour not checked per shader.

**Parity check of the OpenCE cites (2026-10-31):** senv detail mix words 0x3A0A1A09 / 0x380A1809 CONFIRMED at rasterizer_xbox_environment.c:1620 / 1629 / 1638; model detail tables CONFIRMED at rasterizer_xbox_models.c:750 (mask inputs) and :766 (function inputs), not 741 / 762; water reflection blend CONFIRMED at rasterizer_xbox_water.c:925-931, but SRCBLEND DESTALPHA applies only with `_shader_transparent_water_base_map_alpha_modulates_reflection_bit` (else the other branch): the row must say conditional; the water texture_modes 0x64621 at ~967 was NOT found (the file has 0x8421 at :372, 0x61 at :771, 1 at :842): UNVERIFIED. The 'measured gap vs Xbox' column needs known-Xbox crops per pass: none exist yet (PC captures are excluded).

## Shortlists for her

- Biggest visual win: (1) world textures back to 256 (512 for the top materials), (4) object point lights in cutscenes, (2) the lightmap gain calibration.
- Cheapest: (2) the gain calibration (a rebake, no run time cost), (4) point lights in cutscenes only, (1) cap 256 where VRAM shows headroom (a converter constant plus the existing FIT safety).
- Riskiest: (3) bump / radiosity world pass (new pass, CPU), (1) at 512 everywhere (VRAM), any change to a10's frozen scenes beyond lighting.

## Her worst-looking places

(To be added when she names them.)

## Result of #4 (graphics, 2026-10-31, FEATURE_GAPS F81)

Host probe of the shipped `.dyl` lights at the scene positions: the placed point lights do NOT explain the dark a10 cryo Chief or the x30 orange (no dynamic light reaches him there; the x30 pod's lights are not in the BSP data), they DO explain a30's cyan (2 cone lights of the holo object, +0.54 G / +0.46 B before the cone) and add a little blue at x20. The code (CHLIT POINT LIGHTS, default off) runs them on the characters of a baked cutscene at ROOM LIGHT; enable by default after she sees a30 / x20. The cryo and x30 brightness / colour must come from elsewhere: the lightmap sample's gain (F70), and for x30 a cutscene-created light source the .dyl cannot hold.
