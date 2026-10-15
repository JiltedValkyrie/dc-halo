#!/usr/bin/env python3
"""Export every a10 model, weapon and the level geometry as OBJ for hand decimation by an artist.

  python tools/assets/export_3d.py [--map a10]

Output (git-ignored): export/3d/
  README.txt                       rules for the artist
  LIST.md, MANIFEST.csv            everything exported, biggest first (= decimate priority)
  <category>/<name>/<name>.obj     one folder per model, categories: weapons characters vehicles scenery devices powerups
                                   cinematics effects sky; first-person weapon models are <weapon>_fp
  textures/<name>_<tag>.png        base mip of every shader's base map, referenced by the .mtl files
  level/<bsp>/<bsp>.obj            the 9 BSPs, undecimated render geometry (one object per cluster x material chunk)
Models are the best LOD at rest pose, original coordinates. UVs are v-flipped (v = 1 - v) for DCC tools; import undoes it.
The artist's result goes to import/3d/ with the same relative paths (see import_3d.py); anything missing keeps the automatic conversion.
"""
import csv
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps as cbm  # noqa: E402
import convert_bsp as cb  # noqa: E402
import convert_models as cm  # noqa: E402
import halotags as ht  # noqa: E402
import import_3d as i3  # noqa: E402

README = """a10 3D export for hand decimation
=================================
Files here come from the user's own disc; do not share them. Send back the SAME folder layout (only the files you changed).

Rules
- Keep object names exactly: models  G<n>_P<n>   level  C<n>_M<n>   (Blender may add .001, that is fine).
  Do not merge, split or rename objects; one object = one render part with one shader/material.
- Textures are in textures/ (the .mtl files point to them; Blender loads them on OBJ import). Alpha = transparency/cutout.
- Keep UVs. Keep UV seams and material boundaries. Decimating in place (collapse/dissolve) is fine; re-topology is fine
  as long as the UV layout still matches the original texture.
- Level chunks: keep the OUTLINE (boundary edges) of every object, neighbouring chunks share those borders and cracks show otherwise.
- Skinned models (weapons fp, characters, vehicles, doors): keep the silhouette near joints; bone weights are copied from the nearest
  original vertex.
- Max 65535 vertices per object. Triangles only or quads (quads are split).
- Same axis/scale settings on export as you used to import (Blender default in/out is a lossless round trip).
- Models contain the best level of detail only; the engine's lowest LOD is kept as it is.
- Targets: see LIST.md (triangles per file). Dreamcast budget is tight: weapons fp ~600-800, characters ~800-1200, level section 15-25k.
"""


def mtl_name(path):
    return i3.clean(path.split("\\")[-1]) or "default"


_TEX = {}


def texture(m, idx):
    """Bitmap tag index -> 'textures/<name>_<idx>.png' (written once, base mip), or None if it cannot be decoded."""
    if idx is None or idx == 0xFFFFFFFF:
        return None
    if idx not in _TEX:
        rel = None
        try:
            tag = m.tags[idx]
            img = cbm.decode(m, tag.node["bitmap data"][0])
            if img is not None:
                rel = f"textures/{i3.clean(tag.path.split(chr(92))[-1])}_{idx}.png"
                (i3.EXPORT / "textures").mkdir(parents=True, exist_ok=True)
                img.save(i3.EXPORT / rel)
        except Exception as e:  # noqa: BLE001
            print(f"  texture {idx}: {e!r}")
        _TEX[idx] = rel
    return _TEX[idx]


def write_mtl(path, mats):
    """mats: {material name: texture rel path or None}; folders are two levels deep, textures sit in ../../textures."""
    out = []
    for n, tx in sorted(mats.items()):
        out.append(f"newmtl {n}\nKd 0.8 0.8 0.8\n" + (f"map_Kd ../../{tx}\n" if tx else "") + "\n")
    path.write_text("".join(out))


def export_model(m, tag, d, out):
    n = tag.node
    us, vs = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
    geoms, shaders = n["geometries"], n["shaders"]
    best = []
    for r in n["regions"]:
        for p in r["permutations"]:
            order = [g for g in (p["super high"], p["high"], p["medium"], p["low"], p["super low"]) if 0 <= g < len(geoms)]
            if order and order[0] not in best:
                best.append(order[0])
    name = d.split("/")[-1]
    folder = out / d
    folder.mkdir(parents=True, exist_ok=True)
    lines = [f"# tag {tag.index} {tag.path}", f"mtllib {name}.mtl"]
    mats, base, tris_total, verts_total = {}, 1, 0, 0
    for gi in sorted(best):
        for pi, p in enumerate(geoms[gi]["parts"]):
            if not p["vertex count"] or not p["triangle count"]:
                continue
            v, tris = cm.read_part(m, p)
            sh = p["shader index"]
            mt = mtl_name(shaders[sh]["shader"].path) if 0 <= sh < len(shaders) and shaders[sh]["shader"] else "default"
            mats[mt] = texture(m, cm.cb.base_map(shaders[sh]["shader"])[0] if 0 <= sh < len(shaders) else None)
            nrm = v["n"].astype(np.float32)
            nl = np.linalg.norm(nrm, axis=1, keepdims=True)
            nrm = nrm / np.where(nl > 0, nl, 1)
            uv = v["uv"].astype(np.float32) / 32767.0
            lines += [f"o G{gi}_P{pi}", f"usemtl {mt}"]
            lines += [f"v {x:.6f} {y:.6f} {z:.6f}" for x, y, z in v["p"]]
            lines += [f"vt {a * us:.6f} {1.0 - b * vs:.6f}" for a, b in uv]
            lines += [f"vn {x:.5f} {y:.5f} {z:.5f}" for x, y, z in nrm]
            ii = np.array(tris, np.int64).reshape(-1, 3) + base
            lines += [f"f {a}/{a}/{a} {b}/{b}/{b} {c}/{c}/{c}" for a, b, c in ii]
            base += len(v)
            tris_total += len(ii)
            verts_total += len(v)
    (folder / f"{name}.obj").write_text("\n".join(lines) + "\n")
    write_mtl(folder / f"{name}.mtl", mats)
    return tris_total, verts_total


def export_bsps(m, out, rows):
    scn = m.find("scnr")[0].node
    cb.RATIO = 1.0
    for entry in scn["structure bsps"]:
        dep = entry["structure bsp"]
        short = dep.path.split("\\")[-1]
        folder = out / "level" / short
        folder.mkdir(parents=True, exist_ok=True)
        lines, mats, state = [f"# sbsp {dep.path}", f"mtllib {short}.mtl"], {}, {"base": 1, "tris": 0, "verts": 0}

        def capture(ci, mi, mat, v, idx):
            mt = mtl_name(mat["shader_path"]) if mat["shader_path"] else "default"
            mats[mt] = texture(m, None if mat["base"] == 0xFFFFFFFF else mat["base"])
            lines.extend([f"o C{ci}_M{mi}", f"usemtl {mt}"])
            lines.extend(f"v {x:.5f} {y:.5f} {z:.5f}" for x, y, z in v[:, :3])
            lines.extend(f"vt {a:.6f} {1.0 - b:.6f}" for a, b in v[:, 3:5])
            lines.extend(f"f {a + state['base']}/{a + state['base']} {b + state['base']}/{b + state['base']} {c + state['base']}/{c + state['base']}"
                         for a, b, c in idx)
            state["base"] += len(v)
            state["tris"] += len(idx)
            state["verts"] += len(v)
        cb.CAPTURE = capture
        cb.convert(m, entry, m.by_id)
        (folder / f"{short}.obj").write_text("\n".join(lines) + "\n")
        write_mtl(folder / f"{short}.mtl", mats)
        rows.append(("level", short, dep.path, state["tris"], state["verts"], f"level/{short}/{short}.obj"))
        print(f"  level/{short}: {state['tris']} tris")
    cb.CAPTURE = None


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    out = i3.EXPORT
    out.mkdir(parents=True, exist_ok=True)
    m = ht.load_map(name)
    tags = m.find("mode")
    names = i3.model_names(tags)
    rows = []
    for t in tags:
        d = names[t.index]
        try:
            tris, verts = export_model(m, t, d, out)
        except Exception as e:  # noqa: BLE001
            print(f"  FAILED {t}: {e!r}")
            continue
        rows.append((d.split("/")[0], d.split("/")[-1], t.path, tris, verts, f"{d}/{d.split('/')[-1]}.obj"))
    print(f"{len(rows)} models")
    export_bsps(m, out, rows)

    rows.sort(key=lambda r: (r[0] != "level", r[0], -r[3]))
    with open(out / "MANIFEST.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["category", "name", "tag_path", "triangles", "vertices", "file", "note"])
        for r in rows:
            w.writerow([*r, "tiny: skip" if r[3] <= 10 else ""])
    md = ["# a10 export list", "", f"{len(rows)} files, {sum(r[3] for r in rows)} triangles. Biggest first within each folder.", ""]
    cat = None
    for r in rows:
        if r[0] != cat:
            cat = r[0]
            md += ["", f"## {cat}", "", "| name | tris | verts | file | tag |", "| --- | ---: | ---: | --- | --- |"]
        md.append(f"| {r[1]} | {r[3]} | {r[4]} | {r[5]} | {r[2]} |")
    (out / "LIST.md").write_text("\n".join(md) + "\n")
    (out / "README.txt").write_text(README)
    (i3.IMPORT).mkdir(parents=True, exist_ok=True)
    print(f"wrote {out} ({len(rows)} files); put the artist's files into {i3.IMPORT}")


if __name__ == "__main__":
    main(sys.argv[1:])
