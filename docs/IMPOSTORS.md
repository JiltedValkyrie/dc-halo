# Object impostor cards

Distant or budget-starved objects are drawn as one camera-facing card (4 vertices) instead of their mesh. Dreamcast
adaptation: OpenCE has no impostors.

## OpenCE evidence

- `source/render/render_objects.c` `object_get_level_of_detail_pixels`: an object's LOD measure is its bounding sphere's
  projected diameter in pixels (`render_cameras.c` `render_frustum_sphere_diameter_in_pixels`). A movie-star object in a
  cinematic gets `REAL_MAX`, so it is always at full detail.
- `source/models/models.c` `render_model`: nothing is drawn below `detail_cutoff_pixels[0]`. Otherwise the geometry level
  steps down from super high while the pixel size is under each level's cutoff.
- Caller trace: `source/render/render_objects.c` `render_object_list` obtains the measure from
  `object_get_level_of_detail_pixels`, then passes it and animated node matrices to `render_model`.
  OpenCE has no 15-world-unit card threshold. This Dreamcast adaptation reduces SH4 mesh transforms/skinning and
  PVR vertex-list use, reusing the existing four-vertex atlas renderer and bounded VRAM allocation.
- `source/hs/hs.c` `object_beautify_evaluate` calls `source/objects/objects.c` `object_beautify`, which sets or clears
  `_object_movie_star_bit` on that **object**, not its model. The timeline now carries these source calls as `BEAUTIFY`
  events. `render_objects.c` checks this flag in `object_get_level_of_detail_pixels` while a cinematic runs and gives
  that actor `REAL_MAX`. The port keeps such actors as meshes and reserves their model textures before card uploads.
- `source/models/model_definitions.h` `struct model`: `detail_cutoff_pixels[5]` is the first float block. halotags calls
  index 0 "super high detail cutoff". The a10 values confirm the order: cyborg is 5, 50, 120, 250, 400 by index.
- a10 `detail_cutoff_pixels[0]` is 0 for nearly every model (5 for the cyborg and the assault rifle). OpenCE therefore
  draws an object at any distance, limited only by visibility and the far plane.

## Port behaviour before cards (departures)

- `MODEL_FAR` (40 wu) culled objects outright to save geometry.
- Once objects had spent `OBJECT_VERTEX_BUDGET`, the rest of the frame's objects were dropped.
- Under LOD pressure, every non-hero object switched to its far mesh, nearest included.

## What cards change

- An object with a resident card is drawn out to `CARD_FAR` (88 wu, inside `FAR_Z` 90). This is closer to OpenCE than
  the 40 wu cut.
- Objects are sorted nearest first (`draw_models`, as before). Only vehicles
  enter `impostor_choose` with a resident atlas; they use that atlas at every
  distance and disappear if upload fails. Marines, other characters, props,
  and space-scale geometry use their mesh path. The object vertex budget can
  still cull meshes under pressure. Vehicle scripted motion needs its matching
  animated atlas; a still card does not replace moving limbs.
- OpenCE's `detail_cutoff_pixels[0]` is now applied to models whose card carries it.
- A carded object skips its translucent mesh parts that frame.

## Bake (`tools/assets/bake_impostors.py`, step `impostors` of `build_a10.py`)

- Method after oot-sat (`saturn-homebrew/oot-sat/game/tools/build_npc_sprites.py`, `src/npc_sprite.c`): the converted
  model is rendered offline, orthographic and z-buffered, from fixed directions. At runtime the view nearest the camera
  is drawn.
- Larger than oot-sat's VDP1 sprites (5 yaw views, 64 px tall, 4 bpp, mirrored) because the PowerVR has room:
  - 58 views: a side ring of 16, rings of 12 at ±35°, rings of 8 at ±65°, plus straight above and straight below.
  - an 8 × 8 atlas with 64 px cells (32 px for objects under 0.25 wu)
  - ARGB1555, VQ, mipmapped: 89 KB per 512 atlas, 25 KB per 256 atlas
  - no mirrored views, because Halo models are not symmetric
- The baked geometry is the model level.c draws: the near LOD and the first permutation of each region.
- Animated models are posed in frame 0 of `anim_find_idle`'s animation, as level.c poses a placement. Rest pose would
  be a T-pose. The skinning math matches anim.c `mat_from`/`rig_skin`, using the conjugate quaternion convention.
- Shading is level.c's mesh term (0.45 + 0.55 sun). The sun's horizontal part is averaged over yaw because a card cannot
  be re-lit per placement.
- The card is centred on the model's bounds, not its origin, and pulled half its size toward the eye. Objects set into
  walls or floors stay whole.

## Runtime (`src/impostor.c`, `src/level.c` `load_cards`/`draw_cards`)

- At BSP load in gameplay, placed models' textures are preloaded first. They used to upload when first seen, and cards
  must not starve them of VRAM.
- Cutscene load order: character/hero/movie-star mesh textures, then vehicle
  animated and static atlases. Other object types get no atlases.
  Cutscene atlas cap 4 MB; gameplay cap 2 MB. Both keep 768 KB free VRAM reserve.
  BSP boundary now releases the previous shot's geometry, models, cards and textures before the next load. Retaining all
  shot atlases and model data exhausted Dreamcast VRAM across x10's 7→1→8→0 BSP sequence. The scene-wide animation
  preload and sound stream remain active; the next BSP reloads only its own visible dependencies. This is a Dreamcast
  residency adaptation to OpenCE `source/scenario/scenario.c` `scenario_switch_structure_bsp`, which unloads the old
  structure BSP before loading the new one. Cutscene vehicle atlases are card-only,
  so vehicle mesh textures are never uploaded even when an atlas upload fails.
  Earlier failed allocations retry within one BSP; resident animated clips are not uploaded twice within that BSP.
- Cutscenes use cards only for models under `vehicles\` or `scenery\vehicles\`. Every marine and other
  character keeps a mesh at every distance; scenery and BSP props also keep
  meshes. Vehicle mesh textures are skipped in cutscenes, and a vehicle with a
  missing atlas is hidden without mesh fallback or aborting the whole scene.
  The VERBOSE card row counts misses. This is the smallest presentation change
  requested after scorpion tag 1588 failed its atlas upload in BSP 8. The
  renderer still reads vehicle model metadata in RAM for bounds and scripted
  clip validation, but never submits its geometry or mesh textures to PVR.
  Scripted vehicles require their matching animated atlas rather than an idle
  picture. Gameplay also loads only vehicle atlases; vehicles in either mode
  have no mesh fallback or mesh texture upload, and all marine cards are disabled.
  OpenCE `source/render/render_objects.c` `object_get_level_of_detail_pixels`
  gives movie-star actors full detail, and `source/objects/objects.c`
  `object_beautify` sets that flag. Keeping marines and other characters as
  meshes follows that source behavior. Vehicle cards are a Dreamcast 8 MB VRAM
  and vertex-budget adaptation.
- Compact eight-view animated atlases stay cards even at elevated cutscene views. Nearest yaw approximates elevation;
  vehicle animated atlases already have elevated views. Gameplay view/LOD policy unchanged.
- Cards draw in the translucent list, because this PVR setup has no punch-through list. The vertex colour is
  `brightness`, clamped to 1.
- Debug overlay VERBOSE row `CARDS`: cards drawn, missing card-only extras and atlas KB during cinematics; gameplay shows
  resident model count and LOD pressure.

## Remaining differences from OpenCE

- Cards remain flat pictures:
  - gameplay idle cards have no animation beyond the idle frame; scripted cards use sampled limb poses
  - no per-placement lighting, change colours, or permutations other than the first
  - additive and glass shader parts are left out of the card
- Cards replace meshes that OpenCE would draw at its own lower LODs.
- Objects without a card still use the port's `MODEL_FAR` cut.

## Scripted limb/root bakes

Source trace, checked against `D:/Workspace-Claude/game-decomps/xbox/OpenCE`:

- `source/hs/hs.c` `unit_custom_animation_at_frame_evaluate` calls `unit_custom_animation_at_frame`.
- `source/units/units.c` `unit_custom_animation_at_frame` starts the named animation through
  `unit_start_user_animation`, then assigns its source frame. `unit_start_user_animation` selects a base animation,
  enters user-animation state and recomputes object node matrices. Optional six-frame transition interpolation
  exists in OpenCE; the port's existing cinematic timeline does not implement that transition blend.
- `source/models/model_animations.c` `animation_get_node_orientations` reads per-node rotation/translation,
  including compressed source data. `animation_graph_node_matrices_from_orientations` composes local node matrices
  under their parents and the object root. `animation_get_root_matrix` uses node zero's translation and rotation;
  `interpolate_node_orientations` interpolates translation and normalizes interpolated quaternions.
- `source/render/render_objects.c` `render_object_list` supplies animated node matrices to
  `source/models/models.c` `render_model`. OpenCE renders moving meshes, not temporal cards.

Dreamcast adaptation: `tools/assets/bake_scripted_impostors.py` reads the same selected, retargeted DCN2 graphs as
`pose_placement`; no invented motion. Bake removes the animated root from each posed mesh, retaining the model's
bind-root rotation so Halo's permuted skeletal axes do not turn the atlas sideways. Runtime applies animated root
rotation relative to that basis, then placement rotation/scale/translation. Root movement applied exactly once.

- Root quaternion/translation stored at every source frame (30 Hz). Runtime interpolates translation and shortest-path
  normalized quaternions using `pl->anim.t`, already derived from cutscene elapsed time minus animation start.
  Pause/loading, clip changes, restart and completion therefore use the same clock as mesh animation; no second timer.
- Limb poses sampled at roughly 6 Hz, at most 32 poses per clip, including both endpoints. Long clips use fewer samples
  per second (current longest: 2.17 Hz). Eight yaw views per pose, 32-pixel cells, one 512-square VQ/mipmapped atlas:
  89,430 texture bytes per clip. This bounds SH4 work and VRAM rather than caching full 30-Hz, 58-view movies.
- Vehicle clips use all 58 static-card view directions, including high/low elevations, with up to four limb samples
  per 512-square atlas. Full source-rate root movement remains independent of limb sampling. Current selected source
  graphs contain three lifepod vehicle clips; no scripted Warthog clip exists in this selected graph pack. Unscripted
  hangar vehicles use static cards and normal placement transforms; no invented Warthog clip is added.
- Bakes include cinematic-only mesh parts. Region selection remains first permutation, matching existing static-card
  limitation; attached objects still use existing skeletal marker evaluation, not baked marker locations.
- Scene/model/clip key and graph/model CRC32 identify the exact bake. Stale, absent, malformed, excluded or
  over-budget required clips fail cutscene loading. No mesh or unrelated idle-card fallback. Heroes remain meshes.
- Cutscenes keep animated cards above/below their baked horizon. Compact actor atlases approximate those angles;
  vehicle animated atlases include elevated views. Distances for eligible scripted cards use their
  transformed animated centre, not the original anchor.
- Load only at existing cutscene loading boundaries, before optional mesh textures; never read files/upload atlases mid-frame.
  Shared cutscene 4 MB atlas cap and 768 KB free-VRAM reserve apply. Additional metadata capped at 256 KB total. Model unload
  frees texture, metadata and clip list; subsequent level loading rebuilds them. Runtime logs resident clip counts.

Pipeline step `scripted-impostors` runs after `cinematics` in full `build_a10.py` builds. Direct rebuild:
`python tools/assets/bake_scripted_impostors.py --preview`. Outputs `assets_build/a10/campaign/scripted_impostors.pak`
and `.json`; `build_a10.py --stage-only` copies both into disc assets. Generated cache/PNGs stay under `assets_build`.
Cache depends on model, graph, bitmap pack and bake code; unchanged clips reuse output.

Format: DCSP uses the usual 12-byte pack index with key `(scene << 24) | (clip << 16) | model_tag`.
DCIA header `<4s4H5I>`: magic, version=1, source frames, pose count, view count, embedded DCIM offset, root-table
offset, pose-table offset, graph CRC32, model CRC32. Root rows: quaternion xyzw then translation xyz (7 floats).
Pose rows: source frame, half-size, centre xyz (5 floats). DCIM view table describes eight or 58 directions; texture
cell is `pose * view_count + view`. Metadata remains resident; texture bytes upload to PVR and are freed from main RAM.

## Tests

- `tests/test_impostors.py`: bakes a synthetic cube, checks view coverage, pak format and the quaternion convention,
  then builds and runs `tests/impostor_test.c`.
- `tests/impostor_test.c`: covers parse, view pick, card roll, bias and near reject, and every `impostor_choose` rule.
  Also checks scripted metadata bounds, nonfinite roots, quaternion sign/turn interpolation, pose midpoints and endpoint
  clamps. Given static and scripted pack paths, checks every real blob and every source-frame atlas-cell selection.
- `tests/test_scripted_impostors.py`: synthetic rotating/translating root plus moving limb, including permuted bind-root
  axes; reconstructed geometry must match direct skeletal skinning. Checks changing raster poses and each real clip's
  source-rate root transforms, endpoints and graph/model checksums.

## Forced cutscene cards: source and constraint

OpenCE rechecked: `source/render/render_objects.c` `render_object_list` supplies animated nodes to `render_model`;
`object_get_level_of_detail_pixels` gives movie stars `REAL_MAX`. `source/units/units.c`
`unit_custom_animation_at_frame` calls `unit_start_user_animation`, then sets source frame. Existing atlas clock/root
tracking retained. Forced cards depart from OpenCE mesh rendering for Dreamcast SH4 skinning/transform cost and vertex
budget. Scope: cutscene representation/residency; source root motion unchanged. Elevated eight-view cards remain approximate.
SH4ZAM check: `third_party/sh4zam/include/sh4zam/{shz_quat,shz_vector,shz_scalar,shz_trig}.h` provides the dot,
length, nlerp, interpolation, inverse, asin and atan2 functions now used for card sampling and attachment Euler angles.
No hand-written vector/quaternion math added. Host tests cover card selection, source movie-star event propagation,
missing-card no-mesh rule and BSP/sky retention while releasing mesh textures. Hardware/emulator picture still needs replay.
