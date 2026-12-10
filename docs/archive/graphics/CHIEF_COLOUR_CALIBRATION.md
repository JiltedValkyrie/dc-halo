# Chief colour calibration against the Xbox (PLAN, for sign-off, nothing coded or baked)

Written for: her (via dc-halo-lead), dc-halo-graphics (they implement the bake and the lighting side), dc-halo-parity (measurement and analysis).
Status: PLAN 2026-10-30. design ruling (via lead): "Yes make it colour-accurate. This is THE hero asset. It has to look like exactly Xbox in a still frame." Tracker: docs/plans/FEATURE_GAPS.md F60 (rows 1, 3, 4, 15). Related: docs/archive/graphics/CHIEF_ARMOUR_PARITY.md (shader and reflection), docs/archive/graphics/CHIEF_ARMOUR_GRAPHICS.md (budget).
OpenCE authority: the armour colour is decided by `rasterizer/xbox/rasterizer_xbox_models.c` (shader path), `rasterizer/xbox/rasterizer_xbox.c:1179` (`rasterizer_set_model_lighting`), `objects/object_lights.c:2361-2424` (`build_distant_lights`, already ported in src/objlight.h) and the biped tag's change colours.

## 1. One finding first: the true Xbox base colour is NOT the darker forest

- The Xbox base colour is the biped's change colour. `characters\cyborg\cyborg` has change colour 2 with one permutation (weight 1) = (0.341, 0.404, 0.145). convert_bitmaps' tint table already uses that value (graphics' README: "Change colour (0.341, 0.404, 0.145) via convert_bitmaps.tint_table"). So the shipped base tint IS the OpenCE value.
- The "darker forest" (0.26, 0.36, 0.17) is `outpost_mark_vi_f.FOREST`, her approved colour for the OUTPOST Mark VI (2026-10-25). It is not an OpenCE value. Using it for the campaign Chief would be a departure, and the stills say the wrong direction: ours already matches the Xbox value (0.35 vs 0.35), a darker tint would go below it; the gap is saturation (0.24 vs 0.15) and the glints (0.1 % vs 1.2 % of pixels over 0.7).
- What makes the Xbox pixel greyer and "forest dark in the shade" is the reflection add, the lighting colours, the pale worn edges and the detail, not a different base. Calibration therefore works on those, with the base tint kept at the OpenCE value unless the numbers below prove it wrong. Her "darker forest green" reading is a perception of the final pixels, which we can match without changing the tag colour.

## 2. The colour pipeline on both sides (traced)

| stage | Xbox (OpenCE) | ours | status |
| --- | --- | --- | --- |
| base map | `cyborg` 512 DXT1: silver / white plates, black undersuit; sRGB direct, no gamma | the same bitmap, VQ + mips 89 KB (a 2 KB codebook of 256 colours per 4 x 4 block set) | CONFIRMED: quantisation error unmeasured |
| paint | base x lerp(1, change colour, multipurpose BLUE mask); change colour (0.341, 0.404, 0.145) | `convert_bitmaps.apply_tint`, per-texel BLUE mask, same colour | CONFIRMED |
| light | per VERTEX: ambient + 2 distant lights + point lights, constants from the object's lightmap sample: ambient = lightmap x 0.4 + 0.03; light 0 = lightmap colour along the radiosity normal; light 1 = diffuse x brightness along the surface normal; coloured | `src/objlight.h` ports build_distant_lights (grid under the object); the draw (level.c draw_part, base pass) forms `shade = (0.45 + 0.55 x lit) x brightness`, written to r = g = b (monochrome), `lit` from one light vector | CONFIRMED by graphics (source): with a placement light grid (c40 has one) the Chief takes the coloured PV_LIT path, x OBJ_LIGHT_GAIN 1.6; the mono shade is the no-grid fallback. OBJ_LIGHT_GAIN is a port constant (see section 5) |
| reflection | cube x (reflection mask R x tint): gameplay tint = lightmap tint (alpha about 0.5), cutscene op = 1.0 (c40 sets it); added after the lit diffuse; detail x2 after | gameplay: matcap / per-vertex sphere pass; Option 1: baked at 0.5 per texel + cutscene mask pass at the op strength | PLANNED (Option 1) |
| detail | 2 x detail(corroded 128 px x10) x (diffuse + reflection), masked by R | runtime ARMOUR DETAIL layer per vertex mask | CONFIRMED difference |
| fog | in the pixel final combiner, planar / atmospheric | PVR fog table | not compared |
| output | 32 bit framebuffer, no gamma stage, video capture to PNG | 565 framebuffer (dither?), PVR texture x vertex colour modulate, no gamma stage | CONFIRMED neither side has a gamma stage; the capture of the Xbox is video compressed |

Verified numbers: IN-GAME stills (images 36 / 37, c40 opening, armour region, indicative): Xbox rgb 0.31 / 0.35 / 0.30, hue 107, saturation 0.15, value 0.35, luminance std 0.174, 1.2 % of pixels over 0.7; ours rgb 0.27 / 0.35 / 0.27, hue 119, saturation 0.24, value 0.35, std 0.146, 0.1 % over 0.7. (Graphics' study renders, mono shade, not comparable in value: current sat 0.32 / value 0.28, baked variants sat 0.42 / value 0.25.)

## 3. The measurement (define once, use for every pair)

1. MATCHED STILLS. Same scene, same tick, same camera, Xbox capture and DC capture (a real DC or Flycast screenshot, the scaler off). Pairs wanted from her (via lead): the c40 opening pair maintainers gave (images 36 / 37: different camera and a vortex tick, so only a first pass); a close shoulder / chest / helmet / visor / undersuit shot in a gameplay area (a30 start) and in a cutscene; the Chief in a10 x20 (Xbox vs DC), same frame; one first person hands shot. A neutral frame element in both (HUD, sky, a known white) lets us check the capture's black and white level before any gain is applied.
2. REGIONS, sampled by region ID not by eye: armour plates (mid green), plate edges / trim, undersuit (dark), visor (gold), black detail parts, boots, arms. Method: graphics' software raster (env_reflect.render_pass) draws the Chief's mesh at the still's camera pose with a flat colour per region (the region ID from the multipurpose masks and the base map's dark parts); I sample the Xbox still and our still under those masks (a manual pose fit, error about 3-5 px at the plate edges: edges are excluded by a 3 px erosion).
3. METRICS per region: mean sRGB (0..1) and mean linear, HSV (hue, saturation, value), luminance std, share over 0.7 (the glints), CIE76 delta E in Lab of the means, per channel difference. Noise floor: the Xbox capture is video compressed (chroma subsampled), so about 3 delta E of noise is expected; any claim below that is not a measurement.
4. TARGETS (proposed): plates under matched lighting <= 6 delta E, undersuit <= 10 (dark values are noisy), visor <= 8, glint share within a factor 2.

## 4. Where the difference can come from (what to separate)

TEXTURE-LEVEL (a bake can fix, scene independent): the reflection add (desaturates, adds the pale cast on the plates), the pale worn edge (the paint mask B is soft at plate edges: check B's edge ramp in the bake), the VQ quantisation of the 512 map, the baked reflection strength (0.5 gameplay).
LIGHTING-LEVEL (scene dependent, a texture cannot fix it for every scene): the ambient floor (0.45 vs about 0.1-0.4 x the lightmap), coloured vs monochrome light, the lightmap tint in the room (the c40 Index room has coloured emitters), the light direction count (OpenCE 2 distant + points; ours 1).
OUTPUT-LEVEL: PVR vs Xbox output, dithering, 565 banding.
Procedure: (a) build the Xbox pixel model in Python for the Chief's regions from the data (base x paint x (ambient + light0 + light1) + reflection, detail) with the c40_c object light grid sample (bsp/c40_c.dcl) at the Chief's position; compare with the Xbox still: this validates the model per region (residual 1). (b) Run the DC pipeline mimic (graphics' software raster with our shade, our baked texture, our quantisation) under the SAME light sample; the difference to (a) is the DC departure (residual 2): texture-level or lighting-level. (c) a real DC capture of the same frame gives residual 3 (PVR, dither): report it separately.

## 5. Calibration proposal

- Keep: OpenCE change colour for the Chief; reflection per Option 1; detail as is.
- Lighting level first, but value is already matched (0.35 vs 0.35): the remaining lighting questions are the colour of the light (saturation) and OBJ_LIGHT_GAIN 1.6 (a port constant; OpenCE has none for objects, the claim that OpenCE scales world and objects by the same lightmap gain is not source verified: the NV2A vertex program is not readable): confirm the Chief's vertex light path; it is NOT monochrome in c40 (graphics: the placement light grid exists, so the Chief takes the coloured PV_LIT path with OBJ_LIGHT_GAIN 1.6, a port constant that keeps the object / world brightness ratio of the BSP's lightmap gain 1.6, docs/archive/campaign/CAMPAIGN_PRESENTATION.md); the value already matches the Xbox, so the lighting change is only for where the grid is missing: if the Chief ever falls back to mono, route the Chief through `objlight_vertex_colour` (ambient + 2 lights, coloured) as OpenCE forms it. This is a lighting model change in `level.c` (graphics) and the only one that matches the Xbox in every scene.
- Then per-region TEXTURE corrections only for what the model leaves: gains per region ID (plates, trim, undersuit, visor), applied in convert_bitmaps after the tint and the Option 1 reflection bake, as a 3-channel multiplier per region mask (not a flat tint); the values come from residual 2 averaged over all matched pairs, and each is reported with its residual before and after.
- Verification: a software render of the DC pipeline mimic AND a real DC capture, per region delta E before and after, on stills maintainers have not seen used for the fit (hold out one pair).
- Limits stated up front: lighting differs per scene, a texture gain is correct for one lighting; PVR output / dither / 565 banding set a floor of a few delta E; the Xbox capture's compression sets a floor of about 3.

## 6. Split and bake list

- Parity (me): the measurement design, region-ID sampling, the Xbox pixel model, residuals, the per-region gain proposal, the stills side by side with the numbers for verification.
- Graphics: the ID render at the still's pose, the DC pipeline mimic, confirmation of the Chief's light path in level.c, the lighting change (if monochrome), the bake of the corrections in convert_bitmaps.
- Bake list (AFTER her sign-off on the side by side stills): the Chief colour maps for all maps (the tint copies at data index 0xC0-0xEF, the Option 1 reflection bake already agreed, the region gains), the cutscene mask pass 256 px RED mask entry (already planned with graphics). No other bake. No bake before her sign-off.

## 7. Open and unverified

- Whether the Chief draw uses the monochrome `shade` (HYPOTHESIS, needs graphics' confirmation).
- Whether the c40 cutscene Chief's change colour is the biped's default (the scene's object may override: read the scenario's cutscene object colour before any gain).
- The matched pairs do not exist yet apart from images 36 / 37 (different camera and tick).
- Nothing booted; nothing measured on a DC capture yet.

## 8. First look: her six-row collage (direction only, 2026-10-30; not lossless, different poses)

Regions measured in the collage (lit pixels, armour box per row; indicative; the originals named in docs/archive/graphics/CAPTURE_PLAN.md are still needed before any number goes to a bake):

| row | Xbox: value / saturation / share over 0.7 / p95 | DC: the same | reading | cause class |
| --- | --- | --- | --- | --- |
| a30 bridge | 0.31 / 0.17 / 1.0 % / 0.63 | 0.24 / 0.31 / 0.09 % / 0.34 | DC darker (-23 %), more saturated, no highlights | LIGHTING (object light too low here) + REFLECTION (no sheen; this scene does not set the reflection tint op, so Option 1's cutscene pass will not apply: only the baked 0.5) |
| a10 cryo | 0.32 / 0.11 / 2.0 % / 0.63 | 0.21 / 0.08 / 0.0 % / 0.33 | DC much darker (-34 %), same grey saturation, no highlights | LIGHTING mostly (value); a10 is frozen (x10 stays b10): a lighting change here needs confirmation |
| x20 bridge | 0.35 / (warm bg) / 2.8 % / 0.69 | 0.32 / 0.10 / 0.9 % / 0.58 | value close (-9 %); DC greener, darker plates, Xbox plates silver-grey with bright worn edges | ARMOUR: reflection add + wear (pale edges); lighting nearly right |
| x30 lifepod | hue 26 (orange), saturation 0.49 / value 0.23 | hue 59, saturation 0.23 / value 0.21 | same brightness, WRONG LIGHT COLOUR: Xbox Chief is lit orange-brown by the lifepod light, DC is cool grey-green | LIGHTING COLOUR (coloured scene lights / lightmap hue), not the armour |
| b30 first person | pistol near white (p95 0.90), gloves with a blue sheen, green sleeve visible | pistol grey (p95 0.78), gloves flat black | DC weapon and hands darker | LIGHTING: found: the weapon tags carry the object flag `artificially bright` (pistol, assault rifle, plasma rifle, plasma pistol: flags 4 = bit 2), OpenCE brightens their lighting (object_lights.c:2414-2419: ambient +0.2, light 0 +0.3, light 1 +0.2, reflection tint +0.5, brighten_real_rgb_color :1676) and the first person hands belong to that weapon; the port passes flags 0 to objlight_object (level.c:11250, 11257), so OBJLIGHT_BRIGHTEN is never set |
| a50 night | blue-cyan ground, dark | purple cast | not the Chief: scene colour (fog / ambient hue) | outside this audit: flag for the fog / lightmap colour check |

The a30 bridge panel (rainbow slab vs thin blue readout) is the family A holo panel: the unmasked layered path (readout noise tile added over the whole quad), already F60 row 8 / docs/archive/graphics/HOLO_PANEL_BAKE.md.

Per-row verdict on the lead's eye read: (1) confirmed for a10 cryo and a30 bridge (darker, no sheen), mostly lighting for value and reflection for the sheen; x30 is a light COLOUR difference, not darkness. (2) confirmed: x20 DC is greener and flatter: armour wear and reflection, not lighting. (3) confirmed: DC first person reads black; the cause found is the missing artificially-bright flag (lighting), plus the reflection sheen of the hands shader. (4) confirmed, known.
Fix for the brighten flag (one place each, for graphics): export the object definition flag bit 2 per model (models.json / the model header), and pass `OBJLIGHT_BRIGHTEN` from placement_lighting / the first person light (level.c:11250 / 11257 and the first-person light at ~15477) when the model has it. Lighting-level, applies to every held weapon and the hands; weapons only, the cyborg biped has flags 0 (not brightened). Needs a models bake or a load-time table (the flag is in the tag).

## 9. Provenance of the reference crops (2026-10-31, after host PC vs Xbox post, images 54 / 55)

Measured on her known pair (tweet: left PC, right original Xbox) and on every reference crop used above (armour plates, lit pixels):

| crop | plates value / saturation | over 0.7 | sharpness (mean abs neighbour diff) | verdict |
|---|---|---|---|---|
| known PC (tweet left) | 0.39 / 0.23 | 2.8 % | 0.026 | PC |
| known Xbox (tweet right) | 0.37 / 0.24 | 1.4 % | 0.018 | Xbox |
| collage "XBOX" x20 bridge | 0.38 / 0.25 | 2.5 % | 0.027 | **PC** (same framing and pose as the tweet's PC image, PC sharpness) |
| collage "XBOX" a30 bridge | 0.36 / 0.16 | 2.0 % | 0.015 | probably Xbox (soft video capture) |
| collage "XBOX" a10 cryo | 0.37 / 0.18 | 3.9 % | 0.014 | probably Xbox |
| collage "XBOX" x30 lifepod | 0.19 / 0.30 | 0.0 % | 0.005 | probably Xbox (dark, soft) |
| collage "XBOX" b30 first person | 0.36 / 0.11 | 7.5 % | 0.007 | probably Xbox |
| image 36 (c40 opening "Xbox") | 0.32 / 0.17 | 0.6 % | 0.013 | probably Xbox |

Consequences: every x20 target (plates silver-grey with chrome highlights, value 0.35, dE rows) rests on a PC capture and is WITHDRAWN as an Xbox target. The a10 / a30 value gaps (-34 % / -23 %) and the x30 light colour rest on probable Xbox captures: PROVISIONAL until a known-Xbox capture of the same scene. The chrome / reflection reasoning itself does not rest on the crops: it comes from the OpenCE source (the cutscene reflection tint op, rasterizer_xbox_models.c:2155-2175) and stays; the known Xbox image shows less chrome than the PC one, so its STRENGTH must be judged on Xbox captures only. OpenCE (the Xbox build) remains the authority. She likes the current (b8 / b9) Chief: no change requested.
