r"""Hand cuts of the non-hero characters' Halo LOD slots (marines, crew, covenant): the port draws no super high (the user, 2026-10-22: "Never use
super high on Dreamcast. High with your performance adjustments will be the cap for Fidelity+ ... Balanced gets Medium with your adjustments. Try
to keep shoulder pads etc and defining features ... The super lows are too ugly"). Per character: Halo's high (OBJECT DETAIL Fidelity, Xtreme),
medium (Balanced) and low (Performance and the far mesh, in place of super low) geometries, each cut a little, every permutation (heads,
helmets, armour) on its own; convert_models takes them from import/3d (OVERRIDE by G<geometry>_P<part>). docs/PROP_REDUCTIONS.md
"Character cuts" lists every cut.

Two halves in one file, as blender_cut_chief.py:
  host:     python tools/assets/blender_cut_character.py marine_armored
            writes export/3d/characters/<name>/<name>_<slot>.obj (the slot's geometries, textured) and <name>_skin.json (every source vertex's
            skin per G<geometry>_P<part>, the slots' geometry lists, the maps whose models.pak carries the model).
  Blender:  CHARACTER = "marine_armored"; SLOT = "high"; MODE = "preview"   (or "export"; optional OVERRIDE_CUT {...})
            exec(open(r"<repo>/tools/assets/blender_cut_character.py", encoding="utf-8").read())
            Collections dcchar_<name>_<slot>_src and _cut (beside it along Y). "export": the cut slot's parts into
            import/3d/[<map>/]characters/<name>/<name>.obj for every map of the json, merged with the other slots already cut there.

The cut is blender_sealed_qem.sealed_cut per geometry (its parts welded, UV kept on its chart, no face flip, the hole loop), the skin kept: a
vertex blended between two bones never moves, any other collapses only into a vertex of its own bone, so the joints bend as Halo's. A geometry's
open edges (the seams to the other regions: neck, shoulders, waist) never move, so no crack opens between regions. Mirror twins collapse together.
"""
import json
import os
import re
import sys
from pathlib import Path

# the dc-halo checkout: DC_HALO_ROOT, else two folders up from this file (Blender --python sets __file__; an exec() over MCP passes it or sets DC_HALO_ROOT)
ROOT = Path(os.environ.get("DC_HALO_ROOT") or Path(globals().get("__file__") or os.sys.exit("set DC_HALO_ROOT to the dc-halo checkout")).resolve().parents[2])
SLOTS = ("low", "medium", "high")
HALO_SLOT = {"far": "super low"}   # the far mesh (> 10 wu) is cut from Halo's super low (the user: "Maximum 100-250", "they just look like crap")
# per character and slot: ratio = target share of the slot's triangles; maxerr = quadric stop (wu; a marine is 0.7 wu tall); uv_tol / area_tol /
# holes as blender_cut_chief.CUT. A tight maxerr keeps the silhouette (shoulder pads, helmet rims, backpack) and takes the flat runs.
BASE = {"ratio": 0.6, "maxerr": 0.012, "uv_tol": 0.02, "area_tol": 0.3,
        "holes": {"step": 0.03, "rays": 400, "clear": 0.01, "margin": 0.15, "radius": 0.006, "rounds": 8, "near": 0.005}}
CUTS = {
    # The Jackal (a30; her pick 2026-11-10): the game draws Halo's own super low as the near mesh; the XFAR is this "far" cut of that super low. The Jackal is not
    # symmetric (hunched, the shield arm), so no mirror twins; "keep": the two super low heads (geometry 4 armored_head, 23 base00) stay Halo's own, uncut (her rule:
    # "fix the head by using Super Low's"); the neck seam is an open edge, so it does not move on either side. low / medium / high: the BASE cut, not shipped.
    "jackal": {"dir": "characters/jackal", "passes": (), "low": dict(BASE, mirror=False), "medium": dict(BASE, mirror=False), "high": dict(BASE, mirror=False),
               "far": {"ratio": 0.45, "maxerr": 0.25, "uv_tol": 1.0, "area_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "passes": (), "mirror": False,
                       "keep": (4, 23), "holes": dict(BASE["holes"], radius=0.012, near=0.04)}},
    # a marine is 0.65 wu tall, T pose, arms along y: hands |y| > 0.27, boots z < 0.07
    # The Flood forms of d20 / c10 (#304 / #287, Lead GO 2026-11-13): the far tier is a sealed cut of Halo's super low, about a third of it, drawn past the Jackal's switch distance.
    # The Flood have no symmetric rig to protect: no mirror twins, blended vertices free, coarse error (the form is a mass of limbs seen at 4+ wu).
    "floodcombat_human": {"dir": "characters/floodcombat_human", "map": "d20", "passes": (), "low": dict(BASE, mirror=False), "medium": dict(BASE, mirror=False), "high": dict(BASE, mirror=False),
                          "far": {"ratio": 0.35, "maxerr": 0.25, "uv_tol": 1.0, "area_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "keep": (10,), "passes": (), "mirror": False,
                                  "holes": dict(BASE["holes"], radius=0.012, near=0.04)}},
    "floodcarrier": {"dir": "characters/floodcarrier", "map": "d20", "passes": (), "low": dict(BASE, mirror=False), "medium": dict(BASE, mirror=False), "high": dict(BASE, mirror=False),
                     "far": {"ratio": 0.2, "maxerr": 1.0, "uv_tol": 1.0, "area_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "passes": (), "mirror": False,
                             "holes": dict(BASE["holes"], radius=0.03, near=0.1)}},   # #376: 212 t / 265 v (45% of the near's vertices) for d40 c40 c20; d20's file is the first cut (356 / 312, ratio 0.35, maxerr 0.25, radius 0.012 / near 0.04) and is not redone
    # #376: the d20 / c10 file is this spec's 389 triangle cut; the elite's d40 / c40 / c20 file is the same 389 t file (a 235 t cut by OVERRIDE_CUT {ratio 0.15, maxerr 2.0, keep (), holes radius 0.06 / near 0.2} was refused by Gouache: hump a tent, legs fused)
    "floodcombat_elite": {"dir": "characters/floodcombat_elite", "map": "d20", "passes": (), "low": dict(BASE, mirror=False), "medium": dict(BASE, mirror=False), "high": dict(BASE, mirror=False),
                          "far": {"ratio": 0.35, "maxerr": 0.25, "uv_tol": 1.0, "area_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "keep": (13,), "passes": (), "mirror": False,
                                  "holes": dict(BASE["holes"], radius=0.012, near=0.04)}},
    # The Grunt (#376 / F-LOD-ALL-TIERS): Halo's own super low (344 t / 469 v) is the far on every map that carries it; a sealed cut of it
    "grunt": {"dir": "characters/grunt", "map": "a30", "passes": (), "low": dict(BASE, mirror=False), "medium": dict(BASE, mirror=False), "high": dict(BASE, mirror=False),
              "far": {"ratio": 0.6, "maxerr": 0.25, "uv_tol": 1.0, "area_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "keep": (), "passes": (), "mirror": False,
                      "holes": dict(BASE["holes"], radius=0.06, near=0.2)}},   # 344 t / 469 v (Halo's own far) -> 205 t / 347 v in the blob (28% / 41% of the near's 734 / 839); ratio 0.15 / maxerr 2.0 (141 t) lost the arms
    # The Sentinel (#376 / F-LOD-ALL-TIERS): Halo's own far slot is 62% / 62% of the Performance near; a sealed cut of it
    "sentinel": {"dir": "characters/sentinel", "map": "c40", "passes": (), "low": dict(BASE, mirror=False), "medium": dict(BASE, mirror=False), "high": dict(BASE, mirror=False),
                 "far": {"ratio": 0.6, "maxerr": 0.25, "uv_tol": 1.0, "area_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "keep": (), "passes": (), "mirror": False,
                         "holes": dict(BASE["holes"], radius=0.06, near=0.2)}},
    # The Hunter (#376 / F-LOD-ALL-TIERS): its far slot is the heavier one (2,011 t / 2,170 v in the blob against the near's 1,204 / 1,551); a sealed cut of the far: the tool floor is 1,184 t / 1,441 v (hole repair gives triangles back below it), so the far is no longer heavier than the near; 541 t is not reachable
    # The Elite Special (#376 / F-LOD-ALL-TIERS): Halo's far (the low slot, 595 t / 801 v in the blob) is 72% / 78% of the Performance near (826 / 1024)
    "elite_special": {"dir": "characters/elite_special", "map": "d40", "passes": (), "low": dict(BASE, mirror=False), "medium": dict(BASE, mirror=False), "high": dict(BASE, mirror=False),
                      "far": {"ratio": 0.6, "maxerr": 0.25, "uv_tol": 1.0, "area_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "keep": (), "passes": (), "mirror": False,
                              "holes": dict(BASE["holes"], radius=0.06, near=0.2)}},
    "hunter": {"dir": "characters/hunter", "map": "d40", "passes": (), "low": dict(BASE, mirror=False), "medium": dict(BASE, mirror=False), "high": dict(BASE, mirror=False),
               "far": {"ratio": 0.27, "maxerr": 0.5, "uv_tol": 1.0, "area_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "keep": (), "passes": (), "mirror": False,
                       "holes": dict(BASE["holes"], radius=0.03, near=0.1)}},
    # The Crewman (#376 / F-LOD-ALL-TIERS): one geometry in every slot (955 t / 786 v far = the near); a sealed cut of it for the far slot, the far is 298 t / 442 v in the blob (31% / 56%; the vertices stop there)
    "crewman": {"dir": "characters/crewman", "map": "a10", "passes": (), "low": dict(BASE, mirror=False), "medium": dict(BASE, mirror=False), "high": dict(BASE, mirror=False),
                "far": {"ratio": 0.3, "maxerr": 0.5, "uv_tol": 1.0, "area_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "keep": (), "passes": (), "mirror": False,
                        "holes": dict(BASE["holes"], radius=0.03, near=0.1)}},
    # The Pilot (#376 / F-LOD-ALL-TIERS): its far slot is the heavier one (2,043 t against the near's 1,223); a sealed cut of it: 610 t by the tool, 643 t / 680 v in the blob (53% / 56% of the near's 1,223 / 1,208)
    "pilot": {"dir": "characters/pilot", "map": "a10", "passes": (), "low": dict(BASE, mirror=False), "medium": dict(BASE, mirror=False), "high": dict(BASE, mirror=False),
              "far": {"ratio": 0.3, "maxerr": 0.5, "uv_tol": 1.0, "area_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "keep": (), "passes": (), "mirror": False,
                      "holes": dict(BASE["holes"], radius=0.03, near=0.1)}},
    # The Captain in game (#376 / F-LOD-ALL-TIERS): host export only (the SUPER XFAR box reads its far slot), no cut spec yet; its far slot is the heavier one (1,319 t against 1,205)
    "captain_ingame": {"dir": "characters/captain_ingame", "map": "a50", "passes": (), "low": dict(BASE, mirror=False), "medium": dict(BASE, mirror=False), "high": dict(BASE, mirror=False),
                       "far": {"ratio": 0.3, "maxerr": 0.5, "uv_tol": 1.0, "area_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "keep": (), "passes": (), "mirror": False,
                               "holes": dict(BASE["holes"], radius=0.03, near=0.1)}},
    # The Monitor (#376 / F-LOD-ALL-TIERS): host export only (the SUPER XFAR body reads its far slot, one geometry in every slot: 1,126 t)
    "monitor": {"dir": "characters/monitor", "map": "c10", "passes": (), "low": dict(BASE, mirror=False), "medium": dict(BASE, mirror=False), "high": dict(BASE, mirror=False),
                "far": {"ratio": 0.3, "maxerr": 0.5, "uv_tol": 1.0, "area_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "keep": (), "passes": (), "mirror": False,
                        "holes": dict(BASE["holes"], radius=0.03, near=0.1)}},
    "marine_armored": {"dir": "characters/marine_armored", "passes": (
        {"name": "hands", "box": ((-1, 0.27, 0.3), (1, 1, 0.7)), "fuse": True, "ratio": 0.35, "maxerr": 0.02, "uv_tol": 0.1, "area_tol": 0.6},
        {"name": "boots", "box": ((-1, 0, -0.05), (1, 1, 0.07)), "ratio": 0.5, "maxerr": 0.015, "uv_tol": 0.05, "area_tol": 0.5}),
        "low": dict(BASE), "medium": dict(BASE), "high": dict(BASE),
        # far: no region passes, blended vertices free (skin of the heavier bone), coarse error; open seams and own-bone collapses stay
        # (holes "near" 0.04: an outline moving under 4 cm is under a pixel at 10 wu; the seams and bones floor it at 256 tris as drawn, from 352)
        "far": {"ratio": 0.3, "maxerr": 0.25, "uv_tol": 1.0, "collapse_area_tol": 1.0, "piece_floor": 0.0, "blend_free": True, "passes": (),
                "holes": dict(BASE["holes"], radius=0.012, near=0.04)}},
}
BLEND = 0.99   # a vertex whose weight is below this, between two different nodes, is blended: it never moves


def clamp_uv_to_source(fuv0, fpart0, fuv, fpart):
    """The cut's face-corner UVs ([[uv, uv, uv] per face], fpart = each face's part) clamped to the min / max of the SOURCE corners of the same part (fuv0 / fpart0). A quadric collapse may
    place a UV a little off its chart; import_3d.fit_uv refuses a part that leaves the range the model stores. -> the new list; the inputs stay as they are."""
    import numpy as np
    bounds = {}
    for fi, corners in enumerate(fuv0):
        arr = np.asarray(corners, np.float64)
        lo_hi = bounds.setdefault(fpart0[fi], [arr.min(axis=0), arr.max(axis=0)])
        lo_hi[0], lo_hi[1] = np.minimum(lo_hi[0], arr.min(axis=0)), np.maximum(lo_hi[1], arr.max(axis=0))
    return [[tuple(float(x) for x in np.clip(np.asarray(c, np.float64), bounds[fpart[i]][0], bounds[fpart[i]][1])) for c in corners] for i, corners in enumerate(fuv)]


def slot_geometries(node, slots=SLOTS):
    """{slot: sorted geometry indices of every permutation's slot} (Halo's fallback to a lower slot when the slot is empty)"""
    names = ("super low", "low", "medium", "high", "super high")
    out = {}
    for s in slots:
        k = names.index(HALO_SLOT.get(s, s))
        gs = set()
        for r in node["regions"]:
            for p in r["permutations"]:
                for j in range(k, -1, -1):
                    if 0 <= p[names[j]] < len(node["geometries"]):
                        gs.add(p[names[j]])
                        break
        out[s] = sorted(gs)
    return out


def host(name, slots=SLOTS):
    """slots other than SLOTS (the far) write their own <name>_skin_<slot>.json: the existing export stays as it is"""
    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    import halotags as ht
    import import_3d as i3
    import convert_models as cm
    import export_3d as e3
    key = CUTS[name]["dir"]
    m = ht.load_map(CUTS[name].get("map") or ("a10" if name not in ("jackal", "hunter", "marine") else "a30"))
    tags = m.find("mode")
    names = i3.model_names(tags)
    tag = next(t for t in tags if names[t.index] == key)
    slots = slot_geometries(tag.node, slots)
    out = {"slots": slots, "parts": {}, "maps": [], "source_map": m.name if hasattr(m, "name") else None}
    root = i3.export_root("a10")
    texture = e3.texture

    def keep_png(m_, idx, out_):
        """a PNG already exported stays as it is (no overwrite)"""
        if idx is not None and idx != 0xFFFFFFFF:
            rel = f"textures/{e3.texture_name(m_, idx)}.png"
            if (out_ / rel).exists():
                return rel
        return texture(m_, idx, out_)
    e3.texture = keep_png
    path = root / key / (f"{name}_skin.json" if tuple(slots) == SLOTS else f"{name}_skin_{'_'.join(slots)}.json")
    for f in [path] + [root / key / f"{name}_{s}.{x}" for s in slots if s not in SLOTS for x in ("obj", "mtl")]:
        if f.exists() and tuple(slots) != SLOTS:
            sys.exit(f"{f} exists: overwriting counts as deleting, ask the user first")
    for s, gs in slots.items():
        e3.export_model(m, tag, key, root, geoms_only=gs, stem=f"{name}_{s}")
        for gi in gs:
            for pi, p in enumerate(tag.node["geometries"][gi]["parts"]):
                if p["vertex count"] and p["triangle count"]:
                    v, _ = cm.read_part(m, p)
                    out["parts"][f"G{gi}_P{pi}"] = [[round(float(x), 6), round(float(y), 6), round(float(z), 6), int(a), int(b), round(float(w) / 32767, 4)]
                                                 for (x, y, z), a, b, w in zip(v["p"], v["n0"], v["n1"], v["w"])]
    path_name = tag.path
    for models in sorted((ROOT / "assets_build").glob("*/models.json")):
        if any(r.get("name") == path_name for r in json.loads(models.read_text())):
            out["maps"].append(models.parent.name)
    path.write_text(json.dumps(out))
    print(f"wrote {path}: slots {', '.join(f'{s} {len(g)}' for s, g in slots.items())}; maps {', '.join(out['maps'])}")


try:
    import bpy
except ImportError:
    bpy = None

if bpy is None:
    if __name__ == "__main__":
        host(sys.argv[1] if len(sys.argv) > 1 else "marine_armored", tuple(sys.argv[2:]) or SLOTS)
else:
    import numpy as np
    from mathutils.kdtree import KDTree

    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    import importlib
    import blender_sealed_qem as sq
    importlib.reload(sq)   # Blender keeps modules between MCP runs

    NAME = globals().get("CHARACTER", "marine_armored")
    SLOT = globals().get("SLOT", "high")
    MODE = globals().get("MODE", "preview")
    KEY = CUTS[NAME]["dir"]
    SPEC = dict(CUTS[NAME][SLOT], **globals().get("OVERRIDE_CUT", {}))
    SPEC.setdefault("passes", CUTS[NAME].get("passes", ()))
    FOLDER = ROOT / "export" / "3d" / KEY
    SRC = FOLDER / f"{NAME}_{SLOT}.obj"
    SKIN = json.loads((FOLDER / (f"{NAME}_skin.json" if SLOT in SLOTS else f"{NAME}_skin_{SLOT}.json")).read_text())
    scene = bpy.context.scene
    ROW = {"low": 0, "medium": 1, "high": 2, "far": -1}[SLOT]

    def drop(cname):
        old = bpy.data.collections.get(cname)
        if old:
            for ob in list(old.objects):
                me = ob.data
                bpy.data.objects.remove(ob, do_unlink=True)
                if me and me.users == 0:
                    bpy.data.meshes.remove(me)
            bpy.data.collections.remove(old)

    cs, cc = f"dcchar_{NAME}_{SLOT}_src", f"dcchar_{NAME}_{SLOT}_cut"
    drop(cc)
    drop(cs)
    src = bpy.data.collections.new(cs)
    cut = bpy.data.collections.new(cc)
    scene.collection.children.link(src)
    scene.collection.children.link(cut)
    before = set(bpy.data.objects)
    bpy.ops.object.select_all(action='DESELECT')
    bpy.ops.wm.obj_import(filepath=str(SRC), forward_axis='NEGATIVE_Z', up_axis='Y', use_split_objects=True)
    new = sorted((o for o in bpy.data.objects if o not in before and o.type == 'MESH'), key=lambda o: o.name)
    WIDTH = 0.8
    by_geom = {}
    for o in new:
        for c in list(o.users_collection):
            c.objects.unlink(o)
        src.objects.link(o)
        o.rotation_euler = (0.0, 0.0, 0.0)   # the OBJ holds Halo's axes (z up, x forward): world = model space
        o.location = (0.0, 0.0, -1.0 * ROW)
        cp = o.copy()
        cp.data = o.data.copy()
        cp.name = o.name.split(".")[0]
        cut.objects.link(cp)
        cp.location = (0.0, WIDTH, -1.0 * ROW)
        gi = int(re.match(r"G(\d+)_", cp.name).group(1))
        by_geom.setdefault(gi, {})[cp.name] = cp

    report = []
    for gi, cuts in sorted(by_geom.items()):
        order = sorted(cuts)
        objs = [cuts[k] for k in order]
        P, faces0, fuv0, fpart, fnrm0 = sq.build(objs, 1e-5)
        rows = [r for k, part in SKIN["parts"].items() if k.startswith(f"G{gi}_") for r in part]
        kd = KDTree(len(rows))
        for i, r in enumerate(rows):
            kd.insert(r[:3], i)
        kd.balance()
        vgroup, blended, far = np.zeros(len(P), np.int64), set(), 0.0
        for v in range(len(P)):
            _, i, d = kd.find(P[v])
            far = max(far, d)
            n0, n1, w = rows[i][3], rows[i][4], rows[i][5]
            if SPEC.get("blend_free"):
                vgroup[v] = n0 if w >= 0.5 else n1
            elif n0 != n1 and w < BLEND:
                blended.add(v)
                vgroup[v] = -1 - v
            else:
                vgroup[v] = n0
        twin = KDTree(len(P))
        for v in range(len(P)):
            twin.insert(P[v], v)
        twin.balance()
        mirror = np.full(len(P), -1, np.int64)
        for v in range(len(P)):
            _, k, d = twin.find((P[v][0], -P[v][1], P[v][2]))
            if d < 1e-4 and (vgroup[k] >= 0) == (vgroup[v] >= 0):
                mirror[v] = k
        cutp = [True] * len(order)
        fpart0 = fpart
        # region passes first (the user, 2026-10-22: "boots don't need to be so round", "hands can be mitts and a thumb / maybe index finger"):
        # a pass cuts only the vertices inside its box (|y| when absy: both sides, Halo's y is the left), the rest fixed; "fuse": the box's
        # vertices are one skin group (the finger bones may merge into a mitt; import_3d still takes each kept vertex's skin from its nearest
        # source vertex). Then the whole geometry with SPEC's own limits.
        cur = (faces0, fuv0, fpart, fnrm0)
        for ps in list(SPEC.get("passes", ())) + [None]:
            f0, u0, p0, n0 = cur
            spec, fixed, vg = (dict(SPEC, ratio=1.0) if gi in SPEC.get("keep", ()) else SPEC), set(blended), vgroup   # "keep": the geometry stays Halo's own
            if ps is not None:
                lo, hi = ps["box"]
                inside = {v for f in f0 for v in f
                          if all(lo[i] <= (abs(P[v][i]) if (i == 1 and ps.get("absy", True)) else P[v][i]) <= hi[i] for i in range(3))}
                if not inside:
                    continue
                spec = dict(SPEC, **{k: x for k, x in ps.items() if k not in ("box", "absy", "fuse", "name")})
                fixed = {v for f in f0 for v in f} - inside
                if ps.get("fuse"):
                    vg = vgroup.copy()
                    vg[list(inside)] = 10_000
                else:
                    fixed |= blended & inside
            faces, fuv, fnrm, alive, t_before, t_after, stats, loop = sq.sealed_cut(P, f0, u0, p0, n0, cutp, spec, fixed, vg,
                                                                                    mirror if SPEC.get("mirror", True) else None)
            keep_i = [i for i in range(len(f0)) if alive[i]]
            cur = ([faces[i] for i in keep_i], [fuv[i] for i in keep_i], [p0[i] for i in keep_i], [fnrm[i] for i in keep_i])
        faces, fuv, fpart_cut, fnrm = cur
        # a UV stays inside its source part's own range: a collapse may place a corner a little off its chart (the carrier's far cut: -0.023..1.002), and import_3d.fit_uv
        # refuses a part that leaves the range the model stores (base map scale, -1..1) instead of clipping it (clamp_uv_to_source, pinned by tests/test_flood_far.py)
        fuv = clamp_uv_to_source(fuv0, fpart0, fuv, fpart_cut)
        alive = [True] * len(faces)
        fpart = fpart_cut
        sq.write_back(objs, P, faces, fuv, fpart, fnrm, alive, list(range(len(order))))
        report.append({"geometry": gi, "tris": (len(faces0), sum(alive)),
                       "game_verts": (sq.game_vertices(faces0, fuv0, fpart0, fnrm0, [True] * len(faces0)), sq.game_vertices(faces, fuv, fpart, fnrm, alive)),
                       "skin_match_wu": round(far, 6), "blended": len(blended), "no_twin": int((mirror < 0).sum())})
        if MODE == "export":
            globals().setdefault("_dcchar_export", {})[gi] = (P, faces, fuv, fpart, fnrm, alive, order, objs)

    result = {"character": NAME, "slot": SLOT, "mode": MODE, "spec": {k: v for k, v in SPEC.items() if k != "holes"},
              "tris": (sum(r["tris"][0] for r in report), sum(r["tris"][1] for r in report)),
              "game_verts": (sum(r["game_verts"][0] for r in report), sum(r["game_verts"][1] for r in report)), "geometries": report}

    if MODE == "export":
        # one file per map holds every slot's cut parts: the other slots' G objects already there stay (a slot's own are replaced)
        mtl = [("map_Kd " + str((SRC.parent / line[7:].strip()).resolve())) if line.startswith("map_Kd ") else line
               for line in SRC.with_suffix(".mtl").read_text(encoding="utf-8").splitlines()]
        mine = set(by_geom)
        written = []
        # the per-geometry parts go to a scratch dir off the repo (user hard rule 2026-10-22: no delete on D:); an existing import file is
        # overwritten only when this session wrote it or ALLOW_OVERWRITE names it (overwriting counts as deleting: ask the user first)
        import tempfile
        TMP = Path(os.environ.get("DCCHAR_TMP", tempfile.gettempdir())) / "dcchar_cut"
        TMP.mkdir(parents=True, exist_ok=True)
        ours = bpy.app.driver_namespace.setdefault("_dcchar_created", set())   # survives between MCP runs, not a Blender restart
        allow = {str(Path(p).resolve()) for p in globals().get("ALLOW_OVERWRITE", ())}
        for gi, (P, faces, fuv, fpart, fnrm, alive, order, objs) in sorted(globals()["_dcchar_export"].items()):
            part = TMP / f"_{NAME}_{gi}.obj"
            sq.write_obj(part, f"{KEY} {SLOT} cut G{gi} (tools/assets/blender_cut_character.py)", f"{NAME}.mtl", P, faces, fuv, fpart, fnrm, alive,
                         [(i, k, objs[i].data.materials[0].name.split(".")[0] if objs[i].data.materials else "default") for i, k in enumerate(order)])
        globals().pop("_dcchar_export")

        def objects_of(text):
            """OBJ text -> [(object name, [lines])] with the v / vt / vn indices made relative (re-based on merge)"""
            out, cur, vb, tb, nb = [], None, 0, 0, 0
            counts = {"v": 0, "vt": 0, "vn": 0}
            for line in text.splitlines():
                if line.startswith("o "):
                    cur = (line[2:].strip(), [], dict(counts))
                    out.append(cur)
                elif cur is not None and line.split(" ", 1)[0] in ("v", "vt", "vn", "f", "usemtl"):
                    head = line.split(" ", 1)[0]
                    if head in counts:
                        counts[head] += 1
                    cur[1].append(line)
            return out

        def merge(dst, add_files):
            keep = []
            if dst.exists():
                keep = [o for o in objects_of(dst.read_text(encoding="utf-8")) if int(re.match(r"G(\d+)_", o[0]).group(1)) not in mine]
            for f in add_files:
                keep += objects_of(f.read_text(encoding="utf-8"))
            lines = [f"# {KEY} character cuts (tools/assets/blender_cut_character.py)", f"mtllib {NAME}.mtl"]
            base = {"v": 0, "vt": 0, "vn": 0}
            for oname, body, start in keep:
                lines.append(f"o {oname}")
                local = {"v": 0, "vt": 0, "vn": 0}
                for line in body:
                    head = line.split(" ", 1)[0]
                    if head == "f":
                        corners = []
                        for c in line.split()[1:]:
                            idx = c.split("/")
                            fixed = []
                            for j, kind in enumerate(("v", "vt", "vn")):
                                if j < len(idx) and idx[j]:
                                    fixed.append(str(int(idx[j]) - start[kind] + base[kind]))
                                else:
                                    fixed.append("")
                            corners.append("/".join(fixed).rstrip("/"))
                        lines.append("f " + " ".join(corners))
                    else:
                        if head in local:
                            local[head] += 1
                        lines.append(line)
                for kind in base:
                    base[kind] += local[kind]
            dst.write_text("\n".join(lines) + "\n", encoding="utf-8")

        def mtl_blocks(lines):
            out, cur = {}, None
            for line in lines:
                if line.startswith("newmtl "):
                    cur = line.split(None, 1)[1].strip()
                    out[cur] = []
                if cur is not None:
                    out[cur].append(line)
            return out

        def write_mtl(path):
            """the other slots' materials stay (each slot's OBJ names only its own)"""
            blocks = mtl_blocks(path.read_text(encoding="utf-8").splitlines()) if path.exists() else {}
            blocks.update(mtl_blocks(mtl))
            path.write_text("\n".join(line for b in blocks.values() for line in b) + "\n", encoding="utf-8")

        parts = [TMP / f"_{NAME}_{gi}.obj" for gi in sorted(mine)]
        dsts = [ROOT / "import" / "3d" / ("" if map_id == "a10" else map_id) / KEY / f"{NAME}.obj" for map_id in SKIN["maps"]]
        blocked = [str(f) for d in dsts for f in (d, d.with_name(f"{NAME}.mtl"))
                   if f.exists() and str(f.resolve()) not in ours | allow]
        if blocked:
            result["blocked"] = blocked   # nothing written: ask, then pass ALLOW_OVERWRITE
        else:
            for dst in dsts:
                dst.parent.mkdir(parents=True, exist_ok=True)
                for f in (dst, dst.with_name(f"{NAME}.mtl")):
                    ours.add(str(f.resolve()))
                write_mtl(dst.with_name(f"{NAME}.mtl"))
                merge(dst, parts)
                written.append(str(dst))
        for f in parts:
            f.unlink()   # own scratch under TMP, never the repo
        result["written"] = written
