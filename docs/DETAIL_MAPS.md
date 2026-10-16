# Detail maps on BSP surfaces

Status (2026-10-16): coded, host tests pass, `out/halo-dce.elf` links. Not booted. The a30/b30 assets have not been rebuilt
yet, so `.dcb` files on disk are still v4 and draw no detail. Fill-rate is not measured. This is campaign validation item
VIS-08 ("coarse repeated floor texture", [CAMPAIGN_VALIDATION.md](CAMPAIGN_VALIDATION.md)).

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
  on that result (see [ASSETS.md](ASSETS.md)).

Not confirmed: the reviewer's reading that the default detail texture is grey 128 with alpha 255. Nobody decoded the default
bitmap from a cache file. `convert_bsp.detail_layers` assumes it (a missing map is neutral under `2ab`).

## Census (Xbox cache files, halotags)

| Map | senv with micro detail | Primary detail | Notes |
|---|---|---|---|
| a10 | 0 | 0 | No senv detail maps at all. The pass draws nothing on a10. |
| a30 | 21 of 24 | 3-9 shaders per map, mostly `blended` ground (primary + secondary by base alpha) | |
| b30 | 19 of 22 | as above | One `multiply` function; all others double biased multiply. |
| c10 | 22 of 28 | as above | |

Micro detail: scale 8-30, 128 or 256 px, detail fade 0, 0.3 or 0.5, 4-5 distinct bitmaps per map. Primary/secondary detail
scale 120-300.

So micro detail is the layer that matters on outdoor maps. The pass is generic: two multiply layers per material, layer 0 =
primary or secondary, layer 1 = micro.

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
3. **Opaque senv only (kind 0).** Constraint: alpha-tested surfaces (kind 3, trees) draw blended in the TR list (no
   punch-through list), so an equal-z multiply over them is not reliable. Adaptation: no detail on kind 1-4 materials, on
   `soso` shaders, or on models. Remaining difference: trees, glass and objects have no detail.
4. **Distance cutoff.** Constraint: fill-rate and TR list vertices. Adaptation: `draw_detail` walks `chunk_order` nearest
   first (squared distance to the chunk box), breaks past `DETAIL_FAR`, and skips a layer past its converter `far_sq`. Past
   the cutoff Xbox would draw grey mips (no visible change for `2ab`) only beyond `far`; between `DETAIL_FAR` and `far` the
   port shows plain base map where Xbox still shows faded detail.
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
9. **Fog and lighting.** Detail headers have `PVR_FOG_DISABLE` (fog is already in the base pass) and white vertex colour.
   `flashlight_sample` is skipped (it would count luminance twice), as are `frame_transforms`.
10. **Translucent bin size 16 -> 32** (`level_pvr`): each ground tile gains up to two TR primitives per chunk. Costs OPB
    memory; overflow not yet measured.

Assumed, not verified on hardware: the TR autosort draws coplanar equal-z detail primitives over the opaque pass in
submission order.

## DCBS v5 layout

The material record stays 16 B (the runtime aliases file memory; `refresh_materials.py` and `tools/mapeditor/formats.py`
depend on the stride). The 7 v4 section offsets are unchanged.

- Header: `version` 5. `@108` detail_layers offset u32, `@112` detail_layers count u32 (= materials). Both 0 in v2-4 files.
- Blob after `portal_verts`, 32 B aligned. Per material 40 B = 2 layers x 20 B:

  | Field | Type | Meaning |
  |---|---|---|
  | `bitmap_tag` | u32 | tag index into `bitmaps.pak`, `0xFFFFFFFF` none |
  | `scale_u`, `scale_v` | f32 | tag scale x rescale k (detail uv = base uv x scale) |
  | `far_sq` | f32 | squared world distance to the grey mip, `3.4e38` unlimited |
  | `func` | u32 | OpenCE enum value 1:1: 0 double biased multiply, 1 multiply |

  Layer 0 = primary or secondary, layer 1 = micro.
- `src/level.c` uses the blob only when version >= 5, offset non-zero and 4-aligned, count == materials, and it fits in
  the file. Otherwise no detail. A tag of none or a func other than 0/1 gives no texture.
- `refresh_materials.py` accepts v5 and leaves the blob untouched. `formats.read_dcb` fills `Dcb.detail_layers` (read-only,
  all none before v5; the editor never writes DCBS).

## Runtime tunables (`src/level.c`)

| Name | Value | Meaning |
|---|---|---|
| `DETAIL_PASS` | 1 | 0 compiles the pass out (A/B profiling) |
| `DETAIL_FAR` | 12.0 wu | fill-rate cap on top of the converter's far. Placeholder, tune on hardware |
| `DETAIL_RESERVE` | 2000 | TR list vertices the pass never takes |
| `DETAIL_VERTEX_BUDGET` | 8000 | most TR list vertices the pass spends per frame |

Profiling: bucket `FP_DETAIL` and the DRAW row's `detail` count, see [PROFILING.md](PROFILING.md).
RAM: `gpu_texture` grows by two `pvr_poly_hdr_t` (64 B) per pak entry.

## Checking it

- Rebuild a30 and b30 (`python tools/assets/build_map.py --map a30`). `bitmaps.json` detail rows should be 128 px, fmt 1
  (565). The convert summary prints per-material far values.
- Boot a30 or b30 (a10 has no detail maps): ground and walls up close, VERBOSE `detail` ms, list-full hits, OPB overflow.
  Tune `DETAIL_FAR` and the budget from that, then decide on per-chunk blended pick, trees and models.
- Host tests: `tests/test_detail_fade.py`, `tests/test_detail_layers.py`.
