# Chief armour: graphics (Dreamcast budget) recommendation

Written for: the lead (to present to her), dc-halo-parity (Xbox fidelity authority, will argue it), her pick.
Author: dc-halo-graphics, 2026-10-30. Written BEFORE reading parity's analysis, from the tags, the OpenCE source and the port's own docs/measurements.
Status: RECOMMENDATION ONLY. No code, no bake, no image. Her pick first.

## 1. What the tags and OpenCE say (confirmed)

`characters\cyborg\shaders\armor` (soso, a10 tag 1390): base map `cyborg`, multipurpose map `cyborg multipurpose`, reflection cube `cyborg reflection armor` (64x64 DXT1, mean 0.56 / 0.61 / 0.54: dull gold-green,
low contrast), perpendicular and parallel brightness 1, tints (1, 1, 1) (no fresnel change), change colour source `c` (the armour colour), detail map `detail corroded metal light` at scale 10,
detail function double biased multiply, detail mask = reflection mask, shader model flag 1 = detail after reflection. Visor: gold cube, parallel tint (0.447, 0.439, 0.561).
OpenCE rasterizer_xbox_models.c:2020-2330 (set_environment_shader_pixel_shader): per PIXEL, colour = base x detail x lighting + cube(R) x tint x multipurpose RED. RED is a sparse mask (mean 44.5 of 255, 58 % of the
texels under 30, only 2.3 % over 200; docs/archive/campaign/CAMPAIGN_PRESENTATION.md). The tint is the object's lightmap reflection tint (object_lights.c:2347-2353; default alpha 0.5). So on the Xbox the armour is mostly MATTE
base colour with small, narrow glints; the dark texels of the colour map reflect only where the RED mask is on. The scuffs (corroded metal detail) only appear where the reflection mask is on: they are
the same mask as the glints.

## 2. What the port draws and why it looks glassy / streaky

The port adds the reflection as a per VERTEX pass (the PVR has one texture a pass): sphere-map uv + a mask fitted per vertex (env_reflect.py, bounded least squares). Measured in docs/archive/campaign/CAMPAIGN_PRESENTATION.md for the
visor: per-pixel mask vs per-vertex mask rms 36.8 against a best constant 97.5; whole-pass error 10.4 (base mesh) down to 3.2 (16x tessellated visor). For the ARMOUR the mask error dominates: a 1134 to 2176
triangle body cannot follow a 512 x 512 mask of narrow bright bands, so the per vertex mask bleeds across whole triangles along the uv bands: VERTICAL STREAKS (her "lots of vertical lines") and reflection on the
dark parts that OpenCE leaves matte (her "black spots reflective"). The matcap reflection of BASIC / MEDIUM is the same idea with a chrome ramp: "glassy". The scuffs: the detail map is masked by the same RED, which the
port's detail pass refuses (detail_entry reason "mask", docs/archive/graphics/DETAIL_MAPS.md), so the armour has no damage at all.

## 3. Costs of what is there (from the docs, not re-measured)

- Visor tessellation alternatives: +1138 vertices, +2080 triangles, +39,872 B in the Chief blob (a10), chosen by OBJECT DETAIL (Fidelity and every cutscene = 16x visor + armour pass).
- Armour pass at the full level: an extra additive pass over the whole armour (every vertex drawn twice); sphere map 128 px + mips 43,696 B VRAM; per-frame transform of the Chief again.
- ARMOUR REFLECTIONS BASIC / MEDIUM: the matcap on the base mesh (cheap, no extra VRAM, looks like chrome).

## 4. Options (numbers are my estimates from the above; parity to check the look)

A. KEEP as is, fix the bleed: tessellate the armour so the per-vertex mask follows the bands (the visor needed 16x for rms 3.2: the armour is 20x the area): rejected on budget: +10,000+ vertices, over the Chief's whole triangle budget.
B. BAKE the reflection into the base colour texture (recommended): bake `cube mean colour x 0.5 x RED` (the per-texel mask, exactly OpenCE's term with the cube taken at its mean: the cube is low contrast) ADDED to the base map texels in the Chief's colour map. Result: per-texel mask, no streaks, dark texels with RED = 0 stay matte, zero extra passes, zero extra vertices, zero extra VRAM (same texture size). Cost: view dependence of the reflection is lost (the cube's variation: it is a dull low contrast cube); a build step (convert_bitmaps) plus the change-colour interplay (the armour colour is applied by the change colour tint: bake the sheen AFTER the tint, as the existing hero change-colour copies at data index 0xC0+ do, or keep it in a separate additive term only where the mask is on).
C. KEEP the pass but only at the MASK: draw the armour reflection as a second texture pass using the multipurpose RED as the alpha of the sphere pass (two textures need two passes on the PVR: the Chief drawn twice): +1 pass, +1423 vertices, +512 x 512 texture VRAM (up to 175 KB VQ 44 KB): per-pixel mask with view dependence. Acceptable only in cutscenes (VRAM and the pass cost are free there).
D. REMOVE the armour reflection entirely (keep the visor): the Xbox armour is mostly matte; the OpenCE glints are small. Zero cost, loses the sparse glints.

## 5. Recommendation (budget side)

1. Gameplay: option B (bake) for the armour, the visor keeps its own pass (it is small: 104 triangles, tessellated at Balanced and up). The glassy matcap on the Chief armour goes (BASIC / MEDIUM armour reflections become the baked sheen: no pass at all). It removes the streaks and the reflective black spots by construction.
2. Cutscenes: option B too; option C only as a later add-on if she wants the view-dependent glint in cutscenes (cutscene pools are empty: 175 KB and one pass are affordable there).
3. Damage / scuffs (her "missing armour damage"): the detail map is scale 10 over the uv, masked by RED (double biased multiply around 0.5, so near neutral): a bake into a 512 texture would need the detail at 2560 px across the map: the baked result keeps only the low frequencies (a faint mottling), not the scuffs. A bump bake (her key light L (0.55, -0.45, 0.70), strength 1.0, existing tool) of the DETAIL map on top of the mask gives a visible mottling at no cost; true high-frequency scuffs need a runtime detail pass (the existing ARMOUR DETAIL pass, extended to accept the mask per texel = the same cost problem as C). Recommendation: bake the low frequencies now, keep ARMOUR DETAIL pass as it is.
4. Diffuse tone ("darker forest green"): the colour is base x change colour (the armour colour, the player's) x lighting: check the lighting term, not the texture (the port's ambient 0.45 + 0.55 lit floor vs OpenCE's lightmap tint): parity to measure from the shots.

## 6. What I cannot tell without a render / the Xbox shots

- Whether the Xbox armour really shows reflections in the cutscene shot (the tint can be the scene's ambient reflection tint hs op = 1 1 1 1, F56, which would make the glints full strength there).
- The true base colour under the black spots: the colour map's own texels (the tag gives the map, not an off-white): I will report the texel values from the bitmap when we pick B.
- How much of her "glassy" is the matcap vs the visor.

## 7. Questions for parity (Xbox authority)

- Do the Xbox shots show view-dependent glints on the armour, or only a fixed sparse sheen? (decides B vs C)
- What is the Xbox armour's overall diffuse brightness vs ours (lighting model)?

## Option C in every baked scene (2026-10-30, her b6 boot; FEATURE_GAPS F73)

The per pixel mask pass (option C) was gated on the scene setting the hs model tint op, so the a10 x10 / x20 / x30 and a30 bridge scenes (no tint op) had only the baked, camera-independent reflection and no glint that moves with the camera. It now runs in every baked scene at (the reflection tint alpha - 0.5): the scene's tint when it sets one, else the object's own lighting sample (a10 x20 0.95, x10 cryo 0.79, x30 0.99; a30 bridge 0.5 = nothing beyond the bake). Gameplay is unchanged (baked only).

## The visor shares the armour's map (2026-10-30, her b6 x20 shot; FEATURE_GAPS F75)

The visor shader uses the same base map and multipurpose map as the armour, so the baked reflection (cube mean x 0.5 x RED) also lifted the visor's own dark texels (about 10 to 45) and the visor turned pale lemon instead of amber. convert_bitmaps.apply_reflection now leaves the visor parts' uv triangles (plus one texel) out of the bake; the armour bake is unchanged. Needs a bitmaps rebake of the maps that carry the Chief.
