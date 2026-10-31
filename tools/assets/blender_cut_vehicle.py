"""Hand cut LODs of the vehicles whose Halo CE LOD slots give the port no usable far mesh: the Covenant ships with ONE geometry in every slot
(the dropship, the Wraith) and the human Scorpion and Pelican, whose super low slot is their low geometry again (2026-10-21).

Two halves in one file:
  host:     python tools/assets/blender_cut_vehicle.py --map a30 --key vehicles/c_dropship
            writes export/3d/<map>/<KEY>/<name>_nodes.json (the node of every source vertex, by part), after export_3d.py wrote <name>.obj.
            A key with a cut of "source": "low" also gets <name>_low.obj / .mtl: the geometries of every permutation's Halo low slot
            (convert_models HALO_VEHICLE_LODS), which export_3d's best-LOD <name>.obj does not hold; the Blender half cuts that file.
  Blender:  MAP, KEY, LOD, MODE = "a30", "vehicles/c_dropship", "near", "preview"
            exec(open(r"<repo>/tools/assets/blender_cut_vehicle.py", encoding="utf-8").read())
            Works in a scene of its own (SCENE), never the user's: collections dcveh_src_<name> (the untouched source) and dcveh_<lod>_<name> (the cut).
            MODE "preview": cut, report, nothing written.  "export": also writes import/3d/<map>/<KEY>/<name>.obj (near) or <name>_far.obj (far) for
            every map of VEHICLE_MAPS (one geometry, the same tag data in every map).  "render": also renders RENDER_DIR/<name>_<lod>_<view>.png and
            the source's <name>_src_<view>.png (VIEWS; default side, top, three_quarter, underside, plus_x, minus_x, three_quarter_minus_x), textured
            on magenta (a hole shows) and as _wire (every triangle edge). Optional OVERRIDE_CUT {...} replaces table entries for one run.
            The result reports triangles, the game's vertex count (game_verts: distinct position / uv / int8 normal, as import_3d makes them),
            open edges before / after (a new hole adds some) and the source surface's distance to the cut (deviation_wu).

Why (the user, 2026-10-21): "LOD0 dropship still probably 2x too many polygon. It tank framerate when in screen" (3056 skinned vertices, about
6-9 ms of SH4 vertex work). Halo CE's own LODs are the rule for vehicles (convert_models HALO_VEHICLE_LODS, docs/archive/feature/VEHICLES.md item 1) and the user
banned machine decimation of vehicles (the halo-64 QEM put holes through the a30 dropship hull). These are hand cuts like the props'
(blender_decimate_prop.py, docs/archive/graphics/PROP_REDUCTIONS.md): each one signed off against the source in Blender renders; the near cut is the MOST the port
ever draws (no full-poly tier). convert_models.py reads <name>.obj as the model (every slot and tier) and <name>_far.obj as the far geometry only.

The cut is the sealed quadric collapse of blender_sealed_qem.decimate (no cracks: all parts welded by position, open edges and part borders never
move, UV kept on its chart, no face flip), with one addition for a skinned model: the weld key carries the vertex's node and every (part, node)
is its own group, so a door, gun or wing shell never merges with the hull and keeps its own bone (import_3d copies each vertex's node from the
nearest source vertex of the part, import_3d.skin_ties settling shared positions; a Halo vehicle triangle is always one node, checked by the
host half). Every corner is then put back on a source corner at its vertex (same UV chart, near normal), so the cut stores no more game vertices
than the source. A far cut (uv_tol 0.5) may collapse across UV charts; its corner UVs are re-taken from the nearest same-facing source triangle
(reproject) and corners at one vertex within merge_uv / merge_dot share one game vertex.
"""
import json
import os
import sys
from pathlib import Path

# the dc-halo checkout: DC_HALO_ROOT, else two folders up from this file (Blender --python sets __file__; an exec() over MCP passes it or sets DC_HALO_ROOT)
ROOT = Path(os.environ.get("DC_HALO_ROOT") or Path(globals().get("__file__") or os.sys.exit("set DC_HALO_ROOT to the dc-halo checkout")).resolve().parents[2])
# (KEY, LOD) -> the cut. parts: the parts collapsed (the others whole); ratio: target share of their triangles; maxerr: quadric stop (wu);
# uv_tol: how far a moved corner's UV may leave its chart (texture units; the far cut is under 100 / 60 px, a smear there is invisible).
VEHICLE_CUTS = {
    ("vehicles/c_dropship", "near"): {"parts": ("G0_P0", "G0_P1"), "ratio": 0.5, "maxerr": 0.3, "uv_tol": 0.012},
    ("vehicles/c_dropship", "far"): {"parts": ("G0_P0", "G0_P1"), "ratio": 0.15, "maxerr": 2.0, "uv_tol": 0.5, "reproject": True, "area_tol": 0.3,
                                     "piece_floor": 0.1, "piece_min": 4, "merge_dot": 0.6, "snap_uv": 0.06, "merge_uv": 0.03},
    ("vehicles/wraith", "far"): {"parts": ("G0_P0", "G0_P1"), "ratio": 0.38, "maxerr": 0.5, "uv_tol": 0.5, "reproject": True, "area_tol": 0.3,
                                 "piece_floor": 0.1, "piece_min": 4, "merge_dot": 0.6, "snap_uv": 0.06, "merge_uv": 0.03},
    # source "low": the cut starts from Halo's low slot (<name>_low.obj, host half), not export_3d's best LOD. Scorpion: tank G4 (hull reflective P0,
    # hull P1, headlight P2, darkened P3) and treads G5 (whole); nodes 8 turret, 9 aiming gun, 10 cannon. Pelican: G2 (hull P0, thruster glows P1
    # P2 and lights P3 P4 whole: transparent, every edge open); nodes 3-6 engines, 7 chin gun, 8-11 flaps.
    ("vehicles/scorpion", "near"): {"source": "low", "parts": ("G4_P0", "G4_P1", "G4_P3"), "keep_nodes": (9, 10), "ratio": 0.3, "maxerr": 0.35,
                                    "uv_tol": 0.03, "area_tol": 0.8, "piece_floor": 0.1, "piece_min": 4},
    ("vehicles/scorpion", "far"): {"source": "low", "parts": ("G4_P0", "G4_P1", "G4_P3"), "keep_nodes": (8, 9, 10), "cross_parts": True,
                                   "ratio": 0.1, "maxerr": 0.6, "uv_tol": 0.5, "reproject": True, "area_tol": 1.0, "piece_floor": 0.0,
                                   "piece_min": 2, "merge_dot": 0.6, "snap_uv": 0.06, "merge_uv": 0.03},
    ("vehicles/pelican", "far"): {"source": "low", "parts": ("G2_P0",), "keep_nodes": (3, 4, 5, 6, 8, 9, 10, 11), "ratio": 0.1, "maxerr": 1.0,
                                  "area_tol": 0.1, "uv_tol": 0.5, "reproject": True, "piece_floor": 0.25, "piece_min": 8, "merge_dot": 0.6,
                                  "snap_uv": 0.06, "merge_uv": 0.03,
                                  "passes": ({"keep_nodes": (0, 1, 2, 7, 8, 9, 10, 11), "maxerr": 0.5},)},   # then the engines, gently
}
# Every map whose models.pak carries the model (assets_build/*/models.json, 2026-10-21); the source geometry is the same tag data in each.
VEHICLE_MAPS = {
    "vehicles/c_dropship": ("a30", "a50", "b30", "b40", "c40", "d20", "d40"),
    "vehicles/wraith": ("a50", "b40", "c40", "d20"),
    "vehicles/scorpion": ("a10", "b40"),
    "vehicles/pelican": ("a10", "a30", "a50", "b30", "b40", "c10", "d40"),
}
WELD = 1e-4
MERGE_DOT = 0.99   # cos 8 degrees: corner_keys


def cut_file(map_id, key, lod):
    """import/3d/<map>/<KEY>/<name>.obj (near: the model) or <name>_far.obj (far geometry only); a10 has no map folder (import_3d.import_root)."""
    name = key.split("/")[-1]
    base = ROOT / "import" / "3d" / ("" if map_id == "a10" else map_id) / key
    return base / (f"{name}.obj" if lod == "near" else f"{name}_far.obj")


def host_nodes(map_id, key):
    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    import numpy as np
    import halotags as ht
    import import_3d as i3
    import convert_models as cm
    m = ht.load_map(map_id)
    tags = m.find("mode")
    names = i3.model_names(tags)
    tag = next(t for t in tags if names[t.index] == key)
    out = {}
    for gi, g in enumerate(tag.node["geometries"]):
        for pi, p in enumerate(g["parts"]):
            if not p["vertex count"] or not p["triangle count"]:
                continue
            v, tris = cm.read_part(m, p)
            t = np.array(tris, np.int64).reshape(-1, 3)
            n = v["n0"][t]
            mixed = int((~((n[:, 0] == n[:, 1]) & (n[:, 1] == n[:, 2]))).sum())
            if mixed:
                raise SystemExit(f"{key} G{gi}_P{pi}: {mixed} triangles span two nodes; the per node weld assumes rigid triangles")
            out[f"G{gi}_P{pi}"] = [[round(float(x), 6), round(float(y), 6), round(float(z), 6), int(k)] for (x, y, z), k in zip(v["p"], v["n0"])]
    path = i3.export_root(map_id) / key / f"{key.split('/')[-1]}_nodes.json"
    path.write_text(json.dumps(out))
    print(f"wrote {path}: {', '.join(f'{k} {len(v)}' for k, v in out.items())}")
    if any(k == key and spec.get("source") == "low" for (k, _), spec in VEHICLE_CUTS.items()):
        import export_3d as e3
        slot = cm.HALO_VEHICLE_LODS[0]
        low = sorted({p[slot] for r in tag.node["regions"] for p in r["permutations"] if 0 <= p[slot] < len(tag.node["geometries"])})
        tris, verts = e3.export_model(m, tag, key, i3.export_root(map_id), geoms_only=low, stem=f"{key.split('/')[-1]}_low")
        print(f"wrote {path.with_name(key.split('/')[-1] + '_low.obj')}: Halo {slot} slot geometries {low}, {tris} triangles, {verts} vertices")


try:
    import bpy
except ImportError:
    bpy = None

if bpy is None:
    if __name__ == "__main__":
        a = sys.argv[1:]
        host_nodes(a[a.index("--map") + 1], a[a.index("--key") + 1])
else:
    import collections
    import importlib
    import math

    import numpy as np
    from mathutils import Vector
    from mathutils.kdtree import KDTree

    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    import blender_sealed_qem as sq
    importlib.reload(sq)   # Blender keeps modules between MCP runs

    MODE = globals().get("MODE", "preview")
    LOD = globals().get("LOD", "near")
    SPEC = dict(VEHICLE_CUTS[(KEY, LOD)], **globals().get("OVERRIDE_CUT", {}))
    NAME = KEY.split("/")[-1]
    SRC = ROOT / "export" / "3d" / ("" if MAP == "a10" else MAP) / KEY / (f"{NAME}_low.obj" if SPEC.get("source") == "low" else f"{NAME}.obj")
    NODES = SRC.with_name(f"{NAME}_nodes.json")
    SCENE = globals().get("SCENE", "dcveh")
    RENDER_DIR = Path(globals().get("RENDER_DIR", ROOT / "export" / "cuts"))

    scene = bpy.data.scenes.get(SCENE) or bpy.data.scenes.new(SCENE)

    def drop(name):
        old = bpy.data.collections.get(name)
        if old:
            for ob in list(old.objects):
                me = ob.data
                bpy.data.objects.remove(ob, do_unlink=True)
                if me and me.users == 0:
                    bpy.data.meshes.remove(me)
            bpy.data.collections.remove(old)

    def collection(name):
        c = bpy.data.collections.new(name)
        scene.collection.children.link(c)
        return c

    def load_source():
        """The source OBJ, Halo axes kept (Z up), into dcveh_src_<name>; reused while it exists."""
        name = f"dcveh_src_{NAME}{'_low' if SPEC.get('source') == 'low' else ''}"
        have = bpy.data.collections.get(name)
        if have and have.objects:
            return have, sorted(have.objects, key=lambda o: o.name)
        drop(name)
        c = collection(name)
        before = set(bpy.data.objects)
        bpy.ops.wm.obj_import(filepath=str(SRC), forward_axis='Y', up_axis='Z', use_split_objects=True)
        new = [o for o in bpy.data.objects if o not in before and o.type == 'MESH']
        for o in new:
            for u in list(o.users_collection):
                u.objects.unlink(o)
            c.objects.link(o)
            o.name = f"src_{NAME}_{o.name.split('.')[0]}"
        return c, sorted(new, key=lambda o: o.name)

    def part_of(ob):
        return ob.name.split("_")[-2] + "_" + ob.name.split("_")[-1].split(".")[0]

    def face_nodes(ob, table):
        """node of every polygon: the node its corners' exact source positions agree on."""
        kd = KDTree(len(table))
        for i, (x, y, z, _) in enumerate(table):
            kd.insert((x, y, z), i)
        kd.balance()
        out = []
        for p in ob.data.polygons:
            sets = []
            for vi in p.vertices:
                co = ob.data.vertices[vi].co
                sets.append({table[i][3] for _, i, d in kd.find_range(co, 1e-4)})
            common = set.intersection(*sets) if sets else set()
            if len(common) != 1:
                common = collections.Counter(n for s in sets for n in s).most_common(1)
                common = {common[0][0]} if common else {0}
            out.append(next(iter(common)))
        return out

    def build(objs, nodes):
        """sq.build with the node in the weld key and one group per (part, node). -> P, faces, fuv, fgroup, fnrm, groups [(object index, node)]"""
        key, P, faces, fuv, fgrp, fnrm, groups = {}, [], [], [], [], [], {}
        for oi, ob in enumerate(objs):
            me = ob.data
            uvd = me.uv_layers.active.data
            cn = [tuple(c.vector) for c in me.corner_normals]
            fn = nodes[oi]
            for p, node in zip(me.polygons, fn):
                g = groups.setdefault((oi, node), len(groups))
                vs = []
                for vi in p.vertices:
                    co = me.vertices[vi].co
                    k = (round(co.x / WELD), round(co.y / WELD), round(co.z / WELD), node)
                    if k not in key:
                        key[k] = len(P)
                        P.append(tuple(co))
                    vs.append(key[k])
                uv = [tuple(uvd[li].uv) for li in p.loop_indices]
                nr = [cn[li] for li in p.loop_indices]
                for j in range(1, len(vs) - 1):
                    tri = [vs[0], vs[j], vs[j + 1]]
                    if len(set(tri)) == 3:
                        faces.append(tri)
                        fuv.append([uv[0], uv[j], uv[j + 1]])
                        fgrp.append(g)
                        fnrm.append([nr[0], nr[j], nr[j + 1]])
        order = [None] * len(groups)
        for k, g in groups.items():
            order[g] = k
        return np.array(P, np.float64), faces, fuv, fgrp, fnrm, order

    def write_back(ob, P, faces, fuv, fgrp, fnrm, alive, mine):
        idx, co, polys, uvs, nrms = {}, [], [], [], []
        for fi, f in enumerate(faces):
            if not alive[fi] or fgrp[fi] not in mine:
                continue
            poly = []
            for v in f:
                if v not in idx:
                    idx[v] = len(co)
                    co.append(tuple(P[v]))
                poly.append(idx[v])
            uvs.extend(fuv[fi])
            nrms.extend(fnrm[fi])
            polys.append(poly)
        me = ob.data
        mats = list(me.materials)
        me.clear_geometry()
        me.from_pydata(co, [], polys)
        uvl = me.uv_layers.new(name="UVMap")
        for i, u in enumerate(uvs):
            uvl.data[i].uv = u
        for m in mats:
            me.materials.append(m)
        me.update()
        me.normals_split_custom_set(nrms)

    def counts(ob):
        me = ob.data
        me.calc_loop_triangles()
        return len(me.loop_triangles), len(me.vertices)

    def open_edges(objs):
        """edges with one face over all the parts welded by position (with node): holes and outline."""
        cnt = collections.Counter()
        for ob in objs:
            me = ob.data
            pos = [tuple(round(c / WELD) for c in v.co) for v in me.vertices]
            for p in me.polygons:
                vs = list(p.vertices)
                for j in range(len(vs)):
                    a, b = pos[vs[j]], pos[vs[(j + 1) % len(vs)]]
                    if a != b:
                        cnt[(min(a, b), max(a, b))] += 1
        return sum(1 for k in cnt.values() if k == 1)

    def corner_keys(ob, merge_dot=MERGE_DOT, merge_uv=0.0):
        """per loop (vertex, uv, int8 normal): the game's vertex identity (import_3d.weld, then rint(n * 127)). Blender hands back a custom
        normal re-encoded per corner fan, so corners of one source normal differ in the last digits; at one vertex, corners whose UVs are
        within merge_uv and normals within merge_dot take the first one's values (the cut's spec may widen both: the far cuts)."""
        me = ob.data
        uvd, cn = me.uv_layers.active.data, me.corner_normals
        reps = collections.defaultdict(list)
        out = []
        for lp in me.loops:
            uv = (round(uvd[lp.index].uv[0], 6), round(uvd[lp.index].uv[1], 6))
            n = cn[lp.index].vector.normalized()
            for ruv, rn in reps[lp.vertex_index]:
                if abs(uv[0] - ruv[0]) <= merge_uv and abs(uv[1] - ruv[1]) <= merge_uv and n.dot(rn) > merge_dot:
                    uv, n = ruv, rn
                    break
            else:
                reps[lp.vertex_index].append((uv, n))
            out.append((lp.vertex_index, uv, tuple(int(round(c * 127)) for c in n)))
        return out

    def cut_keys(ob):
        return corner_keys(ob, SPEC.get("merge_dot", MERGE_DOT), SPEC.get("merge_uv", 0.0))

    def write_obj(path, objs):
        """OBJ of the cut parts (object names G<n>_P<n>): Halo axes; vt / vn rows shared, so import_3d.weld makes one game vertex per corner_keys."""
        lines = [f"# {KEY} {LOD} cut (tools/assets/blender_cut_vehicle.py, VEHICLE_CUTS); Halo axes", f"mtllib {NAME}.mtl"]
        base, vts, vns = 1, {}, {}

        def row_of(table, text):
            if text not in table:
                table[text] = len(table) + 1
                lines.append(text)
            return table[text]
        for ob in objs:
            me = ob.data
            keys = cut_keys(ob)
            lines += [f"o {part_of(ob)}", f"usemtl {me.materials[0].name.split('.')[0] if me.materials else 'default'}"]
            lines += [f"v {v.co.x:.6f} {v.co.y:.6f} {v.co.z:.6f}" for v in me.vertices]
            for p in me.polygons:
                row = []
                for li in p.loop_indices:
                    vi, uv, n = keys[li]
                    t = row_of(vts, f"vt {uv[0]:.6f} {uv[1]:.6f}")
                    k = row_of(vns, f"vn {n[0] / 127:.5f} {n[1] / 127:.5f} {n[2] / 127:.5f}")
                    row.append(f"{base + vi}/{t}/{k}")
                lines.append("f " + " ".join(row))
            base += len(me.vertices)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("\n".join(lines) + "\n")
        mtl = SRC.with_suffix(".mtl")
        if mtl.exists():
            # the source map's export textures, relative to this map's import folder (a10's has one level less: import/3d/<KEY>)
            rel = os.path.relpath(SRC.parents[2] / "textures", path.parent).replace("\\", "/")
            text = mtl.read_text().replace("../../textures/", rel + "/")
            path.with_name(f"{NAME}.mtl").write_text(text)

    src_coll, src = load_source()
    table = json.loads(NODES.read_text())
    cut_name = f"dcveh_{LOD}_{NAME}"
    drop(cut_name)
    cut_coll = collection(cut_name)
    # the geometries shown and welded: those of the cut parts; a "low" source is the Halo low slot whole (the Scorpion's treads, G5, ride along
    # uncut, so the renders show the model as drawn)
    geometry = {part_of(o).split("_")[0] for o in src} if SPEC.get("source") == "low" else {p.split("_")[0] for p in SPEC["parts"]}
    objs = []
    for o in src:
        if part_of(o).split("_")[0] not in geometry:
            continue
        cp = o.copy()
        cp.data = o.data.copy()
        cp.name = f"{LOD}_{NAME}_{part_of(o)}"
        cut_coll.objects.link(cp)
        objs.append(cp)
    nodes = [face_nodes(o, table[part_of(o)]) for o in objs]
    before = {part_of(o): counts(o) for o in objs}
    open_before = open_edges(objs)
    P, faces, fuv, fgrp, fnrm, groups = build(objs, nodes)
    stats = collections.Counter()
    src_corners = collections.defaultdict(set)   # (vertex, group) -> the source's own (uv, normal) corners there
    for fi, f in enumerate(faces):
        for j, v in enumerate(f):
            src_corners[(v, fgrp[fi])].add((tuple(fuv[fi][j]), tuple(fnrm[fi][j])))
    # decimate edits the lists in place; the facing of a triangle is its corner normals' sum (Halo's winding is not reliable: convert_models.orient)
    src_tris = [(list(f), [tuple(u) for u in fuv[fi]], fgrp[fi], Vector(np.sum(np.array(fnrm[fi]), axis=0)).normalized()) for fi, f in enumerate(faces)]
    # keep_nodes: node indices whose faces stay whole inside a cut part (the Scorpion's cannon and gun: a thin barrel is cheap in triangles and
    # the first thing a collapse breaks). cross_parts (far cuts): the collapse sees one group per node over all the cut parts, so a shader border
    # (the Scorpion's reflective / plain / darkened hull panels, interleaved) is no fixed line; each face still writes back to its own part and
    # shader, the border moves by at most the collapse error. passes: the cut again with these entries changed, on what the pass before left
    # (the Pelican: the hull hard first with the engines and wings whole, then the engines gently), so each region has its own error stop.
    touched = [False] * len(groups)
    for spec in [SPEC] + [dict(SPEC, **ps) for ps in SPEC.get("passes", ())]:
        cut_flags = [part_of(objs[oi]) in spec["parts"] and node not in spec.get("keep_nodes", ()) for oi, node in groups]
        touched = [a or b for a, b in zip(touched, cut_flags)]
        dec_key = {}
        dec_grp = [dec_key.setdefault(("node", groups[g][1]) if spec.get("cross_parts") and cut_flags[g] else ("group", g), len(dec_key)) for g in fgrp]
        dec_cut = [k[0] == "node" or cut_flags[k[1]] for k in sorted(dec_key, key=dec_key.get)]
        alive, t0, t1 = sq.decimate(P, faces, fuv, dec_grp, fnrm, dec_cut, spec["ratio"], spec["maxerr"], spec.get("sliver", 1e-4),
                                    spec.get("uv_tol", 0.5 / 256), stats,
                                    **{k: spec[k] for k in ("piece_floor", "piece_min", "piece_small", "area_tol") if k in spec})
        keep = [fi for fi in range(len(faces)) if alive[fi]]
        for lst in (faces, fuv, fgrp, fnrm):
            lst[:] = [lst[fi] for fi in keep]
        alive = [True] * len(faces)
    cut_flags = touched   # the groups some pass cut: their faces take the re-projected UVs below, a kept node keeps its own
    # Back onto the source's corners: each moved face took its own UV extension and a removed face's normal, so neighbours sharing a vertex
    # disagree and the game would store a vertex per face (import_3d.weld makes one per distinct position, uv, normal). Every kept vertex is a
    # source position, so a corner takes the source corner there (same group) nearest in UV (tiling wrap) whose normal is within SNAP_DOT,
    # when that UV is within SNAP_UV: the cut then has no corner the source did not have, and never more game vertices.
    SNAP_UV, SNAP_DOT = SPEC.get("snap_uv", 0.03), 0.7
    if SPEC.get("reproject"):
        # The far cut collapses across UV charts (uv_tol 0.5: any UV passes), so its corner UVs are re-made: every live face of a cut part takes,
        # at each corner, the affine texture map of the source triangle (same part and node) nearest its centre. A face therefore shows the
        # texture of the chart it sits on, stretched over its own corners; it is seen at under 100 / 60 px.
        from mathutils.bvhtree import BVHTree
        trees = {}
        for g in {fgrp[fi] for fi in range(len(faces))}:
            own = [t for t in src_tris if t[2] == g]
            trees[g] = (BVHTree.FromPolygons([tuple(P[v]) for f, _, _, _ in own for v in f], [(3 * i, 3 * i + 1, 3 * i + 2) for i in range(len(own))]), own)

        def extend_uv(tri, uv, p):
            a, b, c = (P[v] for v in tri)
            e1, e2, d = b - a, c - a, np.asarray(p) - a
            d11, d12, d22 = e1 @ e1, e1 @ e2, e2 @ e2
            den = d11 * d22 - d12 * d12
            if abs(den) < 1e-18:
                return uv[0]
            s1 = ((d @ e1) * d22 - (d @ e2) * d12) / den
            s2 = ((d @ e2) * d11 - (d @ e1) * d12) / den
            return (uv[0][0] + s1 * (uv[1][0] - uv[0][0]) + s2 * (uv[2][0] - uv[0][0]), uv[0][1] + s1 * (uv[1][1] - uv[0][1]) + s2 * (uv[2][1] - uv[0][1]))
        for fi, f in enumerate(faces):
            if not alive[fi] or not cut_flags[fgrp[fi]]:
                continue
            tree, own = trees[fgrp[fi]]
            c = tuple((P[f[0]] + P[f[1]] + P[f[2]]) / 3.0)
            _, _, k, d0 = tree.find_nearest(c)
            if k is None:
                continue
            fn = Vector(np.sum(np.array(fnrm[fi]), axis=0)).normalized()
            gn, _ = sq.normal(P, f)
            # facing the same way (corner normals, and the winding: some Halo surfaces carry inverted normals): a thin wall's outer face must
            # not take its inner side's texture (the pod walls)
            near = [(d, j) for _, n, j, d in tree.find_nearest_range(c, d0 * 1.5 + 0.05)
                    if own[j][3].dot(fn) > 0.3 and (gn is None or Vector(n).dot(Vector(gn)) > 0.3)]
            if near:
                k = min(near)[1]
            tri, uv, _, _ = own[k]
            fuv[fi] = [extend_uv(tri, uv, P[v]) for v in f]
            stats["reprojected"] += 1

    def wrap(d):
        return abs(d - round(d))
    for fi, f in enumerate(faces):
        if not alive[fi]:
            continue
        for j, v in enumerate(f):
            uv, nr = fuv[fi][j], fnrm[fi][j]
            best, bd = None, SNAP_UV
            for suv, sn in src_corners[(v, fgrp[fi])]:
                d = max(wrap(uv[0] - suv[0]), wrap(uv[1] - suv[1])) + 0.01 * (1.0 - sum(a * b for a, b in zip(nr, sn)))
                if d < bd and sum(a * b for a, b in zip(nr, sn)) > SNAP_DOT:
                    best, bd = (suv, sn), d
            if best is not None:
                du, dv = round(uv[0] - best[0][0]), round(uv[1] - best[0][1])   # keep the face's own tile
                fuv[fi][j], fnrm[fi][j] = (best[0][0] + du, best[0][1] + dv), best[1]
                stats["snapped"] += 1
            else:
                stats["unsnapped"] += 1
    for oi, ob in enumerate(objs):
        if part_of(ob) in SPEC["parts"]:
            write_back(ob, P, faces, fuv, fgrp, fnrm, alive, {g for g, (o2, _) in enumerate(groups) if o2 == oi})
            keys = cut_keys(ob)   # the Blender copy shows exactly what the OBJ will hold (merged UVs and normals)
            uvl = ob.data.uv_layers.active.data
            for li, (_, uv, n) in enumerate(keys):
                uvl[li].uv = uv
            ob.data.normals_split_custom_set([Vector(n).normalized() for _, _, n in keys])
    after ={part_of(o): counts(o) for o in objs}
    rows = [{"part": k, "source_tris": before[k][0], "source_verts": before[k][1], "cut_tris": after[k][0], "cut_verts": after[k][1],
             "cut": k in SPEC["parts"]} for k in sorted(before)]
    result = {"model": KEY, "lod": LOD, "spec": SPEC, "source_tris": sum(r["source_tris"] for r in rows),
              "source_verts": sum(r["source_verts"] for r in rows), "cut_tris": sum(r["cut_tris"] for r in rows),
              "cut_verts": sum(r["cut_verts"] for r in rows), "parts": rows, "stats": dict(stats),
              "nodes": sorted({n for ns in nodes for n in ns}), "open_edges_before": open_before, "open_edges_after": open_edges(objs)}
    # the game's vertex count: distinct (position, uv, normal) corners per part, as import_3d.weld makes them
    def deviation():
        """How far the source surface lies from the cut (wu): every source triangle's corners, mid edges and centre against the nearest live
        face of the same part; p99 / max and the worst spot. A lost pod, wing or gun shows as a max near its size."""
        from mathutils.bvhtree import BVHTree
        live = [fi for fi in range(len(faces)) if alive[fi]]
        by_obj = collections.defaultdict(list)
        for fi in live:
            by_obj[groups[fgrp[fi]][0]].append(faces[fi])
        trees = {oi: BVHTree.FromPolygons([tuple(P[v]) for f in fs for v in f], [(3 * i, 3 * i + 1, 3 * i + 2) for i in range(len(fs))])
                 for oi, fs in by_obj.items()}
        ds = []
        for f, _, g, _ in src_tris:
            tree = trees.get(groups[g][0])
            if tree is None:
                continue
            a, b, c = (Vector(P[v]) for v in f)
            for p in (a, b, c, (a + b) / 2, (b + c) / 2, (a + c) / 2, (a + b + c) / 3):
                hit = tree.find_nearest(p)
                if hit[0] is not None:
                    ds.append((hit[3], tuple(round(x, 2) for x in p)))
        ds.sort()
        return {"p99": round(ds[int(len(ds) * 0.99)][0], 4), "max": round(ds[-1][0], 4), "worst_at": ds[-1][1]} if ds else {}
    result["deviation_wu"] = deviation()
    result["game_verts"] = sum(len(set(cut_keys(o))) for o in objs)
    result["source_game_verts"] = sum(len(set(corner_keys(o))) for o in src if part_of(o).split("_")[0] in geometry)
    if MODE == "export":
        cut_objs = [o for o in objs if part_of(o) in SPEC["parts"]]
        written = []
        for map_id in VEHICLE_MAPS[KEY]:
            f = cut_file(map_id, KEY, LOD)
            write_obj(f, cut_objs)
            written.append(str(f))
        result["written"] = written

    def render(views):
        """RENDER_DIR/<name>_<src|lod>_<view>[_wire].png: workbench, Halo axes (+X forward, +Z up), backface culling on a magenta world so a hole
        shows magenta; the _wire copies draw every triangle edge in black over flat grey."""
        RENDER_DIR.mkdir(parents=True, exist_ok=True)
        r = scene.render
        r.engine = 'BLENDER_WORKBENCH'
        r.resolution_x, r.resolution_y, r.resolution_percentage = 1000, 700, 100
        r.film_transparent = False
        r.image_settings.file_format = 'PNG'
        sh = scene.display.shading
        sh.light, sh.show_backface_culling, sh.show_specular_highlight = 'STUDIO', True, False
        scene.view_settings.view_transform, scene.view_settings.exposure = 'Standard', 1.6   # the Covenant textures are dark
        if scene.world is None:
            scene.world = bpy.data.worlds.new("dcveh_world")
        scene.world.color = (0.8, 0.0, 0.8)
        cam = bpy.data.objects.get("dcveh_cam")
        if cam is None:
            cam = bpy.data.objects.new("dcveh_cam", bpy.data.cameras.new("dcveh_cam"))
        if cam.name not in scene.collection.objects:
            scene.collection.objects.link(cam)
        scene.camera = cam
        sets = {"src": [o for o in src if part_of(o).split("_")[0] in geometry], LOD: objs}
        pts = [o.matrix_world @ Vector(c) for o in objs for c in o.bound_box]
        lo = Vector([min(p[i] for p in pts) for i in range(3)])
        hi = Vector([max(p[i] for p in pts) for i in range(3)])
        mid, size = (lo + hi) / 2, (hi - lo).length
        dirs = {"side": (0, -1, 0), "top": (0, 0, 1), "three_quarter": (1, -1.2, 0.8), "underside": (0, 0, -1), "plus_x": (1, 0, 0),
                "minus_x": (-1, 0, 0), "three_quarter_minus_x": (-1, 1.2, 0.6)}   # Halo +X is forward for most models; the dropship's head is at -X
        wires, out = [], []
        try:
            for label, show in sets.items():
                for w in wires:
                    bpy.data.objects.remove(w, do_unlink=True)
                wires.clear()
                for o in scene.objects:   # other models cut in this scene stay out of the picture
                    o.hide_render = o not in show
                for wire in (False, True):
                    if wire:
                        for o in show:
                            w = o.copy()
                            w.data = o.data
                            m = w.modifiers.new("wire", 'WIREFRAME')
                            m.thickness, m.use_replace, m.use_even_offset = size * 0.0012, True, False
                            w.color = (0, 0, 0, 1)
                            scene.collection.objects.link(w)
                            wires.append(w)
                            o.color = (0.75, 0.75, 0.75, 1)
                    sh.color_type = 'OBJECT' if wire else 'TEXTURE'
                    for view in views:
                        d = Vector(dirs[view]).normalized()
                        cam.location = mid + d * size * 2.0
                        if abs(d.z) > 0.99:   # straight down / up: nose (+X) to the right of the frame
                            cam.rotation_euler = (0.0, 0.0, 0.0) if d.z > 0 else (math.pi, 0.0, 0.0)
                        else:
                            cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
                        cam.data.type = 'ORTHO'
                        cam.data.ortho_scale = size * 0.95
                        cam.data.clip_end = size * 10
                        r.filepath = str(RENDER_DIR / f"{NAME}_{label}_{view}{'_wire' if wire else ''}.png")
                        bpy.ops.render.render(write_still=True, scene=scene.name)
                        out.append(r.filepath)
        finally:
            for w in wires:
                bpy.data.objects.remove(w, do_unlink=True)
        return out
    if MODE == "render":
        result["renders"] = render(globals().get("VIEWS", ("side", "top", "three_quarter", "underside", "plus_x", "minus_x", "three_quarter_minus_x")))
