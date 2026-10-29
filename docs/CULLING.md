# Culling fix

Root cause: camera room guessed from overlapping render-chunk boxes. Every
containing box added its PVS and seeded full-screen portal traversal. Hidden
rooms could enter visibility before portal rejection even started. Second
cause: wholly rearward portals inherited full-screen bounds on projection failure.

Source trace:

- `<Halo 64 checkout>/port/n64/game/n64_render_game.c`:
  render view calls `scenario_location_from_point`, then
  `structure_bsp_get_cluster_pvs` for that one camera cluster.
- `<OpenCE checkout>/source/structures/structure_visibility.c`:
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
overdraw outside valid leaves. Closed doors: see "Closed doors" at the end of this file (2026-10-20).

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

- `clusters_in_sphere` / `sphere_meets_portal` (level.c; the test itself is
  `portal_sphere_meets` in `portal_door.h`, so a host test runs the real code): the
  OpenCE flood over the portals on the disc. OpenCE reads the portal plane from the
  collision bsp (`portal->plane_index`, `structures.c:344-436`); the disc exports no plane
  index (`convert_bsp.py` writes the corners and the centroid only), so the plane is
  **Newell's normal of all the corners, through their mean** (fixed 2026-10-21). It was the
  cross product of the first three corners: zero when those lie on one line, and then the
  test answered "no" for every sphere (portal "degenerate"); nearly zero when they are
  nearly collinear, a plane tilted by the rounding. 807 of the 1610 portals of the 41
  converted maps the replay loader reads (a10, a30, a50, b30, b40, c10, d20; it does not read
  the c20, c40 and d40 files) whose first three corners close to a line (sine of the angle
  0.2 or less) were answered wrongly; an object beside one never reached the cluster behind it
  (not drawn from there). a10a portals 17 and 18 are two, and with them the reach guard of the
  door gate refused two cryo doors.
  Proof over those maps (a throwaway script, not in the repo: random spheres 0.05 to 4 wu around each portal
  against a double precision Newell reference): for the 922 portals whose first three corners are
  well conditioned the old and the new answer are identical (0 of 277k samples differ); for the other
  1610 the old answer was wrong in 807 portals (42508 of 483k samples) and the new one in 3 (44
  samples, against a reference that fixes the winding with the stored centroid; b30a 148 has a
  centroid 0.5 wu off its corners). The polygon test runs in 3D with the plane
  normal; the inside of every edge is its left side for Newell's normal, so the stored
  centroid is no longer used for the winding; it is the same half-space test as the
  dropped-axis projection. The bounding-radius early-out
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

## Closed doors stop the portal flood (2026-10-20, leak rule 2026-10-21, dev image, boot pending)

Dreamcast DEPARTURE from OpenCE. Reason, difference and wiring below; the numbers are a host replay and a host ray trace of level.c's visibility, not a boot.

- **OpenCE.** `structure_visibility_traverse_cluster` (`source/structures/structure_visibility.c:1745-1820`, called from `find_clusters` :1830-1885) floods through every
  camera facing portal whose neighbour is in the PVS: facing test, convex hull clip, the z_far test (:1790-1793), `clip_bounds` union (:771
  `grow_clipping_rectangle_by_portal_hull`). The file has no door, machine or occluder input (grep `occlu` finds only lens flares, `render.c:345`). A closed door is an
  opaque object, and the depth buffer hides what is behind it.
- **Platform reason.** The SH4 does all vertex work (no vertex shader, 2-3 us per vertex, PERF_NOTES) and the Z buffer cannot give that time back. The cryo bay start
  (a10a, POS -55.43 0.80 0.62, yaw -0.25, pitch 0.16, widescreen xsq 0.75; the replay reproduces the user's VERBOSE VIS count of 244 chunks, 241 after the 10-29 converter changes) transforms 15154 BSP vertices, of
  which 7581 are in rooms behind the four closed cryo doors (portals 13, 17, 18, 20).
- **Smallest adaptation: three parts.**
  1. *The gate.* `portal_walk` (level.c) does not take a portal while `door_gates_portal` is true. That needs all of: the portal has a covering door (found at the BSP load);
     that placement exists (not hidden, not absent: a script that destroys or has not yet created the door floods again), its device is valid and present, its model is posable and
     the device is not reversed; the machine is at its bind pose exactly as `device_posed` means it (position 0, velocity 0, and with a power overlay full power: an opening, closing
     or powered-down door floods, on the same frame it is drawn posed); the door origin is within 0.9 of its draw reach (`placement_reach`); **the last opaque pass drew the door
     whole** (`draw_models` stamps `door_drawn[placement]` with `door_stamp` when a kind 5 machine went through `draw_regions` with every opaque part textured, `draw_part_missing`
     stays 0, and the list still had room, `verts_left > 6`; the gate asks for the previous pass's stamp, so a door that was out of view, dropped by the object budget or short of a
     texture upload floods, one frame late); the eye is not within 0.5 wu of the portal's box. Never in a cutscene (`cinema_mode`: no devices there). Any doubt floods.
  2. *The leak rule*, below: what the camera sees directly next to a gated door is kept.
  3. *The PVS limit*: a leak chunk must still own a cluster of the home cluster's PVS (`vis_pvs_bits`, taken before the rectangles narrow it), so the rule never draws what Bungie's
     visibility data rules out.
- **Which door covers a portal** (`src/portal_door.h`, `portal_doors_build` in level.c, once per BSP load after `devices_bind` and `placement_visibility`): a kind 5 machine
  placement with a device, whose origin is within 0.8 wu of the portal centroid, whose model has only opaque shaders (kind 0: no glass, alpha, alpha test, additive,
  multiply) and whose drawn geometry covers the portal polygon from BOTH sides for EVERY geometry (LOD): 32 x 32 sample points over the polygon (2 cm margin to its edges
  so the frame does not count), each must lie under a door triangle within **0.2 wu** of the portal plane (the a10 doors sit 0.05 to 0.15 off it; was 0.5); a back-face-culled
  shader only blocks the side it faces; 99.5% of the samples. A door that fails stays flooded: a10 `door blast closed` (its low geometry covers 63% of the doorway, measured),
  `door blast half` (the gap under the gate), the jeff tube doors (49%), every glass or alpha door. At most 32 gated portals per BSP (two leak bits each in a u64; a10a has 17).
- **The leak rule** (`portal_door.h` `portal_door_leak_*`, tables in `portal_doors_build`). A chunk is listed by the clusters that own its surfaces, and the faces that border a
  doorway (frame, sill, the wall it is cut in) are often owned only by the rooms behind the door. Skipping the portal drops those clusters and the chunk with them although the camera
  sees it directly. So per gated portal P and per side of P's plane the camera can be on, the BSP load marks every chunk with a triangle that is within `PORTAL_DOOR_LEAK_NEAR`
  (1 wu) of P's box and either reaches more than 0.02 wu in front of the plane on that side, or lies in the band 0.2 wu behind it to 0.02 in front and (one sided material) faces that
  side. Triangles are read as `draw_chunk` reads them (DCBS v4+ chunks are strips, odd triangles turned round). Cells get the OR of their chunks, static placements get the same bits
  from their bounding sphere. A gate that fires remembers (slot, camera side) in `door_gate_seen` (`portal_door_side` of the eye); `build_chunk_order` keeps a chunk the flood dropped
  when its bits meet `door_gate_seen` (and the PVS limit), `chunk_in_view` skips the portal rectangle for it (the frustum test and the facing cone stay), and `draw_models` lets a marked
  static object skip the cluster and rectangle tests (the range and frustum tests stay). Cost: 5.6k triangles tested per a10a load (0.2 ms on the host, an estimate of 15-20 ms on the SH4,
  not measured), 10 KB of tables, one 64 bit AND per chunk per frame.
- **Measured** (host, `tests/test_portal_door.py` and a ray tracer over the replay: BSP triangles with back face culling plus the closed doors' triangles at their placements; a pixel
  differs when its nearest opaque surface, or the translucent one in front of it, changes against the ungated flood).
  - a10a start, four cryo doors closed: 241 chunks / 15154 BSP vertices -> **163 / 10463 (-31%)** with the leak rule (119 / 7573 without it); **0 differing pixels** at yaw -0.25 pit 0.16
    and at yaw -0.90 pit -0.03 (167 / 10826 -> 150 / 9994, plain gate 122 / 8243), at 128x96 and at 96x72, for both geometries (LODs) of the cryo door. No door closed: OpenCE's 244 (241 after the 10-29 converter changes).
  - 124 cameras in the bay (grid of positions x 6 headings, doors closed, a gate firing): vertices -19.7%; 119 of them identical, 5 differ by at most 44 pixels of 6912 (0.6%).
    The plain gate there: -30.4%, 7 poses differ, up to 506 pixels (7.3%).
  - 537 cameras 0.6 to 7 wu from every gated door of a10a on both sides, every gated door closed: vertices -42.1%; 5 poses differ. The plain gate: -54.0%, **254 poses differ**,
    up to 2609 pixels (38%): standing 1 wu from a door, the frame and the wall around the doorway change 9-13% of the screen (the leak rule's reason).
  - **Gate set of the shipped code (2026-10-21 review fix).** The reach guard in `portal_doors_build` (the door must be drawn from both clusters of its portal) uses
    `sphere_meets_portal`; with the old first-three-corners plane it refused portals 17 and 18 (a10a placements 95 and 96 reached cluster 0 only), so the engine gated 12 portals
    and 241 -> 152 chunks / 15154 -> 9513 vertices at the start pose, not what is written here. With Newell's normal the guard refuses no door of a10a-g and the gated set is the
    17 portals 11-20, 22-25, 27, 30 and 32 (a10a 17 of 34, a10b 17 of 37, a10c 5, a10d 6, a10e 3, a10f 10, a10g 4, x10hangar 0). `tests/test_portal_door.py` now models the
    guard (`cluster_at` + `clusters_in_sphere` + the real `portal_sphere_meets` through the shared library) and pins these sets and the 241 -> 163 start count, so a change of the real
    gated set fails the test. All 17 doors cover 100% of their samples from both sides (not marginal), so no threshold separates 17 and 18 from the rest.
  - **17 and 18 in or out (decided with data: in).** A ray trace of 1050 random cameras (0.12 wu or more from every surface; 600 at 128x96 and 450 at 96x72; 70% within 3 wu of a gated door;
    doors closed): 4 poses differ, 7 pixels in all (1 to 3 each). The same 600 at 128x96 with 17 and 18 not gated: 1 pose, 2 pixels; gating them saved 2.8% more BSP vertices over those
    600 (3.69M against 3.80M) but cost in the bay: at the start pose 165 / 10463 with them against 152 / 9513 without (their leak chunks), and 3 of 3 poses with door 13 or 20 open differ
    by 1 or 2 pixels with them, 0 without. The pixels are not a door edge: they sit at the border of a nearer surface (neighbours 2 wu away, the pixel 3.3 wu), a crack of the converted
    BSP through which OpenCE's flood still draws a wall of the corridor behind door 18 and the gate does not (the same family as any chunk the portal rectangles already drop).
    Kept in: 17 and 18 are doors like the other 15 (no per portal exception) and the difference is a speck of 1 to 3 pixels at 128x96 in 0.4% of random poses. At the user's start pose it
    is 0 pixels at 128x96 and 96x72 and **1 pixel at 256x192** (pixel 223,100: a crack at 4.3 wu, through which chunk 528 of cluster 5, behind door 17, was seen at 7.45 wu; with 17 not
    gated 0). If a boot shows specks next to those two doors, skipping portals 17 and 18 in `portal_doors_build` is the one line remedy; it costs 2.8% of the saving elsewhere and gives
    the start view 152 / 9513.
  - The first review of this gate reported 4.8% of the start view changing. That trace read the chunk index buffers as triangle lists; v4+ chunks are strips (a length, then that many
    indices), so it traced the wrong triangles. Decoded as `draw_chunk` walks them, the start view is identical even with the plain gate; what the plain gate loses is next to the door.
  - **Not measured:** milliseconds (about 1.7 ms per 1000 transformed vertices pro rata from the user's numbers: about -8 ms at the start view, an estimate), the SH4 load cost of the leak
    tables, any real boot.
- **Remaining differences from OpenCE, all stated.**
  - *Door-edge sliver.* The cover test counts a portal covered at 99.5% of its samples and ignores the 0.02 wu next to its edge (the door meets the frame there, and no a10a door covers
    the portal to the last centimetre: with a 0.005 or 0.01 wu margin none passes). A ray that runs through that sliver, or under a door whose bottom edge is a hair above the floor, would
    see the room in OpenCE and the sky colour here: about a pixel wide at most, grazing angles only. The ray trace finds none at the two start poses; a few pixels at some bay corners
    (the 44 pixel poses above) are of this family or of the next.
  - *Cameras closer than the near plane to a surface.* The tracer uses the engine's near plane (0.0625 wu, `near_z`): a surface nearer than that is clipped in both images, and the
    gate then shows sky colour where OpenCE shows the room behind. Measured on 160 cameras 0.0625 to 0.11 wu from the nearest BSP triangle with a gate firing: below 0.08 wu 8 of 80 differ
    (up to 1536 of 6912 pixels), 0.08 to 0.11 wu 2 of 80 (44 and 5 pixels; the 5 pixel one is the crack family above); from 0.12 wu on, the 1050 random cameras above differ only by those cracks.
    Clipping needs a visible surface point with view depth under 0.0625, that is a distance under 0.0625 / cos(47 degrees, the frustum corner at xsq 0.75) = 0.092 wu. **Can the Chief get
    that close?** The player is two spheres of `COLL_RADIUS` 0.2 wu (`collision.h`): the feet sphere centre at `pos`, the head sphere centre `head` above it (`COLL_HEAD` 0.30 standing,
    `COLL_CROUCH_HEAD` 0.10 crouched); every BSP, scenery and door sweep keeps both centres 0.2 from a surface (`coll_trace_body_height`); the eye sits `coll_eye_offset` above `pos` (0.62 - 0.2 = 0.42
    standing, 0.15 crouched). Standing, the eye is 0.12 wu above the head centre, inside the head sphere, so no surface can be nearer to it than 0.2 - 0.12 = **0.08 wu** (a ceiling just above the head;
    a wall is at least 0.2); crouched the eye is 0.05 above the head centre, at least 0.15 wu. So everything under 0.08 wu is unreachable by the pill's eye. What stays is the band 0.08 to 0.092 wu:
    head pressed to a ceiling at full stand, looking up, with a gated room behind that ceiling (none in a10a). Not covered: cameras that are not the pill's eye. The dead camera traces with
    radius 0 (`deadcam.h`), so it can sit against a wall; the chase camera and vehicle seats were not checked; cutscene cameras are not gated at all (`cinema_mode`). The dead camera is a
    remaining difference of up to a few hundred pixels for a frame or two when it ends within 0.09 wu of a wall next to a shut door.
  - *Views through a wall's missing back.* With the camera in the cluster next to a door (a10a cluster 9, the corridor beside door 18, 4 wu away) and looking along the wall, OpenCE's
    flood draws bay chunks that the ray trace sees directly, apparently through a one sided wall with no face on the corridor's side (a reading of the trace, not checked against the surface list). Those chunks lie on the camera's side of the door's plane but farther than
    the leak radius, so they are dropped: 5 of the 537 poses, up to 38% of the pixels. A larger radius does not cure it (4 of the 5 poses still differ at 8 wu) and costs the saving (2 wu: start view -14%, below the 15% bar;
    8 wu: more chunks than the ungated flood); not done.
  - *The door must really be drawn.* A door the object pass drops (vertex budget, list full), or one with a missing texture, is not trusted from the next frame on; for the frame it
    happens in, its opening shows the sky colour instead of the room (the budget drop and the texture upload failure are the cases the gate cannot see ahead of time).
  - *Objects and corpses.* A dynamic object (an actor, a vehicle) behind a shut door is not drawn (`vis_bits`; static objects get the leak rule, dynamic ones none), and a corpse
    there is not marked seen by `corpse_mark_visible` (a rendered-cluster test, level.c). OpenCE `object_visible_to_any_player` (`objects.c:1694`) does not use the render flood at all: it
    asks `players_get_combined_pvs` plus a distance and 45 degree aim cone test (`objects.c:1730-1750`; the garbage collector calls it at :4217). So the port was already a looser match
    there and the gate only adds corpses behind shut doors to the unseen set: a full corpse pool recycles them sooner.
- **Diagnostics.** VERBOSE `VIS home H  PVS p  clu a of b  chunks c  walks w  doors k of m  leak l`: PVS = clusters in the home cluster's PVS, clu = clusters left after the portal
  rectangles, doors = portals skipped this frame by a shut door of the BSP's m covered portals, leak = chunks in the list only because of the leak rule.
- **Tests.** `tests/portal_door_test.c` (the header: grid, covering rules, culled sides, gaps, LODs, shader kinds, the 0.2 wu plane, placements, run time state, the leak rule on
  triangles, chunks as lists and strips, spheres), `tests/test_portal_door.py` (that; the reach guard modelled with the real `portal_sphere_meets`, the gated set of every a10 map and the 241 -> 163 start count pinned, every portal of every converted map met by a sphere on its middle, collinear leading corners included; the level.c wiring of the gate, the leak rule, the drawn-whole record and the VERBOSE row, and the real
  a10 data through a shared build of the same header: cryo exits gated, no blast, jeff tube or glass door ever gated, the start view replay, **zero differing pixels at both start poses at
  two resolutions (128x96, 96x72)**, and near five doors the plain gate changes the picture and the leak rule does not; the replay's plane side agrees with the header's), `tests/test_level_regressions.py`
  (the real `portal_walk` / `compute_visibility` with a gated portal), `tests/bsp_replay.py` (the Python replay and the ray tracer).
