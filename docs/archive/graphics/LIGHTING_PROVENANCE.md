# Lighting provenance audit (OpenCE data vs halo-64 technique vs port invention)

Written for: dc-halo-lead and her (the verdict), dc-halo-graphics (their half of the same audit, merged here), dc-halo-parity (Xbox look authority).
Status: AUDIT 2026-10-30, read from source and tags, nothing measured on a frame, no code, no bake. Her note: "our initial lightmap bake came from halo-64". AGENTS.md: halo-64 may inform optimisation, never overrides OpenCE.

## 1. Verdict in one paragraph

The lightmap DATA is OpenCE's own (the retail sbsp `lightmaps bitmap` pages, the scenario / sky / fog tags). halo-64's share is TECHNIQUE: baking the lightmap into per-vertex colour (the N64 way), the lightmap-driven triangle split, the strip builder and (for the PoA exterior and a few metal BSPs only) the quadric decimator. OpenCE itself lights the world with a lightmap TEXTURE per pixel (with incident radiosity and bump), so our world lighting is a per-vertex approximation of OpenCE data with one invented constant (LM_GAIN 1.6). The OBJECT lighting (the Chief and props) does not come from halo-64 at all: it is OpenCE's `object_lights.c` run offline (the .dcl grid) and at runtime (`build_distant_lights`), with one invented constant (OBJ_LIGHT_GAIN 1.6). So calibrating the Chief against Xbox stills is NOT wasted effort before touching the BSP lightmap, with one caveat in section 4.

## 2. Table: every lighting input

| input | where it lives | origin | OpenCE reference | difference and visible effect | plan |
| --- | --- | --- | --- | --- | --- |
| BSP lightmap pixels | convert_bsp.py `lightmap_images` (decodes the sbsp `lightmaps bitmap` tag) | OPENCE DATA | structure_bsp lightmaps | none in data | none |
| world lighting form | vertex colour = lightmap page sampled bilinearly at each vertex uv, x LM_GAIN, clipped at 1 (convert_bsp.py:1567); no lightmap texture at runtime | halo-64 TECHNIQUE (per-vertex lighting) + PORT constant | OpenCE: per pixel lightmap texture in the environment pixel shader (rasterizer_xbox_environment.c `_rasterizer_environment_lightmap_draw`, with `lightmap_incident_radiosity_enabled`: directional lightmap with the bump map) | per vertex = soft pools of light, shadow edges only where the triangle split put a vertex; no directional / bump shading of the walls: "flat" walls and floors | see section 5 |
| LM_GAIN 1.6 | convert_bsp.py:102 | PORT INVENTION (a Dreamcast adaptation: the PVR cannot exceed 1.0 per vertex colour, and the gain lifts the lightmap) | not an OpenCE constant; whether the Xbox lightmap path doubles the lightmap in the combiner is not readable (the pixel shader is packed hex, `0x20200000` / `0x484B0A01`: not decoded here) | clipped at 1: bright lightmap areas lose gradation; the right value is unmeasured | a matched floor / wall pair isolates it (section 4) |
| lightmap triangle split | convert_bsp.py:1138 `LightSplitter` | halo-64 TECHNIQUE (`split_by_lightmap`, CC0), depth 2 default | none | adds about 15 % triangles so vertex colour can follow shadow edges; PoA exterior depth 2 | keep |
| strip builder / decimator | convert_bsp.py:1070, `decimate_halo64` | halo-64 CODE (CC0), the decimator on `HALO64_DECIMATE` = a10_space only | none (geometry, not lighting) | not lighting | keep |
| per pixel lightmap layer | convert_bsp.py `lightmap_layers`, `LIGHTMAP_LAYER = {"a10_space"}` (line 1159) | PORT (an optional second pass, the detail slot, x LM_GAIN) | the per pixel lightmap | baked only for BSPs in that set: a10_space; graphics reads it as the Fidelity / Xtreme gate for that BSP: verify before quoting it as general | extending it = the VRAM discussion in section 5 |
| object light grid `bsp/<map>.dcl` | export_object_lights.py, src/objlight.c / .h | OPENCE (function for function) run offline | `lights_prepare_for_object_static` (object_lights.c:2574-2693), `lights_distant_lighting_at_point` (:2388-2572) | precomputed ray columns blended over 4 neighbours, 8 bit texels, step Z 0.5: small spatial errors | none |
| object light formula | objlight.c (runtime) | OPENCE | `build_distant_lights` (:2323-2386): ambient = lightmap x 0.4 + 0.03; light 0 = lightmap colour along -radiosity normal; light 1 = diffuse x brightness along the surface normal; tint alpha = clamp(1.5 b + 0.25) | none | none |
| how the vertex combines them | level.c PV_LIT = ambient + c0 max(-n.d0,0) + c1 max(-n.d1,0), k = OBJ_LIGHT_GAIN | the combination is a HYPOTHESIS (the NV2A vertex program is not readable; objlight.h says so) | rasterizer_set_model_lighting (rasterizer_xbox.c:1179) feeds constants only | per vertex, as OpenCE (the Xbox model light is per vertex too) | none |
| OBJ_LIGHT_GAIN 1.6 | level.c:809 | PORT INVENTION: it copies LM_GAIN so objects keep the world's brightness ratio | not an OpenCE constant; the claim "OpenCE scales world and objects by the same lightmap" is not source verified | in c40 the Chief's value equals the Xbox's (0.35 vs 0.35), so for that scene it is not an error; elsewhere unmeasured | dark interior / floor pairs |
| mono fallback | level.c draw_part `(0.45 + 0.55 x lit)` r = g = b | PORT | none | only without a .dcl (and space shots): flat grey light | irrelevant for c40 |
| dynamic lights | export_dynamic_lights.py (.dyl) | OPENCE (`ligh` tag attachments, dynamic flag) | scenario / object lights | none known | none |
| ROOM LIGHT glow, flashlight, shadow tiers | level.c lamp_glow_object, flashlight.h, FAIRY etc. | PORT (her tiers) | OpenCE casts one shadow, no room glow | additions | none |
| fog | src/atmofog.h | OPENCE (sky tag fog, scenario.c:1404-1570, rasterizer_xbox.c:873-997); PVR fog table instead of the BSP fog pass | the BSP fog density ramp bitmap is not in readable source: the port uses the linear model term | slightly different density curve on the BSP | none |
| sky ambient / directional | no separate input found in this audit | not audited: OpenCE's world lighting comes from the lightmap; sky lights enter via the BSP default lighting block (objlight.h "default lighting") | | | audit later if a matched pair shows an outdoor mismatch |

## 3. What this means for "flat"

Flat world lighting has three independent causes, none from halo-64's data: (1) per-vertex instead of per-pixel lightmap (soft, shadow edges only at split vertices); (2) no incident radiosity / bump shading (the Xbox shades the wall by the bump normal against the incident light direction); (3) the invented 1.6 gain clipped at 1. Object lighting (the Chief) is the OpenCE form with a port gain.

## 4. Calibration order, and the caveat

- Chief calibration is not wasted by the BSP vertex bake: his light comes from the .dcl grid (OpenCE data and formulas), not from the vertex bake. What the BSP bake changes is the WORLD around him (floor bounce, wall colour), which the Xbox stills include but which does not enter his own light sample except through the grid's lightmap texels (those are OpenCE's, so they are right).
- Caveat 1: OBJ_LIGHT_GAIN 1.6 is a port constant: it matched in c40 (0.35 vs 0.35) but nothing says it matches in a dark interior or a30 daylight. The matched pairs in other areas test it; the calibration fits the Chief's texture gains AFTER the gain is confirmed, or the gains absorb a global error.
- Caveat 2: LM_GAIN is separate: it moves the world only; verify it with a floor / wall pair that has no object (graphics' ask; lead holds the list). Add to the capture list: a flat lit floor or wall, no objects, same tick (a30 outdoor and one interior), plus the same wall at two lightmap brightnesses to see the clipping.
- So: calibrate the Chief now; keep a "gain check" step first (dark interior and a30 daylight pairs); change LM_GAIN only from the floor / wall pairs.

## 5. Plan to rebuild toward OpenCE data (cost; no code, no bake before her go)

A. Tune LM_GAIN per BSP (a one-line `convert_bsp --lm-gain` experiment, bake of the BSPs: minutes each, no VRAM, no runtime cost). Cheapest, only fixes brightness.
B. Per-pixel lightmap layer on more BSPs: the lightmap pages are 0.95-1.4 MB r5g6b5 per BSP (16 MB total, graphics' number from docs/archive/campaign/CAMPAIGN_PRESENTATION.md); one extra pass per material; a budget decision per map, as the existing Fidelity / Xtreme layer.
C. Directional / bump lighting like OpenCE (incident radiosity direction + the senv bump map): the PVR has a hardware bump texture format (KOS `PVR_TXRFMT_BUMP`) that takes one light direction per vertex, so the per-vertex radiosity direction could drive it. Larger project: new bump bake of every environment bump map, a second pass, vertex data for the direction; not costed; only worth it if A and B leave the walls flat after her stills.
D. Do nothing to the world and fix the object side first (the Chief calibration plan).

## 6. Unverified

The packed pixel shader hex of the environment path (the real multiplier of the lightmap on the Xbox) is not decoded here; OpenCE sky ambient not audited; nothing measured on a frame; LIGHTMAP_LAYER's runtime gate not read. CHECKED 2026-11-02: the incident-radiosity debug flag defaults TRUE (OpenCE rasterizer/rasterizer.c:647), see LIGHTMAP_REDO 2.2; the combiner word 0x484B0A01 DECODED by Parity 2026-11-02 (rasterizer_xbox_environment.c :827 no self-illumination, :908 self-illumination; NV2A register-combiner layout, C reading, not run): reg8 = dot(expand(bump TEX0), expand(TEX3 cube-map lookup of a per-vertex vector, H: the incident radiosity direction)), no x2 / x4 / bias, negative lobe clamps to 0 = saturate(N.L); SPARE0 = lightmap texel (TEX2) x constant0, the final combiner (0x0A0F000C) multiplies them. Flag OFF gives dot of (1,1,1) with (1,1,1) = bump has no effect. Still OPEN before a bump-on-cliff fix: the vertex-shader source of the stage-3 vector, the value of constant0, final-combiner E/F/G (Parity can trace, post-image).
