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
