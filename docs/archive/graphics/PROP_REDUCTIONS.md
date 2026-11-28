# Reduced models (hand cuts, the Dreamcast maximum)

Halo CE's own meshes are the rule for props ([PERF_NOTES.md](../../PERF_NOTES.md) 2026-10-21 "Props: Halo's own meshes"; `convert_models.py`
`PROP_MODELS`). A model listed here is the exception: its Xbox geometry is too heavy for the SH4, so a **reduced copy is the highest detail the
port ever has**. There is no full-size tier for these (the user, 2026-10-21: "we don't ever need the full poly versions of those super duper
high models; the Dreamcast simply cannot do the big ones"). The reduced mesh is the new cap: do not bring the original back, and do not
raise it without a boot measurement.

**Keep this list current.** Add a row when a model is cut, change it when a ratio changes. The machine-readable twin is the `CUTS` table in
[tools/assets/blender_decimate_prop.py](../../../tools/assets/blender_decimate_prop.py); `tests/test_prop_models.py` fails when the two disagree.
`convert_models.py` stops a build when a prop passes `PROP_MAX_TRIANGLES` (3000) without a cut here.

How a cut is made: `export_3d.py --map X --only-model TAG` writes the real mesh, `blender_decimate_prop.py` (Blender MCP) collapses the named
parts and shows the cut beside the original, the user signs off, `MODE = "export"` writes `import/3d/[<map>/]<KEY>/<name>.obj`, and
`convert_models.py` picks it up (`--no-import` disables). `import/` and `export/` are git ignored: they come from the user's own disc, so redo
the cut from this table when they are gone.

| Model (tag path) | Maps | CE triangles | Cap (triangles) | Parts cut (ratio of the part's triangles), the rest whole | Why / look |
| --- | --- | ---: | ---: | --- | --- |
| `vehicles\lifepod\lifepod` (key `vehicles/lifepod`) | a10, a30, b30 | 7486 | 4590 | sealed: `G0_P1` interior vinyl, `G0_P3` interior metal, `G0_P4` seats, 5976 -> 3080 triangles; hull, glass, wing region and far hull whole | A10 launch lifepod, fps destroyer (about 10600 vertices). Game 4615 triangles / 6828 vertices. Its far-only machine pass (`FAR_ONLY`) is gone: the cut is both versions' source. The interior is seen from inside (a10 launch, a30 crash) |
| `scenery\vehicles\lifepod_crashed\lifepod_crashed` (`scenery/lifepod_crashed`) | a30 | 6954 | 3974 | sealed: the same three interior parts (`G0_P2`, `G0_P3`, `G0_P4`), 5976 -> 2996 triangles | a30 crashed pod, the same interior, seen through the open hatch and from inside. Game 4531 triangles / 6734 vertices with Halo's own low slot (527 triangles) as the far version |

**The two lifepods are sealed cuts** (`SEALED` in the script, [blender_sealed_qem.py](../../../tools/assets/blender_sealed_qem.py)). The first cut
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
| `scenery\c_storage\c_storage` (`scenery/c_storage`) | a50, b30, b40, c10, c40, d20 | 208 | 112 | sealed cut of the whole body (`blender_sealed_qem`, maxerr 0.3, uv_tol 0.02, hole check with a 5 cm outline allowance); the four corner fins whole (40), one part `G0_P0` | Not over `PROP_MAX_TRIANGLES`: a perf reduction by her ruling (the a50 ship section draws 23 of these, 23 draws x 208 triangles). Halo's own UVs, no background texel, watertight. Signed off in Blender 2026-10-29 |

## Covenant storage crate (2026-10-29, her ruling)

**Departure from OpenCE.** OpenCE draws Halo's whole `scenery\c_storage\c_storage` mesh (`source/models/models.c` `render_model`; 208 triangles). Dreamcast constraint: draw cost, not the repo's `PROP_MAX_TRIANGLES` 3000 rule (208 is far under it). The a50 ship section places 23 of these crates and the user ruled it a performance reduction (23 draws x 208 triangles). Smallest adaptation: Halo's own mesh cut by `blender_sealed_qem.sealed_cut` (the four corner fins locked whole, 40 triangles; the body 168 -> 72), 112 in all and 222 game vertices (Halo's 337). Every corner is a Halo vertex with Halo's own UV and normal (except the two nudged triangles below); no triangle samples the bitmap's background (the grey around the UV islands); the mesh is watertight with the fins welded to the body; the same bounding box (0.481 x 0.840 x 0.840 wu). Collision comes from the coll tag, unchanged.

**Remaining difference.** The surface lies within 5.5 mm (mean) and 9.6 cm (worst) of Halo's. Two side triangles (about halfway up the -y end bevels) have their UVs pulled 14% toward their centre so they stay off the background. A first primitive rebuild (104 triangles) was dropped after her review: its flat top and cap strips sampled the background (grey) and its fins stood open at the root. Files: `import/3d/<map>/scenery/c_storage/c_storage.obj` + `.mtl` for the six maps, byte-identical; `convert_models.py` takes them as the near override (no `CUTS` row), `tests/test_crate_recreate.py` pins them, the FIREFIGHT b30 / c40 rows in `level.c` use 112.

### Far cuts of 2026-11-08 (DEPARTURE, performance; Lead GO, made in her open Blender)

| Model | Maps | Near (t / game v) | Far (t / game v) | Saved per far crate |
|---|---|---|---|---|
| `scenery\c_storage\c_storage` | a50, b30, b40, c10, c40, d20 | 112 / 222 | 12 / 24 | 198 v |
| `scenery\c_storage_large\c_storage_large` | c10 | 122 / 230 | 24 / 48 | 182 v |

**Why.** Her a50 hangar HUD: 27 crates drawn, models 45-56 ms of a 70-85 ms frame; Halo ships both crates with ONE geometry in every LOD slot, so near = far.
**Departure from OpenCE.** OpenCE draws the whole mesh at any distance (`source/models/models.c` `render_model`). Smallest adaptation: a far geometry of
their own, drawn only past the DRAW DISTANCE scenery line (`level.c` `far_scenery`: 4 / 8 / 12 / 16 / 24 wu at 65 / 70 / 75 / 80 / 100 %; 0 at 60 % and
below), and NEVER inside 6 wu (`level.c` `PROP_FAR_MIN_WU`, `model_t.far_min`, these two models only; held 1 wu inside once far, as `SCENERY_LOW_HOLD`).
Lead call 2026-11-08 on Gouache's look: PASS at 8 wu and past, at 4 wu the small crate's top corners went flat and the large crate turned slab; keeping the
two top fins (her alternative) was not taken (more vertices). b30 bakes the crate through the vehicle LOD path (`vehicle_lod`, far slot 0): the same far cut
and the same 6 wu floor. ESTIMATE (a50 hangar, 37 stand points x 8 headings, 70 degree view, no walls; scaled to her 27 in view): far crates 22 at 50-65 %,
20 at 70 %, 13 at 75 %, 5 at 80 % -> 4.4 / 4.0 / 2.6 / 1.0 k vertices, 10-14 / 9-13 / 6-8 / 2-3 ms (2.3-3.2 us a vertex).
**Cut.** c_storage (v3, her Blender note 2026-11-08: symmetrical, a box with the same slight taper on both sides): a closed tapered box mirrored left-right
and front-back, 0.44 x 0.71 at the floor to 0.38 x 0.60 at 0.77 wu, 6 faces; each face's UVs an affine least-squares fit of Halo's own UVs cast onto
the near (no new texel, inside the near's UV box), so the two red pods stay on the sides. v2 (Blender collapse 0.2, 26 t) bulged left and sloped right:
replaced. c_storage_large (unchanged, her "fine"): Blender collapse 0.2 of its near, the near's UVs, open bottom like its near. Normals sharp at 30 degrees.
**Remaining difference.** The four corner fins and the bevels go at the switch; the far body is inside the near's bounds (c_storage 0.44 x 0.71 x 0.77 wu
vs 0.48 x 0.84 x 0.84: the fins), so nothing pops outward; the converter winds every triangle by its normals (`orient`). Files: `import/3d/<map>/scenery/c_storage/c_storage_far.obj` (six maps, byte-identical, uses
`c_storage.mtl`) and `import/3d/c10/scenery/c_storage_large/c_storage_large_far.obj`; `convert_models.py` `PROP_FAR_CUTS` loads them as `FAR_OVERRIDE`
(as `VEHICLE_FAR_CUTS`); `tests/test_crate_recreate.py` `CrateFarCut` and `tests/test_hand_cut_wiring.py` pin them. Cost: models.pak +704 B per map with
c_storage (resident; v2 was +1,152), c10 +2,048 B (Lead ruling 2026-11-08: accepted, offsets V20 and the level.c cold -Os switch); level.o text +964 B
(Parity, Makefile flags); VRAM 0, AICA 0. Gouache PASS at 8 wu and past on v2 (the 6 wu floor is her 4 wu fix), v3 look pending; Parity PASS on v2
(OpenCE `models.c:999-1060`). Boot (her a50 hangar HUD) pending.

## Hand cuts of 2026-10-30 (her approval; lights, c10 plants, lily pads)

**Departure from OpenCE.** OpenCE draws each of these models whole (`source/models/models.c` `render_model`; one geometry in every LOD slot, the fern
one per permutation). Dreamcast constraint: SH4 vertex cost of props placed by the dozen (c10: 135-421 placements per plant type, 118 / 123 lily
clusters); her ruling "under 100 tris each". Smallest adaptation: her Blender cuts (approved in her scene, exported to `import/3d/<map>/...`, not in git),
taken by `convert_models.py` as the near override like every other hand cut. Collision comes from the coll tags, unchanged.

| Model (key) | Maps | CE triangles | Game triangles / vertices | Cut |
| --- | --- | ---: | ---: | --- |
| `levels\c10\scenery\red point light\red point light` (`scenery/red_point_light`) | c10 (NOT a10, held) | 184 | 40 / 86 | frame 36 + area lights 4 |
| `levels\c10\scenery\cyan point light\cyan point light` (`scenery/cyan_point_light`) | c10 | 184 | 40 / 86 | the red one's geometry, its own shaders |
| `levels\a50\devices\light_ground\light_ground` (`devices/light_ground`) | a50, c10 | 172 | 46 / 114 | fixture 30 + volumetric cone 16 |
| `levels\b30\devices\light fixtures\light fixture wall3\light fixture wall3` (`devices/light_fixture_wall3`) | b30, c10 | 168 | 52 / 140 | frame 22 + area lights 6 + vol 24 |
| `scenery\plants\plant fern\plant fern` (`scenery/plant_fern`) | c10 | 42 / 54 / 42 | 32 / 96 each | her decimated fern in all three permutations (the per-placement variety goes) |
| `levels\c10\scenery\c10_smallplant\c10_smallplant` | c10 | 280 | 60 / 166 | stem 20 + top 40, bottom layer dropped, top two sided |
| `levels\c10\scenery\c10_bigplant\c10_bigplant` | c10 | 352 | 66 / 188 | stem 22 + top 44, the same |
| `levels\c10\scenery\c10_plantclump\c10_plantclump` | c10 | 616 | 90 / 242 | stem 30 + top 60, the same |
| `levels\c10\scenery\c10_lilypadcluster\c10_lilypadcluster` | c10 | 46 | 2 / 4 | one quad over a baked top-down bitmap (below) |
| `levels\c10\scenery\c10_lilypadclusterb\c10_lilypadclusterb` | c10 | 44 | 2 / 4 | the same |

**a10 held.** Her ruling 2026-10-30: a10's x10 cutscenes stay byte-identical while a perf regression is investigated. The red point light file also sits in
the flat a10 root (`import/3d/scenery/red_point_light`); `import_3d.HELD_CUTS` holds that key on a10 (model_overrides returns nothing, whatever the manifest
says), so only c10 takes it. Door small is not exported (waits for her approval).

**`scenery\c_storage_large\c_storage_large`** (c10 only; approved 2026-10-30): 392 -> 122 triangles / 230 game vertices, a primitive box (hexagonal body,
V notches at the crate seams, four horns), flat shaded, the `c_storage` shader and bitmap with each crate's pictures mapped once (the texture appears three
times), UVs u 0.065-0.65 v 0.03-0.94 (re-exported after the first file sampled the grey background), the same bounds (0.60 x 1.774 x 0.84 wu). Collision
from its coll tag, unchanged.

**Lean broadleaf plants (departure).** Halo's broadleaf plants are two back-to-back layers: `broadleaf top` and `broadleaf bottom` are one-sided shaders
over the same bitmap (`broadleaf stem` is two sided). Her cuts are one layer of cards. Instead of a turned-over copy as the bottom layer (100 / 110 / 150
triangles), the cut file `<name>.cut.json` (`import_3d.load_cut_rules`) DROPS Halo's `G0_P2` (a part the OBJ leaves out would otherwise keep Halo's own) and
draws `G0_P1`'s shader two sided in these three models only (the shader record's two sided bit, `convert_models.py` `cut_two_sided`): 60 / 66 / 90.
Remaining difference: the underside of a leaf shows the top-leaf picture (Halo: the bottom-leaf picture).

**Lily pad quads (departure, `tools/assets/lily_quads.py`).** The two cluster models (46 / 44 triangles of flat pads) become one horizontal quad at the
area-weighted mean z of the pads, over the XY footprint, with a texture baked from the tag's own mesh: top-down orthographic, unlit, z-buffered, 256 x 256
ARGB1555 VQ + mips (23.3 KB each, only while a cluster is drawn), 1-bit alpha for the shader's alpha test. The texture is a bitmaps.pak entry of its own
under the lily MODEL's tag index (data index 0; a mode tag has no bitmap entry, and the tagindex names it, so later steps that prune bitmaps.pak rows keep it),
named by the quad's shader record; the shared `c10_lilypad` bitmap, the bunches and the single pad are unchanged.
Her hand cut OBJ is the switch (exists, enabled, not held); the quad itself is made from the tag so texture and quad share one frame. Remaining
difference: about 3.5x coarser texels at full size (213 per wu against the pad bitmap's 750); the pads no longer step in height (0.06 wu spread).

## Vehicle hand cuts (no usable lower Halo LOD)

Vehicles are Halo CE's own LODs ([docs/archive/feature/VEHICLES.md](../feature/VEHICLES.md) item 1). Two Covenant vehicles ship ONE geometry in every slot, so Halo never draws
them lower; the user (2026-10-21): the dropship "tank framerate when in screen" (3056 skinned vertices). The Scorpion and the Pelican have real
higher slots, but their super low slot is their low geometry again (Scorpion `G4` + treads `G5`, 575 triangles; Pelican `G2`, 972), so they had no
far mesh either; the user (2026-10-21): "Tank needs a far LOD still", "Also need Far model for Pelican", and cut the Scorpion's near too. Machine decimation of vehicles stays
banned (the halo-64 QEM holed the a30 dropship hull); these are hand cuts in Blender, each rendered beside the source (side, top, 3/4, underside,
both ends; textured on a magenta background so a hole shows, plus triangle edges) for sign-off. The **near cut is the most the port ever draws**
(every slot and every OBJECT DETAIL tier); there is no full-poly tier. The machine-readable twin is `VEHICLE_CUTS` in
[tools/assets/blender_cut_vehicle.py](../../../tools/assets/blender_cut_vehicle.py); `tests/test_prop_models.py` checks the two agree.

How: `export_3d.py --map X --only-model TAG`, then `python tools/assets/blender_cut_vehicle.py --map X --key vehicles/<name>` (node of every source
vertex), then in Blender (MCP) `MAP, KEY, LOD, MODE = ...; exec(...)` with MODE "preview", "render" (sign-off images) or "export" (writes
`import/3d/<map>/<KEY>/<name>.obj` for the near cut, `<name>_far.obj` for the far cut, into every map of `VEHICLE_MAPS`). A cut with
`"source": "low"` (Scorpion, Pelican) starts from `<name>_low.obj`, Halo's low slot geometries, which the host step writes (`export_3d.export_model`
`geoms_only`); its near cut replaces only those geometries (the Scorpion's Performance / Balanced and gameplay near), the higher tiers stay Halo's. The cut is
`blender_sealed_qem.decimate` (all parts welded, outline and part borders fixed, no face flip) with the vertex's node in the weld key, so a door,
gun, hatch or wing never merges with the hull and every triangle keeps one bone (`import_3d.skin_ties` settles shared positions). The far cuts may
cross UV charts; their corner UVs are re-taken from the nearest same-facing source triangle. `convert_models.py` reads `<name>.obj` as the
model (`OVERRIDE`) and `<name>_far.obj` as the far geometry only (`FAR_OVERRIDE`, `VEHICLE_FAR_CUTS`). Per-cut knobs for these older,
more open meshes: `keep_nodes` (bones kept whole: the Scorpion's cannon and gun, its far turret; the Pelican's engines and flaps in the first
pass), `cross_parts` (a far collapse may move a shader border: the Scorpion's interleaved hull panels) and `passes` (the Pelican: hull and chin
gun hard first, then the engines gently).

| Model (tag path) | Maps | CE triangles / vertices | Cut | Game triangles / vertices | Surface error (wu, p99 / max) | Look |
| --- | --- | ---: | --- | ---: | --- | --- |
| `vehicles\c_dropship\c_dropship` (key `vehicles/c_dropship`, near) | a30, a50, b30, b40, c40, d20, d40 | 2956 / 3056 | hull `G0_P0` + fresnel `G0_P1` to 0.5 (maxerr 0.3, UV kept on its chart within 0.012); tractor beam `G0_P2` whole | 1504 / 1737 | 0.078 / 0.155 | pods, bay doors, teeth, fins, tractor plate all there; no new open edge (92 before and after) |
| `vehicles\c_dropship\c_dropship` (key `vehicles/c_dropship`, far) | same | 2956 / 3056 | same parts to 0.15 (maxerr 2.0, chart crossing, UV re-projected) | 537 / 786 | 0.279 / 0.358 | silhouette whole; pod walls show a few interior texels (under 100 px) |
| `vehicles\wraith\wraith` (key `vehicles/wraith`, far) | a50, b40, c40, d20 | 1086 / 1200 | `G0_P0` + `G0_P1` to 0.38 (maxerr 0.5, UV re-projected); near stays Halo's mesh, the `~damaged` geometry untouched | 415 / 581 | 0.074 / 0.128 | gun, mortar, hatch, wings and retros whole; no new open edge (28) |
| `vehicles\scorpion\scorpion` (key `vehicles/scorpion`, near) | a10, b40 | 575 / 1023 | Halo low slot: hull `G4_P0` + `G4_P1` + darkened `G4_P3` to 0.3 (maxerr 0.35, UV on its chart within 0.03), cannon and gun bones whole; headlight `G4_P2`, treads `G5` whole. Replaces low / medium (Performance, Balanced, gameplay near); high 1298 and super high 1628 stay Halo's | 423 / 735 | 0.104 / 0.125 | treads, pods, turret, barrel, gun, hatches all there; no new open edge (85) |
| `vehicles\scorpion\scorpion` (key `vehicles/scorpion`, far) | same | 575 / 1023 | same parts to 0.1 (maxerr 0.6, shader borders may move, UV re-projected), turret, cannon and gun bones whole | 331 / 538 | 0.168 / 0.311 | turret, barrel, gun, treads whole; pod corners and the rear deck step simplified (under 20 px). 287 / 486 stored: the treads are one geometry near and far |
| `vehicles\pelican\pelican` (key `vehicles/pelican`, far) | a10, a30, a50, b30, b40, c10, d40 | 972 / 1409 | Halo low slot: hull `G2_P0` in two passes (hull and chin gun maxerr 1.0, engines and flaps whole; then engines maxerr 0.5), UV re-projected; thruster glows, lights, cockpit, decals whole (transparent, every edge open). Near stays Halo's | 670 / 1010 | 0.244 / 0.293 | wings, flaps, all four engines, tail, troop bay, chin gun there; no new open edge (313) |

Game counts are what `models.json` reports (the converter doubles a few weakly wound triangles: 1498 / 510 / 412 / 660 in Blender).

Below the old machine rule's results, regenerated 2026-10-21 for the compare (`convert_models` before 2bbf003, seams locked): the Scorpion's far
was its low slot to 23% (target 142), but the locked seams stalled the QEM at 521 of 575 and it still split the barrel; the Pelican's far
(a10 / b40 / c10 / d40: target 81) and its gameplay near = far (a30 / a50 / b30: 600 budget) stalled at 704 (708 in the pak) and turned the
two rear engine pods into flat spikes. The hand cuts are smaller with every part whole.

**Dreamcast departure, the far switch.** OpenCE `models.c:1059-1064 render_model` leaves the near slot only below that slot's
`detail_cutoff_pixels`; both tags have all five at 0, so OpenCE never switches (the Pelican: low cutoff 0 too, tag (0, 0, 0, 175, 300)). The port switches to the far cut below an invented projected
diameter, written into `vehicles.bin` `lod_cutoff[1]` by `export_vehicles.INVENTED_FAR_PIXELS` and read by `vehicle.c vehicle_lod` (pixels of a
640 wide frame, focal 457): **dropship 100 px** (radius 5.4 wu, at about 49 wu; the far cut's worst error is 3.3 px there, p99 2.6 px),
**Wraith 60 px** (radius 1.7 wu, at about 26 wu; 2.3 px worst), **Pelican 115 px** (radius 5.6 wu, at about 45 wu; 3.0 px worst, p99 2.5 px).
The **Scorpion keeps OpenCE's own switch**: its tag's low cutoff is 20 px (models.pak tier `far_pixels`, `vehicles.bin` once it is a gameplay
vehicle); Halo drew the same geometry there, the port draws the far cut, whose worst error at 20 px is 1.4 px. Remaining difference from OpenCE: a far mesh exists at all, and an occupied
gameplay vehicle (a dropship carrying riders) stays near by the port's own `vehicle_lod` rule; a placement that is not a gameplay vehicle (the maps
without gameplay vehicles: a10, b40, c10, c40, d20, d40, and cutscene copies such as `pelican_astral`, `pelican_crashing`) takes the far geometry
by the port's usual size rules (the Scorpion: OpenCE's 20 px).

## The Chief's super high (OBJECT DETAIL Xtreme and the cutscenes)

The user (2026-10-22): the cutscene Chief, OpenCE's movie star at super high (2016 triangles / 2256 vertices), is too many vertices for the
Dreamcast; "create a chief in Blender that looks nearly identical but has fewer faces", keep "the vents on the back 3D" ("the most important"),
the chest vents may go, and "Don't need super high anymore. This will be the new benchmark." The hand cut **replaces** Halo's super high
geometry (import/3d `cyborg.obj`, the armour `G0_P2` only; the visor, light shield and its generator stay Halo's), so it is what Xtreme draws
and what every cutscene draws where OpenCE picks super high. Halo's low, medium and high slots are untouched. Halo's high was tried as the
source first (1340 triangles), but it has no 3D back vents.

`tools/assets/blender_cut_chief.py` (host half: the skin of every source vertex, `export/3d/characters/cyborg/cyborg_skin.json`; Blender half:
`MODE` "preview", "render" or "export") runs `blender_sealed_qem.sealed_cut` with:
- the skin kept: a vertex blended between two bones never moves, any other collapses only within its own bone;
- mirror symmetry: every collapse on both sides at once (the first cut's belly plate came out lop-sided);
- the back vents locked: on his back, every super high face more than 1.5 mm off Halo's high surface never moves (3 mm lost them);
- the visor rim locked (2 cm: a cut there left a bright sliver across the brow);
- the hole loop seen from 9500 cameras round the body, a lost spot with Halo's own sky within 5 mm counting as the outline moving (`near`).

| Model | Maps | Halo super high | Cut | Game triangles / vertices | Surface error (wu, p99 / max) | Look |
| --- | --- | --- | --- | ---: | --- | --- |
| `characters\cyborg\cyborg` super high | all ten | 2016 / 2256 (game 2023 / 2256) | armour to 1754 triangles (maxerr 0.03, UV within 0.02 of its chart), 115 back detail faces locked | 1767 / 1982 | 0.005 / 0.010 | back vents, helmet, chest and belly beside Halo's super high and high: the same plates, symmetric; no new open edge, no hole |

The Chief's blob shrinks from 254362 to 246234 bytes (the player body: 1033142 of its 1 MiB).

## The Chief's high: the new top (phase 2, DESIGN NOTE, 2026-10-22, nothing cut yet)

The user's ruling (relayed by ce): after the characters, no super high anywhere: "We need to hand cut those too for new benchmark. Dreamcast struggles with
framerate everywhere with them." Only a vehicle the player ENTERS is exempt (the Pelican and lifepod interiors are already as low as they go). For the
Chief that retires the 1767 triangle super high cut above (6c, commit 23b4dc1): **Fidelity and Xtreme both draw one hand cut high, Balanced Halo's medium,
Performance Halo's low.** The cutscene Chief stays capped at the setting (`model_tier.h model_tier_cinematic`, 2484c61), so it now tops out at this high too.

**Source.** Not Halo's high: it has no 3D back vents (the user's "most important" feature, `The Chief's super high` above). The cut starts from the
existing hand cut (1767 / 1982: back vents, symmetric, visor rim locked, surface error p99 5 mm) and cuts it further, same tool and same locks
(`blender_cut_chief.py` MODE "preview" / "render" / "export", `blender_sealed_qem.sealed_cut`).

**Kept** (the user's list): the visor and its 2 cm rim (visor mesh untouched), shoulder pads, the 3D back vents (the 115 locked back faces; the chest vents may
go, as before), helmet and its rim, symmetry (mirror twins collapse together), the skin (blended vertices never move), no open edge, no hole. **Taken first:**
flat runs, the belly and thigh plates' interior detail, the greebles; the silhouette stays inside `maxerr` of the 1767 cut.

**Target** (armour parts only; the visor, light shield and generator stay whole). Game triangles / vertices per tier, now and proposed:

| Tier | Now | Proposed |
| --- | ---: | ---: |
| Performance (Halo's low) | 653 / (low) | unchanged |
| Balanced (Halo's medium) | 1134 / 940 | unchanged |
| Fidelity (Halo's high) | 1605 / 1686 | **about 1400 / 1500**, the new high |
| Xtreme (the 1767 hand cut) | 1767 / 1982 | the same geometry as Fidelity |

So Xtreme is 21% fewer triangles and 24% fewer vertices than today, Fidelity 13% / 11% fewer. The size is a proposal: the Blender renders (MODE "render":
the cut beside Halo's high and the 1767 cut from the front, back, side and head, textured) decide, and the user signs off the cut live before anything is
exported. A harder variant (about 1250) is rendered beside it for comparison. The cost to beat: the ARMOUR DETAIL pass and the REFLECTION passes draw the Chief
a second and third time (docs/archive/graphics/DETAIL_MAPS.md "The Chief"), so every vertex saved here is saved up to three times.

**Bytes.** The Chief blob is 246234 B in every map that carries him (all ten). It holds two near geometries of about 1605 and 1767 triangles besides the
low and medium ones; one 1400 triangle geometry replaces both, so the blob should shrink by about 90 to 100 KB (about 45 B per triangle from the blob's
size over its triangles: an ESTIMATE, measured with `campaign_floor.py` after the build). The worst floor today is `c40_b` 10.98 MiB against the 11.0 MiB
tripwire, so this adds headroom (about 0.09 MiB), it cannot add risk. models.pak shrinks by the same per map.

**What changes in the code and the text** (none of it before the user signs off the cut; the loader piece waits for ce's OBJECT DETAIL tier loader patch,
`blender_cut_character.py` is ce's, nothing there is touched):
- `tools/assets/blender_cut_chief.py` CUT / OVERRIDE: the target above; the 1767 cut's `import/3d/**/cyborg.obj` is replaced by the new one and the Xtreme tier
  row of the DCMD tier table points at the Fidelity geometry (convert_models `HALO_LODS`, the Chief's slots; the super high slot stops being written).
- `src/model_tier.h`: the Chief's tiers (a header comment and the cutscene ladder: Xtreme and Fidelity now pick the same geometry, so the 400 px super high
  step of the ladder is the high); `tests/model_tier_test.c`.
- README `Video settings`: the Master Chief model rows (README:75, :79, :134 and the Object detail row), `docs/CONTROLS.md` Object detail paragraph, the
  in-game hint (`src/main.c level_notes`: Xtreme "Halo's super high, hand cut (Chief 1767)" becomes the high cut's own number), `docs/archive/graphics/DETAIL_MAPS.md`.
  The setting name SUPER HIGH stays for Xtreme (it still means super high for the vehicles and props until c5 and the character cuts retire it there).
- Not touched: the first person arms, Cortana, the far model (Halo's super low, 313 triangles), the visor tessellation levels (ARMOUR REFLECTIONS).

**Open questions.** (1) Xtreme and Fidelity draw the same Chief: is that intended, or should Xtreme keep a slightly richer cut? The note assumes the ruling's
"both use it". (2) The cutscene ladder's super high step (400 px) and the movie star both reach the high: no other change. (3) Boot check after the build:
the x10 / a10 cutscene Chief at Fidelity and Xtreme (frame rate against the 1767 build), the Warthog seat and third person, the back vents from behind.

## Character cuts (non-hero characters, one model per OBJECT DETAIL tier)

The user (2026-10-22): "Never use super high on Dreamcast. High with your performance adjustments will be the cap for Fidelity+ on all models in
the game. Balanced gets Medium with your adjustments. Try to keep shoulder pads etc and defining features"; boots flatter, hands mitts with a
thumb and trigger finger, fewer armour polygons; the far model 100-250 triangles, seen past 10 wu ("they just look like crap" there, by design).
Each slot is cut in Blender by `tools/assets/blender_cut_character.py` (`blender_sealed_qem.sealed_cut` per geometry: skin kept, blended
vertices fixed, open seams to the other regions fixed, mirror twins together, the hole loop; region passes for hands and boots) and signed off by
the user live in Blender. The cuts go into `import/3d/[<map>/]characters/<name>/<name>.obj` as overrides of Halo's own geometries. Once a
character's low, medium and high are all cut, `convert_models.py CHARACTER_TIERS` stores it as three whole blobs (no tier table): models.pak the
Performance one (near = the low cut), `models_b.pak` Balanced (the medium cut), `models_f.pak` Fidelity and Xtreme (the high cut); the far mesh
(Halo's super low, with its cut) is in all three. A side pak is `DCMT` | count | {tag, offset, size, crc32 of the models.pak blob} | blobs;
the crc keeps the impostor and scripted cards (baked from models.pak) valid at every tier.

| Model | Maps | Slot (OBJECT DETAIL) | Halo | Cut (as drawn: base permutation of every region; the far: the heaviest permutations) | Look |
| --- | --- | --- | ---: | ---: | --- |
| `characters\marine_armored\marine_armored` | a10 a30 a50 b30 b40 c10 | high (Fidelity, Xtreme) | 1147 | 1017 triangles (1199 game vertices from 1329) | signed off 2026-10-22: "I couldn't even tell the difference for 20 seconds" |
| | | medium (Balanced) | 910 | 834 (1073 game vertices from 1177) | signed off with the high |
| | | low (Performance) | 594 | 570 (hands mitts, boots flatter) | signed off 2026-10-22: "looks fine" |
| `characters\floodcombat_human\floodcombat_human` | c10 d20 c20 c40 d40 | far (every OBJECT DETAIL level, beyond the near distance) | 504 (Halo's lowest authored slot, whole) | 288 triangles (`import/3d/<map>/characters/floodcombat_human/floodcombat_human_far.obj`, the same file on c10, d20 and, since #376, c20, c40, d40 (no new cut: 293 of the near's 711 triangles, 481 of 1,121 vertices = 41% / 43%); sealed cut, seams and skin kept; the head G10 stays Halo's own, 34 triangles) | #304 / #287, Lead GO 2026-11-13; Gouache: first cut sent back (skull a cone), head kept whole |
| `characters\floodcombat elite\floodcombat elite` | c10 d20 | far (every OBJECT DETAIL level, beyond the near distance) | 509 (Halo's lowest authored slot, whole: G10 to G14) | 389 triangles (`import/3d/<map>/characters/floodcombat_elite/floodcombat_elite_far.obj`, the same file on c10 and d20; the arm with the hand lump G13 stays Halo's own, 83 triangles) | #304 / #287; Gouache PASS after the hand lump |
| `characters\floodcombat elite\floodcombat elite` | c20 c40 d40 | far (every OBJECT DETAIL level, beyond the near distance) | 509 (Halo's own far slot, whole: 536 t in the blob, a twin of the near's 538) | 389 triangles / 246 vertices (`import/3d/<map>/characters/floodcombat_elite/floodcombat_elite_far.obj`, the same file as c10 and d20, no new cut; the earlier 235 t cut (250 t / 351 v in the blob) was refused) | #376; Gouache 2026-11-15: 389 t KEEP (round hump, hand and claws kept, true back matches near at 24 px / 4 wu / 2 wu; head tip a little sharper at 2 wu side); the 235 t cut CHANGE (hump a tent, legs fused at 4 wu, arm a blade), usable only under 24 px |
| `characters\grunt\grunt` | a10 a30 a50 b30 b40 c10 c40 d20 d40 | far (every OBJECT DETAIL level, beyond the near distance) | 344 t / 469 v (Halo's own super low, whole) | 332 triangles by the cut tool, 205 t / 347 v in the baked blob (28% / 41% of the near's 734 / 839) (`import/3d/<map>/characters/grunt/grunt_far.obj`, a10 at `import/3d/characters/grunt/`; ratio 0.6 / maxerr 0.25, holes radius 0.06 / near 0.2; the harder 0.15 / 2.0 cut, 141 t, and a 256 t cut turned the arms to spikes) | #376 F-LOD-ALL-TIERS; Gouache KEEP 2026-11-15 (the arms read slightly flatter than the near at 2-5 wu; a 2 wu render goes to him if the first boot shows a pop) |
| `characters\sentinel\sentinel` | c10 c20 c40 d40 | far (every OBJECT DETAIL level, beyond the near distance) | 576 t / 914 v (Halo's own far, whole; the 80 t shield shell is kept) | 344 triangles by the cut tool, 345 t / 573 v in the baked blob (37% / 39% of the Performance near's 923 / 1466; Balanced near 1272 / 2227: 27% / 26%) (`import/3d/<map>/characters/sentinel/sentinel_far.obj`; ratio 0.6 / maxerr 0.25, holes radius 0.06 / near 0.2; the harder 0.3 / 1.0 cut, 232 t, is the fallback) | #376 F-LOD-ALL-TIERS; Gouache KEEP 2026-11-15 (wings, fuselage, nose cannon and blue lights hold the near silhouette in all four views at 4 and 2 wu; the lower fuselage is a touch rougher up close; the 232 t fallback is refused, the wings would lose their edges) |
| `characters\hunter\hunter` | a50 b30 b40 c40 d20 d40 | far (every OBJECT DETAIL level, beyond the near distance; Halo's far slot was the HEAVIER one) | 2,006 t / 2,164 v (the far slot, whole) | 1184 triangles by the cut tool, 1,200 t / 1,440 v in the baked blob (100% / 93% of the Performance near's 1,204 / 1,551; was 167% / 140%) (`import/3d/<map>/characters/hunter/hunter_far.obj`; ratio 0.27 / maxerr 0.5, holes radius 0.03 / near 0.1; the tool floor: looser holes give triangles back, 1,604 t at radius 0.15) | #376 F-LOD-ALL-TIERS; Gouache KEEP 2026-11-15 (plates, shield arm, fuel gun with its green glow and head hold in all four views and at 2 wu; only the lower legs lose a little detail; not to be pushed below: a Hunter must stay heavy) |
| `characters\crewman\crewman` | a10 a30 | far (every OBJECT DETAIL level, beyond the near distance; Halo ships ONE geometry in every slot, so the far was the near) | 950 t / 804 v (the one geometry, whole) | 352 triangles by the cut tool (the whole body a hand cut of the near mesh by Cortana, head 84 t; Gouache PASS 2026-11-27 final), 352 t / 441 v in the baked blob (37% / 56% of the Performance near's 957 / 787; before: 282 t by the tool, 298 t / 442 v; the vertices stop at the face and seam splits; 238 t / 392 v at ratio 0.25 / maxerr 1.0) (`import/3d/<map>/characters/crewman/crewman_far.obj`, a10 at `import/3d/characters/crewman/`; ratio 0.3 / maxerr 0.5, holes radius 0.03 / near 0.1) | #376 F-LOD-ALL-TIERS; Gouache KEEP 2026-11-15 (suit, stripes, belt and arms hold, at 2 wu the same man; the side-view head profile is flattened (nose, chin): the far slot must never draw in a cutscene or close dialogue; boots lose a little, unnoticed) |
| `characters\pilot\pilot` | a10 a30 | far (every OBJECT DETAIL level, beyond the near distance; Halo's far slot was the HEAVIER one) | 2,036 t / 1,770 v (the far slot, whole) | 610 triangles by the cut tool, 643 t / 680 v in the baked blob (53% / 56% of the Performance near's 1,223 / 1,208; was 167% / 144%) (`import/3d/<map>/characters/pilot/pilot_far.obj`, a10 at `import/3d/characters/pilot/`; ratio 0.3 / maxerr 0.5, holes radius 0.03 / near 0.1; 508 t at ratio 0.25 / maxerr 1.0) | #376 F-LOD-ALL-TIERS; Gouache KEEP 2026-11-15 (helmet, face, vest, trousers and boots are the same pilot in all four views and at 2 wu) |
| `characters\elite\elite_special\elite_special` | a50 b30 b40 c40 d20 d40 | far (every OBJECT DETAIL level, beyond the near distance; Halo's low slot, whole, her 2026-10-26 ruling) | 592 t / 837 v (Halo's low slot) | 354 triangles by the cut tool, 361 t / 580 v in the baked blob (44% / 57% of the Performance near's 826 / 1024; the vertices stop there, the tool floor is 340 t / 563 v at ratio 0.45) (`import/3d/<map>/characters/elite_special/elite_special_far.obj`; ratio 0.6 / maxerr 0.25, holes radius 0.06 / near 0.2) | #376 F-LOD-ALL-TIERS; DEPARTURE from her 10-26 'Halo's own low is great' ruling by the 11-15 all-tiers rule; Gouache look verdict pending (silhouette holds, boots a little spiky, head a little dented in close view) |
| `characters\floodcarrier\floodcarrier` | d20 | far (every OBJECT DETAIL level, beyond the near distance) | 1022 (Halo's lowest authored slot, whole) | 356 triangles (`import/3d/d20/characters/floodcarrier/floodcarrier_far.obj`) | #304 / #287; Gouache PASS |
| `characters\floodcarrier\floodcarrier` | c20 c40 d40 | far (every OBJECT DETAIL level, beyond the near distance) | 1022 (Halo's lowest authored slot, whole; the far slot repeated the near's 1,024 triangles) | 212 triangles, 265 vertices (45% of the near's 590) (`import/3d/<map>/characters/floodcarrier/floodcarrier_far.obj`, redone for the 45% vertex rule; d20 keeps its first cut above) | #376; Gouache PASS 2026-11-15 (8 px at the 12.8 wu switch, no pop, silhouette kept) |
| `characters\jackal\jackal` | a30 a50 b30 b40 c10 c40 d20 | far (every OBJECT DETAIL level, beyond the near distance) | 667 (Halo's super low, all parts; 525 drawn) | 348 triangles in all parts; the armored permutation (the worst) 268 triangles / 362 game vertices = 45% / 43% of the near's 597 / 832 (`import/3d/<map>/characters/jackal/jackal_far.obj`, the same file on the seven maps; hand cut A 2026-11-15: the body one welded decimation of the super low pulled back onto its surface, uv and normals taken from Halo's own charts, the armored helmet's front Halo's own and its dome cut to 62 triangles, the base head G23 kept whole, the eyes and shield arm as before) | her pick in her open Blender 2026-11-10 (#254): near = Halo's super low as it is; far was the sealed cut (491 / 349 drawn, 71% / 79%); #376 2026-11-15: Junior's tool cut (281 t) refused (helmet lump, thin legs), Cortana's hand cut A "is fine" (her word via Junior) |
| | | near (every level) | 667 | Halo's own super low, NOT cut (525 drawn) | her ruling 2026-11-10: the Jackals tank the frame rate, so the near tier is Halo's super low at every setting (F-B13-JACKAL-TIERS) |
| | | super low (far, every tier) | 352 | 314 as drawn for the base permutation since 2026-10-29 (was at most 256: the arms `G16_P0` / `G59_P0` are Halo's own again, 100 / 84 instead of 56 / 40, and the six helmet heads' faces are Halo's own 20 triangles instead of a folded 6; over the 12 super low geometries of every permutation 1070 -> 1242 through the converter, the capped heads G35 / G60 being Halo's own (`CUT_REJECTS`); seams and bones locked, the outline may move 4 cm) | signed off 2026-10-22: "It looks incredible"; the arms and faces re-done 2026-10-29 after her review of the seat poses |
| | | super low, the two capped heads (head_marcus_cap, sgt_johnson) | 88 | **not used** (`convert_models.py CUT_REJECTS`): the cut folded the 30-triangle cap into 16, "a pointy white hat" (user report 2026-10-22); Halo's own super low head is drawn | 2026-10-22, lead's go |

**Far arms of the Warthog crew (2026-10-29, her review of the seat poses).** The far mesh of a marine seated in a Warthog (`w-gunner`, `w-passenger`, `w-driver` seat idles, `antr` 398) showed spindly forearms and a hard hinge at the elbow. Plain `characters\marine\marine` (a30, a50, c10; no hand cut before, Halo's own super low): the three arm geometries `G16_P0` (bare arms), `G24_P0` and `G29_P0` (full sleeve), all only the super low slot of the arms region, were cut by hand in Blender with one elbow ring at |y| 0.205 whose radius matches the near LOD forearm (mean radius at the ring: bare arms `G16_P0` 0.020 wu against the far's 0.013 and the near `G4_P0`'s 0.020; sleeves `G24_P0` / `G29_P0` 0.023 against the far's 0.020 and the near `G21_P0` / `G26_P0`'s 0.023; measured by cross-section), blended 13/15 (left) and 14/17 (right) at weight 0.0909 = Halo's own elbow rows (`marine_skin_high.json`), mirrored left and right, UV within 0.02 of the source surface. `import/3d/<map>/characters/marine/marine.obj` + `marine.skin.json` (a30, a50, c10): 104 / 110 / 110 -> 136 / 146 / 146 triangles (+32 / +36 / +36, inside her +40). Sign-off: her "APPROVED" on the labeled sheet (near | shipped | new). Only the far slot changes; the other slots and the Performance floor are Halo's own (`LOW_TIER_UNCUT`).

**`marine_armored` far arms and faces (2026-10-29, her decision: option B).** The shipped far cut crushed the arms (`G16_P0` 56 and `G59_P0` 40 triangles: the forearm gauntlet collapsed into a cloth wedge, hard hinge at the elbow) and folded the face of every helmet head into a 6 triangle patch with a narrow UV range (u 0.305 .. 0.702 of face_marcus / face_charles: "a weird triangle thing"). Those eight objects (`G16_P0`, `G59_P0` and `G17_P1`, `G25_P1`, `G30_P1`, `G40_P1`, `G45_P1`, `G50_P1`) were replaced in the six per-map `marine_armored.obj` copies by Halo's own super-low objects (100 / 84 and 20 triangles, UV u 0.339 .. 1.016), merged object by object (`index shifting` of the shared v / vt / vn lists; the other 103 objects, the Balanced / Fidelity tiers included, are geometry-identical to the committed copy; backups of the six files were taken before the merge). Base permutation far body (arms + head + face + legs + torso): 256 -> 314 triangles (+58). No elbow loop (she picked B over C, whose 272 arm faces went over the old 256 figure); the helmet shells (`G17_P0` etc., 50 of Halo's 72 triangles, UV just below 0) are unchanged. The tier blobs grow by about 4.9 KB each (+160 vertices at 24 bytes, +516 indices at 2; an estimate, the quoted blob sizes below are from before). Do not re-export `marine_armored` with `blender_cut_character.py` over these files without merging the eight objects again (its overwrite guard lets a re-run in the same Blender session replace them with the older cut). Pins: `tests/test_marine_armored_far.py`.

The blob a load reads (`models.json` `character_tiers`, a10): Performance 100,800 bytes, Balanced 120,480, Fidelity / Xtreme 126,976, against
134,848 for the one machine cut (QEM) of the super high before; every BSP that loads the marine has a 7,872 byte lower floor. **Departure.** OpenCE picks a geometry per region permutation every frame from the projected size
(`source/models/models.c` `render_model` :1046-1050 against `detail_cutoff_pixels`; `source/render/render_objects.c` :454-465
`object_get_level_of_detail_pixels`, a cinematic movie star REAL_MAX). Dreamcast constraint: the SH4 transforms every vertex in software and the
console has 16 MB of main RAM, so all five Xbox slots resident per character do not fit the 11.0 MiB per-BSP floor (the three whole Halo slots
measured 11.21 / 11.32 / 11.15 MiB on b40_a / c40_b / d20_hangar). Smallest adaptation: OBJECT DETAIL fixes the near slot and the level loads
only that tier's blob (`level.c model_row`, latched when the models load, every `level_view`: `tier_pak_open`); super high is never drawn; the far mesh stays OpenCE's
lowest slot. What stays different: no per-frame walk through the slots by pixels (the distance bands are a later piece), and an OBJECT DETAIL change reaches
these characters at the next load (the next area, map or new game). Kill switches: `CHARACTER_TIER_PAKS 0` (level.c, every model from models.pak) and
`convert_models.py --no-character-tiers` (models.pak as before the cuts, empty side paks).

Characters without the cuts (`LOW_TIER_UNCUT`, 2026-10-22): models.pak holds Halo's own low whole (the Flood combat forms' medium), the side
paks the model as before, so OBJECT DETAIL Performance draws Halo's own model up close until a hand cut replaces it.

## Arena far tier (OUTPOST and FIREFIGHT only; Halo: DCE DEPARTURE, her ask 2026-10-26)

"Everything should be getting its lowest LOD in OUTPOST": in `firefight_mode` the props (far scenery), the ground pickups (kinds 3 and 4) and the vehicles
the player is not aboard always draw their lowest tier (`level.c ff_lowest_tier`, no near/far distance switch; OBJECT DETAIL is ignored for them;
allies and the player's body keep it; since 2026-10-27 the OUTPOST enemies use the lowest tier too, `firefight_waves.h ff_roster_enemy_model`). OpenCE has no such rule (`models.c:1059-1064` picks a slot by `detail_cutoff_pixels`, every frame): the Dreamcast constraint is the
SH4 vertex cost of an arena of 40-70 props that are all drawn, always (the props are no longer culled by range, so there is no pop-in). Where Halo has a
real lower slot that is the tier; for the ORGANIC props (`convert_models.py ARENA_ORGANIC`: shrubs, rocks, bushes, ground cover) that have only
one geometry, `convert_models.py` writes a second blob to `models_a.pak` (a `DCMT` side pak like the character tiers', `ARENA_PAK`): one geometry, a quadric cut of Halo's mesh to at most
`ARENA_FAR_TRIS` (100) triangles per geometry (`decimate_to`, open edges free like every far version), stored once (near == far: an arena run draws only the lowest tier, so the blob is smaller than models.pak's). Only an
OUTPOST / FIREFIGHT run opens it (`level.c arena_pak_open`, `model_row`); `models.pak` is byte for byte what it was, so the campaign is unchanged. The pak
is optional: absent or unreadable, every prop loads from `models.pak` (`Model tier fallback` if a blob cannot be read) and draws as before. Hard-surface
props (`c_uplink`, `c_field_generator`, `c_storage`, `blue landing beacon`) are not machine cut: they need Blender hand cuts (listed for the user). The
collision of every prop is its coll tag whatever is drawn. `convert_models.py` prints each cut's `arena_far` check (`bbox_change`: the largest bounding-box
change of the far mesh as a share of the near extent; `uv_stretch_p95`: the far texel density over the near's); `--no-arena-far` writes an empty pak.
Rebake: `python tools/assets/convert_models.py --map <b30|c40|...>` (or `build_map.py --map X --only models`) rewrites `models_a.pak` next to an unchanged
`models.pak`, then `build_map.py --map X` stages it (`FIREFIGHT_HOST_FILES`, `disc_sort.py PAK_FILES`).

**Trees** are not machine cut (a quadric cut ate the canopy): the user hand cuts them in Blender. A cut is
`import/3d/<map>/<category>/<name>/<name>_arena.obj` (objects `G<g>_P<p>` of the parts it replaces, UVs from the original), read by
`import_3d.model_arena_file` into `models_a.pak` only; a tree without one stays whole. `scenery\trees\tree_leafy_doublewide` (b30): the canopy
583 -> 124 triangles, the trunk unchanged, 717 -> 258 in all, bounding box within 4 %, UV stretch 0.92 (UVs copied from the original canopy in Blender,
at most 0.36 wu off its surface).

**Rebake note:** the built `assets_build/c40/models_a.pak` is stale when it still holds the two QEM-cut snow pines: rebake c40 so it keeps only the
four rocks. b30 gets the hand cut doublewide.

## Looked at and left whole (no cut, measure on a boot first)

Props between 1500 and 3000 triangles, Halo's own mesh: `c_dropship_crashed` 2916 (c10), `halo_destroyed` 2672 (d40), `fighterbomber` as scenery 2514
(d40), `index platform` 2176 (c20), `holo halo ring` 1748 (b40, c40), `elite_corpse` 1698 (c10), `lifepod device` 1679 (a10; 0.5 and 0.7 smeared its
top deck texture), `torpedo_bridge` 1566 (a30), `holo control ring` 1558 (b30). Candidate cuts, if a boot says one costs too much: pick the part
ratios in `blender_decimate_prop.py` (`OVERRIDE_RATIOS` previews them), compare against the original in Blender, then add a row above.

### Ammo crate far box and the d40 oxy tank (2026-11-15, #389 / #386)

| Model | Maps | Near (t / v) | Far (t / v) | Blob | Gouache |
|---|---|---|---|---|---|
| `powerups\rocket launcher ammo\rocket launcher ammo` | 20 (every map with the crate) | 190 t | 12 / 24, a closed box of the body's bounds (was a machine cut of about 46 t with holes) | 7,868 -> 7,036 B per map | KEEP 2026-11-15 (sheet): SPNKr lid, straps, brown body read as the crate at 24 px and 4 wu; the ends first went black (the near's end panel is the dark inner one), now a plain brown wall slice; far slot only, never at 2 wu (flat, caps missed); the lid print a little bigger than near, not a gate |
| `levels\a10\devices\h oxy tank\h oxy tank` | d40 | 335 / 482 | 198 / 336 (a10's hand cut, copied to `import/3d/d40/devices/h_oxy_tank`) | 14,224 -> 9,904 B | a10's cut, already approved |

## What the old machine rule did (removed)

halo-64's QEM gave every prop a near version of at most 800 triangles and a far version of 25% of that. 301 of the 341 props in the ten built maps
have one geometry in every Halo LOD slot, so the far copy was a quarter of the only mesh: the a10 oxy tank (335 triangles) came out as 90 triangles
of floating shards. The a10 `lifepod device`, `door blast`, `door small`, the b40 solar system and others were cut near too. All of them are Halo's
own mesh now.

**Marine far heads (2026-11-27, her go; Cortana's recut, Gouache PASS; F-MARINE-FAR-HEADS, #478).** The plain `characters\marine\marine` far tier (a30, a50, c10) drew the four bare heads at Halo's super low, 67 triangles each (`G17_P0` Marcus, `G34_P0` Charles, `G44_P0` Fred, `G69_P0` Rob; +72 of the marine far's 1,477 -> 1,549 t). Cortana recut each from the near head, 85 triangles (the near head's UV chart kept, the neck ring welded to the far body's 5 vertices, four closed-eye patches because the far slot has no eyes part), appended after the arm cuts in the per-map `marine.obj`, vt / vn welded by value (a30, a50 and c10 weld by value; the files carry the same vertices the game stores). The built blob keeps 85 triangles per head (the eye-rim slivers carry their own plane normal, so the build writes no doubled side): 3,868 -> 3,940 t per map (+72), 147,376 -> 146,320 B (-1.0 KB). Skin: every head vertex takes its nearest source vertex (all head bones 9 / 12 / 16 / 84). One known zero-width UV triangle under the chin (2 cm2, the near's two neck vertices share one UV).
