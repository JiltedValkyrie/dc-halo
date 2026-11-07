# Detail maps on BSP surfaces

Status (2026-10-16): coded, host tests pass, `out/halo-dce.elf` links. Not booted. The a30/b30 assets have not been rebuilt
yet, so `.dcb` files on disk are still v4 and draw no detail. Fill-rate is not measured. This is campaign validation item
VIS-08 ("coarse repeated floor texture", [docs/archive/campaign/CAMPAIGN_VALIDATION.md](../campaign/CAMPAIGN_VALIDATION.md)).

Later the same day: VIDEO > MORE > DETAIL DISTANCE drives real-detail cutoff, BUMP MAP separately drives the PoA fallback,
both layers fade out instead of cutting off, and opaque model shaders (`soso`, boulders, pine trunks) get detail from a DCMD v2 table (sections below). Also coded, not booted;
`models.pak` must be rebuilt as v2 (and cards rebaked, the model CRC changes) before object detail shows.

Halo's environment shaders (`senv`) multiply the base map by up to three tiling detail maps. Up close they add grain that the
128 px base map lacks. The port drew none of them before this change.

## OpenCE behaviour (confirmed in source)

`source/rasterizer/xbox/rasterizer_xbox_environment.c`, `_rasterizer_environment_diffuse_texture_draw` (:1469-1754):

- Texture stages: t0 base map, t1 primary detail, t2 secondary detail, t3 micro detail.
- Primary/secondary mix: `D = mix(secondary, primary)`.
  - Type `normal`: `rgb_inputs[0] 0x3A0A1A09` = `(1 - t2.a)*t2 + t2.a*t1`. The weight is the **secondary map's** alpha.
  - Types `blended` / `blended base specular`: `0x380A1809` = `(1 - t0.a)*t2 + t0.a*t1`. The weight is the **base map's** alpha.
- Then `C = f(base, D)` and `C = g(C, micro)`. f is `detail map function`, g is `micro detail map function`. Enum (:251-257):
  0 double biased multiply (`0x080C080C`, `2ab`), 1 multiply (`0x080C0000`, `ab`), 2 double biased add (`0x08204C20`, `a + 2b - 1`).
- Scale (:1567-1611): detail uv = base uv x tag scale x k. k = base map size / detail map size per axis when `diffuse flags`
  bit 0 (`rescale detail maps`) is set, else 1. The sizes are those `rasterizer_set_texture` returns for the bound bitmap
  element (bitmap data [0]).
- Pass state before the draw (:1447-1462): blend `D3DBLEND_DESTCOLOR` / `ZERO` over the lightmapped frame, `D3DRS_ZFUNC
  D3DCMP_EQUAL`, `ZWRITEENABLE FALSE`.
- A missing detail map binds a default texture: `source/rasterizer/xbox/rasterizer_xbox.c` `rasterizer_set_texture`
  (:1373-1380) uses `default_textures[type]`, bitmap of usage 2.
- No runtime fade and no LOD bias. The fade is baked by the tool:
  `source/bitmaps/bitmap_extract.c:1641-1678`, detail map usage only. For each mip `i` in `0..mipmap_count` (inclusive):

  ```
  fade = PIN(i / (mipmap_count*(1 - detail_fade) + detail_fade), 0, 1)
  ```

  then `bitmap_fade(mip, 0xFF7F7F7F, fade)`. `source/bitmaps/bitmap_utilities.c:782-815` `bitmap_fade`:
  `a = floor(PIN(fade)*256 + .5)`, `out = (in*(256 - a) + c*a + 0x7F) >> 8` per channel (colour 0x7F, alpha 0xFF). It does
  nothing when `fade <= 0`. `detail_fade` is the bitmap tag field (`bitmap_group.h:78`). Invader's "invert detail fade" and
  "use average color" flags do not exist in OpenCE and are not implemented.
- Alpha-tested surfaces (trees) take their cut from the bump alpha in the lightmap pass; the texture pass uses ZFUNC EQUAL
  on that result (see [docs/archive/reference/ASSETS.md](../reference/ASSETS.md)).

Not confirmed: the reviewer's reading that the default detail texture is grey 128 with alpha 255. Nobody decoded the default
bitmap from a cache file. `convert_bsp.detail_layers` assumes it (a missing map is neutral under `2ab`).

## Census (Xbox cache files, halotags)

| Map | senv with micro detail | Primary detail | Notes |
|---|---|---|---|
| a10 | 0 | 0 | No senv detail maps. Its 34 OpenCE P8 bump maps use the Dreamcast native bump layer below. |
| a30 | 21 of 24 | 3-9 shaders per map, mostly `blended` ground (primary + secondary by base alpha) | |
| b30 | 19 of 22 | as above | One `multiply` function; all others double biased multiply. |
| c10 | 22 of 28 | as above | |

Micro detail: scale 8-30, 128 or 256 px, detail fade 0, 0.3 or 0.5, 4-5 distinct bitmaps per map. Primary/secondary detail
scale 120-300.

So micro detail is the layer that matters on outdoor maps. The pass is generic: two multiply layers per material, layer 0 =
primary or secondary, layer 1 = micro. When both layers are absent, an opaque `senv` P8 bump map can occupy layer 0 as the
Pillar-specific native bump layer.

### Native PVR bump lighting (2026-10-20)

Static scalar relief removed. OpenCE `rasterizer_xbox_environment.c`
`_rasterizer_environment_reflection_draw` binds P8 vectors and cube map (around
2775-2882); `bitmaps.c global_vector_palette` supplies the actual normal vectors.
The source reflection shader is not reproducible by PVR's one-texture combiner.
User explicitly requests native PVR bump mapping and permits invented graphics.

`pvr_bump.py` converts the source palette vectors to PowerVR S/R polar texels.
Cartesian normals are resized before angle encoding. Raw twiddled 64x64 maximum,
no VQ, mipmaps or filtering: 8 KiB maximum per map, versus 7510 bytes for old 128px
VQ relief. Avoids filtering across wrapped azimuth angles. Transparent palette
entries become flat normals; alpha-cut masks still come from the original P8 data.

Native `PVR_TXRFMT_BUMP` hardware computes per-pixel brightness from these normals
and K1/K2/K3/Q in offset colour. DECAL produces brightness near the camera, fading
to white over the last 30% of the selected range; DESTCOLOR/ZERO multiplies the
already lit base. No RTT, new render list, or baked directional shading.
One additional surface submission remains. Existing range/vertex budgets remain.

Port art choice: one camera-side light and one cached tangent frame per chunk,
from its first non-degenerate UV triangle. Mirrored UV handedness preserved;
curved chunks or chunks containing different UV frames are approximate and need
visual checking for seams. No per-vertex light calculations. Flat normals remain
neutral; slopes facing away darken, highlights saturate. This is dynamic PVR
normal lighting, not Xbox normal-perturbed cubemap reflection. Real detail layers
still take precedence in the two-slot BSP format; alpha-tested surfaces excluded.

BUMP MAP OFF skips preload; pause resume drains both PVR banks before freeing
native bump textures and the CPU frame cache. ON can reload. BSP trims keep only
active detail/bump layer references (other shared texture users remain protected).
Old RGB relief packs are skipped by the draw path; rebuild with
`python tools/assets/convert_bitmaps.py --map <map> --only-bumps` and stage updated
`bitmaps.pak`. Settings/presets unchanged: OFF/OFF/OFF/24 wu.

KOS evidence: `examples/dreamcast/pvr/bumpmap/bump.c`, `math/fmath.c pvr_pack_bump`,
`utils/dcbumpgen/dcbumpgen.c`. Sega System Architecture section 3.4.7.3 specifies
white texture RGB, computed brightness alpha, and polygon-constant parameters.
SH4ZAM handles runtime vector, inverse, root and atan2 operations. Offline NumPy
normal-image operations have no SH4ZAM Python equivalent.

### Environment reflection pass

DCBS v6 restores the missing view-dependent part for opaque OpenCE `senv` `bumped cube map` shaders. Evidence: OpenCE
`source/rasterizer/xbox/rasterizer_xbox_environment.c` `_rasterizer_environment_reflection_draw` (the bumped-cube program) and
`_rasterizer_environment_diffuse_texture_draw` (base/detail before it); `halotags.py dump senv steel --map a10` supplies its
P8 bump, `cube map pillar controls`, tints and 0.35 / 0.25 brightness.

- `convert_bitmaps.py` bakes each eligible Xbox DXT1 or x8r8g8b8 cube to the 128 px sphere map used by `env_reflect.h`.
- `convert_bsp.py` v6 stores an octahedral source normal in the already-baked-lightmap UV words and writes a 40-byte per-material
  world reflection row: cube tag, perpendicular/parallel RGB tints and brightness. The vertex record stays 32 bytes.
- `level.c draw_world_reflections` replays only the opaque chunks under additive, no-write, GEQUAL headers after detail. It uses
  the geometric normal (not the unavailable P8 tangent-space normal), so it is a documented Dreamcast adaptation. It spends at
  most 6000 TR vertices; a skipped or missing opaque base never receives reflection.
- VIDEO MORE `REFLECTIONS` gates the pass: OFF none, BASIC visor only, FULL enabled environment/vehicle/armour passes. The
  target selector and toggle independently enable ENVIRONMENT, VEHICLES and ARMOUR. BASIC/FULL does not change visor mesh:
  Object Detail still selects base / 4x / 16x for Performance / Balanced / Fidelity.

## Pipeline

1. `tools/assets/convert_bitmaps.py`: usage `detail map` gets category `detail`.
   - `LIMIT["detail"]` 128 (was 64). Our mip 0 stands for Xbox mip `shift = round(log2(xbox width / side))`; 128 keeps the
     shift at 1 for the 256 px micro maps.
   - Always RGB565 (the pass modulates colour; alpha unused).
   - `detail_fade(levels, mipmap_count, detail_fade, shift)` applies the OpenCE formula above to our level i as Xbox mip
     `i + shift`. It runs after `mip_chain` has built every level, because each level is box-filtered from the one above and
     fading earlier would stack. A zero denominator follows C floats: `0/0` is NaN (no fade), `j/0` is inf (full grey).
   - Still VQ. `kmeans(fixed=...)` pins codebook entry 0 to the exact 565 grey `0x7BEF` and `vq_encode(fixed_px=...)` writes
     it bit-exact, so the fully faded mips stay one neutral value instead of a tinted cluster mean.
2. `tools/assets/convert_bsp.py`: `detail_layers(shader, kind, ratio)` per material, packed into the DCBS v5 side blob
   (layout below). Per-material far distances print in the convert summary (`detail mN wu/uv ... L0 ... L1 ...`) and go to
   `bsp_index.json` under `"detail"` (PC only).
3. `src/level.c`: loads the blob, preloads the detail textures, draws `draw_detail()` at the end of the translucent list.

### Far distance (converter)

The first fully grey Xbox mip is `ceil(count*(1 - fade) + fade)`; ours is that minus `shift`. Texels per pixel at distance d
is `side*scale/ratio * d/FOCAL`, so

```
far = 2^grey * ratio * FOCAL / (side * max(|su|, |sv|))
```

- `ratio` = `uv_ratio`: median of `sqrt(world area / uv area)` over the material's triangles (world units per base uv).
- `FOCAL = 320 / 0.70020753821` (`src/level.c`: 320 / tan(35 degrees)).
- `side` = `side_for(..., LIMIT["detail"])`. The denser axis is used, since it reaches the grey mip first.
- `grey <= 0`: already grey at our mip 0, the layer is dropped.
- Past our last mip, mipmap count 0, ratio 0, or func multiply: `DETAIL_FAR_UNLIMITED` (3.4e38). Multiply is unlimited
  because grey 0x7F is not neutral under `C*D`.

With fade 0 the grey mip is the last one, so in practice the runtime's `DETAIL_FAR` sets the cutoff.

## Dreamcast adaptations

Each is a departure from OpenCE, with the platform constraint and what still differs.

1. **One pass per layer.** Constraint: the PVR has no multitexture. Adaptation: each layer is its own TR-list primitive over
   the chunk, with the base pass's exact vertex positions (same transform, same clip path, so same z).
   - Double biased multiply: blend src `DESTCOLOR`, dst `SRCCOLOR` = `src*dst + dst*src = 2ab`, exact. KOS has no name for
     dst factor SRCCOLOR; PVR blend code 2 reads as the source colour when used as the destination factor, so `level.c`
     defines `DETAIL_BLEND_SRCCOLOR PVR_BLEND_DESTCOLOR`.
   - Multiply: `DESTCOLOR` / `ZERO`.
   - Double biased add: no PVR blend gives `a + 2b - 1`. The layer is stored as none. None seen in the sampled maps.
   - Remaining difference: OpenCE combines base, detail and micro in one combiner pass; the PVR writes the framebuffer after
     each layer, so two layers round twice.
2. **Blended ground draws one of primary/secondary.** Constraint: a per-texel mix needs two detail textures in one pass.
   Adaptation: layer 0 picks primary when the mix weight's mean alpha is at least 0.5, else secondary. The weight is the
   secondary map's mean alpha for `normal`, the base map's for `blended*`. A missing secondary weighs 1; picking a missing map
   gives no layer (default texture assumed neutral, see above). Remaining difference: ground that blends rock and grass by the
   base alpha shows one detail pattern everywhere. A per-chunk pick is a later option.
3. **Opaque surfaces only (kind 0).** Constraint: alpha-tested surfaces (kind 3, trees) draw blended in the TR list (no
   punch-through list), so an equal-z multiply over them is not reliable. Adaptation: no detail on kind 1-4 materials or
   model shaders. Opaque `soso` model shaders do get detail (see Object detail). Remaining difference: tree boughs, glass,
   alpha-tested and animated-base objects have no detail.
4. **Distance cutoff.** Constraint: fill-rate and TR list vertices. Adaptation: `draw_detail` walks `chunk_order` nearest
   first (squared distance to the chunk box), breaks past `detail_far` (the menu slider), and skips a layer past its
   converter `far_sq`. Inside the cutoff the layer fades to neutral (next section), so the cut is not seen. Past the cutoff
   Xbox would draw grey mips (no visible change for `2ab`) only beyond `far`; between `detail_far` and `far` the port shows
   plain base map where Xbox still shows faded detail.
5. **Vertex budget.** Constraint: shared 30000-vertex TR list. `draw_detail` runs last in `draw_list(1)`, never takes the
   last `DETAIL_RESERVE` vertices, spends at most `DETAIL_VERTEX_BUDGET`, and never counts as a list-full hit
   (`prof_budget_hits`). Chunks the opaque pass skipped (no base texture) or did not finish (`op_world_end`) get no detail, so
   the GEQUAL no-z-write layer never lands on what lies behind a missing surface. Remaining difference: in busy views the
   farthest detail chunks drop first.
6. **Detail map size 128 px, VQ, bilinear + mips.** Constraint: VRAM (about 8 KB per VQ detail map against about 43 KB
   raw, 4-5 per outdoor map). Filtering is bilinear like every other world texture in `level.c`. Remaining difference: a
   256 px source loses its top mip, VQ blurs the pattern, and mip transitions are hard steps.
7. **Grey precision.** 565 grey `0x7BEF` (r5 15, g6 31) expands to about 123/255 and 125/255. Under `2ab` the fully faded
   mips multiply by about 0.965 instead of the Xbox's 0.996, so far detail ground is about 3.5% darker. Hypothesis until
   seen on hardware; a Dreamcast bias of the grey value or blend may follow.
8. **UV precision.** At scale 300 detail uvs get large. Each chunk subtracts `floorf` of its first vertex's scaled uv
   (integer shift, same texels).
9. **Fog and lighting.** Detail headers have `PVR_FOG_DISABLE` (a multiply layer over a fogged base pass would darken the fog; layers end by 24 wu, where the fog is still thin) and white vertex colour.
   `flashlight_sample` is skipped (it would count luminance twice), as are `frame_transforms`.
10. **Translucent bin size 16 -> 32** (`level_pvr`): each ground tile gains up to two TR primitives per chunk. Costs OPB
    memory; overflow not yet measured.

Assumed, not verified on hardware: the TR autosort draws coplanar equal-z detail primitives over the opaque pass in
submission order.

## DCBS v5 layout

The material record stays 16 B (the runtime aliases file memory; `refresh_materials.py` and `tools/mapeditor/formats.py`
depend on the stride). The 7 v4 section offsets are unchanged.

- Header: `version` 6. `@108` detail_layers offset u32, `@112` detail_layers count u32 (= materials). `@116` world reflection
  offset u32, `@120` world reflection count u32 (= materials). Detail fields are 0 in v2-4; world fields are 0 before v6.
- Blob after `portal_verts`, 32 B aligned. Per material 40 B = 2 layers x 20 B:

  | Field | Type | Meaning |
  |---|---|---|
  | `bitmap_tag` | u32 | tag index into `bitmaps.pak`, `0xFFFFFFFF` none |
  | `scale_u`, `scale_v` | f32 | tag scale x rescale k (detail uv = base uv x scale) |
  | `far_sq` | f32 | squared world distance to the grey mip, `3.4e38` unlimited |
  | `func` | u32 | Low bits: OpenCE enum 1:1 (0 double biased multiply, 1 multiply). Bit 31 marks the Dreamcast P8 native bump layer. |

  Layer 0 = primary or secondary, layer 1 = micro.
- `src/level.c` uses the blob only when version >= 5, offset non-zero and 4-aligned, count == materials, and it fits in
  the file. Otherwise no detail. A tag of none or a func other than 0/1 gives no texture.
- `src/level.c` reads world reflection rows only when version >= 6 with the same bounded offset/count checks. A missing cube
  entry is simply no reflection pass.
- `refresh_materials.py` accepts v5 and leaves the blob untouched. `formats.read_dcb` fills `Dcb.detail_layers` (read-only,
  all none before v5; the editor never writes DCBS).

## Runtime tunables (`src/level.c`)

| Name | Value | Meaning |
|---|---|---|
| `DETAIL_PASS` | 1 | 0 compiles the pass out (A/B profiling) |
| `DETAIL_FAR` | 12.0 wu | start value of `detail_far`; `video_apply_options` sets it from the DETAIL DISTANCE slider |
| `BUMP_FAR` | 6.0 wu | start value of `bump_far`; `video_apply_options` sets it from the BUMP MAP slider |
| `DETAIL_RESERVE` | 2000 | TR list vertices the pass never takes |
| `DETAIL_VERTEX_BUDGET` | 8000 | most TR list vertices the pass spends per frame (objects + BSP) |
| `MODEL_DETAIL_VERTEX_BUDGET` | 3000 | object detail's share, spent first, inside `DETAIL_VERTEX_BUDGET` |
| `MODEL_DETAIL_MAX` | 64 | most placements queued for object detail per frame (nearest first) |

Profiling: bucket `FP_DETAIL` and the DRAW row's `detail` count, see [docs/archive/build/PROFILING.md](../build/PROFILING.md).
RAM: `gpu_texture` grows by two `pvr_poly_hdr_t` (64 B) per pak entry.

## Detail distance slider and fade (Dreamcast departure)

OpenCE has neither: `rasterizer_xbox_environment.c` draws every detail layer at every distance and only the tool-baked grey
mips fade it. The slider exists for fill-rate; the fade hides the cut the slider makes.

- Detail slider: VIDEO > WORLD > DETAIL DISTANCE, OFF, 3, 6 (Balanced default), 9, 12, 16 or 24 wu
  (`menu.c video_detail_distance`, saved in HALOCFG v3, [CONTROLS.md](../../CONTROLS.md)). Bump slider: the same values, Balanced default 6 wu,
  in HALOCFG v5. Each disables only its own layer; `draw_detail` returns when both are OFF.
- Fade (`src/detail_fade.h`, pure and host tested): `f = saturate(r/(0.3 D) - 0.7/0.3)`, so full detail up to 0.7 D, neutral
  at D. `r` is eye distance (`shz_vec3_magnitude` of the view position), not view depth: chunks are dropped by their nearest
  box point, so every vertex of a dropped chunk has `r > D` and is already neutral, while its depth can be under D
  off-axis and would leave a seam.
- How a multiply fades on the PVR: vertex colour `c = 1 - f` (MODULATE, tex x c) plus a specular offset
  `o = n f` per channel, so the layer outputs `tex (1 - f) + n f`. `n` is the layer's neutral value: 0.5 for `2ab`
  (`DETAIL_NEUTRAL_MUL2`, then `2 x 0.5 x dst = dst`), 1.0 for `ab` (`DETAIL_NEUTRAL_MUL`).
  - KOS: `pvr_poly_compile` puts `gen.specular` into the TA command (`pvr_prim.c`); `make_headers` turns it on for the
    `detail_mul2` / `detail_mul` headers only (every other context is memset to off). The offset sits in
    `pvr_vertex_t.oargb`; its alpha is ignored and fog is off on these headers.
  - `emit` and `strip_put` write `oargb = detail_fade_offset(colour, n)` while `detail_offset_n > 0` (set per layer by
    `draw_detail`, back to 0 after). The offset is built from the vertex colour they receive, which `clip_emit` has
    already interpolated, so clipped vertices stay exactly `tex (1 - f) + n f`.
  - The second layer of a chunk reuses the cached colours (the fade depends only on distance); only `n` changes.
- Remaining differences: a fully faded `2ab` layer uses offset 128, i.e. `dst x 1.004` (clamped), and the colour byte
  truncates like `pack_color`; both are under one step of 8-bit colour. A layer whose converter `far_sq` is below
  `detail_far^2` still hard-cuts at its grey-mip distance, as before (it relies on those mips already being neutral).

## Object detail (`soso` model shaders)

OpenCE (confirmed in source): `source/rasterizer/xbox/rasterizer_xbox_models.c` draws a model shader's detail map in the same
pass as its base map. The vertex programs (`rasterizer_xbox_vertex_shaders_data.inc` programs 9, 10, 17, 27) compute
`t = (dph(texcoord, c[-83]), dph(texcoord, c[-82]))`, `oT0 = t`, `oT1 = t x c[-84].xy`.
`c[-83]/c[-82]` are `shader_texture_animation_evaluate(base map scale x map u scale, ... x map v scale)` (:2129-2141) and
`c[-84] = (detail map scale, detail map scale x detail map v scale, 1, 1)` (:2107-2109). So the detail uv is the
map-scaled, animated base uv times the detail scale. The combine follows `detail function` and `detail mask`
(:214-252), same enum as senv.

Pipeline:

1. `tools/assets/convert_models.py` writes DCMD v2: one 20 B detail entry per shader ([docs/archive/reference/ASSETS.md](../reference/ASSETS.md) has the layout).
   `detail_entry` marks an entry eligible only for a `soso` shader with a detail bitmap that has data, base kind 0, func 0
   or 1, mask 0 and a far distance > 0. `su = detail scale x map u scale`, `sv = detail scale x detail v scale x map v
   scale`: the port's runtime base uv (`raw/32767 x header uscale/vscale`) lacks the shader map scale, so the converter
   folds it in. `far_sq` comes from `convert_bsp.detail_far` with the shader's uv density (`shader_uv_ratio`), as for BSP
   materials; multiply is unlimited. a30 scenery census: 12 shaders with a detail map, 7 eligible (granite boulders small,
   large and gigantic, pine trunk and bark, light frame, lifepod seats); pine boughs (kind 3) and the masked lifepod
   shaders are rejected. `models.json` lists each entry with its reason (PC only).
2. `src/level.c` `load_model_detail` reads the table only when version >= 2, count == shaders, the offset is past the
   indices and the table fits; it re-checks the converter's rules per entry and returns NULL (draw as before) when nothing
   is eligible. v1 blobs (custom models) never get detail. Detail textures follow the base textures through
   `preload_model_textures` and `trim_scene_textures`.
3. `draw_models(0)` queues, nearest first, up to `MODEL_DETAIL_MAX` placements that have detail, are unposed meshes (not
   cards), were drawn whole (`verts_left > 6` after their opaque draw) and reach inside `detail_far` (eye distance minus
   radius). Each entry keeps the LOD it drew and its squared near distance.
4. `draw_detail` draws `draw_model_detail()` first, within `MODEL_DETAIL_VERTEX_BUDGET`, then the BSP chunks. a10 has no
   senv detail but still runs the object pass. `draw_model_detail` calls `build_ctx` and `draw_regions(m, lod, 0, variant)`
   per queued placement, so permutation, LOD, parts, cinematic-only skip, cull and clip match the opaque pass.
   `draw_regions` in detail mode draws only parts whose shader has a layer and a base texture, and skips a shader whose
   `far_sq` is below the placement's near distance.
5. `draw_part` (now `static __attribute__((noinline))`) shares the position, outcode and distant-model code with the opaque
   pass, then in detail mode writes uv = base uv x (su, sv) minus the whole texels of the part's first vertex (same trick as
   `draw_chunk`), and colour = the distance fade, with no lighting or flashlight. The fade offset works as for the BSP.

Departures (Dreamcast):

- Same as BSP adaptations 1, 4, 5, 9: one TR multiply pass per layer at equal z, distance cutoff and fade, a vertex
  sub-budget (farthest objects drop first), no fog or light on the layer.
- Eligibility: kind 0, func 0/1 and no mask only. `a + 2b - 1`, masked and alpha-tested shaders get no detail.
- Base texture animation: carried into the object detail uv since CE fidelity Phase C (`level.c texanim_detail_uv`: animated base uv x
  (su, sv), as OpenCE's `c[-83]/c[-82]` feed both); no eligible detail shader of a10 / a30 / a50 / b30 animates. BSP detail layers do not
  follow an animated senv base (none of those maps has one with detail); see docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Texture animation".
- Only unposed placements (scenery, static devices); skinned actors and cards get none.
- Equal z depends on both passes running the same instructions: one noinline `draw_part`; the build has
  `-ffp-contract=fast` and `-O2` does not unswitch loops. Not verified on hardware: look for z-fighting or detail
  floating on boulders and trunks.
- **Object layer depth nudge (user boot, a30 boulders: "texture shimmer / stripes").** Equal z was not enough: the base pass sends model strips
  (`mstrip`) and the layer separate triangles (`emit`), and the rasteriser's plane setup differs by rounding between the two, so GEQUAL lost
  about half the pixels. `level.c draw_regions` (detail mode) now draws the layer with `emit_z_scale = OBJECT_DETAIL_Z_BIAS` (1.0003: 0.03% nearer in 1/w,
  0.0006 wu at 2 wu). It is one rung of the model depth ladder in `env_reflect.h` (see below). It covers boulders, trunks and the Chief's armour (the first person hands get it too, shed under load: see The Chief)
  (all go through that branch); the BSP's world layers are unchanged (nobody reported stripes there). Not OpenCE: its detail pass is one
  multitexture pass with ZFUNC EQUAL, there is nothing to fight. Not booted: look at a30 boulders from 1 to 12 wu (the layer's range) while moving the camera.

## Model depth ladder (the Chief's reflection tied with his detail layer)

User: "the Chief's reflection layer sits at the same level as the detail and flickers". The object detail nudge above (1.0003) was added at the value `ENV_Z_BIAS` already
had, so on the Chief's armour and hands the reflection pass and the detail layer drew at the SAME depth (both GEQUAL, no z write, over the base pass): a tie, decided
pixel by pixel by rounding. `src/env_reflect.h` now holds the whole ladder, each rung one step of 3e-4 (the margin the reflection pass has run with; 2500 to 5000
float32 ulps of 1/w, a factor, so it holds at every distance: 0.0003 wu at 1 wu, 0.0015 at 5, 0.003 at 10, the x10 shot):

| layer | factor | drawn by |
| --- | --- | --- |
| base pass | 1.0000 | the opaque pass (depth GREATER, writes z) |
| object detail | `OBJECT_DETAIL_Z_BIAS` 1.0003 | `draw_regions` detail branch -> `emit` (`emit_z_scale`): boulders, trunks, the Chief's armour |
| reflection | `ENV_Z_BIAS` 1.0006 | `env_vertices`, `ring_vertices`, `matcap_vertices`, `glass_vertices`; the first person arms too (`viewmodel_env`, same `draw_env_part`) |
| shield flare | `ENV_SHIELD_Z_BIAS` 1.0009 | `shield_vertices` (`draw_shield_part`, env_mode 6) |

Also fixed in the same change: only unclipped triangles got the reflection / shield nudge (it was applied to `xf_scr`, which a triangle with a corner at the near plane or
past the guard band does not use); those go through `clip_emit` -> `emit` at exactly the base pass's depth. First person hands near the camera clip often. `draw_part` now sets
`emit_z_scale` to the layer's rung for `env_mode` and restores it after. `ENV_Z_BIAS` rose from 1.0003 for every reflection pass (vehicles, glass, matcap too), not only the Chief:
a second rung of 0.03% is invisible and a per-model factor would need more code than it saves. Not OpenCE (its detail and reflection are shader passes). Not booted: look at the Chief's
armour at 1 to 5 wu in a30 third person / the Warthog seat, the first person hands under ARMOUR REFLECTIONS, the x10 cutscene Chief and the shield hit flare for flicker.

## The Chief (VIDEO OBJECTS ARMOUR DETAIL)

Status (2026-10-21): committed in 2bbf003 (kos compile clean). Same day: the Chief's layer leaves DETAIL DISTANCE (below) and
every map's cyborg blob was refreshed (`convert_models.py --only-model`, the pak's other models untouched). Not booted. A
`models.pak` from before has no eligible armour entry and draws as before; the hands already had theirs.

OpenCE (confirmed in source):

- `characters\cyborg\shaders\armor` (`halotags.py dump soso`): detail function `double biased multiply`, detail mask
  `reflection mask`, detail map scale 10, `detail corroded metal light`, `shader model flags` 1 (detail after reflection).
  The first person hands (`characters\cyborg\fp\shaders\rubber hands`, `armor hands`) use the same bitmap with mask none.
- `rasterizer_xbox_models.c` `set_environment_shader_pixel_shader` (:729-860): stage 0 writes the multipurpose map's RED to R1
  (dot with c0 0x00FF0000) and GREEN to R0; stage 3 makes T1 = (1 - mask) k + mask detail, k = 1/2 for 2ab and 1 for ab
  (`detail_function_alpha_inputs`), mask from `detail_mask_alpha_inputs` (1 = R1 inverted, 2 = R1). With
  `detail after reflection` set, stage 6 adds the reflection to base x diffuse first and stage 7 applies the detail function.
  The call site (:2300-2330) passes the shader's own function, mask and flag on every soso pass: no distance limit, every model.

Port:

1. `convert_models.py MASKED_DETAIL_MODELS` (the cyborg only): a soso shader with mask 1 / 2 gets an eligible detail entry,
   and its parts' vertices, near and far meshes and every Halo LOD tier, carry RED in the pad byte
   (`env_reflect.part_vertex_mask`, the same least squares fit as the armour reflection; written even when the map editor
   opts the reflection out). Other masks (self illumination, change colour, auxiliary) stay rejected.
2. `level.c load_model_detail` accepts mask <= 2; `draw_part` detail mode scales the fade colour by the vertex RED
   (`detail_fade.h detail_mask_colour`): src = n + mask (1 - f) (tex - n), OpenCE's mix with the fade on top.
3. `draw_models(0)` queues the Chief posed when ARMOUR DETAIL is on and one of `MODEL_DETAIL_SKIN_SLOTS` (2) is free, copying the
   opaque pass's skin. Fading bodies and pose-culled
   placements are not queued.
4. `draw_detail` runs `draw_hero_detail` first: the first person hands again (`fp_arms_detail`, from `viewmodel_place` at `VM_NEAR`,
   `fp_arms_tier`), unless S1 of the dynamic controller is shedding, then the queued Chiefs from their copied skins, in `HERO_DETAIL_VERTEX_BUDGET`
   taken before the 8000 vertex scenery + BSP budget. The detail pass is after `draw_models(1)` in the TR list, so it multiplies the
   reflection too, matching the armour's detail-after-reflection flag.

Departures (Dreamcast):

- First person hands (shed first under load: FRAME FAR step 0, framefar.h; back last): OpenCE applies the shader's detail stage to the hands in their single draw
  (`interface/first_person_weapons.c:601` render_model(hands); render/render_objects.c:344-366). The PVR has no second texture
  stage, so the hands are transformed a second time on the translucent list (1042 vertices, 990 triangles a frame). The
  dynamic controller sheds that first: while `dyndist_s1_active(&dd_ctl)` is 1 (OBJECT DETAIL DYNAMIC and S1 shedding, dyndist.h) the
  pass is skipped, and it returns last, after every character and the arms are back (framefar.h: dwell, hold and back-off, plus
  `dyndist_s1_may_recover`). That is the hysteresis; `dyndist_s1_active` keeps no state of its own. Shedding is reported by
  `dyndist_s1_shed`, which level.c calls every frame with framefar.h's `hands_shed` (set on the first slow decision, before any
  character goes far; cleared after the last step back).
- Mask per vertex, not per pixel (no second texture on the PVR): the armour's RED bands are as sharp as the mesh lets the
  fit follow them.
- Not a departure any more: no DETAIL DISTANCE cut and no runtime fade for the Chief. OpenCE draws the layer at every distance
  and the only fade is the tool's grey mips (`bitmap_extract.c:1641-1678`; `detail corroded metal light` has detail fade 0, so
  mip j is j/7 grey, the 1x1 mip fully grey). `convert_bitmaps.detail_fade` bakes the same mips, so the PVR's mip choice gives
  the Xbox fade; the queue and `draw_regions` stop at the converter's far (`model_detail_reach_sq`, per shader `far_sq`), where
  the mips are grey. ARMOUR DETAIL OFF (Performance) skips it (CPU: a second transform of the Chief, 653-2023 triangles; TR list: three vertices per triangle).
- Brightness: the map averages 0.256 (std 0.073), so 2ab doubles it to about 0.51: up close the masked metal draws
  at about half the brightness of the base pass, as on Xbox, and return to it as the mips go grey. The port without the layer
  drew the Chief's metal about twice too bright up close.
- Enemies, marines and the cryotube's baked Chief (8 x 1105 vertices behind glass) keep no masked detail.
- Equal z relies on the generic `draw_part` loop matching `part_vertices` for skinned vertices (same SH4ZAM calls in the same
  order); look for z-fighting on the armour at boot.

## Checking it

- Rebuild a30 and b30 (`python tools/assets/build_map.py --map a30`). `bitmaps.json` detail rows should be 128 px, fmt 1
  (565). The convert summary prints per-material far values.
- Boot a30 or b30 (a10 has no real detail maps): ground and walls up close, VERBOSE `detail` ms, list-full hits, OPB overflow.
  Tune `DETAIL_FAR` and the budget from that, then decide on per-chunk blended pick, trees and models.
- Boot a10: check panel/steel relief at 3, 6 and 24 wu; BUMP MAP OFF must remove it while DETAIL DISTANCE still controls real
  detail on other maps. Record the `detail` bucket and DRAW `detail` count for the quality presets before revising Balanced's 6 wu.
- Object detail: rebuild `models.pak` (v2) and rebake cards, then check boulders and pine trunks on a30 up close.
- Detail distance: walk away from a detailed surface at several slider values; the layer should thin out between 0.7 D
  and D with no line. OFF must remove the pass (VERBOSE `detail` near 0).
- Host tests: `tests/test_detail_fade.py` (also runs `tests/detail_fade_test.c`), `tests/test_detail_layers.py`,
  `tests/test_model_detail.py` (converter), `tests/test_object_detail_runtime.py` (table parser, draw wiring).
