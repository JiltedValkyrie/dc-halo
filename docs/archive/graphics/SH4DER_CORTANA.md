# SH4DER-CORTANA: cortana2, a steady hologram with a light in her chest that follows her breathing

> **Library layout (2026-10-26):** the chest core is now the holo effect of **SH4DER-CORE**, `third_party/sh4der-core` (`sh4der_holo.h`, `sh4der_holo_*`, `SH4DER_HOLO_*`; the breath tracker and the glint are its shared parts in `sh4der_core.h`, `SH4DER_BREATH_*`, `SH4DER_GLINT_*`). See [docs/archive/graphics/SH4DER_CORE.md](SH4DER_CORE.md). Paths below are the current ones; API names in the design sections are the pre-merge ones (`sh4der_core_*` is now `sh4der_holo_*`, `SH4DER_CORE_*` tuning `SH4DER_HOLO_*`, `SH4DER_CORE_BREATH_*` `SH4DER_BREATH_*`).

Status 2026-10-26: design + storyboard v2 (after her answers below) + host-tested library (lane B). **Not committed: on hold until she approves the storyboard.** No engine file touched; lane A waits for the lead's go.

Her request: use the energy sword's concept to make Cortana glow, with a light inside her (chest, centre of her mass). Keep the Xbox's opaque and translucent sections. She must NOT flicker or distort; she stays filled like that permanently. The glow may oscillate, but not flicker like the sword. Colour like the Xbox: violet-blue, bright cyan-white matrix strokes, dark opaque trim bands, translucent flesh. It is a `cortana2` switch.

**Her answers (2026-10-26):**
1. A build switch only, no menu row.
2. No timer: "Cortana's anim graph has breathing. Use that to determine brightness. Breath in max = brighter. Never off."
3. Keep the code rain.
4. The glint: "show me and I will decide" (storyboard top row, third panel); after seeing it: **"glint on"**.
5. The storyboard colour values for now.
6. **One Cortana everywhere**: this look replaces the current one on every map she is in (a10, b40, c40, d40: the Halo 2 package on both Halo 1 model names). Her other features stay as they are.

Storyboard: [docs/images/sh4der_cortana_storyboard.png](../../images/sh4der_cortana_storyboard.png), made by [tools/sh4der_cortana_storyboard.py](../../../tools/sh4der_cortana_storyboard.py) from her real Balanced mesh posed by her own idle clip. Its `core_weight` / `Breath` / `core_ref` are the reference maths the host tests pin.

## 0. What the sources say

### `cortana2` today

There is no `cortana2` in `src/`, `tools/` or `docs/` (grep, 2026-10-26). The switch is new: a compile-time kill switch `CORTANA2` (1 on) in `src/level.c` beside her other Cortana code, for every Cortana (`is_cortana_model_name`). No menu row (her answer 1).

### OpenCE / Halo 1 (`halo_enhanced`, b40 tags read with `tools/assets/halotags.py`)

| Thing | Value | Source |
| --- | --- | --- |
| Shaders | `cortana_he_hair`, `cortana_teeth`, `cortana_he_body`: all `sotr` transparent_generic, framebuffer blend **add**. Halo 1 has no opaque part on her. | mode tag 477 |
| `cortana_he_body` stages | Stage 0: code streams (`particle_stream` x5 / x4, sliding) masked by the body alpha; constant alpha **cosine 1.0 to 0.85, period 0.1 s**, times the sliding noise mask. Stage 1: + body map x white 1.0..0.867. Stage 2: x scratch alpha, scale x4. Stage 3: x colour cosine, **period 2 s**, between (0.20, 0.30, 0.25) and (0.20, 0.016, 0.50), scale x4: a teal-to-violet hue swing. | sotr tag |
| The flicker she dislikes | Stage 0's 0.1 s alpha cosine (10 Hz) and the sliding noise mask. The port today adds its own: `cortana_level` = 0.72 x (0.93 + 0.05 sin 2.3t + 0.025 sin 8.7t) (`src/level.c update_glow_time`). | |
| Light `he light` | Attached at marker **`body`**: node 6 `bip01 spine1`, offset (0.0098, 0.0010, 0), bind position (-0.0064, 0, 0.1348). She is 0.18 wu tall, so this is her chest. Radius 1.25, colour white (1, 1, 1), **flags 0 (not dynamic)**, lens flare `he lense flare`. | b40 `attachments.json`; ligh tag 488 |
| What that light does | `light_new` makes a light only for the dynamic bit or a lens flare; only the dynamic bit lights things. So in CE it **lights nothing**: it carries a lens flare. | OpenCE `objects/object_lights.c:851-918` (`light_new`), `:1143` |
| The lens flare | Reflection 0 is a quad of radius 0.025 wu x the flare's corona scale (4, 6): **0.20 x 0.30 wu, bigger than she is**. Soft flares bitmap 5 (32 px), tint (0.21, 0.48, 0.36) x brightness 0.4, added. Full brightness within 3 wu of the camera, gone past 6.5 wu; occlusion tested (radius 0.0075). | OpenCE `rasterizer/rasterizer_lights.c:983-990`, `:1054-1140`; lens tag |
| Draw order | `cortana_hack`: when the scenario flag is set and the model's node checksum is Cortana's, her transparent groups sort after every other transparent group and are never presorted. | OpenCE `models/models.c:981-989`, `rasterizer/rasterizer_transparent_geometry.c:492-500`, `rasterizer_xbox_transparent_geometry.c:3607`, `:3649` |

So her request "a light inside her, at her chest" is **the OpenCE spot**: Halo 1's own Cortana light sits on that marker.

### Her breathing (CONFIRMED from the tags; `tools/sh4der_cortana_storyboard.py idle_pose`, b40 `anims.pak`)

- Her Halo 1 graph `characters\cortana\cortana` (antr, the same in every map) has no breathing clip of its own. The breath is in her base idle `stand unarmed idle%1`: 90 frames (3.0 s), a loop in which only the spine moves.
  - `bip01 spine1` arches 8.5 degrees and back.
  - Marker `body` (her chest) moves 0.0013 wu forward of the pelvis and back.
  - Clavicles and neck stay still.
  - Chest forward = breath in; the peak is clip frame 35 (1.17 s).
- Her cutscene clips (b40 clip00..12, x20 and the rest) carry acting, not a clean breath: the spine leans with gestures, up to 30 degrees.
- Halo node quaternions are the inverse rotation: the matrix is the transpose of the usual one (the pose comes out upright only that way).

### Halo 2 (the model we draw; `01b_spacestation.map`, recorded in the decomp clone `docs/dce_notes/h2_cortana_shader.md`)

- All six materials use the template `shaders\shader_templates\transparent\cortana` (CONFIRMED).
- `cortana_alpha` alpha (CONFIRMED):
  - **1 = flesh** (mean 0.22, 0.23, 0.48).
  - **0 = the circuit trim bands** (dark, 0.05, 0.05, 0.10). The `trace_a` code is not in this map: it is a separate additive pass (`plasma_alpha`).
  - How the template turns alpha into opacity: see **How Halo 2 draws her** below (2026-10-27). The bands are **see-through**, not opaque: the dark look on the Xbox is the room behind her plus the bright code pass, not an opaque band.
- A colour constant **(0.41, 0.06, 1.00)** in `cortana_body`'s postprocess block: violet-blue, LIKELY her tint (the cache drops parameter names).
- No light on her in Halo 2.

### How Halo 2 draws her (read-only reading of `01b_spacestation.map`, 2026-10-26/27; recorded in the decomp clone `docs/dce_notes/h2_cortana_shader.md`)

| What | Halo 2 | Confidence |
| --- | --- | --- |
| Template passes | `shaders\shader_templates\transparent\cortana` has **5 passes**, in order: `z_prepass`; `transparent\cortana_default_transparent_one_sided` (the body); `plasma_alpha` (the code rain); `bumped_environment_additive`; `transparent_bloom` | CONFIRMED (tag names in the cache) |
| Body pass blend | **alpha blend** (SRCALPHA / INVSRCALPHA) by `cortana_alpha`'s alpha. Shader pass state block of the cortana spas (cache 0x807b08c4, implementation 0x807b0940, state block 0x807b0a74): blend flag bytes `3f 03 03` = alpha blend, against `3f 01` = additive in the additive passes | LIKELY (byte comparison, the field names are not in the cache) |
| Code rain pass | `plasma_alpha`, **additive**, scrolling `trace_a` | LIKELY |
| Alpha meaning | `cortana_alpha` alpha **1 = flesh** (about 55 % of the texels), **0 = the dark circuit bands** (about 25 %) | CONFIRMED (texel statistics) |
| So the bands are | **transparent** in the body pass; the rain adds over them | LIKELY (follows from the two rows above) |
| Depth | a `z_prepass` first: her nearest surface wins, her own far side is hidden | CONFIRMED pass name; its exact effect LIKELY |
| Body texture | `cortana_alpha` 512 x 512 | CONFIRMED |

**What the port does now (2026-10-27).** One alpha-blended pass (kind `alpha`, ARGB4444 VQ) with alpha = Halo 2 alpha x 0.55, and the code rain as its own additive pass (`rain_replay`, Balanced and up). Textures: 128 px for gameplay (every OBJECT DETAIL tier shares one tag: `custom_models.MAX_SIDE`), the 512 px twin in cutscenes (Balanced and up, pool permitting) and in the gallery.

**Remaining Dreamcast differences.**
- **No z prepass.** The PVR autosorts translucent pixels; there is no depth-only pass in the TR list, so her far side can show through her near side where both are translucent. Smallest adaptation: none yet for the body (a depth-only pass would cost a second submit of her strips). **Face (2026-10-27, FACE FEATHER in `tools/assets/h2_cortana.py`, bake only):** with teeth and eyeballs kept, her eyeballs, teeth, mouth pocket and lid folds showed through the 0.55 face skin. Halo 2's face is not more opaque by shader (`cortana_head` shares every constant with `cortana_body`; its texels are flesh: cortana_alpha mean 0.95 on the head island against 0.30 on the body); its z prepass hides them. The bake lifts the head island's alpha to 0.93 at the face front, feathered back to 0.55 toward the ears, neck and crown, and gives the eyes and teeth 0.93 (seen only through the lid and lip openings). Host render test: the face then matches the nearest-surface-only (z prepass) render; difference left: the face front is 93 % opaque, so the room shows through it less than through Halo 2's.
- **Rain not masked by the body.** Halo 2's rain pass reads the body map; a second PVR pass cannot read the first's alpha, so the rain adds over the whole body (`RAIN_GAIN` keeps it faint).
- **No `bumped_environment_additive` or `transparent_bloom` pass.** Not drawn (the chest core and CE's glint stand in for the glow).
- **Flesh alpha 0.55** is a tuning constant chosen from her shots; Halo 2's own opacity scale is not read.

### Port today (before cortana2)

One additive pass, ONE + ONE, no depth write (`level.c` `add_full`). Black adds nothing, so the dark trim bands are **holes**: the room shows through every band, and nothing on her is opaque. Her level shimmers (`cortana_level` above). That is the "Xbox vs ours" difference she pointed at (storyboard, top left).

## (a) Design

### The look: one alpha-blended pass instead of one additive pass

- **Texture (build time, `cortana2_texture`).** Made from Halo 2's `cortana_alpha` alone (corrected 2026-10-27 to match Halo 2's alpha-blend body pass):
  - **Alpha = Halo 2 alpha x 0.55** (`C2_FLESH_ALPHA`): the trim bands (H2 alpha 0) are **clear**, the flesh (H2 alpha 1) **0.55, translucent**.
  - **Flesh colour**: its colour x 2.58 (1 / BODY x 1.6) x a half mix of white and the H2 constant; toward the bands it blends by the H2 alpha into the bands' own colour (invisible at alpha 0).
  - **No code baked in.** The first bake (2026-10-26) made the bands opaque near-black with static `trace_a` strokes x 1.35: the bright blue spots on black. That doubled the runtime rain and is gone; the moving rain is its own additive pass (`rain_replay`), as Halo 2's `plasma_alpha`.
  - Texels with alpha < 0.1: **0 %** in the first bake, **27.6 %** now (the bands; Halo 2's own map has about 25 % at alpha 0).
  - Stored **ARGB4444** (VQ, the same size as today's VQ entry), with a 4x4 ordered dither against 4-bit banding. The 512 px cutscene entry gets the same bake.
- **Draw.** The TR list with SRCALPHA / INVSRCALPHA, texture MODULATEALPHA, instead of `add_full`. The PVR's autosort sorts her pixels against each other and the scene. So the bands show what is behind them, as on the Xbox, and the flesh shows 45 % of it.
- **No flicker.** The vertex alpha is constant (the fade only). `cortana_level`'s shimmer and CE's 0.1 s alpha cosine are not used.
- **No vertex distortion.** The effect writes colour only; positions are untouched.
- **Code rain** (`rain_replay`, Balanced and up) stays as it is (her answer 3).

### The chest core and the breath: `third_party/sh4der-core`

The sword's library is built on tubes and blockers that move. Cortana needs neither: she needs one still light whose strength follows her breathing. So the core is a small sibling library, `third_party/sh4der-core`, in its own folder (`third_party/sh4der-core` is the sword session's). It uses the same falloff, SH4DOW-DC's column feather.

- **Load time, per vertex.** weight = round(63 x falloff(|bind position - chest|, 0.010, 0.055)), one byte.
  - The chest is marker `body`'s bind position (-0.00642, 0, 0.13477).
  - Her chest vertices ride node 6 like the marker, so the bind distance holds when she moves.
- **Per frame: the breath.** It is read from the pose the game already skins her with.
  - raw = (marker `body` - pelvis origin) . pelvis forward axis. This is `sh4der_breath_raw`: one dot product; the pelvis's local y is her forward.
  - `sh4der_breath_push` remembers the last 90 frames (one idle loop) and returns breath = (raw - their middle) / their range + 0.5, clamped to 0..1.
  - The range is at least 0.0013 wu (the idle's travel), so standing still is not read as a deep breath.
  - In the idle loop the breath is exactly 0 at breath out and 1 at breath in.
  - In a cutscene, a lean reads as a breath and settles within 3 s of holding the pose.
  - No clock anywhere. With no pose (a frame drawn in the bind pose), breath = 0.5.
- **Per frame: the table.** 64 entries: level(w) = min(1, (0.90 + 0.10 breath) x 0.62 + (0.60 + 0.40 breath) x 0.40 x w / 63), in grey; alpha = the fade.
- **Per vertex.** colour = table[weight]: one load, in place of today's flat `brightness x cortana_level`.

**The numbers** (storyboard curves):

| | breath out | breath in |
| --- | --- | --- |
| body away from the core | 0.558 | 0.620 (+-5 % around 0.589) |
| chest centre | 0.798 | 1.000 |
| alpha | 1.00 | 1.00 (constant) |

- **Never off.** At breath out the core keeps 0.60 of its strength, and the chest is still 0.80.
- The texture is baked 1 / 0.62 brighter, so at breath in the body shows the texture as painted.
- The core adds white (the CE `he light` colour); the violet comes from the texture.

### The light on the world

- **OpenCE: none.** `he light` is not dynamic, so CE lights nothing with it. cortana2 keeps that: the light is inside her.
- **CE's glint** (the lens flare, table above) is OpenCE behaviour that the port does not draw: there is no lens-flare renderer for objects.
  - It is a faint teal haze over her and the room behind her. The storyboard's third top panel shows breath in, without (top) and with (bottom) it.
  - **On (her answer 4).** One additive quad at marker `body`: half size 0.10 x 0.15 wu, CE's soft flares bitmap 5 tinted (0.21, 0.48, 0.36), brightness `sh4der_glint(depth, fade)` = 0.4 within 3 wu, fading to 0 at 6.5 wu. 4 vertices, 2 KB of VRAM (32 px ARGB4444).
  - **Dreamcast adaptation (occlusion).** CE tests the flare's visibility with a GPU pixel-count query on a small quad (radius 0.0075), then fades the whole flare. The PVR has no occlusion query. Smallest change: the quad is drawn 0.0075 wu toward the viewer (CE's own occlusion offset), depth tested against the world, no depth write. A wall in front hides the glint per pixel instead of fading all of it. Her own body does not hide it (she writes no depth), as in CE, where the test quad sits in front of the marker.
  - Billboard: the quad faces the camera, upright in screen space. CE rotates it by the corona rotation function (`none` in this tag, so 0) plus a 30 degree rotation offset (reflection 0). The port keeps the 30 degrees.
- Not proposed: lighting the room from her. That would be a departure; CE does not do it.

### The colour against the Xbox

The storyboard's top-right panel holds the swatches:
- The H2 flesh mean (0.22, 0.23, 0.48) is a dim lavender.
- The H2 constant (0.41, 0.06, 1.00) is the violet-blue.

The flesh gain (1.6 over 1 / BODY) and the tint mix (0.5) are tuning, set by eye against her Xbox description. They are build-time constants in the texture bake, not engine code.

## (b) Storyboard

![storyboard](../../images/sh4der_cortana_storyboard.png)

- **Top row**, left to right:
  1. The port today: additive, the trim bands are holes, and the grid shows through all of her.
  2. The fill classes: orange = trim (clear since 2026-10-27; opaque in the first storyboard), blue = flesh (translucent), and the chest core with its inner / outer circles at marker `body`.
  3. The glint: breath in, without (top) and with (bottom) CE's lens flare.
  4. Colour swatches: the H2 texture, the H2 constant, the cortana2 flesh at breath out and in, the trim, the strokes, CE's light and glint.
- **8 frames** across her idle clip (frames 0, 11, 22, 34, 45, 56, 68, 79 of 90). Her real Balanced mesh (1738 triangles, 1719 vertices) is posed by the clip, over a lit grid.
  - The bands show the grid (clear since 2026-10-27); the flesh shows it at 45 %.
  - The chest brightens as she breathes in and dims as she breathes out.
  - The labels give the breath and the chest / body levels.
- **Curves** over the clip:
  - the chest's forward offset (0.0013 wu travel)
  - the breath (0..1)
  - the chest level (0.80..1.00)
  - the body level (0.558..0.620)
  - the alpha (flat 1.00: no flicker)
  - today's `cortana_level` (dropped)

## (c) Budget (per Cortana on screen; she is one at a time in every scene today)

| Item | Cost |
| --- | --- |
| Polygons, PVR | The same triangles in one TR pass, alpha blend instead of add: no change in polygon count or fill. The code rain is unchanged. |
| VRAM | ARGB4444 VQ is the same size as today's VQ entry (128 px gameplay, 512 px cutscene): 0 B. The glint: +2 KB. |
| Glint | One quad (4 vertices, 2 triangles) in the TR list, additive; one marker transform and `sh4der_glint` a frame. |
| CPU per vertex | One table load replaces the flat colour multiply: about 2-3 cycles, under 6k cycles (30 µs) for Fidelity's 1877 vertices. |
| CPU per frame | The breath: one marker transform, a dot product and the tracker's 90 compares. The table: 64 multiply-adds. Under 2 µs. |
| CPU at load | The weights: one distance test a vertex, about 40 cycles. 1877 vertices = 0.4 ms, once, and again on an OBJECT DETAIL tier change. |
| RAM | Weights: one byte a vertex for the tier drawn (1877 B at Fidelity; 5129 B if all three tiers are kept). The frame table: 272 B. The breath tracker: 364 B per Cortana placement. The library allocates nothing and has no globals. |
| models.pak | The texture entry changes format, not size. No new record field. |

## (d) Tests, lanes, integration

**Host tests (lane B, now).**
- `third_party/sh4der-core/test/holo_test.c` checks:
  - the storyboard's weights and table entries at fixed points and breaths
  - the breath tracker over a breathing chest that then leans
  - that the table never gets darker with more weight or more breath
  - the fade: alpha only, clamped, NaN
  - bad params
  - the loop
  - It runs on plain C and on the SH4ZAM path. FSRRA's square root of 0 is guarded: the core test comes before the root.
- `tests/test_sh4der_core.py` checks:
  - both builds
  - C against Python `core_ref` / `core_weight` / `Breath`: 61 breaths x 64 entries, 1728 grid weights within one step, 400 tracker frames
  - the real idle clip's breath: peak at frame 35, 0.0013 wu of travel (skipped without a built b40)
  - the header against the storyboard constants
  - the README: its table, its prototypes compile, no secret words
  - standalone includes

**Lanes.**

| Lane | Files | When |
| --- | --- | --- |
| B (now, not committed: her hold) | `third_party/sh4der-core/**`, `tests/test_sh4der_core.py`, `tools/sh4der_cortana_storyboard.py`, `docs/images/sh4der_cortana_storyboard.png`, this doc | done |
| B (after her yes) | `tools/assets/h2_cortana.py`: the `cortana2_texture` bake as the package texture, ARGB4444, gameplay and 512 px entries; the glint tile (CE soft flares bitmap 5, 32 px) as a second part-less extra. `tools/assets/custom_models.py` / `apply_preferred_models.py`: a material kind `alpha` for the 4444 entry. Their tests. Then a pak rebuild of a10, b40, c40 and d40. | after her yes |
| A (after the lead's go) | `Makefile`: OBJS + include for sh4der-core. `src/level.c`: the `CORTANA2` switch; the TR alpha header for her parts instead of `add_full`; the weights at model load and tier change; per placement, a breath tracker fed from its node matrices (pelvis, spine1 + marker `body`); the table once a frame; colour = table[weight] where `cortana_level` is used today (mesh path); the glint quad at marker `body`. `src/credits_text.c` + its test, only if a line is wanted (the SH4DER-DC line covers it). | after the go |

**Revised runtime plan (lead's review, approved 2026-10-26; supersedes the 90-frame tracker and the 64-entry table above for the engine).** Every maths step uses SH4ZAM (AGENTS.md "SH4ZAM first"); the names below are checked against `third_party/sh4zam/include`.
- **Weights, on the fly in the post pass** (no buffer, no tier-change hook), per vertex from its bind position:
  - d2 = `shz_mag_sqr3f(x - cx, y - cy, z - cz)`;
  - x = `shz_saturatef((outer2 - d2) * inv)`, inv = `shz_invf_fsrra(outer2 - inner2)` once per model;
  - w = x * x * `shz_fmaf(x, -2, 3)` (smoothstep on d²: no square root; not `shz_smoothstepf`).
- **Colour:** level = `shz_fminf(1, shz_fmaf(k, w, a))`, with a = (0.90 + 0.10 b) x 0.62 and k = (0.60 + 0.40 b) x 0.40 once per frame (b = breath). One fmac and a min per vertex.
- **Breath:** her own 2-slot table {placement, ema, last}, read straight from her skeleton (`skin[]`), independent of any other per-placement state.
  - raw = `shz_dot6f(cx - ox, cy - oy, cz - oz, fx, fy, fz)`: the chest marker minus the pelvis origin, dotted with the pelvis forward axis.
  - ema += (raw - ema) x `shz_fminf(1, shz_divf(dt, 3 s))`, with dt in game time (a pause gives dt 0: frozen).
  - breath = `shz_saturatef(0.5 + (raw - ema) x (1 / 0.0013))`.
- **Glint (a later step after the base look):** brightness = 0.4 x `shz_saturatef((depth - 6.5) x (1 / (3 - 6.5)))` x `shz_saturatef(fade)`; billboard corners with `shz_fmaf`.
- **Rain order:** the rain replay is nudged toward the camera (1/w x (1 + 2^-12)), so the PVR's autosort always draws it after her alpha-blended body (alpha then add does not commute). Needs her real-hardware boot check.
- Where a square root is still needed it is `shz_sqrtf_fsrra`, behind the core test (`d2 <= inner2` first: FSRRA's root of 0 is NaN).

**HARD RULE: the package and the engine ship together (her rulings 2026-10-26: "she will always have the new look going forward").**
- `src/level.c` today spots her look by "Cortana and additive". A cortana2 package (alpha material, glint extra) without the engine's CORTANA2 code would lose her code rain and her own glow and be shaded like any solid character.
- So `tools/assets/apply_preferred_models.py require_cortana2_engine` (the preferred-models build step) refuses:
  - a cortana2 package while `src/level.c` lacks the switch `#define CORTANA2 1` (one regex, `^\s*#define\s+CORTANA2\s+1\b`);
  - once the switch is in, any Cortana package without the cortana2 look (the old additive one).
- The build stops with the reason; nothing is written. Tests: `tests/test_h2_cortana.py` (`test_hard_rule_*`).
- The rebuild of a10 / b40 / c40 / d40 therefore goes in the same image as the lane A change, never before or after it.

**Credits.** `SH4DER-DC Copyright (c) 2026 Jilted Valkyrie`, as for the sword.

## Hair (option A: Halo 2's own hair keyframes, no physics; her pick 2026-10-27)

**What Halo 2 does (read off `01b_spacestation.map`; recorded in the decomp clone `docs/dce_notes/h2_cortana_hair.md`).**
- CONFIRMED: she has no physics model, no collision model and no cloth or antenna widget. Her hair moves only by skeleton keyframes. Her 12 hair
  bones are 35-40 (`hair_{l,r}_{back,bangs,mid}1`) and 44-49 (the `...2` children): six chains of two, and every one of her 31 clips has rotation tracks on them.
- CONFIRMED: the jmad animation data layout, read on her graph:
  - jmad blocks: +0x0C nodes (32 B), +0x2C animations (108 B), +0xAC resource groups (20 B).
  - animation element: +0x14 frames, +0x24 group, +0x28 offset in the group, +0x42 default data size u16, +0x48 animated data size u32. The default
    data, the animated data and 72 B of node flags fill the group exactly.
  - codec header (32 B): type, rotation, translation and scale counts, two floats, then offsets and strides.
  - type 1 (the default / still data): int16 x4 per rotation, /32767.
  - type 3 (animated): one track per animated node, int16 x4 a frame, track stride = frames x 8, translations after the rotations.
  - The quaternions are the render model's convention: her still eye and toe tracks equal the bind rotation within 0.02 degrees.
- Not decoded: the keyframe codecs (types 4, 6, 8). Most of her idles and posings use them, but one clip is enough for the loop.
- LIKELY: 30 animation frames a second (Halo 2's 30 Hz tick).
- Her idle `combat:unarmed:idle:var0` is codec 3, 100 frames, and loops: frame 99 equals frame 0 within 0.07 degrees.
  - Relative to the head, the root bones sway 0.4-0.7 degrees and the tips 1.8-2.6 degrees about a steady hang of 2-10 degrees off the bind.

**DCE (`tools/assets/h2_cortana.py hair_overlay`, `custom_models.hair_section`, `src/level.c` `CORTANA_HAIR`).**
- The bake (`hair_overlay`):
  - Per hair bone and frame: its rotation relative to the head, as the head-frame turn from its bind orientation.
  - The bones of each Halo 1 hair node (`BONE_MAP`: both back chains -> 26 `frame hair back`, bangs -> 27 `frame hair front`, left mid -> 28,
    right mid -> 29) are averaged, weighted by their skin weight in her mesh.
  - The loop's own mean is taken out. The 2-10 degree hang is not kept, so the hair rests where the approved package puts it and only the motion is added.
  - The turn is carried into the Halo 1 bind model space through the head's bind frame.
  - Each node turns about the bind origin of its Halo 2 root bones, put in Halo 1 space the way their vertices are.
- The loop:
  - 99 frames = 3.3 s, resampled to 50 keys (15 Hz).
  - Peaks: back 1.23, front 0.96, left 1.46, right 1.30 degrees.
  - 6 degree cap: the bake stops above it, and the runtime refuses the section.
- The data: package `hair.json` (4.4 KB of text), turned into the DCMD HAIR section by `apply_preferred_models`.
  - Size: 1680 B (16 B header, 16 B per node, 4 x 50 x 8 B keys).
  - It is found through a part-less, bitmap-less shader record: flag bit 19, `MODEL_SHADER_HAIR`, with permutation = offset / 32. Bits 0..7 are all taken.
  - The gallery's id renumbering does not touch the record's permutation and flags.
- Check against Halo 2 (her 158 hair vertices, relative to the head, about the loop mean): Halo 2 peaks at 0.00066 wu and the DCE loop at 0.00063 wu.
  The DCE mean is a little higher (0.00019 vs 0.00014 wu), because one Halo 1 node moves a whole chain rigidly.
- Runtime (`cortana_hair_apply`):
  - Sampled on the texture clock, so a pause freezes it.
  - Two keys are blended with `shz_quat_nlerp`, and the turn matrix comes from `anim_mat_from`.
  - skin[node] = skin[node] x turn (`anim_mat_mul`, XMTRX), so the loop rides every clip, cutscene and viewer pose.
  - It is applied once per fresh pose: in `draw_models` right after the pose (before the matcap copy, never on a copied pose), and in the viewer in `gallery_pose`.
  - Cost: 4 nodes x (an nlerp, a quaternion to matrix, a 3x4 multiply), about 2 µs a frame per Cortana. RAM: the 1680 B stay in her model blob.
- Honest scale: it is subtle. The hair tips move at most 0.00066 wu, about 2 % of her head height (0.029 wu). That is what Halo 2's idle does.
  Option B (a simulated sway in the viewer) is a separate, later step.
- Rebuild: `python tools/assets/h2_cortana.py`, then the preferred-models step for a10 / b40 / c40 / d40 (her package gains `hair.json`; its hash
  changes, so `apply_preferred_models` rebuilds her model). Tests: `tests/test_cortana_hair.py`, `tests/test_custom_models.py` (HairSection),
  `tests/test_h2map.py` (AnimationCodecs), `tests/test_h2_cortana.py` (the real-data loop).

## Open for her / the lead

1. Her yes to commit (her hold).
2. The lead: the lane A go, and the pak rebuild of a10 / b40 / c40 / d40 after her yes.
3. Tuning after the first dev image: flesh gain 1.6, tint mix 0.5, flesh alpha 0.55, the breath's body swing (+-5 %) and core swing (0.60..1.00).
