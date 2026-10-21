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
| `vehicles\lifepod\lifepod` (key `vehicles/lifepod`) | a10, a30, b30 | 7486 | 2622 | `G0_P1` interior vinyl 0.15, `G0_P3` interior metal 0.2, `G0_P4` seats 0.25; hull, glass and the wing region whole | A10 launch lifepod, fps destroyer (about 10600 vertices). Its far-only machine pass (`FAR_ONLY`) is gone: the cut is both versions' source. Interior is seen only through the windows. Collapse chart by chart; welding the charts smeared the seats |
| `scenery\vehicles\lifepod_crashed\lifepod_crashed` (`scenery/lifepod_crashed`) | a30 | 6954 | 2089 | same three interior parts as above | a30 crashed pod, same interior and the same ratios. Halo's own low slot (527 triangles) stays the far version |
| `levels\b30\devices\interior tech objects\holo control room display\holo control room display` (`devices/holo_control_room_display`) | b30 | 2720 | 852 | `G0_P1` hologram shell 0.3 (5628 unshared vertices, now far fewer); markers and beam whole | fps destroyer (the shell alone is 5628 unshared vertices, 11362 with its far copy). Silhouette and tint kept in Blender |
| `scenery\vehicles\pelican_crashed\pelican_crashed` (`scenery/pelican_crashed`) | b30, c10 | 4277 | 2744 | `G0_P0` hull 0.65 (welded first), `G0_P2` bay 0.6, `G0_P4` cargo net 0.6 | Over `PROP_MAX_TRIANGLES`. 0.28 on the hull put a black patch on the roof, 0.65 looks like the original |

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
