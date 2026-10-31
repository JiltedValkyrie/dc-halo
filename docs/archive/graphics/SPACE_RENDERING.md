# Intro space rendering

This space backdrop is a10 only (`level.c` `draw_space_backdrop`/`draw_space_detail` take it when
`map_current() == MAP_A10`); every other map draws its own sky model, see [docs/archive/campaign/MAPS.md](../campaign/MAPS.md) "Sky (any map but a10)".

OpenCE trace (2026-10-14):

- `source/render/render.c`, `render_window`: calls `render_sky` before
  `render_objects`.
- `source/render/render_sky.c`, `render_sky`: transforms sky model nodes with
  scale `1/1024` and camera translation `camera.position * 0.9990234375`, then
  calls `rasterizer_models_begin(TRUE)` and `render_model`. Sky remains model
  geometry, with perspective texture interpolation.
- `source/render/render_objects.c`: `render_objects` calls
  `process_rendered_objects`; object rendering uses
  `object_get_level_of_detail_pixels`. Cinematic objects with
  `_object_movie_star_bit` receive `REAL_MAX` detail; others use projected
  bounding-sphere diameter. This establishes cinematic hero LOD behavior,
  not proof that Halo's source instance has that flag.
- Local converted asset `assets_build/a10/models.json`: Halo model tag 1689,
  `scenery\halo\halo`. Both static and dynamically loaded models resolve this
  name through the asset manifest.

Dreamcast fixes in `src/level.c`:

- The port's x10 exterior far bound rises from 2,048 to 8,192 world units.
  `source/render/render.c` `render_window` passes the camera's far bound into
  the frustum, constraining it for dense fog; the former fixed 2,048 bound was
  a port limit, not a source x10 event. This changes only x10 exterior shots;
  interior and gameplay limits stay bounded.
- `source/cutscene/cinematics.c` `cinematic_start` starts the cinematic, while
  `source/hs/hs_runtime.c` `hs_evaluate_sleep` advances scripts by game ticks;
  `source/camera/camera_scripting.c` `scripted_camera_set` starts camera motion
  on its own call. `autumn_glory_1` creates `glory_halo` at tick 60 and destroys
  it at tick 440 (sleeps 180 + 100 + 100), as the camera starts its move to
  `autumn_glory_1f`; `autumn_glory_2` destroys it again at 690 (a no-op).
  Since 2026-10-21 (CE fidelity plan Phase E) the port keeps that source
  timing. The 2026-10-14 adaptation that deferred the first destroy by the
  240-tick static pre-roll (to playback tick 680) is removed
  (`build_cinematics.py compile_scene`). `tests/test_cinematic_x10_shots.py`
  pins every space shot against the hsc. The on-screen Frame counter still
  begins at first camera motion (`cinematic.c motion_start_ticks`, a debug
  display only).
- Planet cards previously submitted constant reciprocal depth `.00053`.
  PVR uses that depth for perspective UV interpolation too: constant depth
  makes projected cards affine, causing diagonal distortion. Submit
  `1e-9 / view_z` instead. Common scale cancels in perspective interpolation.
  Existing near and side clipping remains. Backdrop/stars/galaxy depths become
  `1e-12`, `2e-12`, `3e-12`, behind both cards.
- Previous backdrop depth `.00050` occluded models beyond 2,000 world units;
  planet depth `.00053` occluded them beyond about 1,887. Sky now occupies a
  much farther depth range. Planet near clipping bounds its reciprocal depth
  at `1e-6`; ordinary geometry through one million units stays ahead of it.
- Halo receives hero detail and first submission within the existing object
  vertex budget. Skip only its port-specific model-distance, cluster-distance,
  and triangle far-plane rejection. Keep hidden/script state, near/side
  clipping, back-face rejection and normal object depth testing. Other objects
  retain existing limits.

Adaptation scope: PVR shares texture reciprocal and visibility depth, and has
finite vertex memory. Scaled sky depth and ring submission priority address
these constraints. Ring-only distance exemption removes port heuristics;
no claim that OpenCE disables all far clipping. Hero classification here is
explicit port policy requested for Halo, not a newly decoded source flag.
Existing camera-relative planet cards remain an approximation of the full
OpenCE sky model transform. Sky depth range is finite, not infinite.

Validation: Dreamcast build and CDI generation; numerical perspective/depth
check. Emulator/hardware visual confirmation still needed: opening camera
pan, ring beyond 2,048 units, ship crossing ring, native and reduced resolution.

## Ring night side (multiply shaders)

Bug: in x10 the ring showed a grey-to-white band hiding the inner ring texture. `scenery\halo\halo` (tag 1689) has three
shaders: `halo inner ring` (soso), `halo outer ring` (soso, corroded metal detail) and `halo inner ring shadow` (schi, 170
triangles over the inner ring). The shadow's framebuffer blend is **multiply**; `convert_bsp.base_map` filed every
non-additive transparent blend as alpha (kind 1), so the shadow bitmap itself was painted over the ring.

OpenCE: `source/rasterizer/xbox/rasterizer_xbox.c` `rasterizer_set_framebuffer_blend_function`: multiply is
`D3DBLEND_DESTCOLOR / D3DBLEND_ZERO`, frame = frame x texel. White leaves the ring as is, the dark end shades its night side.

Port: shader kind 5 (multiply) for schi/scex/sotr with blend `multiply`. `level.c multiply_header` swaps the TR header's
blend to `DESTCOLOR / ZERO`; models, BSP chunks and sky parts draw it unlit (white vertices) and unfogged (fog would tint
the factor; no fog in space). Same fix for `cinematics\effects\cortana effects\shaders\cortana base` (sotr, one map, no
stages), Cortana's holo pedestal disc. `levels\a10\shaders\cryo glass tint` is also multiply but has no map: not drawn,
unchanged. a30, a50, b30 have no multiply shaders. Assets: `tools/assets/refresh_materials.py --map a10 --stage` (2
bindings). Map editor preview draws kind 5 the same way.

Validation: host test (`test_assets` multiply kind), Dreamcast build. Visual check in emulator pending.

## Ring water sheen

OpenCE: `halo inner ring` (soso) has reflection cube `scenery\halo\bitmaps\cubemap halo`, perpendicular brightness 1 tint
(0.60, 0.59, 0.76), parallel brightness 1 tint (1.0, 0.98, 0.98), cutoff 0, so `rasterizer_xbox_models.c:1748-1761` gives
`reflection_fraction` 1. The pixel shader adds `cube(R) x tint x fresnel x multipurpose RED` (`env_reflect.py` header). RED of
`halo inner ring multi` is white on the oceans and black on land: the oceans get a moving sun glint, land stays matte.

Dreamcast constraint: the visor's per-vertex mask cannot carry it. The inner ring is 145 vertex columns by 2 rows over six
repeats of a 2048 x 128 map (about 85 mask texels per column), and the PVR has one texture per pass.

Port (`tools/assets/ring_sheen.py`, `level.c draw_ring_part`, `ring_vertices`):
- The RED channel becomes its own texture: 256 px square, mipmapped, VQ, bitmaps.pak data index `0xF0` of the multipurpose tag.
- An env record at level 5 (`ENV_LEVEL_RING`, mask tag in ext bits 8..31) on the inner ring shader.
- One additive GEQUAL pass of the part: texture = mask with the base uv (wrapped), vertex colour = `env_vertex` tints and
  Fresnel times the sphere map sampled along R (`env_probe.h`), times the lighting reflection tint (default alpha 0.5).
- Always drawn, no video setting (user ruling 2026-10-20).

Remaining departures: the glint is Gouraud between vertices instead of per pixel, so it is softer and wider; the coastlines are
exact. No -Z pole fade (the map is sampled at each vertex). The outer ring's metal reflection is not drawn.

The gameplay sky rings are a different asset; their invented sheen is in [docs/archive/campaign/MAPS.md](../campaign/MAPS.md) "Sky ring sheen".

## Sky sphere follows the camera

Bug: the backdrop was a screen-space quad scrolled by `yaw / 2pi`, so the whole texture spanned one screen width. A
full turn moved it only one screen while the world turned about five, roll was ignored, and pitch only shifted it.

OpenCE (`render_sky.c` `render_sky`): the sky is its model, with its nodes at the camera position, drawn before the
objects. a10 sky models `sky\space\space` (sky 0) and `sky\sky_x10\sky_x10` (sky 1) contain:
- `01.space`: a star sphere, radius about 20400 in models.pak, 320 triangles.
- `02.galaxy`: a band of 16 triangles.
- the two planet cards.

Shaders (owned tags):
- `sky_x10\shaders\space` (chicago): star mask x3 multiply, `stars` x16/x10 add, `sky_x10\bitmaps\space` (nebula)
  x1 add.
- `space\shaders\space`: star mask x3, stars x16/x10.
- `sky_x10\shaders\galaxy`: one map x1.

Port (`level.c` `load_sky_mesh`, `sky_layer`):
- Load the sphere and band from models.pak, scaled to unit radius, the same scale as the planet table.
- Rotate them by the camera axes each frame, no translation. Clip and project like the planet cards.
- Layers: the nebula opaque (stars x16/x10 when there is no nebula), stars added over it, and the galaxy added.
- Depth is `1e-12`, `2e-12` and `3e-12` divided by view z, behind the planet cards (`1e-9 / z`).
- Without the model, the old screen quad remains as a fallback.

Remaining departures:
- Star mask layer is left out.
- The nebula is drawn opaque instead of added over the clear colour. This looks the same over black.
- The port keeps its existing star and galaxy tints.

## Interior windows and shared shot assets

Further OpenCE trace:

- `source/structures/structure_visibility.c`,
  `structure_visibility_find_camera`: resolves the camera leaf's cluster,
  takes its `sky_index`, and enables the referenced sky model. `render_window`
  calls `structure_visibility_compute` before `render_sky`; sky selection is
  not restricted to an exterior BSP name.
- Owned a10 scenario data: sky 0 references `sky\space\space`; sky 1 references
  `sky\sky_x10\space_x10`. Interior a10b/a10e/a10g clusters reference sky 0.
  The interior model uses the stars bitmap as its backdrop; its planet cards
  match x10's geometry rotated +90 degrees about Z, with identical UVs.
- `source/scenario/scenario.c`, `scenario_switch_structure_bsp`: disconnects
  BSP users, calls `scenario_structure_bsp_unload/load`, then reconnects.
  `source/cache/cache_files.c` implements those BSP cache operations. A BSP
  switch is not a whole-scenario/tag-system teardown.

Port changes:

- Preload skies referenced by BSP clusters, including interior window areas.
  Select the camera cluster sky each frame; preserve the port's exterior
  fallback for cameras outside the space BSP. Walls/glass still use normal
  depth and blending. Interior lighting no longer depends on whether stars
  happen to be loaded.
- `unload_bsp` frees geometry, visibility, collision and transform scratch.
  Cinematic BSP changes keep PVR, render target, HUD, bitmap archive/index,
  model archive/index, loaded models, animation graphs and scene animation
  bindings resident. New placements reuse model tags and rebuild cluster links.
- Discover incoming actor models before trimming textures. Keep incoming BSP
  material textures, resident model textures and shared sky textures; free only
  outgoing BSP-only textures. Retained successful uploads preserve VRAM pointers
  and polygon headers. Failed uploads may retry after the trim.
- Same-BSP camera cuts already avoid loading. Scene completion, skip or failure
  still calls full `unload_assets`, then releases the scene animation backing
  memory. Cache lifetime is one cinematic playback, not the whole campaign.

Dreamcast constraint: retain common assets, not every BSP's geometry. The staged
a10 model archive is about 2.78 MiB and the animation archive about 2.37 MiB; only
requested models/graphs are loaded. Camera cluster lookup now uses the collision
leaf to cluster table (DCLF, see [docs/archive/graphics/CULLING.md](CULLING.md)); the bounding-box
approximation remains only for assets without that table. Planet cards remain
cards; the star sphere and galaxy band come from the sky model ("Sky sphere follows the camera").

Validation: Dreamcast ELF/CDI build; host tests execute actual texture trimming,
BSP-only cleanup, full cleanup and partial-load failure cleanup; cinematic
timeline/skip/restart tests pass. Owned-asset tests verify interior planet
geometry rotation and shared UVs. Visual window appearance and peak runtime RAM
still require emulator/hardware playback.

## Autumn hull lighting

User report (2026-10-21): in the x10 space opening the Autumn never shows and half the shots look empty. CE fidelity plan Phase E,
item 14; user ruling 4 reverses the 2026-10-18 "no lightmap split on a10_space" ruling.

Verified on the converted assets (host, before the change):

- The hull is the `a10_space` BSP (BSP 7), compiled and drawn in every space shot. It is not an object.
- Its light was baked to one colour per vertex, with no split: 44.3% of the opaque hull vertices had every channel under 32/255, 60.1% under 64.
- The light map pages themselves are dark too: 29-79% of the chart texels per page are under 32/255. So most of the darkness is Halo's own.
  What the vertices lost are the lit panels and the shadow edges between them: the 90th percentile texel per page is 98-222/255.
- Splitting before the halo-64 collapse did almost nothing (7394 -> 7670 triangles, near-black 44.3% -> 43.7%). The collapse does not see
  light, so it merged the split triangles again.
- The ring-only opening shot (`autumn_glory_1a2`, ticks 60-240) is OpenCE's own framing. No Covenant ships exist in x10: the
  `x10_battle_*` machines are made only by `battle_start`, and no script calls it.

OpenCE (CONFIRMED): `source/rasterizer/xbox/rasterizer_xbox_environment.c` `_rasterizer_environment_lightmap_draw` (:510). The lightmap
pass sets texture mode `0x00018401` when the lightmap is present (:824). It draws with the second vertex stream `vertex_buffer +
!lightmap_missing` (:1019), so the lightmap is a texture sampled per pixel with the surface's own lightmap uv.

Converter (`tools/assets/convert_bsp.py`):
- `BSP_SPLIT_DEPTH['a10_space']` is 2 at every tier. A halo-64 BSP is now split AFTER its collapse (Halo's triangles -> collapse -> split),
  so the split survives: 7394 -> 10395 triangles, strip vertices 15464 -> 20745, chunks 200 -> 279, near-black vertices 44.3% -> 42.6%.
- `LIGHTMAP_LAYER = {"a10_space"}`: every opaque material that has lightmap vertices and a free detail slot 1 gets
  `DETAIL_LAYER_LIGHTMAP` (func bit 30). That is 31 of 55 materials. The layer's tag is the lightmap bitmap | page << 16.
- `bsp/a10_space.dlu` (`pack_lmuv`) holds each vertex's lightmap uv as u16. The DCBS v6 vertex reuses those two words for the octahedral
  normal. The file also holds the gain LM_GAIN / 2 = 0.8. Size: 63 KB of RAM in that BSP.
- `convert_bitmaps.py dilate_lightmap`: every lightmap page's padding (Halo's yellow / red fill) takes the nearest chart colour. Then the
  256 px shrink, the bilinear filter and the mips never pull the fill into the hull. The 7 pages stay VQ RGB565 with mips, 24 KB each.

Runtime (`src/lmlayer.h`, `level.c lm_layer_*`, `draw_lm_layer`):
- OBJECT DETAIL Fidelity / Xtreme only (`hero_tier >= MODEL_TIER_FIDELITY`). No new setting.
- In the opaque pass, `lm_take` draws a layered chunk white, nearest chunks first, while the frame's reservation fits
  `LMLAYER_VERTEX_BUDGET` (18,000 TR-list vertices). A chunk past it keeps its baked vertex colour.
- First in the TR list, `draw_lm_layer` draws every taken chunk again with the page's `detail_mul2` header (GEQUAL, no z write,
  unfogged, `2 x frame x src`). The vertex colour is 0.8 x brightness, so the result is base x lightmap x 1.6: the converter's LM_GAIN.
- Performance and Balanced keep the per-vertex bake (with the split).
- The pages upload with the BSP (167 KB of VRAM) and are freed when the cutscene leaves `a10_space` (`trim_scene_textures`).

DREAMCAST ADAPTATION, remaining differences:
- The page is shrunk to 256 px (page 2 is 512 px on Xbox).
- It is mipmapped (Xbox lightmaps have no mips).
- It is VQ compressed.
- The gain is the port's LM_GAIN, not OpenCE's lightmap combiner.
- The layer costs a second transform of each taken chunk.

Cutscene timeline (`build_cinematics.py`): `glory_halo` is destroyed at the source tick 440 again (see the first section). The shot list
S0-S7 is pinned against the hsc in `tests/test_cinematic_x10_shots.py`:

| Shot | Ticks | Camera | Content |
|---|---|---|---|
| S0 | 60-240 | `autumn_glory_1a2` | glory_halo and 6 bombers created, fade in 90 |
| S1 | 240-340 | `autumn_glory_1b` | 180 tick move |
| S2 | 340-440 | `autumn_glory_1c` | `bomber_flight_1` |
| S3 | 440-690 | `autumn_glory_1f` | ring destroyed, `bomber_flight_2` |
| S4 | 690-840 | `autumn_glory_2a` / `2b` | bombers again, `bomber_flight_3`; Keyes, crew, chairs, space_display |
| S5 | 840-990 | `autumn_glory_2c` | `bomber_flight_6` at 940 |
| S6 | 990-1290 | `autumn_glory_2d` | `bomber_flight_4`, crew recording 29, `bomber_flight_5` |
| S7 | 1290-1305 | - | fade out 15 |

Every bomber flight (12 recording 30 plays) has its baked vehicle path.

Not changed, for the user to decide:
- The six `space_bomber_*` are cards because the pinned editor version ("Saved 2026-10-21 14:34") asks for cards. OpenCE draws them
  as meshes. Switch them to mesh in the map editor to get OpenCE's look. The test only checks that every card comes from the profile.
- The engine exhaust animation belongs to Phase C (texture animation).

Validation: host tests `tests.test_lmlayer` (`lmlayer_test.c`, converter, wiring, real assets), `tests.test_cinematic_x10_shots`,
`tests.test_cinematic` and `tests.test_bsp_split_depth`; SH4 compile of `level.o`.

Boot checks:
- x10 at Fidelity: the hull shows lit panels and sharp shadows, with no yellow or red seams at chart edges.
- VERBOSE: DRAW `detail` counts the layer's chunks. Watch FRAME ms and the VTX peak in the opening shots.
- At Balanced the hull is per vertex as before, plus the split.
- The ring is gone from the shot at 440 (14.7 s).
