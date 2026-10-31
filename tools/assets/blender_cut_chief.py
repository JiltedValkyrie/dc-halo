r"""The Chief's super high, cut by hand (geometry 0 of characters\cyborg\cyborg): the port's top Chief model (OBJECT DETAIL Xtreme, and every
cutscene where OpenCE picks super high, Balanced included).

The user, 2026-10-22: the cutscene Chief (OpenCE's movie star, super high: 2016 triangles / 2256 vertices) costs the SH4 too much; "create a chief
in Blender that looks nearly identical but has fewer faces ... lower faces around the head, armour, all the little greebles", keep "the vents on
the back 3D", and then "Don't need super high anymore. This will be the new benchmark." Halo's high lacks the back vents, so the cut starts from
super high; it replaces it (import/3d <name>.obj, convert_models OVERRIDE), docs/archive/graphics/PROP_REDUCTIONS.md "The Chief's super high".

Two halves in one file:
  host:     python tools/assets/blender_cut_chief.py
            writes export/3d/characters/cyborg/cyborg_skin.json: per part every source vertex (position, node0, node1, weight) and the maps whose
            models.pak carries the Chief (the cut is written into each one's import/3d). export_3d.py --only-model must have written cyborg.obj.
  Blender:  MODE = "preview"   (or "render", "export"; optional OVERRIDE_CUT {...})
            exec(open(r"<repo>/tools/assets/blender_cut_chief.py", encoding="utf-8").read())
            Collections dcchief_src (the Halo slot cut) and dcchief_cut (the cut, beside it along Y). "render": also dcchief_high (the other slot:
            Halo's high for a super high cut) and RENDER_DIR/chief_<view>_{src,cut,ref}.png, textured on magenta. "export":
            import/3d/[<map>/]characters/cyborg/cyborg.obj (the cut parts only) for every map of the json.

The cut is blender_sealed_qem.sealed_cut (all parts welded, UV kept on its chart, no face flip, the hole loop seen from cameras round the body),
with the skin kept: a vertex blended between two bones never moves, any other collapses only into a vertex of its own bone (vgroup), so every
kept vertex keeps its own Halo skin (import_3d takes it from the nearest source vertex) and the joints bend as Halo's. Only the armour is cut, and
never within 2 cm of the visor; the visor (its reflection mesh), the light shield and its generator stay whole.
"""
import json
import os
import sys
from pathlib import Path

# the dc-halo checkout: DC_HALO_ROOT, else two folders up from this file (Blender --python sets __file__; an exec() over MCP passes it or sets DC_HALO_ROOT)
ROOT = Path(os.environ.get("DC_HALO_ROOT") or Path(globals().get("__file__") or os.sys.exit("set DC_HALO_ROOT to the dc-halo checkout")).resolve().parents[2])
KEY = "characters/cyborg"
NAME = "cyborg"
# the cut: parts collapsed (the others whole); ratio: target share of their triangles; maxerr: quadric stop (wu, the Chief is 0.7 wu tall);
# uv_tol: how far a moved corner's UV may leave its chart; holes: the hole loop (blender_sealed_qem.sealed_cut)
# geometry: the source slot, 0 super high (Halo's high, 1, lacks the 3D back vents); keep (part, radius): vertices within radius of that part never
# move (the visor: a cut there left a bright sliver across the brow); uv_tol 0.05 smeared the visor rim. Surface error p99 about 5 mm.
CUT = {"geometry": 0, "parts": ("P2",), "ratio": 0.3, "maxerr": 0.03, "uv_tol": 0.02, "area_tol": 0.3, "keep": (("P3", 0.02),), "keep_detail": (0.0015, -0.02),
       "holes": {"step": 0.03, "rays": 600, "clear": 0.01, "margin": 0.15, "radius": 0.006, "rounds": 10, "near": 0.005}}
BLEND = 0.99   # a vertex whose weight is below this, between two different nodes, is blended: it never moves


def host_skin():
    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    import halotags as ht
    import import_3d as i3
    import convert_models as cm
    m = ht.load_map("a10")
    tags = m.find("mode")
    names = i3.model_names(tags)
    tag = next(t for t in tags if names[t.index] == KEY)
    out = {"parts": {}, "maps": []}
    for gi in (0, 1):   # super high, high (export_3d geoms_only=[1], stem cyborg_high)
        for pi, p in enumerate(tag.node["geometries"][gi]["parts"]):
            if not (p["vertex count"] and p["triangle count"]):
                continue
            v, _ = cm.read_part(m, p)
            out["parts"][f"G{gi}_P{pi}"] = [[round(float(x), 6), round(float(y), 6), round(float(z), 6), int(a), int(b), round(float(w) / 32767, 4)]
                                         for (x, y, z), a, b, w in zip(v["p"], v["n0"], v["n1"], v["w"])]
    for models in sorted((ROOT / "assets_build").glob("*/models.json")):
        if any(r.get("name") == "characters\\cyborg\\cyborg" for r in json.loads(models.read_text())):
            out["maps"].append(models.parent.name)
    path = i3.export_root("a10") / KEY / f"{NAME}_skin.json"
    path.write_text(json.dumps(out))
    print(f"wrote {path}: {', '.join(f'{k} {len(v)}' for k, v in out['parts'].items())}; maps {', '.join(out['maps'])}")


try:
    import bpy
except ImportError:
    bpy = None

if bpy is None:
    if __name__ == "__main__":
        host_skin()
else:
    import numpy as np
    from mathutils import Vector
    from mathutils.kdtree import KDTree

    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    import importlib
    import blender_sealed_qem as sq
    importlib.reload(sq)   # Blender keeps modules between MCP runs

    MODE = globals().get("MODE", "preview")
    SPEC = dict(CUT, **globals().get("OVERRIDE_CUT", {}))
    GEOM = SPEC.get("geometry", 0)   # the source slot: 0 super high (cyborg.obj), 1 high (cyborg_high.obj)
    SRC = ROOT / "export" / "3d" / KEY / (f"{NAME}.obj" if GEOM == 0 else f"{NAME}_high.obj")
    SKIN = json.loads((ROOT / "export" / "3d" / KEY / f"{NAME}_skin.json").read_text())
    RENDER_DIR = Path(globals().get("RENDER_DIR", ROOT / "export" / "3d" / KEY / "renders"))
    scene = bpy.context.scene

    def drop(name):
        old = bpy.data.collections.get(name)
        if old:
            for ob in list(old.objects):
                me = ob.data
                bpy.data.objects.remove(ob, do_unlink=True)
                if me and me.users == 0:
                    bpy.data.meshes.remove(me)
            bpy.data.collections.remove(old)

    drop("dcchief_cut")
    drop("dcchief_src")
    src = bpy.data.collections.new("dcchief_src")
    cut = bpy.data.collections.new("dcchief_cut")
    scene.collection.children.link(src)
    scene.collection.children.link(cut)
    before = set(bpy.data.objects)
    bpy.ops.object.select_all(action='DESELECT')
    bpy.ops.wm.obj_import(filepath=str(SRC), forward_axis='NEGATIVE_Z', up_axis='Y', use_split_objects=True)
    new = sorted((o for o in bpy.data.objects if o not in before and o.type == 'MESH'), key=lambda o: o.name)
    WIDTH = 0.6
    cuts = {}
    for o in new:
        for c in list(o.users_collection):
            c.objects.unlink(o)
        src.objects.link(o)
        o.rotation_euler = (0.0, 0.0, 0.0)   # the OBJ holds Halo's axes (z up, x forward): world = model space
        cp = o.copy()
        cp.data = o.data.copy()
        cp.name = o.name.split(".")[0]
        cut.objects.link(cp)
        cp.location.y += WIDTH
        cuts[cp.name.split(".")[0]] = cp
    order = sorted(cuts)
    objs = [cuts[k] for k in order]
    P, faces0, fuv0, fpart, fnrm0 = sq.build(objs, 1e-5)
    # the skin of every welded vertex: the source vertex at its position (any part; coincident vertices share it)
    rows = [r for k, part in SKIN["parts"].items() if k.startswith(f"G{GEOM}_") for r in part]
    kd = KDTree(len(rows))
    for i, r in enumerate(rows):
        kd.insert(r[:3], i)
    kd.balance()
    vgroup, blended, far = np.zeros(len(P), np.int64), set(), 0.0
    for v in range(len(P)):
        _, i, d = kd.find(P[v])
        far = max(far, d)
        _, n0, n1, w = rows[i][:3], rows[i][3], rows[i][4], rows[i][5]
        if n0 != n1 and w < BLEND:
            blended.add(v)
            vgroup[v] = -1 - v   # a group of its own
        else:
            vgroup[v] = n0
    cutp = [k.split("_")[1] in SPEC["parts"] for k in order]
    keep = set()
    for part, radius in SPEC.get("keep", ()):
        near = KDTree(len(P))
        for v in range(len(P)):
            near.insert(P[v], v)
        near.balance()
        for v in {v for fi, f in enumerate(faces0) if order[fpart[fi]].split("_")[1] == part for v in f}:
            keep.update(k for _, k, _ in near.find_range(P[v], radius))
    # keep_detail (depth wu, x below): on his back (Halo's x is his front) the faces of super high that Halo's high does not have (farther than
    # depth from high's surface: the back vents) never move; a cut flattened the vents into bright slivers (the user, 2026-10-22: "keep the vents
    # on the back 3D", "the back vents are the most important"); 3 mm already lost them
    if SPEC.get("keep_detail") and GEOM == 0:
        from mathutils.bvhtree import BVHTree
        before_ref = set(bpy.data.objects)
        bpy.ops.wm.obj_import(filepath=str(SRC.with_name(f"{NAME}_high.obj")), forward_axis='NEGATIVE_Z', up_axis='Y', use_split_objects=True)
        ref_objs = [o for o in bpy.data.objects if o not in before_ref]
        rv, rt = [], []
        for o in ref_objs:
            if o.type == 'MESH':
                o.data.calc_loop_triangles()
                for lt in o.data.loop_triangles:
                    rt.append(tuple(len(rv) + k for k in range(3)))
                    rv += [o.data.vertices[i].co.copy() for i in lt.vertices]
        for o in ref_objs:
            me = o.data
            bpy.data.objects.remove(o, do_unlink=True)
            if me is not None and me.users == 0:
                bpy.data.meshes.remove(me)
        high_tree = BVHTree.FromPolygons(rv, rt, epsilon=0.0)
        detail = 0
        for fi, f in enumerate(faces0):
            if cutp[fpart[fi]]:
                c = Vector((P[f[0]] + P[f[1]] + P[f[2]]) / 3.0)
                if c.x < SPEC["keep_detail"][1] and high_tree.find_nearest(c)[3] > SPEC["keep_detail"][0]:
                    keep.update(f)
                    detail += 1
        result_detail = detail
    # mirror twins (x, -y, z; Halo's y is the Chief's left): every collapse is made on both sides at once, so the plates stay symmetric (the
    # user, 2026-10-22: the belly plate came out lop-sided). A vertex without a twin never moves.
    twin = KDTree(len(P))
    for v in range(len(P)):
        twin.insert(P[v], v)
    twin.balance()
    mirror = np.full(len(P), -1, np.int64)
    for v in range(len(P)):
        _, k, d = twin.find((P[v][0], -P[v][1], P[v][2]))
        if d < 1e-4 and (vgroup[k] >= 0) == (vgroup[v] >= 0):
            mirror[v] = k
    faces, fuv, fnrm, alive, t_before, t_after, stats, loop = sq.sealed_cut(P, faces0, fuv0, fpart, fnrm0, cutp, SPEC, blended | keep, vgroup,
                                                                            mirror if SPEC.get("mirror", True) else None)
    sq.write_back(objs, P, faces, fuv, fpart, fnrm, alive, [i for i, k in enumerate(order) if cutp[i]])

    def deviation():
        """the source armour's distance to the cut's (wu): p99 and max of area weighted samples, both ways"""
        from mathutils.bvhtree import BVHTree
        import random
        random.seed(3)
        out = []
        for a_live, b_live in ((None, alive), (alive, None)):
            fa = [fi for fi in range(len(faces0)) if cutp[fpart[fi]] and (a_live is None or a_live[fi])]
            fb = [fi for fi in range(len(faces0)) if cutp[fpart[fi]] and (b_live is None or b_live[fi])]
            A = faces0 if a_live is None else faces
            B = faces0 if b_live is None else faces
            tree = BVHTree.FromPolygons([Vector(p) for p in P], [B[fi] for fi in fb], epsilon=0.0)
            area = [sq.normal(P, A[fi])[1] for fi in fa]
            d = []
            for fi in random.choices(fa, weights=area, k=6000):
                a, b, c = (P[k] for k in A[fi])
                u, w = random.random(), random.random()
                if u + w > 1:
                    u, w = 1 - u, 1 - w
                d.append(tree.find_nearest(Vector(a + (b - a) * u + (c - a) * w))[3])
            d.sort()
            out.append((round(d[int(len(d) * 0.99)], 5), round(d[-1], 5)))
        return {"src_to_cut": out[0], "cut_to_src": out[1]}

    result = {"mode": MODE, "spec": {k: v for k, v in SPEC.items() if k != "holes"}, "skin_match_wu": round(far, 6), "blended": len(blended),
              "no_twin": int((mirror < 0).sum()), "detail_faces_kept": globals().get("result_detail", 0),
              "source_tris": len(faces0), "cut_tris": sum(alive), "cut_parts": (t_before, t_after),
              "game_verts": (sq.game_vertices(faces0, fuv0, fpart, fnrm0, [True] * len(faces0)), sq.game_vertices(faces, fuv, fpart, fnrm, alive)),
              "open_edges": (round(sq.open_edge_length(P, faces0, [True] * len(faces0)), 4), round(sq.open_edge_length(P, faces, alive), 4)),
              "deviation_wu": deviation(), "stats": dict(stats), "holes": loop}

    if MODE == "render":
        # textured on magenta (a hole shows) and wire; the source at y 0, the cut at y WIDTH
        VIEWS = globals().get("VIEWS", {"front": ((0.9, 0.0, 0.45), (0.0, 0.0, 0.4)), "three_quarter": ((0.65, 0.6, 0.55), (0.0, 0.0, 0.4)),
                                         "side": ((0.0, 0.9, 0.45), (0.0, 0.0, 0.4)), "back": ((-0.9, 0.0, 0.45), (0.0, 0.0, 0.4)),
                                         "head": ((0.32, 0.08, 0.66), (0.0, 0.0, 0.63)), "head_side": ((0.04, 0.32, 0.66), (0.0, 0.0, 0.63)),
                                         "chest": ((0.4, 0.15, 0.5), (0.0, 0.0, 0.47))})
        RENDER_DIR.mkdir(parents=True, exist_ok=True)
        drop("dcchief_high")   # the other Halo slot beside them as a reference: high for a super high cut, super high for a high cut
        high = bpy.data.collections.new("dcchief_high")
        scene.collection.children.link(high)
        ref = SRC.with_name(f"{NAME}_high.obj" if GEOM == 0 else f"{NAME}.obj")
        if ref.exists():
            before = set(bpy.data.objects)
            bpy.ops.wm.obj_import(filepath=str(ref), forward_axis='NEGATIVE_Z', up_axis='Y', use_split_objects=True)
            for o in [o for o in bpy.data.objects if o not in before and o.type == 'MESH']:
                for c in list(o.users_collection):
                    c.objects.unlink(o)
                high.objects.link(o)
                o.rotation_euler = (0.0, 0.0, 0.0)
                o.location.y += 2 * WIDTH
        cam =bpy.data.objects.get("dc_cam") or bpy.data.objects.new("dc_cam", bpy.data.cameras.new("dc_cam"))
        if cam.name not in scene.collection.objects:
            scene.collection.objects.link(cam)
        sh, vs = scene.display.shading, scene.view_settings
        saved = (scene.camera, scene.render.engine, scene.render.resolution_x, scene.render.resolution_y, tuple(scene.world.color), vs.view_transform,
                 sh.light, sh.color_type, sh.show_backface_culling, {o.name: o.hide_render for o in scene.objects}, scene.render.film_transparent)
        scene.camera, scene.render.engine = cam, 'BLENDER_WORKBENCH'
        scene.render.resolution_x, scene.render.resolution_y = 640, 480
        scene.world.color = (1.0, 0.0, 1.0)
        vs.view_transform = 'Standard'
        exposure, vs.exposure = vs.exposure, 1.6
        sh.light, sh.color_type, sh.show_backface_culling = 'STUDIO', 'TEXTURE', True
        cam.data.angle, cam.data.clip_start = 0.7, 0.005
        shots = []
        try:
            for view, (at, look) in VIEWS.items():
                for tag, coll, dy in (("src", src, 0.0), ("cut", cut, WIDTH), ("ref", high, 2 * WIDTH)):
                    if not len(coll.objects):
                        continue
                    for o in scene.objects:
                        o.hide_render = o.name not in coll.objects and o != cam
                    p = Vector(at) + Vector((0, dy, 0))
                    cam.location = p
                    cam.rotation_euler = (Vector(look) + Vector((0, dy, 0)) - p).to_track_quat('-Z', 'Y').to_euler()
                    path = RENDER_DIR / f"chief_{view}_{tag}.png"
                    scene.render.filepath = str(path)
                    bpy.ops.render.render(write_still=True)
                    shots.append(str(path))
        finally:
            (scene.camera, scene.render.engine, scene.render.resolution_x, scene.render.resolution_y, wc, vs.view_transform, sh.light, sh.color_type,
             sh.show_backface_culling, hidden, scene.render.film_transparent) = saved
            scene.world.color = wc
            vs.exposure = exposure
            for o in scene.objects:
                if o.name in hidden:
                    o.hide_render = hidden[o.name]
        result["renders"] = len(shots)
        result["render_dir"] = str(RENDER_DIR)

    if MODE == "export":
        mtl = [("map_Kd " + str((SRC.parent / line[7:].strip()).resolve())) if line.startswith("map_Kd ") else line
               for line in SRC.with_suffix(".mtl").read_text(encoding="utf-8").splitlines()]
        written = []
        for map_id in SKIN["maps"]:
            dst = ROOT / "import" / "3d" / ("" if map_id == "a10" else map_id) / KEY / f"{NAME}.obj"
            dst.parent.mkdir(parents=True, exist_ok=True)
            dst.with_name(f"{NAME}.mtl").write_text("\n".join(mtl) + "\n", encoding="utf-8")
            sq.write_obj(dst, f"{KEY} super high cut (tools/assets/blender_cut_chief.py)", f"{NAME}.mtl", P, faces, fuv, fpart, fnrm, alive,
                         [(i, k, objs[i].data.materials[0].name.split(".")[0] if objs[i].data.materials else "default")
                          for i, k in enumerate(order) if cutp[i]])
            written.append(str(dst))
        result["written"] = written
