#!/usr/bin/env python3
"""Make the supplied Halo 2 Cortana 3DS into a H1-Cortana-rigged .dcactor.

Superseded for the preferred Cortana by h2_cortana.py (the Halo 2 disc's own model, retargeted with its own skin weights).

The source 3DS has Physique data which the 3DS interchange format does not
carry as Halo-compatible skin weights.  This importer intentionally emits an
ordinary actor package whose donor is ``characters\\cortana\\cortana``.  The
custom-model builder therefore copies the H1 Cortana bind skeleton, markers,
animation graph and nearest bind-pose skin weights (custom_models.py).

    python tools/assets/import_h2_cortana.py
    python tools/assets/import_h2_cortana.py --output path/to/H2_Cortana.dcactor
"""
from __future__ import annotations

import argparse
import io
import json
import struct
import sys
import zipfile
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "import" / "3d" / "H2_Cortana"
DEFAULT_OUTPUT = SOURCE / "H2_Cortana.dcactor"
DEFAULT_OBJ = SOURCE / "H2_Cortana_H1_rig_space.obj"

CHUNK_OBJECT = 0x4000
CHUNK_TRIMESH = 0x4100
CHUNK_VERTICES = 0x4110
CHUNK_FACES = 0x4120
CHUNK_MATERIAL_GROUP = 0x4130
CHUNK_UVS = 0x4140
CHUNK_LOCAL = 0x4160


@dataclass
class Mesh:
    name: str
    vertices: np.ndarray | None = None
    uvs: np.ndarray | None = None
    faces: list[tuple[int, int, int]] = field(default_factory=list)
    materials: dict[str, list[int]] = field(default_factory=dict)
    local: np.ndarray | None = None


def chunks(data: bytes, start: int = 0, end: int | None = None):
    """Yield direct 3DS chunks; reject malformed lengths instead of guessing."""
    end = len(data) if end is None else end
    pos = start
    while pos < end:
        if pos + 6 > end:
            raise ValueError("truncated 3DS chunk header")
        kind, size = struct.unpack_from("<HI", data, pos)
        if size < 6 or pos + size > end:
            raise ValueError(f"invalid 3DS chunk {kind:#x} length {size}")
        yield kind, pos + 6, pos + size
        pos += size
    if pos != end:
        raise ValueError("3DS chunk alignment error")


def cstring(data: bytes, pos: int, end: int) -> tuple[str, int]:
    stop = data.find(b"\0", pos, end)
    if stop < 0:
        raise ValueError("unterminated 3DS name")
    return data[pos:stop].decode("latin-1", "replace"), stop + 1


def parse_mesh(data: bytes, name: str, start: int, end: int) -> Mesh | None:
    mesh = Mesh(name)
    for kind, body, finish in chunks(data, start, end):
        if kind == CHUNK_VERTICES:
            count, = struct.unpack_from("<H", data, body)
            need = body + 2 + count * 12
            if need > finish:
                raise ValueError(f"{name}: truncated vertex list")
            mesh.vertices = np.frombuffer(data, "<f4", count * 3, body + 2).reshape(count, 3).copy()
        elif kind == CHUNK_UVS:
            count, = struct.unpack_from("<H", data, body)
            need = body + 2 + count * 8
            if need > finish:
                raise ValueError(f"{name}: truncated UV list")
            mesh.uvs = np.frombuffer(data, "<f4", count * 2, body + 2).reshape(count, 2).copy()
        elif kind == CHUNK_FACES:
            count, = struct.unpack_from("<H", data, body)
            p = body + 2
            if p + count * 8 > finish:
                raise ValueError(f"{name}: truncated face list")
            mesh.faces = [tuple(int(x) for x in struct.unpack_from("<3H", data, p + 8 * i)) for i in range(count)]
            for subkind, subbody, subfinish in chunks(data, p + count * 8, finish):
                if subkind != CHUNK_MATERIAL_GROUP:
                    continue
                mat, q = cstring(data, subbody, subfinish)
                n, = struct.unpack_from("<H", data, q)
                q += 2
                if q + 2 * n > subfinish:
                    raise ValueError(f"{name}: truncated material faces")
                mesh.materials[mat] = list(struct.unpack_from(f"<{n}H", data, q))
        elif kind == CHUNK_LOCAL:
            if body + 48 > finish:
                raise ValueError(f"{name}: truncated local transform")
            mesh.local = np.frombuffer(data, "<f4", 12, body).reshape(4, 3).copy()
    # 3ds Max stores cameras, lights and helper lines as EDIT_OBJECT entries
    # too.  They have no TRI_VERTEXL/FACEL1 pair and are not actor geometry.
    if mesh.vertices is None or not mesh.faces:
        return None
    if any(max(face) >= len(mesh.vertices) for face in mesh.faces):
        raise ValueError(f"{name}: face refers to missing vertex")
    return mesh


def load_3ds(path: Path) -> list[Mesh]:
    data = path.read_bytes()
    result = []
    for kind, body, finish in chunks(data):
        if kind != 0x4D4D:
            continue
        for ekind, ebody, efinish in chunks(data, body, finish):
            if ekind != 0x3D3D:
                continue
            for okind, obody, ofinish in chunks(data, ebody, efinish):
                if okind != CHUNK_OBJECT:
                    continue
                name, p = cstring(data, obody, ofinish)
                for mkind, mbody, mfinish in chunks(data, p, ofinish):
                    if mkind == CHUNK_TRIMESH:
                        mesh = parse_mesh(data, name, mbody, mfinish)
                        if mesh is not None:
                            result.append(mesh)
    if not result:
        raise ValueError("no triangle meshes in 3DS")
    return result


def cortana_body(meshes: list[Mesh]) -> list[Mesh]:
    """The file also contains visible 3ds Max helper-bone meshes; exclude them."""
    out = [m for m in meshes if m.name.lower() == "cortana"]
    if len(out) != 1:
        raise ValueError(f"expected one Cortana body mesh, found {[m.name for m in out]}")
    return out


def h1_bind_space(pos: np.ndarray) -> np.ndarray:
    """3ds Max H2 Cortana space -> the retail H1 Cortana bind-pose space.

    The supplied mesh is X=side, Y=depth, Z=up.  Its local 3DS transform has
    already changed that to X=side, Y=down, Z=forward.  Values below match the
    retail donor bounds: x -0.01850..0.00734, y -0.04372..0.04375 and z
    0.00007..0.17705.  Matching that space is what makes nearest-bind-vertex
    skin transfer choose the intended H1 arm, leg and head nodes.
    """
    out = np.empty_like(pos)
    # The retail rig faces +X. A first version put the face toward -X (the knees and elbows then bent backwards, the legs like a bird's,
    # and the nearest-vertex skin transfer copied front weights onto the back): turned a half turn about Z around the same box centre.
    out[:, 0] = -0.00734 - pos[:, 2] * 0.002140
    out[:, 1] = pos[:, 0] * 0.002113
    out[:, 2] = (0.82235634 - pos[:, 1]) * 0.002470 + 0.00006867
    return out


def obj_text(meshes: list[Mesh]) -> str:
    """Mesh list -> OBJ, preserving source material assignments and UVs."""
    lines, base = ["# H2 Cortana mesh; converted from supplied H2 Cortana.3DS"], 1
    for mesh in meshes:
        pos = mesh.vertices
        if mesh.local is not None:  # 3DS local matrix is 3 axes plus origin, stored by rows.
            pos = pos @ mesh.local[:3] + mesh.local[3]
        pos = h1_bind_space(pos)
        lines.append(f"o {mesh.name}")
        lines.extend(f"v {x:.7g} {y:.7g} {z:.7g}" for x, y, z in pos)
        if mesh.uvs is not None:
            lines.extend(f"vt {u:.7g} {v:.7g}" for u, v in mesh.uvs)
        assigned = set()
        for material, indices in sorted(mesh.materials.items()):
            lines.append(f"usemtl {material or 'body'}")
            for i in indices:
                if i >= len(mesh.faces):
                    raise ValueError(f"{mesh.name}: material refers to missing face")
                assigned.add(i)
                face = mesh.faces[i]
                if mesh.uvs is None:
                    lines.append("f " + " ".join(str(base + v) for v in face))
                else:
                    lines.append("f " + " ".join(f"{base + v}/{base + v}" for v in face))
        rest = [i for i in range(len(mesh.faces)) if i not in assigned]
        if rest:
            lines.append("usemtl body")
            for i in rest:
                face = mesh.faces[i]
                if mesh.uvs is None:
                    lines.append("f " + " ".join(str(base + v) for v in face))
                else:
                    lines.append("f " + " ".join(f"{base + v}/{base + v}" for v in face))
        base += len(mesh.vertices)
    return "\n".join(lines) + "\n"


def package(meshes: list[Mesh], output: Path, texture: Path) -> dict:
    materials = sorted({m or "body" for mesh in meshes for m in mesh.materials} | {"body"})
    meta = {
        "format": 1,
        "name": "H2_Cortana",
        "origin": "Halo 2 Advanced Cortana by TheSlinger; rigging/texture work Ultimate_Dragon; conversion TheSlinger and Ultimate_Dragon (source Readme.txt)",
        "donor": "characters\\cortana\\cortana",
        "materials": {m: {"texture": "textures/Blue_Cortana.png", "kind": "additive", "two_sided": True} for m in materials},
    }
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("actor.json", json.dumps(meta, indent=1) + "\n")
        z.writestr("model.obj", obj_text(meshes))
        z.writestr("textures/Blue_Cortana.png", texture.read_bytes())
    return meta


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--source", type=Path, default=SOURCE / "H2 Cortana.3DS")
    ap.add_argument("--texture", type=Path, default=SOURCE / "Textures" / "Blue Cortana.png")
    ap.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    ap.add_argument("--obj", type=Path, help="write transformed H1-bind-space OBJ and stop")
    ap.add_argument("--report", action="store_true", help="read only; print source mesh statistics")
    ns = ap.parse_args(argv)
    meshes = cortana_body(load_3ds(ns.source))
    verts = np.concatenate([m.vertices for m in meshes])
    print(f"{ns.source}: {len(meshes)} Cortana body mesh(es), {len(verts)} vertices, {sum(len(m.faces) for m in meshes)} triangles")
    print("source bounds min", verts.min(0), "max", verts.max(0))
    for m in meshes:
        print(f"  {m.name}: {len(m.vertices)} vertices, {len(m.faces)} triangles, materials {sorted(m.materials) or ['body']}")
    if ns.obj:
        ns.obj.parent.mkdir(parents=True, exist_ok=True)
        ns.obj.write_text(obj_text(meshes), encoding="utf-8")
        print(f"wrote {ns.obj} (H1 Cortana bind space)")
    elif not ns.report:
        package(meshes, ns.output, ns.texture)
        print(f"wrote {ns.output} (H1 Cortana donor rig)")


if __name__ == "__main__":
    main()
