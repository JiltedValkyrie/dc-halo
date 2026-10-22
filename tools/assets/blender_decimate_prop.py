"""Hand cut of one huge prop model for import/3d (runs INSIDE Blender; export_3d.py writes its input).

  Blender MCP:  MAP, KEY, MODE = "a30", "scenery/lifepod_crashed", "preview"
                exec(open(r"<repo>/tools/assets/blender_decimate_prop.py", encoding="utf-8").read())
  KEY is the model's export folder (export/3d/[<map>/]<category>/<name>/<name>.obj, import_3d.model_dir).
  MODE "preview": collection dcprop_<name> holds the cut copies and dcsrc_<name> the untouched originals (side by side along Y), nothing is written.
        "export":  also writes import/3d/[<map>/]<KEY>/<name>.obj, object names G<n>_P<n> kept, modifiers applied, no normals in the file
                   (import_3d.model_overrides then takes each normal from the nearest original vertex, so hard edges survive a weld).
                   A SEALED cut writes only its cut parts (the others convert from the tag, Halo's own) with the source's own corner UVs and
                   normals (blender_sealed_qem.write_obj; a guessed normal on a thin wall turns the triangle's front away).
  Optional global OVERRIDE_RATIOS {"G0_P1": ratio} replaces the table entry for one run, OVERRIDE_SEAL {"maxerr": wu, ...} the SEALED entry's keys.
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
    "scenery/lifepod_crashed": {"G0_P2": 0.15, "G0_P3": 0.2, "G0_P4": 0.25},   # a30 6954 -> about 3970 (SEALED): hull and glass whole, the interior (vinyl, metal, seats) cut
    "vehicles/lifepod": {"G0_P1": 0.15, "G0_P3": 0.2, "G0_P4": 0.25},   # a10, a30, b30 (the a10 lifepod, FAR_ONLY in convert_models): 7486 -> about 4590 (SEALED), the same interior as lifepod_crashed; hull, glass, wing region and far hull whole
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
# Sealed cuts (blender_sealed_qem; the user, 2026-10-21: the chart by chart collapse left the lifepod interior "full of holes", and it is seen from
# inside in the a10 launch and a30 crash): every part welded into one mesh, so charts and parts keep their shared borders; the texture stays where
# it was. The CUTS entry names the parts cut; `ratio` is the target share of their triangles, `maxerr` (wu) stops it before the shape goes
# (0.05: no surface point moves more than about 0.02 wu; 0.1 already showed light slivers at the seat straps). `holes`: cameras on a `step` wu
# grid over the cut parts (plus `margin`) look along `rays` directions as the game draws the model (back faces culled); where the source showed
# a surface and the cut shows sky (a seat edge moved off the hull's culled inside), the vertices within `radius` wu are fixed and the cut runs
# again, at most `rounds` times (blender_sealed_qem.holes).
HOLES = {"step": 0.08, "rays": 1000, "clear": 0.04, "margin": 0.3, "radius": 0.03, "rounds": 10}
SEALED = {"vehicles/lifepod": {"ratio": 0.2, "maxerr": 0.05, "uv_tol": 0.03, "holes": HOLES},
          "scenery/lifepod_crashed": {"ratio": 0.2, "maxerr": 0.05, "uv_tol": 0.03, "holes": HOLES}}
SEAL = dict(SEALED.get(KEY, {}), **globals().get("OVERRIDE_SEAL", {})) if KEY in SEALED else None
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
    if ratio < 1.0 and SEAL is None:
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
seal_report = None
if SEAL is not None:
    import collections
    import sys
    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    import importlib
    import blender_sealed_qem as sq
    importlib.reload(sq)   # Blender keeps modules between MCP runs
    geometry = {k.split("_")[0] for k in RATIOS}   # only the cut parts' own geometry (the lifepod's G1 is its far hull, at the same place)
    order = sorted(k for k in cuts if k.split("_")[0] in geometry)
    objs = [cuts[k] for k in order]
    P, faces0, fuv0, fpart, fnrm0 = sq.build(objs, SEAL.get("weld", 1e-4))
    before_open = sq.open_edge_length(P, faces0, [True] * len(faces0))
    cutp = [k in RATIOS for k in order]
    hc = SEAL.get("holes")   # cut, look for holes from inside (blender_sealed_qem.holes), fix the vertices round each one, cut again
    if hc:
        from mathutils.kdtree import KDTree
        soup0 = sq.game_soup(P, faces0, fnrm0, [True] * len(faces0))
        cv = sorted({v for fi, f in enumerate(faces0) if cutp[fpart[fi]] for v in f})
        cams = sq.view_cameras(soup0, P[cv].min(0) - hc["margin"], P[cv].max(0) + hc["margin"], hc["step"], hc["clear"])
        dirs = sq.sphere(hc["rays"])
        seen = sq.views(soup0, cams, dirs)
        kd = KDTree(len(cv))
        for v in cv:
            kd.insert(P[v], v)
        kd.balance()
    src_corners = sq.source_corners(faces0, fuv0, fpart, fnrm0)
    fixed, rounds = set(), []
    for _ in range(hc["rounds"] if hc else 1):
        faces, fuv, fnrm = [list(f) for f in faces0], [list(u) for u in fuv0], [list(nr) for nr in fnrm0]
        stats = collections.Counter()
        alive, before_tris, after_tris = sq.decimate(P, faces, fuv, fpart, fnrm, cutp, SEAL["ratio"], SEAL["maxerr"],
                                                     SEAL.get("sliver", 1e-4), SEAL.get("uv_tol", 0.5 / 256), stats, fixed=fixed)
        sq.snap_corners(faces, fuv, fpart, fnrm, alive, src_corners, stats=stats)
        if not hc:
            break
        lost = sq.holes(sq.game_soup(P, faces, fnrm, alive), cams, dirs, seen)
        rounds.append([after_tris, len(lost)])
        if not lost:
            break
        for p, fi in lost:   # the lost face's corners and every cut vertex round the spot
            fixed.update(faces0[fi])
            fixed.update(v for _, v, _ in kd.find_range(p, hc["radius"]))
    sq.write_back(objs, P, faces, fuv, fpart, fnrm, alive, [i for i, k in enumerate(order) if k in RATIOS])
    seal_report = {"cut_parts_before": before_tris, "cut_parts_after": after_tris, "stats": dict(stats),
                   "open_edges_before": round(before_open, 4), "open_edges_after": round(sq.open_edge_length(P, faces, alive), 4),
                   "game_verts_before": sq.game_vertices(faces0, fuv0, fpart, fnrm0, [True] * len(faces0)),
                   "game_verts_after": sq.game_vertices(faces, fuv, fpart, fnrm, alive)}
    if hc:
        seal_report.update(cameras=len(cams), rounds=rounds, fixed=len(fixed), holes_left=rounds[-1][1])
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
if MODE == "export" and SEAL is not None:   # the cut parts only, from the cut's own corners; the other parts convert from the tag as Halo's
    DST.parent.mkdir(parents=True, exist_ok=True)
    mtl = [("map_Kd " + str((SRC.parent / line[7:].strip()).resolve())) if line.startswith("map_Kd ") else line
           for line in (SRC.parent / f"{NAME}.mtl").read_text(encoding="utf-8").splitlines()]   # the source's materials, textures by full path
    (DST.parent / f"{NAME}.mtl").write_text("\n".join(mtl) + "\n", encoding="utf-8")
    sq.write_obj(DST, f"{KEY} sealed cut (tools/assets/blender_decimate_prop.py SEALED)", f"{NAME}.mtl", P, faces, fuv, fpart, fnrm, alive,
                 [(i, k, objs[i].data.materials[0].name.split(".")[0] if objs[i].data.materials else "default") for i, k in enumerate(order) if k in RATIOS])
elif MODE == "export":
    DST.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action='DESELECT')
    for o in cut.objects:
        o.location.y -= width
        o.select_set(True)
    bpy.ops.wm.obj_export(filepath=str(DST), forward_axis='NEGATIVE_Z', up_axis='Y', export_selected_objects=True, export_uv=True,
                          export_normals=False, export_materials=True, apply_modifiers=True)
    for o in cut.objects:
        o.location.y += width
result = {"model": KEY, "mode": MODE, "source_tris": t0, "cut_tris": t1, "parts": rows, "written": str(DST) if MODE == "export" else None,
          "sealed": seal_report}
