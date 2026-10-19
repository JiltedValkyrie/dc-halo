# Culling fix

Root cause: camera room guessed from overlapping render-chunk boxes. Every
containing box added its PVS and seeded full-screen portal traversal. Hidden
rooms could enter visibility before portal rejection even started. Second
cause: wholly rearward portals inherited full-screen bounds on projection failure.

Source trace:

- `D:/Workspace-Claude/game-decomps/n64/halo-64/port/n64/game/n64_render_game.c`:
  render view calls `scenario_location_from_point`, then
  `structure_bsp_get_cluster_pvs` for that one camera cluster.
- `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source/structures/structure_visibility.c`:
  `structure_visibility_find_camera` calls `bsp3d_test_point`, maps collision
  leaf through `structure->leaves` to cluster. `structure_visibility_compute`
  calls `structure_visibility_find_clusters`; traversal starts from camera
  cluster. `structure_visibility_traverse_cluster` filters neighbors by PVS
  and intersects visible portal hulls.
- OpenCE `source/structures/structure_bsp_definitions.h`: `structure_leaf`
  stores signed cluster index. Corresponding tag layout: leaves reflexive at
  224, 16-byte leaves, cluster at byte 8.
- OpenCE `source/structures/structure_bsp_definitions.c`:
  `structure_bsp_get_cluster_pvs` indexes rows rounded to 32-bit words.

Change: append optional `DCLF | count u32 | cluster i16[count]` after existing
DCPV rows. Reuse loaded collision tree through `coll_point_leaf`; existing
SH4ZAM `shz_vec4_dot` computes plane side. No duplicate tree or handwritten
vector math. Tables freed on BSP unload. Camera, placement home and sky lookup
use authored leaf cluster. Existing multi-cluster object bounds remain.

Dreamcast adaptation: existing conservative portal rectangles retained instead
of OpenCE polygon hull intersections to bound SH4 work. Rearward polygons now
reject; polygons crossing eye/near plane still retain incoming rectangle.
Traversal-budget overflow still falls back to PVS, never incomplete visibility.
Legacy files without leaf table retain box approximation. Invalid/solid camera
lookup shows all clusters; OpenCE can reuse previous camera leaf instead. This
conservative fallback avoids missing geometry during fly/debug cameras, but can
overdraw outside valid leaves. Closed doors still have no dynamic occlusion.

Validation: host regression executes actual cluster lookup, PVS selection and
portal traversal with overlapping rooms, leaf changes, rearward/forward/eye-crossing
portals, invalid camera and legacy assets. Collision test covers empty/solid and
unloaded leaf queries. Converter test checks row preservation, leaf ordering and
invalid cluster rejection. All nine a10 BSP visibility tables regenerated and staged; the `collision` step of
`build_map.py` writes the same tables for the other maps.
Dev disc only; emulator triangle reduction and visual boundaries await user run.

## Objects through walls, whole rooms per chunk (2026-10-16)

Symptoms: actors drawn behind walls; ~12k triangles submitted while facing a wall.

Causes found in `src/level.c`:

- `placement_visibility` gave an object every cluster whose bounding box overlapped
  its sphere. Cluster boxes are the union of chunk boxes and overlap heavily on a10
  (corridors above and beside rooms), so an actor in the next room was "in" the
  visible cluster too, and `draw_models` only asked whether any reached cluster was
  visible, never where on screen that cluster is seen.
- One chunk per (cluster, material): `chunk_in_view` tested a box the size of the
  whole room against the frustum and the cluster's portal rectangle, so facing one
  wall transformed and submitted the entire room, and the entire next room through
  any portal rectangle it overlapped.

Source trace (OpenCE):

- `source/objects/objects.c` `object_reconnect_to_map`: the object's cluster from
  `scenario_location_from_point` (leaf), then `cluster_partition_reconnect`
  (`source/structures/cluster_partitions.c`) which calls
  `structure_clusters_in_sphere` (`source/structures/structures.c`): the home cluster,
  then recursively through every portal `sphere_intersects_cluster_portal` accepts
  (sphere cuts the portal plane, centre within the portal's bounding radius, and the
  circle on the plane passes `convex_hull2d_test_circle` in `source/math/geometry.c`:
  the centre is not farther than the radius beyond any polygon edge).
- `source/structures/structure_visibility.c` `structure_visibility_find_objects`:
  per rendered cluster, each object in it passes `render_frustum_sphere_visible`
  against that cluster's own frustum (`rendered_cluster->frustum`, from its portal
  clip bounds).
- `structure_visibility_traverse_subclusters` (same file): per rendered cluster, each
  `structure_visibility_subcluster` has `world_bounds` tested with
  `render_frustum_cube_visible` against that cluster's frustum; only the surfaces of
  passing subclusters are drawn. The sbsp tag carries these (invader
  `ScenarioStructureBSPSubcluster`: world bounds x/y/z, surface indices). a10a has
  675 subclusters over 33 clusters, median 64 surfaces each.
- halo-64 `port/n64/game/n64_render_game.c` `object_reaches_visible_cluster` uses the
  same object cluster list against the PVS; `port/n64/src/n64_render.c` splits
  clusters over 32 batches into groups of 16 by halving the longest side and
  frustum-tests group then batch (its own spatial split, not the tag's).

Changes:

- `clusters_in_sphere` / `sphere_meets_portal` (level.c): the OpenCE flood over the
  portals on the disc. The portal plane is taken from the first three corners (the
  tag's plane index is not exported); the polygon test runs in 3D with the plane
  normal, with the polygon winding fixed from the stored centroid, which is the
  same half-space test as the dropped-axis projection. The bounding-radius early-out
  is skipped (no stored radius; the edge test is exact enough). Legacy assets
  without the leaf table, and positions outside every leaf, keep the box overlap.
  Static placements and actors both go through `placement_visibility`.
- `placement_in_rects` (level.c): when portal rectangles are on, an object's box
  rectangle must meet the portal rectangle of a visible cluster it reaches, the same
  test `chunk_in_view` applies to world chunks. A box reaching the eye is drawn.
- `tools/assets/convert_bsp.py` `cell_partition`: a chunk per (cluster, material,
  subcluster cell). Each final triangle goes to the subcluster whose world bounds
  hold its centroid (nearest bounds otherwise, after lightmap splitting and any
  decimation moved it), cells under `CELL_MIN_TRIS` (48) merge into the nearest cell.
  Chunk boxes come from the cell's own vertices. Hand-imported chunks
  (`import/3d`, keyed by cluster and material) stay whole. DCBS layout and version
  are unchanged; `.dco` owners repeat per cell.

Dreamcast adaptations: cells are merged below 48 triangles to bound the per-chunk
8-corner transform and sort; OpenCE tests every subcluster. Object rectangles are
box rectangles against portal rectangles rather than a sphere against a portal-hull
frustum (as the world already was). Behaviour difference: a merged cell can draw a
few more triangles than OpenCE's subcluster test; nothing is drawn that OpenCE
would hide, beyond what the rectangle approximation already allowed.

Validation: `tests/test_visibility.py` flood harness (own cluster, through a portal
of either winding, two hops, a room with no portal never reached, sphere beside the
opening rejected, clipping an edge accepted); `tests/test_bsp_cells.py` partition
(split by bounds, small cell merge, gap fallback, single subcluster). All BSPs
regenerated. Triangle counts and the wall case await the user's dev image boot.

## M8 culling repairs (PERF_PLAN phase 5, 2026-10-18)

Source: OpenCE `structure_visibility_traverse_cluster` (the rectangle walk this port already follows); the changes below are speed and
completeness, not new behaviour.

- **DCO2 chunk owners.** `convert_bsp.py` `pack_owners`: `'DCO2' | count u32 | count x 4 x u64`, bit c of the 256 bit mask = cluster c lists
  a surface of the chunk. The first format (DCOW, one u64) cut the mask at cluster 63, so the 11 BSPs with more than 64 clusters
  (a50_hangar, a50_muster, c10_exterior a-d, c20_2/3, d20_hangar, d20_muster, d40e) fell back to the home cluster rule and
  `chunk_in_view` skipped the rectangle test for every chunk. Runtime (`level.c`): `chunk_owner` is `uint32_t (*)[8]`, `build_chunk_order`
  ANDs eight words with `vis_bits` (the `vis64` mask is gone), and `chunk_in_view` walks the set owner bits with `__builtin_ctz`. The loader
  reads DCO2, and a DCOW file only when the BSP has 64 clusters or fewer (then in words 0 and 1, identical to before); a DCOW file for a
  larger BSP is ignored, which is today's home cluster behaviour. Maps get DCO2 when their converter runs (`build_map.py` runs
  `convert_bsp.py`); a10 was regenerated 2026-10-18. a10 has at most 58 clusters, so DCO2 changes nothing there: that is what the
  `CULL byp` counter shows (a10 byp 8-28 per frame in Boot A was all the near-the-eye case below, none the cluster limit).
- **Portal adjacency** (`src/portal_adj.h`, built at BSP load): `portal_walk` loops its cluster's own portals, ascending, instead of
  scanning every portal of the BSP per visit (same visit order, same result; `tests/portal_adj_test.c` checks it against the scan), and
  loads XMTRX once per visit instead of once per portal. Without adjacency (allocation failure) rectangles stay off, so everything in the
  PVS draws.
- **Budget overrun**: unchanged. A stopped walk keeps the conservative all-on fallback. Boot A read `CULL ovf 0` in every shot with 6-8
  walks per frame, so `PORTAL_WALK_MAX` (4096) stays.
- **Near-plane rectangles: not done (departure from the plan, with the reason).** The plan clips a straddling portal or chunk box to
  z = near_z and projects the rest. A ray in the view frustum that passes through the part of a portal nearer than near_z in depth
  continues into the next room and is visible, but the clipped polygon has no footprint for it, so the next room would be culled while the
  eye is within about 10 cm of the portal plane (standing in the doorway). Clipping at an epsilon instead keeps those rays, and then the
  clipped polygon's extent is huge on one axis, so there is nothing left to narrow. For chunk boxes the bypass is the box reaching the eye:
  the floor and walls around the camera, which are in view anyway. The pass-through stays (`prof_rect_bypassed` counts those chunks).
