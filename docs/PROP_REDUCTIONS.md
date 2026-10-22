# Reduced models (hand cuts, the Dreamcast maximum)

Halo CE's own meshes are the rule for props ([PERF_NOTES.md](PERF_NOTES.md) 2026-10-21 "Props: Halo's own meshes"; `convert_models.py`
`PROP_MODELS`). A model listed here is the exception: its Xbox geometry is too heavy for the SH4, so a **reduced copy is the highest detail the
port ever has**. There is no full-size tier for these (the user, 2026-10-21: "we don't ever need the full poly versions of those super duper
high models; the Dreamcast simply cannot do the big ones"). The reduced mesh is the new cap: do not bring the original back, and do not
raise it without a boot measurement.

**Keep this list current.** Add a row when a model is cut, change it when a ratio changes. The machine-readable twin is the `CUTS` table in
[tools/assets/blender_decimate_prop.py](../tools/assets/blender_decimate_prop.py); `tests/test_prop_models.py` fails when the two disagree.
`convert_models.py` stops a build when a prop passes `PROP_MAX_TRIANGLES` (3000) without a cut here.

How a cut is made: `export_3d.py --map X --only-model TAG` writes the real mesh, `blender_decimate_prop.py` (Blender MCP) collapses the named
parts and shows the cut beside the original, the user signs off, `MODE = "export"` writes `import/3d/[<map>/]<KEY>/<name>.obj`, and
`convert_models.py` picks it up (`--no-import` disables). `import/` and `export/` are git ignored: they come from the user's own disc, so redo
the cut from this table when they are gone.

| Model (tag path) | Maps | CE triangles | Cap (triangles) | Parts cut (ratio of the part's triangles), the rest whole | Why / look |
| --- | --- | ---: | ---: | --- | --- |
| `vehicles\lifepod\lifepod` (key `vehicles/lifepod`) | a10, a30, b30 | 7486 | 4590 | sealed: `G0_P1` interior vinyl, `G0_P3` interior metal, `G0_P4` seats, 5976 -> 3080 triangles; hull, glass, wing region and far hull whole | A10 launch lifepod, fps destroyer (about 10600 vertices). Game 4615 triangles / 6828 vertices. Its far-only machine pass (`FAR_ONLY`) is gone: the cut is both versions' source. The interior is seen from inside (a10 launch, a30 crash) |
| `scenery\vehicles\lifepod_crashed\lifepod_crashed` (`scenery/lifepod_crashed`) | a30 | 6954 | 3974 | sealed: the same three interior parts (`G0_P2`, `G0_P3`, `G0_P4`), 5976 -> 2996 triangles | a30 crashed pod, the same interior, seen through the open hatch and from inside. Game 4531 triangles / 6734 vertices with Halo's own low slot (527 triangles) as the far version |

**The two lifepods are sealed cuts** (`SEALED` in the script, [blender_sealed_qem.py](../tools/assets/blender_sealed_qem.py)). The first cut
(chart by chart, 2622 and 2089 triangles) left the interior "full of holes" (the user, 2026-10-21): the OBJ had no normals, so each corner took
the nearest source normal, and on the thin two-layer walls that turned triangles' fronts outward, where the game culls them. Now every part is
welded into one mesh, so no crack can open between charts or parts; each triangle keeps the source's own corner normals (its game front side
never turns) and its texture on its own chart (UV within 0.03); the shape stays within `maxerr` 0.05 (surface error p99 0.011 wu, max 0.02;
0.1 already showed light slivers at the seat straps). After each cut a hole check looks from about 10400 camera spots over the interior and
0.3 wu round it (1000 rays each, back faces culled as `convert_models.orient` winds them): where the source showed a surface and the cut shows
sky (a seat edge moved off the hull's culled inside), the vertices within 0.03 wu are fixed and the cut runs again (three rounds, about 300
vertices fixed). An independent check from 15700 other spots (1200 rays) finds no new hole; 23 / 27 of its 19 million rays fall at the edge of an
opening the source already has (windows, hatch). Only the cut parts are written, with the source's corner UVs and normals on shared rows, so
`import_3d.weld` makes no vertex the source did not have; the other parts convert from the tag.
| `levels\b30\devices\interior tech objects\holo control room display\holo control room display` (`devices/holo_control_room_display`) | b30 | 2720 | 852 | `G0_P1` hologram shell 0.3 (5628 unshared vertices, now far fewer); markers and beam whole | fps destroyer (the shell alone is 5628 unshared vertices, 11362 with its far copy). Silhouette and tint kept in Blender |
| `scenery\vehicles\pelican_crashed\pelican_crashed` (`scenery/pelican_crashed`) | b30, c10 | 4277 | 2744 | `G0_P0` hull 0.65 (welded first), `G0_P2` bay 0.6, `G0_P4` cargo net 0.6 | Over `PROP_MAX_TRIANGLES`. 0.28 on the hull put a black patch on the roof, 0.65 looks like the original |

## Vehicle hand cuts (one Halo geometry in every LOD slot)

Vehicles are Halo CE's own LODs ([VEHICLES.md](VEHICLES.md) item 1). Two Covenant vehicles ship ONE geometry in every slot, so Halo never draws
them lower; the user (2026-10-21): the dropship "tank framerate when in screen" (3056 skinned vertices). Machine decimation of vehicles stays
banned (the halo-64 QEM holed the a30 dropship hull); these are hand cuts in Blender, each rendered beside the source (side, top, 3/4, underside,
both ends; textured on a magenta background so a hole shows, plus triangle edges) for sign-off. The **near cut is the most the port ever draws**
(every slot and every OBJECT DETAIL tier); there is no full-poly tier. The machine-readable twin is `VEHICLE_CUTS` in
[tools/assets/blender_cut_vehicle.py](../tools/assets/blender_cut_vehicle.py); `tests/test_prop_models.py` checks the two agree.

How: `export_3d.py --map X --only-model TAG`, then `python tools/assets/blender_cut_vehicle.py --map X --key vehicles/<name>` (node of every source
vertex), then in Blender (MCP) `MAP, KEY, LOD, MODE = ...; exec(...)` with MODE "preview", "render" (sign-off images) or "export" (writes
`import/3d/<map>/<KEY>/<name>.obj` for the near cut, `<name>_far.obj` for the far cut, into every map of `VEHICLE_MAPS`). The cut is
`blender_sealed_qem.decimate` (all parts welded, outline and part borders fixed, no face flip) with the vertex's node in the weld key, so a door,
gun, hatch or wing never merges with the hull and every triangle keeps one bone (`import_3d.skin_ties` settles shared positions). The far cuts may
cross UV charts; their corner UVs are re-taken from the nearest same-facing source triangle. `convert_models.py` reads `<name>.obj` as the
model (`OVERRIDE`) and `<name>_far.obj` as the far geometry only (`FAR_OVERRIDE`, `VEHICLE_FAR_CUTS`).

| Model (tag path) | Maps | CE triangles / vertices | Cut | Game triangles / vertices | Surface error (wu, p99 / max) | Look |
| --- | --- | ---: | --- | ---: | --- | --- |
| `vehicles\c_dropship\c_dropship` (key `vehicles/c_dropship`, near) | a30, a50, b30, b40, c40, d20, d40 | 2956 / 3056 | hull `G0_P0` + fresnel `G0_P1` to 0.5 (maxerr 0.3, UV kept on its chart within 0.012); tractor beam `G0_P2` whole | 1504 / 1737 | 0.078 / 0.155 | pods, bay doors, teeth, fins, tractor plate all there; no new open edge (92 before and after) |
| `vehicles\c_dropship\c_dropship` (key `vehicles/c_dropship`, far) | same | 2956 / 3056 | same parts to 0.15 (maxerr 2.0, chart crossing, UV re-projected) | 537 / 786 | 0.279 / 0.358 | silhouette whole; pod walls show a few interior texels (under 100 px) |
| `vehicles\wraith\wraith` (key `vehicles/wraith`, far) | a50, b40, c40, d20 | 1086 / 1200 | `G0_P0` + `G0_P1` to 0.38 (maxerr 0.5, UV re-projected); near stays Halo's mesh, the `~damaged` geometry untouched | 415 / 581 | 0.074 / 0.128 | gun, mortar, hatch, wings and retros whole; no new open edge (28) |

Game counts are what `models.json` reports (the converter doubles a few weakly wound triangles: 1498 / 510 / 412 in Blender).

**Dreamcast departure, the far switch.** OpenCE `models.c:1046-1051 render_model` leaves the near slot only below that slot's
`detail_cutoff_pixels`; both tags have all five at 0, so OpenCE never switches. The port switches to the far cut below an invented projected
diameter, written into `vehicles.bin` `lod_cutoff[1]` by `export_vehicles.INVENTED_FAR_PIXELS` and read by `vehicle.c vehicle_lod` (pixels of a
640 wide frame, focal 457): **dropship 100 px** (radius 5.4 wu, at about 49 wu; the far cut's worst error is 3.3 px there, p99 2.6 px),
**Wraith 60 px** (radius 1.7 wu, at about 26 wu; 2.3 px worst). Remaining difference from OpenCE: a far mesh exists at all, and an occupied
gameplay vehicle (a dropship carrying riders) stays near by the port's own `vehicle_lod` rule; a placement that is not a gameplay vehicle (the maps
without gameplay vehicles: b40, c40, d20, d40) takes the far geometry by the port's usual size rules.

## Looked at and left whole (no cut, measure on a boot first)

Props between 1500 and 3000 triangles, Halo's own mesh: `c_dropship_crashed` 2916 (c10), `halo_destroyed` 2672 (d40), `fighterbomber` as scenery 2514
(d40), `index platform` 2176 (c20), `holo halo ring` 1748 (b40, c40), `elite_corpse` 1698 (c10), `lifepod device` 1679 (a10; 0.5 and 0.7 smeared its
top deck texture), `torpedo_bridge` 1566 (a30), `holo control ring` 1558 (b30). Candidate cuts, if a boot says one costs too much: pick the part
ratios in `blender_decimate_prop.py` (`OVERRIDE_RATIOS` previews them), compare against the original in Blender, then add a row above.

## What the old machine rule did (removed)

halo-64's QEM gave every prop a near version of at most 800 triangles and a far version of 25% of that. 301 of the 341 props in the ten built maps
have one geometry in every Halo LOD slot, so the far copy was a quarter of the only mesh: the a10 oxy tank (335 triangles) came out as 90 triangles
of floating shards. The a10 `lifepod device`, `door blast`, `door small`, the b40 solar system and others were cut near too. All of them are Halo's
own mesh now.
