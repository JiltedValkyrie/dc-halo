> **DEPRECATED 2026-10-29 (her ruling).** Impostor cards are no longer used anywhere: not in gameplay, FIREFIGHT, OUTPOST, the viewer or the cutscenes (the editor's Card
> representation rows now resolve to the model mesh). `src/level.c IMPOSTORS_DEPRECATED 1` stops `load_cards` / `load_motion_cards` from opening `impostors.pak` and
> `campaign/scripted_impostors.pak` (a requested card takes the old missing-pak path, `IMPOSTOR_ATLAS_NO_PAK`, and degrades to its mesh), and `tools/assets/build_map.py
> IMPOSTORS_DEPRECATED` neither bakes (`impostors`, `scripted-impostors` steps) nor stages either file on any map. Nothing was deleted: the bake scripts, `src/impostor.[ch]`, the draw
> paths and any file already in `assets_build` stay, switched off. **What replaced them:** the model's own far MESH (ships, characters, weapons) and, for rocks, trees and plants, the XFAR cross-quads
> and low-poly meshes (`cross_quads.pak`, `models_x.pak`; a separate system that stays). The text below is the history of the deprecated system.
>
> **Cutscene card rows are back (her ruling 2026-10-30).** x10's bridge shot fell from a steady 30 fps (b10) to about 19 when its editor card rows became meshes (7 fighterbombers at
> 4,217 vertices each; confirmed on hardware with the CINEMA PERF image, FEATURE_GAPS F53). In a baked scene only (`cinema_mode`), `load_cards` reads `cutscene_cards.pak` and
> `load_motion_cards` reads `campaign/scripted_impostors.pak`, exactly as b10 did; gameplay, FIREFIGHT, OUTPOST and the viewer stay card-free. `tools/assets/cutscene_cards.py`
> (build step `cutscene-cards`, last of a map build, in a10's `profile-bake` group) keeps from the full bake (`impostors.pak`, never staged) only the atlases of the models a scene asks
> for as a card: a cinematics.bin actor with a REPRESENTATION = 2 event while not hidden, and a `.pl` row whose byte 29 says card and not hidden in cutscenes. The blobs are copied byte
> for byte; a10's 10 atlases (0.70 MB) and its clip cards (3.15 MB) are byte-equal to b10's. A map with no such row gets no pak. A row whose atlas is missing or does not fit VRAM keeps
> its far mesh (`card_far`). Held weapons stay meshes (`CINE_HELD_CARDS 0`, her 2026-10-29 ruling). The full `impostors` bake runs only on an explicit `--only impostors`
> (verify_build_inputs names it after a models / bitmaps change of a map that has cutscene cards).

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

- `MODEL_FAR` (now 15 wu) culls mesh-only objects outright to save geometry. Carded objects retain their separate 88 wu card reach.
- Once objects had spent `OBJECT_VERTEX_BUDGET`, the rest of the frame's objects were dropped.
- Under LOD pressure, every non-hero object switched to its far mesh, nearest included.

## What cards change

- A card-capable object (a placement or cutscene actor whose representation is Card) with a resident card is drawn out to `CARD_FAR` (88 wu; a10's gameplay far clip is 90, other maps take theirs from map.bin), beyond the 15 wu mesh cutoff. For static card-capable models, the Dreamcast projected-radius card transition is 3 px; animated actors keep meshes so cards do not freeze their movement.
- Objects are sorted nearest first (`draw_models`, as before). By default no
  object enters `impostor_choose` with a card: every kind, vehicles included, uses its mesh path (OpenCE
  `render_objects.c render_object_list`; Halo-64 draws vehicles as models too, `tools/n64/models.py` `LOD_PREFERENCE` /
  `GROUP_BUDGETS["vehi"]`). Only an actor or placement marked Card in the map editor uses its atlas at every distance;
  if that card cannot be had it draws the mesh. The object vertex budget can
  still cull meshes under pressure. Scripted motion of a Card actor needs its matching
  animated atlas; a still card does not replace moving limbs.
- OpenCE's `detail_cutoff_pixels[0]` is now applied to models whose card carries it.
- A carded object skips its translucent mesh parts that frame.

## Bake (`tools/assets/bake_impostors.py`, step `impostors` of `build_a10.py` and `build_map.py`)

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
- Cutscene load order: mesh-actor (hero/movie-star) mesh textures, then static atlases of the models with a Card actor
  (most used first), then their animated clip atlases, then the remaining mesh textures. Models without a Card actor get
  no atlases.
  Cutscene atlas cap 4 MB; gameplay cap 2 MB. Both keep 768 KB free VRAM reserve.
  BSP boundary now releases the previous shot's geometry, models, cards and textures before the next load. Retaining all
  shot atlases and model data exhausted Dreamcast VRAM across x10's 7→1→8→0 BSP sequence. The scene-wide animation
  preload and sound stream remain active; the next BSP reloads only its own visible dependencies. This is a Dreamcast
  residency adaptation to OpenCE `source/scenario/scenario.c` `scenario_switch_structure_bsp`, which unloads the old
  structure BSP before loading the new one. A fully carded model's mesh textures are not uploaded; if its atlas upload
  fails, the request degrades and the mesh textures load instead.
  Earlier failed allocations retry within one BSP; resident animated clips are not uploaded twice within that BSP.
- Unless the editor profile asks for a card (section "Explicit card requests"), cutscenes use no cards: every kind,
  vehicles included, keeps a mesh at every distance, as OpenCE `source/render/render_objects.c` `render_object_list`
  draws it (Halo-64 also draws vehicles as models). OpenCE `object_get_level_of_detail_pixels` gives movie-star actors
  full detail, and `source/objects/objects.c` `object_beautify` sets that flag. The VERBOSE card row counts misses.
  Scripted Card actors require their matching animated atlas rather than an idle picture. Gameplay loads atlases only for
  models with a placement marked Card (and held weapons). Unedited x10/x20/x30 cutscene vehicles (bombers, Pelican,
  lifepod, hangar Warthog/Scorpion) therefore cost mesh VRAM and vertices; mark heavy ones Card in the editor (the old
  vehicle-card default came from scorpion tag 1588 failing its atlas upload in x10 BSP 8, so watch VRAM there).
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

Source trace, checked against `<OpenCE checkout>`:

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
  hangar vehicles are meshes unless marked Card (then static cards with normal placement transforms); no invented Warthog clip is added.
- Bakes include cinematic-only mesh parts. Region selection remains first permutation, matching existing static-card
  limitation; attached objects still use existing skeletal marker evaluation, not baked marker locations.
- Scene/model/clip key and graph/model CRC32 identify the exact bake. A stale, absent, malformed, excluded or
  over-budget clip leaves its model's card incomplete: the requested card degrades to the mesh, vehicles included (see
  "Explicit card requests"). Never an unrelated idle-card fallback. Heroes remain meshes unless a card is
  requested.
- Cutscenes keep animated cards above/below their baked horizon. Compact actor atlases approximate those angles;
  vehicle animated atlases include elevated views. Distances for eligible scripted cards use their
  transformed animated centre, not the original anchor.
- Load only at existing cutscene loading boundaries, before optional mesh textures; never read files/upload atlases mid-frame.
  Shared cutscene 4 MB atlas cap and 768 KB free-VRAM reserve apply. Additional metadata capped at 256 KB total. Model unload
  frees texture, metadata and clip list; subsequent level loading rebuilds them. Runtime logs resident clip counts.

Pipeline step `scripted-impostors` runs after `cinematics` in full `build_a10.py` builds. Direct rebuild:
`python tools/assets/bake_scripted_impostors.py --preview`. Outputs `assets_build/a10/campaign/scripted_impostors.pak`
and `.json`; `build_map.py --map a10 --stage-only` copies only the `.pak` into disc assets. The `.json`, cache and PNGs stay under `assets_build`.
Cache depends on model, graph, bitmap pack and bake code; unchanged clips reuse output.

Format: DCSP uses the usual 12-byte pack index with key `(scene << 24) | (clip << 16) | model_tag`.
DCIA header `<4s4H5I>`: magic, version=1, source frames, pose count, view count, embedded DCIM offset, root-table
offset, pose-table offset, graph CRC32, model CRC32. Root rows: quaternion xyzw then translation xyz (7 floats).
Pose rows: source frame, half-size, centre xyz (5 floats). DCIM view table describes eight or 58 directions; texture
cell is `pose * view_count + view`. Metadata remains resident; texture bytes upload to PVR and are freed from main RAM.

## Explicit card requests (map editor profile): degrade policy and overrides

Cards are chosen per actor/placement in the editor (`tools/mapeditor`, profile states Default / Model / Card). The
choice reaches the game as cutscene `REPRESENTATION` events (op 18, aux 1 mesh / 2 card) and as `.pl` byte 29.

OpenCE trace (what the card departs from): `source/render/render_objects.c` `render_object_list` draws every visible
object as a mesh, with the level of detail from `object_get_level_of_detail_pixels` (movie stars `REAL_MAX`);
`source/objects/objects.c` `object_new_from_scenario` places scenery/weapons/machines/equipment from the scenario
(`placement_flags`, `variant_number`, euler rotation) with no representation choice. A card is therefore a Dreamcast
VRAM/vertex adaptation, and the mesh is the OpenCE-closest result whenever a card cannot be had.

- **Degrade policy, never an abort.** A card request that cannot be satisfied degrades per model to its mesh: no
  `impostors.pak` or no atlas row (excluded / "no opaque textured surface"), unreadable atlas, VRAM cap or 768 KB reserve
  (`load_cards`), an incomplete scripted clip set (`load_motion_cards`: absent, stale CRC, 256 KB metadata cap, heroes
  with no baked clips). `resolve_card_requests` (level.c) then frees the model's atlases for its mesh textures, loads those
  textures, clears representation 2 on its placements and logs
  `Card request degraded to mesh: <tag name> (tag N): <reason>, ...` once per model. `preload_scene_models` returns -1 only
  for corrupt data. The decision is the pure `impostor_card_verdict` (impostor.c), host-tested.
- **Vehicles are like every other kind (2026-10-18).** Default is the mesh (OpenCE `render_object_list`; Halo-64
  `tools/n64/models.py` `LOD_PREFERENCE` / `GROUP_BUDGETS["vehi"]`, the 600-triangle decimated LOD of
  `tools/assets/convert_models.py`). A Card request on a vehicle follows the degrade policy above and never hides it; the
  old vehicle card default, `IMPOSTOR_CARD_HIDE` and `vehicle_card` are gone.
- **Mixed card + mesh of one model in one BSP** (the x10-alt a10b crewman: crew_panic_1-4 cards, six mesh crewmen) is
  supported. `cinematic_model_uses` is one scan of the actor lifecycle giving per model a card flag and a mesh flag
  (`cinematic_card_model_tags`/`cinematic_mesh_model_tags` are views of it). Residency (`impostor_card_resident`: atlas and
  every clip) is separate from "mesh textures skippable" (`impostor_card_mesh_skippable`: resident and no mesh user): a
  mixed model keeps its atlas and its mesh textures, and each actor draws as it is flagged. The old single predicate used
  both meanings, returned 0 for a mixed model, and aborted the campaign scene.
- **VRAM order.** Static atlases (explicit requests, plus held weapons in gameplay, most used first) load in one pass,
  scripted clip atlases after, so a requested model's static atlas is reserved before any clip can take the VRAM.
- **Gameplay `.pl` override.** DCPL row `<I6fB3x>` byte 29 is the representation (0 default, 1 mesh, 2 card; bytes 30-31
  reserved). `load_models` reads it into `placement_t.representation` (values above 2 ignored; old files hold padding
  zeros). A model with any card placement is eligible for an atlas (`placement_card`); `placement_mesh` records placements that keep the mesh, so a mixed gameplay model draws per placement.
  The atlas is per model but the card is per placement (`placement_may_card`: representation 2, never a machine): Default
  (0) and mesh (1) siblings of a carded model keep the mesh rules (`MODEL_FAR` reach, no card by distance, budget or
  size), exactly as before the atlas was resident, and a mesh actor of a mixed cutscene model does no card-pose work
  (`placement_motion` returns early). Unmet requests degrade as above and never hide the object. Campaign mode still skips `.pl` bipeds and vehicles.
- **`force_mesh`** (`impostor_choice_t`): set for representation 1. Order in `impostor_choose`:
  `force_card` (not locked) -> card or nothing; `list_full` -> nothing for a mesh-forced object (never a card), else the
  old card-or-nothing; `locked` -> near; `force_mesh` -> past the mesh range nothing, otherwise far/near by size, budget
  and pressure like an object without a card (no card rule applies). `force_card` wins over `force_mesh`.

Departure statement (AGENTS.md): cards depart from OpenCE (always a mesh) because the Dreamcast has 8 MB of PVR VRAM, a
bounded vertex list and SH4 skinning/transform cost. The smallest adaptation is a per-actor/per-placement card the user
asks for in the editor; with no request every kind, vehicles included, is the mesh. Remaining differences: a degraded request draws the mesh with the
port's usual limits (`MODEL_FAR`, the vertex budget); a card's detail, lighting, permutations and animation are the
limits listed under "Remaining differences from OpenCE"; mixed models hold both the atlas and the mesh textures for the
whole BSP (residency is per model per BSP, not per time); a scripted model needs every clip of its scene graph resident,
not only the ones its BSP plays, or it degrades as a whole.

## Enemy ship far cards (2026-10-21, user ruling; bake side)

User ruling 2026-10-21: the enemy ships (Banshee, Ghost, Wraith, c_dropship) stay visible out to the map's fog distance, and
far away they "need cards/LODs". This is a scoped exception to "vehicles are never cards" ([docs/archive/feature/VEHICLES.md](../feature/VEHICLES.md)
departure 1a): a ship is a card only when it is small on screen or far; near it keeps Halo's own LODs.

- **OpenCE.** `models/models.c render_model` draws a vehicle as its mesh down to `detail_cutoff_pixels[0]` and steps its
  geometry by the other cutoffs (`render_objects.c object_get_level_of_detail_pixels`). It has no card and no object draw
  distance. The c_dropship (2,956 triangles) and the Wraith (1,086) have one geometry in every LOD slot, so Halo never draws them
  cheaper.
- **Constraint.** SH4 transforms every object vertex (no vertex shader), and the object share of the vertex list is
  `OBJECT_VERTEX_BUDGET`. Several ships seen across a valley out to the fog line cost their full mesh each.
- **Smallest adaptation.** Past a small projected size, use the four-vertex card the bake already makes. The static
  card bake (`bake_impostors.py`) never left vehicles out: `EXCLUDE` names skies, first-person rigs, effects, markers and
  Cortana, not `vehicles\`. So every map's `impostors.pak` already has a row for each ship model in its `models.pak`. No bake
  code changed. Editing `bake_impostors.py` above its `# --- command line` marker would stale every a10 scripted clip
  (`bake_scripted_impostors.py cache_fingerprint` hashes that source). The change was to rebake the stale rows
  (`build_map.py --map M --only impostors` on a30, a50, b30, b40, c40, d20 and d40), because every ship row came from an
  older `models.pak`.
- **View set.** These are the normal 58 views: a side ring of 16, rings of 12 at ±35°, rings of 8 at ±65°, and straight
  above and straight below. The views cover a ship that pitches and banks, and one seen from above or below. `draw_cards`
  → `emit_card` takes the camera into model space through the placement's full `pl->r`, and `sync_vehicle_placements`
  copies the vehicle's pose there every frame. It picks the nearest of the 58 directions, then turns the cell's right and
  up vectors back through `pl->r`, so a banked Banshee's card rolls with it. No elevation row needed adding.
- **Cost.** Every ship atlas is 512 × 512 (64 px cells), VQ and mipmapped. The blob is 91,574 B and the texture is 89,430 B
  (87.3 KB of VRAM after level.c's 32 B round-up). Per map, counting only the ship models placed in the scenario:
  a30 175 KB (Banshee, c_dropship), a50 87 KB (c_dropship; the Wraith is in the palette only), b30 262 KB (Banshee,
  c_dropship, Ghost), b40 349 KB (all four), c40 262 KB (Banshee, Ghost, Wraith), d20 87 KB (c_dropship), d40 175 KB
  (Banshee, c_dropship). These come out of the gameplay atlas cap `CARD_VRAM_MAX` (2 MB, with 768 KB of VRAM kept free).
  Halving that cost is possible: a 256 atlas (32 px cells, about 23 KB) would need a per-model size rule below the CLI
  marker, or a `SMALL_RADIUS` exception, and that would stale the a10 scripted cache. It was not done, because the runtime
  pixel threshold decides whether 32 px cells are enough.
- **The dropship gun.** `vehicles\c_dropship\cd_gun\cd_gun` is a biped. It is the `built in gunner` (actor variant
  `cd gun turret gunner`) of the c_dropship's seats, not a scenario placement: no biped or actor palette row names it on
  a30, a50, b30, b40, c40, d20 or d40. The port spawns no built-in gunners, so it is never drawn as its own placement
  today, and it needs no ship card rule. Its atlas is baked anyway (it is in `models.pak`).
- **Runtime (`src/level.c`, wired 2026-10-21).** `ENEMY_SHIP_MODELS` sets `model_t.enemy_ship` by tag name. `vehicle_models_load` leaves
  `card_tried` 0 for those (every other vehicle keeps 1: never an atlas); `load_cards` picks them (`ship`), uploads the atlas, and does not
  set `card_only` (the mesh stays up close). `draw_models`' `pl->vehicle` branch: an enemy ship the player is not aboard drops the port's
  "occupied stays near" rule (OpenCE's pixel cutoffs alone), and under `ENEMY_CARD_PIXELS` (32 px projected diameter) or when the list
  is too full for its mesh it is `IMPOSTOR_DRAW_CARD` (opaque pass only; the translucent pass skips a carded placement). `draw_cards`
  sets `ship_vfog_card` + `enemy_ship_fog`: the card skips the shortened `FAR_Z` cut (out to `map_far`) and takes OpenCE's per object fog as
  PVR vertex fog, as the mesh does. `placement_may_card` is unchanged (`representation == 2`).
- **Stale cards.** A `models.pak` rebuild of a ship model (for example the dropship or Wraith hand cuts) stales its row
  (`model_crc` in `impostors.json`). Rerun `bake_impostors.py --map M --only-model TAG` or the `impostors` step. The
  scripted cache (`build_map.py --map a10 --only profile-bake`) does not apply here: only a10 has scripted cards, and they hold no
  ship.

## Tests

- `tests/test_cinematic.py` / `tests/cinematic_test.c` (`mixed` mode): a crewman-like model that is card and mesh in one
  BSP, carried actors across a BSP switch, a one-tick card, a CREATE that resets the card, bounded outputs, and the
  `REPRESENTATION` validation bounds (aux 0, 3 and 0xFFFFFFFF, arg 65536 rejected).
- `tests/test_cinematic_residency.py`: runs the real `preload_scene_models`, `resolve_card_requests`,
  `cinematic_card_complete` and `preload_model_textures` from level.c over that synthetic `cinematics.bin` with stubbed
  card loading: mixed model with everything resident, one clip short, no atlas row, VRAM failure with a row, a requested
  vehicle without an atlas (degrades to its mesh like any model), a fully carded model keeping its mesh textures unloaded, and the gameplay `.pl` placements.
  None may return -1.
- `tests/impostor_test.c`: `force_mesh` rules, `list_full` precedence, `force_card` without an atlas, and the pure
  residency policy (`impostor_card_*`).
- `tests/test_impostors.py`: bakes a synthetic cube, checks view coverage, pak format and the quaternion convention,
  then builds and runs `tests/impostor_test.c`.
- `tests/impostor_test.c`: covers parse, view pick, card roll, bias and near reject, and every `impostor_choose` rule.
  Also checks scripted metadata bounds, nonfinite roots, quaternion sign/turn interpolation, pose midpoints and endpoint
  clamps. Given static and scripted pack paths, checks every real blob and every source-frame atlas-cell selection.
- `tests/test_scripted_impostors.py`: synthetic rotating/translating root plus moving limb, including permuted bind-root
  axes; reconstructed geometry must match direct skeletal skinning. Checks changing raster poses and each real clip's
  source-rate root transforms, endpoints and graph/model checksums. Also the `draw_models` choice (extracted from
  level.c) for representation 0/1/2, vehicles and a degraded request.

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

## Held weapons (M2, 2026-10-15)

Actors hold their weapon as a card at the hand.

**What OpenCE does.**
- `ai/actors.c:2440 actor_customize_unit` creates the variant's weapon.
- `units/units.c:7675 unit_ready_desired_weapon` attaches it: `object_attach_to_marker(unit, weapon_class->hand_marker_name, weapon,
  weapon_class->grip_marker_name)` (`objects/objects.c:4126`).
- The hand marker comes from the seat's weapon class whose weapon type label matches the weapon's label (`units.c:8192`, the last
  matching class wins).
- Every a10 class has an empty grip marker, so the weapon's origin sits at the hand marker.

**What the port does.**
- `weapons.bin` (`export_weapons.py`) gives each actor variant its weapon and the hand marker of the `stand` seat's class:
  - marine and crewman: `right hand`, node 19
  - elite: `right hand elite`, node 21
  - grunt: `right hand`, node 16
- At BSP load, `level.c hold_weapon`:
  - resolves that marker on the actor model (`model_marker`, OpenCE `models.c:837 model_get_marker_by_name`);
  - stores `bind[node] * marker`;
  - loads the weapon's third person model and makes its atlas resident (`load_cards`, `held_card`). The mesh textures stay
    unloaded unless a pickup of that weapon lies in the BSP.
- Each frame:
  - The opaque model pass captures the hand of every drawn armed actor: `world = place * skin[node] * bind[node] * marker`, the
    composition `cinematic_mount` uses for cutscene attachments. Without a pose it uses the bind pose.
  - The translucent list then draws one card per held weapon (`draw_held_cards`). Its basis is the hand matrix, so `impostor_pick`
    chooses the view from the camera direction in weapon space.
- The actor's idle and move-front clips come from the same class (anims.pak `DCWC` stance table, `anim_stance_find`): rifle class
  for an assault rifle, pistol class for the security crewmen.

**Dreamcast departures:**
1. **A card instead of the attached weapon object.** This is the user's choice, made because of the vertex budget: an armed actor
   would add 600-700 mesh triangles at about 16 fps today.
2. **Bias 0.** The card sits at the weapon's own depth and is depth-tested against the body, so parts behind the torso are hidden.
   Static cards are pulled forward by `CARD_BIAS`; held cards are not.
3. **Lighting.** The sun is baked into the atlas in weapon space, so it turns with the gun. There is no flashlight term.
4. **No weapon card on a dead actor.** OpenCE keeps the weapon in the hand until `weapon_drop_delay_ticks` and then drops it (`units.c:2851`,
   :5703); the port drops the pickup after that delay (M3/M4) but the held card is gone at the instant of death (docs/archive/feature/WEAPON_AUDIT.md M4).
5. **No weapon when the body is not drawn** (culled, beyond reach, or the object list is full).
6. **Stand seat only.** The hand marker and the stance always come from the stand seat; OpenCE uses the current seat (alert, crouch
   and flee classes may differ). The class clip is played as is, with no random permutation (`model_animations.c:692`).
7. **A missing marker draws no card.** OpenCE falls back to node 0 (`objects.c:2123`). Only model-level markers are matched, as in
   OpenCE.
8. **64 px cells.** Held weapons get 512 px atlases with 64 px cells (`bake_impostors.py held_weapon_models`, from
   `weapons.json`); other small props keep 256 px atlases with 32 px cells.

**Weapons that are no weapons.bin kind (2026-10-26).** The held weapon code knew only the eight kinds (`weapon.h` WPN_*), so a variant
whose weapon is none of them held nothing: the sword elites (`elite commander energy sword`, `stealth elite major energy sword`), the
flamethrower carriers and the grunts' fuel rod guns. OpenCE attaches every variant weapon the same way (`units.c:7675`).
- `weapons.bin` variant `held_model` (u16, was pad; `export_weapons.py held_model_of`): the weapon's third person model when it goes in a
  hand marker, 0xFFFF none (an integrated weapon: hunter fuel rod, sentinel beam). Kinds carry it too; their path is unchanged.
- `bake_impostors.py held_weapon_models` gives those models the held 512 atlas (64 px cells).
- Carried today (hand marker, not a kind): energy sword on a50, b30, b40, c40 (`right hand elite`); flamethrower on c20, d20 and fuel rod
  gun on c40, d20, d40 (`right hand`).
- The energy sword's blade is two additive parts (`es blade top` / `es blade bottom`, kind 2); a card holds only opaque surfaces, so the
  sword's card is the hilt alone. The runtime draws the sword as its mesh (128 triangles near, 46 far; `draw_weapon_mesh`, which draws
  the additive parts additively).
- Runtime (`level.c`): `hold_weapon` loads the variant's `held_model` for a weapon that is no kind into `held_extra` (4 entries per BSP,
  by tag; `held_extra_add` marks a model with an additive shader `held_mesh`); `capture_held` takes the model through `actor_held_model`
  (the kind's `held_models` entry, else the linked variant's `held_extra`); `draw_held_cards` draws a `held_mesh` model as its mesh. A `held_mesh` model gets no atlas (`load_cards` skips it: the hilt-only
  card would cost 89 KB of VRAM for nothing) and its mesh textures preload with the BSP (`preload_model_textures`, no first-sight hitch). The
  actor's gameplay weapon stays GP_WEAPON_UNKNOWN (the sword elites stay melee only, `gameplay.c` melee_only_weapon). Its dynamic light (`ligh` "energy sword dynamic" at the `flare` marker, the weapon's only attachment) is not
  drawn: weapon lights are not exported (`export_dynamic_lights.py`).
- Main RAM per BSP that places such an actor: energy sword model 7.6 KB, fuel rod gun 26 KB, flamethrower 40 KB (models.pak blobs).
  VRAM: the sword's 128 x 128 base map (mesh); the fuel rod gun and flamethrower each a held atlas (89 KB) like a kind.

**Budget.**
- VRAM: 4 atlases x about 89 KB = 349 KB, only for the weapon kinds carried in the current BSP.
- Vertices: 4 per held weapon on the translucent list (at most 32 weapons = 128 vertices).
- CPU: two 3x4 multiplies and one transpose per armed actor drawn.

**Tests:** `tests/test_held_weapons.py`:
- `anim_stance_find`;
- the baked stance rows;
- the real `models.pak` hand markers through the `level.c` code;
- every armed variant's marker;
- the 64 px atlases.

`tests/test_cinematic_residency.py` checks that a held atlas is resident in gameplay and not in cutscenes.

**Cutscenes (2026-10-22).** User ruling: "all non-hero characters (Chief, Johnson, enemy) do not get 3D weapons, they get the imposters. This frees up triangles for the scene." Already so in gameplay; the baked scenes now follow the same path.
- Which weapons: a weapon model of weapons.bin (`level.c cine_held_card_test`: the models `hold_weapon` / `capture_held` draw as held cards) attached to a parent that is neither Cortana nor the captain: the units' initial weapons (the `0x8000 + holder` actors of `build_cinematics.py attach_held_weapons`) and a weapon a script attaches (`objects_attach`: the Chief's and a marine's rifle in x30, a30's bridge rifle, c40's). The captain's handover pistol (a prop in a hero's hand) and any attached object that is no weapon model stay meshes.
- How: `cinematic_model_uses` counts such a child as a CARD use (`cinematic_set_held_card_test`), so `load_cards` makes its static atlas resident like any requested card; `cinematic_models` marks the placement `cine_held`; `draw_models` hands it to `capture_cine_held`, which fills the gameplay `held_cards[]` from the placement `cinematic_mount` already put at the hand (`place * skin[node] * bind[node] * marker`, the composition `capture_held` uses, grip marker empty), and `draw_held_cards` draws it: bias 0, the view picked in weapon space, and the mesh (`draw_weapon_mesh`) when the atlas is not resident. Gameplay is untouched (`tests/test_held_weapons.py CutsceneHeldWeaponTests` pins the five gameplay functions by hash).
- Triangles saved (assault rifle 636 each, the only weapon model in the a10, a30, c10, c40 and d40 scenes): a10 x10 37 rifles, up to 13 at once (8,268), x30 2 (1,272), a30 bridge 1, c40 insertion 2 (1 at once), c10 x50 and extraction 1 each, d20 insertion / lift / fall 1 each and captain 2, d40 x70 legendary 1; x20 and the handover none. Cost: the rifle atlas, 89 KB of video memory per weapon kind in the scene (impostors.pak has a row for the assault rifle, pistol, plasma pistol, plasma rifle and the two grenades on a10; the others on each map's own pak); a weapon whose atlas does not fit is its mesh. Not booted.

**Thrown grenades and dropped weapons (2026-10-19).**
- OpenCE: a thrown grenade is a projectile object with the equipment's model (matg grenades); a dropped weapon is its model on the floor (`units.c:6853-6870`). The port had a 0.022 wu dark ball for the frag grenade and no card for weapons the BSP did not give an actor.
- Dreamcast departure, as the held weapons: a card of the model. The `weapons.bin` grenade record carries the equipment's model tag (`wpn_grenade_def_t.model`, was pad; re-export needed, 0 in an old file keeps the old ball/glow). `level.c draw_grenade_card` draws it spinning about the vertical on the translucent list.
- Every weapon model the BSP already has (carried or placed) gets a resident card, so a swapped or dead-actor drop is visible. `load_cards` loads held weapon and grenade atlases before scenery atlases (they have no placement uses to rank by, so scenery cards could take the VRAM first).
- Not verified on screen: the user boots the dev image.

**Weapons and grenades always show (2026-10-21).** User boot: thrown grenades and fallen weapons were not drawn, armed enemies and marines often held nothing, a dead body's weapon never appeared. The ruling: every weapon except the Chief's is its card; if VRAM is full, its model.
- Cause found in `load_cards`: a card loaded only while `pvr_mem_available() >= bytes + CARD_VRAM_RESERVE` (768 KB), and the cards load after every world and actor texture, so at 640x480 none of the weapon atlases (89 KB each, grenades 25 KB) fitted, and a card that is not resident was drawn as nothing (`capture_held`, `draw_held_cards`, `draw_grenade_card` each returned silently).
- Held weapon and grenade atlases (`held_card` models) now keep a reserve of 192 KB (`CARD_VRAM_RESERVE_HELD`), scenery cards the old 768 KB.
- A weapon or grenade without a resident card is drawn as its mesh (`level.c draw_weapon_mesh`: `draw_regions` on the translucent list at fade 0.996, so every part, nearly opaque; near geometry within 14 wu, the low one past it). The mesh textures upload lazily from the slack `fit_room` leaves; a part whose texture cannot upload draws nothing (`draw_part_missing`). `capture_held` no longer needs the card; it needs the model.
- An armed actor drawn as its own card now has its weapon too (`capture_held_card`: the bind pose hand, as a far body in the bind pose).
- A weapon lying on the ground (a drop of a dead actor or the player, `model_tag` 0) is drawn out to 60 wu (was 20), card or mesh.
- Not changed (departure 4 stays): a dying actor's weapon is not in its hand during the death clip; it appears on the floor at the drop delay (`units.c:6853`). OpenCE also drops the carried grenades at death (`unit_died`); not ported (docs/archive/feature/WEAPON_AUDIT.md M4).
- Boot: look at armed enemies and marines at 5, 15, 30 wu; a dead elite's rifle on the floor; a thrown frag and plasma grenade; serial lines `Object card skipped (VRAM)` say which atlas still fell back.

## Cortana card (2026-10-19)

**Retired 2026-10-20:** the user ruled she is never a card (the Halo 2 Cortana mesh with OBJECT DETAIL tiers, docs/archive/reference/ASSETS.md "Halo 2 Cortana"); `characters\cortana\` is back in the EXCLUDE lists and the code below is unused. The user asked for Cortana as a high resolution card. Dreamcast adaptation, not OpenCE: OpenCE draws her mesh with the additive `cortana_body` / `cortana_hair` shaders (docs/archive/campaign/CAMPAIGN_PRESENTATION.md); the card is 2 triangles instead of 2687 and the mesh is the fallback when the card cannot be had (the usual degrade policy).

- `tools/assets/cortana_card.py`: ONE view from the front (+X), 256 x 256 texels per picture, ADDITIVE (light on black: the sum of every surface a ray crosses, as the additive mesh draws, so no alpha cut-out and no colour bleed). Her texture comes from the preferred package's own PNG (`import/prefer/...`), because its bitmap is not a retail tag. `characters\cortana\` is no longer in `bake_impostors.EXCLUDE` / `cutscene_profiles.EXCLUDE_PREFIXES`.
- Static card: impostors.pak row, DCIM 1 view, 256 square, 24 KB. Clips: scripted_impostors.pak, DCIA 1 view, 1024 square atlas of 4 x 4 cells, up to 16 poses (350 KB of VRAM each), root motion per source frame exactly as the other scripted cards. Her five x20 clips are 1.78 MB together against the 4 MB cutscene cap; any clip that does not fit degrades her to the mesh.
- Sampling: the usual 6 Hz, capped by the 16 poses, so her 296 frame clip runs at about 1.6 Hz (the others 5 Hz). The pose nearest the clip time is shown; there is no cross-fade.
- Runtime: `impostor_motion_parse` accepts the second layout (1 view, 1024, grid 4, 11 mips, 351574 byte texture); `level.c` draws her cards with the additive header (`add_full`) at the same 0.72 dimming as her mesh, and lets a clip blob be 512 KB.
- Default: `build_cinematics.py` emits `REPRESENTATION` card for every actor whose model is Cortana unless the profile says Model (`cutscene_profiles.effective_actor` mirrors it). Gameplay placements are unchanged (she has none).
- Not verified on screen: the user boots the dev image.
- Cross-fade (same day): Cortana's card draws the two poses either side of the frame at weights (1 - t, t) (`impostor_sample_t.pair_*`, `level.c draw_cards`), 4 vertices more, so the slow sampling of her long clip is not steppy. Additive, so the two pictures add up to one at every frame.
- Residency (2026-10-19): her five 352 KB clip atlases did not fit next to the 768 KB free-VRAM reserve (VRAM is 91-95% used), so the card degraded to the mesh in the bridge cutscene. Her clip cards are now lazy: the texture stays in RAM (1.76 MB) and `motion_cards_prepare` copies the clip a placement plays into the model's ONE VRAM slot (352 KB) before the scene begins, after `pvr_wait_render_done`, once per clip change. A placement whose clip is not in the slot draws nothing that frame. `cortana_level` (mesh and card) now breathes and shimmers like the stand and engines (`update_glow_time`).
