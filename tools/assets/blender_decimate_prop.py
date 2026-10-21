"""Hand cut of one huge prop model for import/3d (runs INSIDE Blender; export_3d.py writes its input).

  Blender MCP:  MAP, KEY, MODE = "a30", "scenery/lifepod_crashed", "preview"
                exec(open(r"<repo>/tools/assets/blender_decimate_prop.py", encoding="utf-8").read())
  KEY is the model's export folder (export/3d/[<map>/]<category>/<name>/<name>.obj, import_3d.model_dir).
  MODE "preview": collection dcprop_<name> holds the cut copies and dcsrc_<name> the untouched originals (side by side along Y), nothing is written.
        "export":  also writes import/3d/[<map>/]<KEY>/<name>.obj, object names G<n>_P<n> kept, modifiers applied, no normals in the file
                   (import_3d.model_overrides then takes each normal from the nearest original vertex, so hard edges survive a weld).
  Optional global OVERRIDE_RATIOS {"G0_P1": ratio} replaces the table entry for one run.
The result lists per part the triangles, vertices and a UV error: points sampled on the cut surface, the cut's UV there against the original
surface's UV at the nearest point (modulo 1 for tiling), as the share of samples off by more than 0.02 of the texture and the 95th percentile.

Why not halo-64's QEM (convert_models.decimate_to): AGENTS.md / the user's ruling 2026-10-21 - props are Halo CE's own meshes; only the few models
that cost the SH4 too many vertices (the lifepods and the b30 control room display were fps destroyers) are cut, by hand, each one signed off
against the real mesh in Blender. A Halo mesh is stored as UV charts that share no vertices. Blender's collapse then works on each chart on its own, which keeps the
texture where it is (the lifepod interior) but can open black cracks between charts on a smooth hull (the Pelican roof); welding the charts by
position first (WELDED) closes those and instead smears texture on chart-dense interiors (the lifepod seats). The UV error above is a hint only (stacked or hologram surfaces score high); the textured copy beside the original decides. Parts that hold the silhouette stay whole (no table entry).
"""
import os
import random
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.interpolate import poly_3d_calc

ROOT = Path(os.environ.get("DC_HALO_ROOT", r"D:\Workspace-Claude\dc-homebrew\dc-halo"))
MODE = globals().get("MODE", "preview")
# KEY -> {object name suffix "G<n>_P<n>": ratio of that part's triangles}; a part not listed stays whole.
CUTS = {
    "scenery/lifepod_crashed": {"G0_P2": 0.15, "G0_P3": 0.2, "G0_P4": 0.25},   # a30 6954 -> about 2100: hull and glass whole, the seats seen through the windows cut
    "vehicles/lifepod": {"G0_P1": 0.15, "G0_P3": 0.2, "G0_P4": 0.25},   # a10, a30, b30 (the a10 lifepod, FAR_ONLY in convert_models): 7486 -> about 2620, the same interior as lifepod_crashed; hull, glass and wing region whole
    "devices/holo_control_room_display": {"G0_P1": 0.3},   # b30 2720 -> about 850: the hologram shell (5628 unshared vertices), markers and beam whole
    "scenery/pelican_crashed": {"G0_P0": 0.65, "G0_P2": 0.6, "G0_P4": 0.6},   # b30, c10: 4277 -> about 2800; 0.28 on the hull put a black patch on the roof
}
RATIOS = dict(CUTS.get(KEY, {}), **globals().get("OVERRIDE_RATIOS", {}))
NAME = KEY.split("/")[-1]
SRC = ROOT / "export" / "3d" / ("" if MAP == "a10" else MAP) / KEY / f"{NAME}.obj"
DST = ROOT / "import" / "3d" / ("" if MAP == "a10" else MAP) / KEY / f"{NAME}.obj"
COLL = f"dcprop_{NAME}"
SRC_COLL = f"dcsrc_{NAME}"
WELD = 1e-5
WELDED = {"scenery/pelican_crashed"}   # models whose cut parts are welded by position first; the others collapse chart by chart (the lifepod seats smeared when welded, the Pelican roof turned black when not)
WELD_PARTS = globals().get("WELD_PARTS", KEY in WELDED)
SAMPLES = 2500


def drop(name):
    old = bpy.data.collections.get(name)
    if old:
        for ob in list(old.objects):
            me = ob.data
            bpy.data.objects.remove(ob, do_unlink=True)
            if me and me.users == 0:
                bpy.data.meshes.remove(me)
        bpy.data.collections.remove(old)


def evaluated(ob):
    bpy.context.view_layer.update()
    ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get())
    me = ev.to_mesh()
    me.calc_loop_triangles()
    return ev, me


def uv_error(orig, cut, seed=1):
    """{"bad": share of samples whose UV is off by more than 0.02, "p95": 95th percentile UV distance} of the cut mesh against the original."""
    random.seed(seed)
    orig.calc_loop_triangles()
    cut.calc_loop_triangles()
    ouv = orig.uv_layers.active.data
    verts, tris, tuv = [], [], []
    for lt in orig.loop_triangles:   # a triangle soup: the BVH hit names one triangle whose corner UVs interpolate exactly
        i = len(verts)
        verts += [orig.vertices[v].co.copy() for v in lt.vertices]
        tris.append((i, i + 1, i + 2))
        tuv.append([ouv[k].uv.copy() for k in lt.loops])
    bvh = BVHTree.FromPolygons(verts, tris)
    cuv = cut.uv_layers.active.data
    cts = list(cut.loop_triangles)
    errs = []
    for lt in random.choices(cts, weights=[t.area for t in cts], k=SAMPLES):
        a, b, c = [cut.vertices[v].co for v in lt.vertices]
        u, v = random.random(), random.random()
        if u + v > 1:
            u, v = 1 - u, 1 - v
        uvc = [cuv[k].uv for k in lt.loops]
        uv_cut = uvc[0] + (uvc[1] - uvc[0]) * u + (uvc[2] - uvc[0]) * v
        loc, _, idx, _ = bvh.find_nearest(a + (b - a) * u + (c - a) * v)
        if idx is None:
            continue
        t = tris[idx]
        w = poly_3d_calc([verts[t[0]], verts[t[1]], verts[t[2]]], loc)
        uv_o = tuv[idx][0] * w[0] + tuv[idx][1] * w[1] + tuv[idx][2] * w[2]
        d = uv_cut - uv_o
        errs.append(Vector(((d.x + .5) % 1 - .5, (d.y + .5) % 1 - .5)).length)
    errs.sort()
    return {"bad": round(sum(1 for e in errs if e > 0.02) / max(1, len(errs)), 3), "p95": round(errs[int(len(errs) * .95)], 4) if errs else 0.0}


drop(COLL)
drop(SRC_COLL)
src = bpy.data.collections.new(SRC_COLL)
cut = bpy.data.collections.new(COLL)
bpy.context.scene.collection.children.link(src)
bpy.context.scene.collection.children.link(cut)
before = set(bpy.data.objects)
bpy.ops.object.select_all(action='DESELECT')
bpy.ops.wm.obj_import(filepath=str(SRC), forward_axis='NEGATIVE_Z', up_axis='Y', use_split_objects=True)
new = [o for o in bpy.data.objects if o not in before and o.type == 'MESH']
for o in new:
    for c in list(o.users_collection):
        c.objects.unlink(o)
    src.objects.link(o)
width = max(o.dimensions.y for o in new) * 1.2
cuts = {}
for o in new:
    key = o.name.split(".")[0]
    ratio = RATIOS.get(key, 1.0)
    cp = o.copy()
    cp.data = o.data.copy()
    cp.name = key
    cut.objects.link(cp)
    cp.location.y += width
    cuts[key] = cp
    if ratio < 1.0:
        if WELD_PARTS:
            bm = bmesh.new()
            bm.from_mesh(cp.data)
            bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=WELD)
            bm.to_mesh(cp.data)
            bm.free()
        m = cp.modifiers.new("Dec", 'DECIMATE')
        m.decimate_type = 'COLLAPSE'
        m.ratio = ratio
        m.use_collapse_triangulate = True
rows, t0, t1 = [], 0, 0
for o in sorted(new, key=lambda o: o.name):
    key = o.name.split(".")[0]
    ea, ma = evaluated(o)
    eb, mb = evaluated(cuts[key])
    row = {"part": key, "ratio": RATIOS.get(key, 1.0), "source_tris": len(ma.loop_triangles), "cut_tris": len(mb.loop_triangles),
           "source_verts": len(ma.vertices), "cut_verts": len(mb.vertices)}
    if key in RATIOS:
        row["uv"] = uv_error(ma, mb)
    rows.append(row)
    t0 += row["source_tris"]
    t1 += row["cut_tris"]
    ea.to_mesh_clear()
    eb.to_mesh_clear()
if MODE == "export":
    DST.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action='DESELECT')
    for o in cut.objects:
        o.location.y -= width
        o.select_set(True)
    bpy.ops.wm.obj_export(filepath=str(DST), forward_axis='NEGATIVE_Z', up_axis='Y', export_selected_objects=True, export_uv=True,
                          export_normals=False, export_materials=True, apply_modifiers=True)
    for o in cut.objects:
        o.location.y += width
result = {"model": KEY, "mode": MODE, "source_tris": t0, "cut_tris": t1, "parts": rows, "written": str(DST) if MODE == "export" else None}
