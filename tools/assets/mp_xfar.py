#!/usr/bin/env python3
"""MULTIPLAYER far players (F15.f, 2026-11-03): the XFAR Spartan, the hand cut figure, as a models_x.pak row of the cyborg.

  python tools/assets/mp_xfar.py --map bloodgulch      (mp_models.py runs it after convert_models.py, the MP maps' "models" step)

Input: tools/assets/mp_xfar/cyborg_xfar.obj (model space of the cyborg mode tag; object G0_P2 the armour, 9 rigid segments, 84 triangles,
64 positions; object G0_P3 the visor, a 2 triangle quad just in front of the head's face),
cyborg_xfar.skin.json (import_3d sidecar form {"G0_P2": [[x, y, z, node0, node1, weight of node 0], ...]}: one row per position, weight 1, the cyborg's own
node indices) and cyborg_xfar.pad.json ({"G0_P2": [[x, y, z, pad], ...]}: the DCMD vertex pad byte, from the nearest masked lod1 vertex of the same bone family).

Output: a whole DCMD of the cyborg (version 2) built from its baked models.pak blob: its nodes, region, markers and shaders byte for byte (so the level poses it
with the cyborg's own skin matrices and tints it with the armour shader's change colour copies, SHADER_CC_MAP), one geometry of one part per OBJ object (each takes the
shader and flags of the cyborg part it names: G0_P2 the armour, G0_P3 the visor) as both lod0 and lod1, the detail table with every layer off (a far
figure draws no detail layer), the reflection table byte for byte (the visor's plain reflection pass; its mask is the pad byte), no tier table. The row is
added to (or replaces the cyborg's row in) the map's models_x.pak, base crc = the models.pak blob's (convert_models.write_tier_pak). The level reads it in a
match only (level.c sxfar_load_meshes) and draws it for a match player below MP_XFAR_PIXELS of projected diameter (src/mp_xfar.h); the campaign never reads it
(xfar_load_meshes skips characters).

DEPARTURE (Dreamcast vertex cost): OpenCE's render_model (models.c:1059-1064) picks the model's geometry slot by projected size against the model's own cutoffs and has nothing below its super low mesh; the port draws this 76 vertex figure below the pixel
line instead of the 507 vertex super low (SH-4 2.4-3.2 us a model vertex, docs/PERF_NOTES.md). Every check is a stop (SystemExit): no half-built row."""
import json
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

ROOT = Path(__file__).resolve().parent.parent.parent
DATA = Path(__file__).resolve().parent / "mp_xfar"
CYBORG = "characters\\cyborg\\cyborg"
PART_KEYS = ("G0_P2", "G0_P3")   # the armour, the visor: OBJ objects, in part order
VERTEX_BYTES = 24   # "<3f3bB2h2BH": position, normal, pad, uv, two nodes, weight
ENV_BYTES = 56   # convert_models.py env record, one per shader
TIER_PAK_MAGIC = b"DCMT"      # convert_models.TIER_PAK_MAGIC
HEAD = struct.Struct("<4s8H2I2f9I2I2I2I")   # convert_models.py header (96 B): magic, 8 counts, vertex / index counts, u / v scale, 9 offsets, detail, env, tier
POS_TOL = 1e-4


def read_tier_pak(data):
    """'DCMT' side pak -> [(tag, blob, base crc)] (convert_models.read_tier_pak without its numpy import)."""
    if not data:
        return []
    if len(data) < 8 or data[:4] != TIER_PAK_MAGIC:
        raise SystemExit("mp_xfar: models_x.pak is not a DCMT pak")
    count, = struct.unpack_from("<I", data, 4)
    rows = []
    for i in range(count):
        tag, off, size, crc = struct.unpack_from("<IIII", data, 8 + 16 * i)
        rows.append((tag, data[off:off + size], crc))
    return rows


def write_tier_pak(rows):
    """convert_models.write_tier_pak, the same bytes."""
    rows = sorted(rows, key=lambda r: r[0])
    head = (8 + 16 * len(rows) + 31) & ~31
    table, blobs = bytearray(TIER_PAK_MAGIC + struct.pack("<I", len(rows))), bytearray()
    for tag, blob, crc in rows:
        blobs += b"\0" * (-len(blobs) % 32)
        table += struct.pack("<IIII", tag, head + len(blobs), len(blob), crc)
        blobs += blob
    return bytes(table) + b"\0" * (head - len(table)) + bytes(blobs)


def models_pak_blob(pak, tag):
    """The DCMD of `tag` in a models.pak ('DCMP' | count | {tag, offset, size} rows)."""
    count, = struct.unpack_from("<I", pak, 4)
    for i in range(count):
        t, off, size = struct.unpack_from("<III", pak, 8 + 12 * i)
        if t == tag:
            return pak[off:off + size]
    raise SystemExit(f"mp_xfar: tag {tag} is not in models.pak")


def parse_obj(text):
    """-> positions [(x, y, z)], uvs [(u, v)], normals [(x, y, z)], {object name: triangles [((vi, ti, ni) x 3)]}."""
    v, vt, vn, objects = [], [], [], {}
    tris = objects.setdefault(PART_KEYS[0], [])
    for line in text.splitlines():
        t = line.split()
        if not t or t[0].startswith("#"):
            continue
        if t[0] == "o":
            tris = objects.setdefault(t[1], [])
        elif t[0] == "v":
            v.append(tuple(float(x) for x in t[1:4]))
        elif t[0] == "vt":
            vt.append(tuple(float(x) for x in t[1:3]))
        elif t[0] == "vn":
            vn.append(tuple(float(x) for x in t[1:4]))
        elif t[0] == "f":
            c = []
            for tok in t[1:]:
                f = (tok.split("/") + ["", ""])[:3]
                if not f[1] or not f[2]:
                    raise SystemExit(f"mp_xfar: face corner {tok} needs a uv and a normal")
                c.append((int(f[0]) - 1, int(f[1]) - 1, int(f[2]) - 1))
            for i in range(1, len(c) - 1):
                tris.append((c[0], c[i], c[i + 1]))
    return v, vt, vn, {k: f for k, f in objects.items() if f}


def row_at(rows, p, what):
    """The sidecar row at position p (POS_TOL); exactly one must match."""
    hits = [r for r in rows if all(abs(r[k] - p[k]) <= POS_TOL for k in range(3))]
    if not hits:
        raise SystemExit(f"mp_xfar: {what} has no row at {p}")
    if any(h[3:] != hits[0][3:] for h in hits):
        raise SystemExit(f"mp_xfar: {what} has two different rows at {p}")
    return hits[0]


def source_part(src, off, key):
    """(shader, flags) of the cyborg part `key` ('G<geometry>_P<part>')."""
    gi, pi = (int(x) for x in key[1:].split("_P"))
    fp, pc = struct.unpack_from("<HH", src, off["geoms"] + 8 * gi)
    if pi >= pc:
        raise SystemExit(f"mp_xfar: {key} is not a part of the cyborg (geometry {gi} has {pc} parts)")
    return struct.unpack_from("<hH", src, off["parts"] + 40 * (fp + pi))


def part_mesh(v, vt, vn, tris, skin_rows, pad_rows, nodes, us, vs):
    """One part: (vertex bytes, local indices, vertex count, centre). One vertex per (position, uv);
    a box's flat face normals are averaged into the vertex (a 24 px figure has no hard edge to keep)."""
    normal = {}
    for tri in tris:
        for vi, ti, ni in tri:
            a = normal.setdefault((vi, ti), [0.0, 0.0, 0.0])
            for k in range(3):
                a[k] += vn[ni][k]
    corners, verts, index = {}, bytearray(), []
    for tri in tris:
        for vi, ti, _ in tri:
            key = (vi, ti)
            if key not in corners:
                p = v[vi]
                s = row_at(skin_rows, p, "skin.json")
                n0, n1, w0 = int(s[3]), int(s[4]), float(s[5])
                if n0 >= nodes or n1 >= nodes or not 0.0 <= w0 <= 1.0:
                    raise SystemExit(f"mp_xfar: skin row {s} is out of range ({nodes} nodes)")
                pb = int(row_at(pad_rows, p, "pad.json")[3])
                if not 0 <= pb <= 255:
                    raise SystemExit(f"mp_xfar: pad {pb} at {p}")
                nx, ny, nz = normal[key]
                ln = (nx * nx + ny * ny + nz * nz) ** 0.5 or 1.0
                u, w = vt[ti]
                us16 = max(-32768, min(32767, round(u / us * 32767)))
                vs16 = max(-32768, min(32767, round((1.0 - w) / vs * 32767)))   # export_3d: v flipped for the DCC tools, import undoes it
                verts += struct.pack("<3f3bB2h2BH", *p, *(max(-127, min(127, round(c / ln * 127))) for c in (nx, ny, nz)), pb, us16, vs16, n0, n1,
                                     round(w0 * 32767))
                corners[key] = len(corners)
            index.append(corners[key])
    nv = len(corners)
    centre = tuple(sum(v[k[0]][a] for k in corners) / nv for a in range(3))
    return verts, index, nv, centre


def build_blob(src, obj_text, skin, pad):
    """The XFAR DCMD from the cyborg's models.pak blob `src` and the hand cut. -> (blob, report)."""
    if len(src) < 96 or src[:4] != b"DCMD":
        raise SystemExit("mp_xfar: the source is not a DCMD")
    h = HEAD.unpack_from(src, 0)
    nodes, markers, regions, perms, shaders, geoms, parts, version = h[1:9]
    us, vs = h[11], h[12]
    off = dict(zip(("nodes", "regions", "perms", "markers", "shaders", "geoms", "parts", "vertices", "indices"), h[13:22]))
    detail_off, detail_count = h[22], h[23]
    env_off, env_count = h[24], h[25]
    if version != 2:
        raise SystemExit(f"mp_xfar: source DCMD version {version} (only 2: no texanim section)")
    if regions != 1 or perms != 1:
        raise SystemExit(f"mp_xfar: the cyborg has {regions} regions / {perms} permutations (one of each expected)")
    v, vt, vn, objects = parse_obj(obj_text)
    if sorted(objects) != sorted(PART_KEYS):
        raise SystemExit(f"mp_xfar: the OBJ objects are {sorted(objects)}, {list(PART_KEYS)} expected")
    verts, index, part_recs = bytearray(), [], []
    for key in PART_KEYS:
        shader, flags = source_part(src, off, key)
        part_verts, part_index, nv, centre = part_mesh(v, vt, vn, objects[key], skin[key], pad[key], nodes, us, vs)
        first_vertex = len(verts) // VERTEX_BYTES
        part_recs.append(struct.pack("<hHIIII3f8x", shader, flags & 0x7fff, first_vertex, nv, len(index), len(part_index), *centre))   # bit 15 PART_CINEMATIC_ONLY cleared
        verts += part_verts
        index += part_index
    nv, ni_ = len(verts) // VERTEX_BYTES, len(index)
    if nv > 65535 or not nv:
        raise SystemExit(f"mp_xfar: {nv} vertices")
    perm = bytearray(src[off["perms"]:off["perms"] + 48])
    struct.pack_into("<hh", perm, 32, 0, 0)   # lod0 = lod1 = the one geometry
    detail = bytearray(src[detail_off:detail_off + 20 * detail_count]) if detail_off else bytearray()
    for k in range(detail_count):
        struct.pack_into("<H", detail, 20 * k + 18, struct.unpack_from("<H", detail, 20 * k + 18)[0] & ~1)   # bit 0 eligible: off, no detail layer far away
    env = src[env_off:env_off + ENV_BYTES * env_count] if env_off else b""
    sec = {
        "nodes": src[off["nodes"]:off["nodes"] + 44 * nodes],
        "regions": src[off["regions"]:off["regions"] + 40],
        "perms": bytes(perm),
        "markers": src[off["markers"]:off["markers"] + 68 * markers],
        "shaders": src[off["shaders"]:off["shaders"] + 16 * shaders],
        "geoms": struct.pack("<HH4x", 0, len(part_recs)),
        "parts": b"".join(part_recs),
        "vertices": bytes(verts),
        "indices": struct.pack(f"<{ni_}H", *index),
        "detail": bytes(detail),
        "env": env,
    }
    order = ("nodes", "regions", "perms", "markers", "shaders", "geoms", "parts", "vertices", "indices", "detail", "env")
    pos, offs = 96, []
    for k in order:
        pos = (pos + 31) & ~31
        offs.append(pos)
        pos += len(sec[k])
    detail_at = offs[9] if detail_count else 0
    env_at, env_rows = (offs[10], env_count) if env else (0, 0)
    out = bytearray(HEAD.pack(b"DCMD", nodes, markers, 1, 1, shaders, 1, len(part_recs), 2, nv, ni_, us, vs, *offs[:9],
                              detail_at, detail_count, env_at, env_rows, 0, 0))
    for k, o in zip(order, offs):
        out += b"\0" * (o - len(out))
        out += sec[k]
    report = {"triangles": ni_ // 3, "positions": len(v), "vertices": nv, "bytes": len(out), "parts": len(part_recs), "nodes": nodes,
              "bones": sorted({int(r[3]) for k in PART_KEYS for r in skin[k]}),
              "pad_masked": sum(1 for k in PART_KEYS for r in pad[k] if int(r[3]) & 15)}
    return bytes(out), report


def add_rows(name, root=ROOT):
    """Build the XFAR row for map `name` into its models_x.pak; writes assets_build/<name>/mp_xfar.json. -> report."""
    out = Path(root) / "assets_build" / name
    stats = json.loads((out / "models.json").read_text(encoding="utf-8"))
    tags = [s["tag"] for s in stats if s.get("name") == CYBORG]
    if not tags:
        raise SystemExit(f"mp_xfar: {name}: no {CYBORG} in models.json")
    src = models_pak_blob((out / "models.pak").read_bytes(), tags[0])
    blob, report = build_blob(src, (DATA / "cyborg_xfar.obj").read_text(encoding="utf-8"),
                              json.loads((DATA / "cyborg_xfar.skin.json").read_text(encoding="utf-8")),
                              json.loads((DATA / "cyborg_xfar.pad.json").read_text(encoding="utf-8")))
    xp = out / "models_x.pak"
    rows = [r for r in read_tier_pak(xp.read_bytes() if xp.exists() else b"") if r[0] != tags[0]]
    rows.append((tags[0], blob, zlib.crc32(src)))
    xp.write_bytes(write_tier_pak(rows))
    report.update(map=name, tag=tags[0], models_x_rows=len(rows))
    (out / "mp_xfar.json").write_text(json.dumps(report, indent=1) + "\n", encoding="utf-8")
    print(f"mp_xfar: {name}: cyborg {tags[0]} XFAR {report['triangles']} triangles, {report['vertices']} vertices, {report['bytes']} B in models_x.pak")
    return report


def main(argv):
    if "--map" not in argv:
        raise SystemExit("usage: mp_xfar.py --map <multiplayer map>")
    add_rows(argv[argv.index("--map") + 1])


if __name__ == "__main__":
    main(sys.argv[1:])
