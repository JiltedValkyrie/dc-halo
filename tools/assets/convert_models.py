#!/usr/bin/env python3
"""Convert every a10 `mode` (model) tag into a compact skinned model 'DCMD' and pack them in models.pak.

  python tools/assets/convert_models.py [--map a10] [--obj] [--lod-only-low]

Output: assets_build/<map>/models.pak ('DCMP' | count | count x {tag u32, offset u32, size u32} | blobs, 32B aligned)
        assets_build/<map>/models.json (per-model stats)
LODs: each region permutation keeps two geometries, [0] best detail, [1] lowest detail (identical geometry shared).
Model blob (little endian):
  header 48B: 'DCMD', nodes u16, markers u16, regions u16, perms u16, shaders u16, geoms u16, parts u16, pad u16,
              vertex_count u32, index_count u32, uscale f32, vscale f32, 6 x u32 section offsets
              (nodes, regions, perms, markers, shaders, geoms, parts, vertices, indices -> stored after header; see SECTIONS)
  node   44B : parent s16, child s16, sibling s16, pad s16, translation 3f, rotation quat xyzw 4f, dist f32, pad 4
  region 40B : name[32], first_perm u16, perm_count u16, pad 4
  perm   48B : name[32], lod0 s16, lod1 s16, first_marker u16, marker_count u16, flags u32, pad 4
  marker 68B : name[32], node s16, pad 2, rotation 4f, translation 3f, pad 4
  shader 16B : shader_tag u32, permutation u16, kind u16 (0 opaque, 1 alpha blend, 3 alpha tested), base_bitmap_tag u32 (0xFFFFFFFF none), pad 4
  geom    8B : first_part u16, part_count u16, pad 4
  part   40B : shader s16, flags u16, first_vertex u32, vertex_count u32, first_index u32, index_count u32,
               centroid 3f, pad 8
  vertex 24B : x y z f32, nx ny nz s8, pad u8, u v s16 (value/32767 * uscale), node0 u8, node1 u8, weight0 u16 (/32767)
  index  u16 triangle list relative to part.first_vertex"""
import json
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bsp as cb  # noqa: E402  (base_map: shader -> base bitmap + blend kind)
import halotags as ht  # noqa: E402

VDT = np.dtype([("p", "<f4", 3), ("n", "<u4"), ("b", "<u4"), ("t", "<u4"), ("u", "<i2"), ("v", "<i2"),
                ("n0", "u1"), ("n1", "u1"), ("w", "<u2")])


def unpack_normal(packed):
    """Halo compressed vector: x 11 bits, y 11 bits, z 10 bits, all signed fixed point."""
    def sx(v, bits):
        v = v.astype(np.int32)
        m = 1 << (bits - 1)
        v = (v ^ m) - m
        return v / float(m - 1)
    x = sx(packed & 0x7FF, 11)
    y = sx((packed >> 11) & 0x7FF, 11)
    z = sx((packed >> 22) & 0x3FF, 10)
    return np.stack([x, y, z], -1)


def strip_to_list(idx):
    out = []
    for i in range(2, len(idx)):
        a, b, c = (idx[i - 2], idx[i - 1], idx[i]) if i % 2 == 0 else (idx[i - 1], idx[i - 2], idx[i])
        if a != b and b != c and a != c and 0xFFFF not in (a, b, c):
            out += [a, b, c]
    return out


def name32(s):
    return s.encode("latin-1")[:31].ljust(32, b"\0")


def convert(m, tag, only_low=False):
    n = tag.node
    uscale, vscale = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
    nodes = n["nodes"]
    geoms = n["geometries"]
    shaders = n["shaders"]

    # perm LOD pick: best / worst available geometry index
    regions, perms, markers, perm_lods = [], [], [], []
    need = set()
    for r in n["regions"]:
        first = len(perms)
        for p in r["permutations"]:
            order = [p["super high"], p["high"], p["medium"], p["low"], p["super low"]]
            order = [g for g in order if 0 <= g < len(geoms)]
            best = order[0] if order else -1
            low = order[-1] if order else -1
            if only_low:
                best = low
            first_marker = len(markers)
            for mk in p["markers"]:
                markers.append(mk)
            perms.append((p, best, low, first_marker, len(markers) - first_marker))
            need |= {g for g in (best, low) if g >= 0}
        regions.append((r["name"], first, len(perms) - first))

    geom_map, out_geoms, parts, V, I = {}, [], [], [], []
    vcount = icount = 0
    for gi in sorted(need):
        geom_map[gi] = len(out_geoms)
        first_part = len(parts)
        for p in geoms[gi]["parts"]:
            nv, tc = p["vertex count"], p["triangle count"]
            if not nv or not tc:
                continue
            vp = struct.unpack_from("<I", m.data, m.a2o(p["vertex offset"]) + 4)[0]
            raw = np.frombuffer(m.data, dtype=VDT, count=nv, offset=m.a2o(vp))
            strip = struct.unpack_from("<%dH" % (tc + 2), m.data, m.a2o(p["triangle offset"]))
            tris = strip_to_list(strip)
            if max(tris, default=0) >= nv:
                raise ValueError("triangle index out of range")
            v = np.zeros(nv, dtype=np.dtype([("p", "<f4", 3), ("n", "i1", 3), ("pad", "u1"), ("uv", "<i2", 2),
                                             ("n0", "u1"), ("n1", "u1"), ("w", "<u2")]))
            v["p"] = raw["p"]
            v["n"] = np.clip(np.rint(unpack_normal(raw["n"]) * 127), -127, 127).astype(np.int8)
            v["uv"] = np.stack([raw["u"], raw["v"]], -1)
            v["n0"] = raw["n0"] // 3  # Xbox stores node index * 3
            v["n1"] = np.where(raw["n1"] == 255, 255, raw["n1"] // 3)
            v["w"] = raw["w"]
            parts.append((p["shader index"], p["flags"], vcount, nv, icount, len(tris), p["centroid"]))
            V.append(v)
            I.append(np.array(tris, np.uint16))
            vcount += nv
            icount += len(tris)
        out_geoms.append((first_part, len(parts) - first_part))
    Va = np.concatenate(V) if V else np.zeros(0, np.dtype([("p", "<f4", 3), ("n", "i1", 3), ("pad", "u1"), ("uv", "<i2", 2), ("n0", "u1"), ("n1", "u1"), ("w", "<u2")]))
    Ia = np.concatenate(I) if I else np.zeros(0, np.uint16)
    if len(Va) and Va["n0"].max() >= max(1, len(nodes)):
        raise ValueError(f"node index {Va['n0'].max()} >= node count {len(nodes)}")

    sec = {}
    b = bytearray()
    for nd in nodes:
        b += struct.pack("<hhhh3f4ff4x", nd["parent node index"], nd["first child node index"], nd["next sibling node index"], 0,
                         *nd["default translation"], *nd["default rotation"], nd["node distance from parent"])
    sec["nodes"] = bytes(b)
    sec["regions"] = b"".join(name32(nm) + struct.pack("<HH4x", f, c) for nm, f, c in regions)
    b = bytearray()
    for p, best, low, fm, mc in perms:
        b += name32(p["name"]) + struct.pack("<hhHHI4x", geom_map.get(best, -1), geom_map.get(low, -1), fm, mc, p["flags"] if isinstance(p["flags"], int) else 0)
    sec["perms"] = bytes(b)
    sec["markers"] = b"".join(name32(mk["name"]) + struct.pack("<hxx4f3f4x", mk["node index"], *mk["rotation"], *mk["translation"]) for mk in markers)
    sec["shaders"] = b"".join(struct.pack("<IHHI4x", s["shader"].tag.index if s["shader"] else 0xFFFFFFFF, max(0, s["permutation"]), cb.base_map(s["shader"])[1],
                     0xFFFFFFFF if cb.base_map(s["shader"])[0] is None else cb.base_map(s["shader"])[0]) for s in shaders)
    sec["geoms"] = b"".join(struct.pack("<HH4x", f, c) for f, c in out_geoms)
    sec["parts"] = b"".join(struct.pack("<hHIIII3f8x", sh, fl if isinstance(fl, int) else 0, fv, nv_, fi, ni, *c) for sh, fl, fv, nv_, fi, ni, c in parts)
    sec["vertices"] = Va.tobytes()
    sec["indices"] = Ia.astype("<u2").tobytes()
    order = ["nodes", "regions", "perms", "markers", "shaders", "geoms", "parts", "vertices", "indices"]
    pos, offs = 96, []
    for k in order:
        pos = (pos + 31) & ~31
        offs.append(pos)
        pos += len(sec[k])
    hdr = b"DCMD" + struct.pack("<8H2I2f9I", len(nodes), len(markers), len(regions), len(perms), len(shaders), len(out_geoms), len(parts), 0,
                                len(Va), len(Ia), uscale, vscale, *offs)
    out = bytearray(hdr)
    for k, o in zip(order, offs):
        out += b"\0" * (o - len(out))
        out += sec[k]
    stats = dict(tag=tag.index, name=tag.path, nodes=len(nodes), regions=len(regions), perms=len(perms), markers=len(markers),
                 parts=len(parts), vertices=len(Va), triangles=len(Ia) // 3, bytes=len(out),
                 shaders=[s["shader"].path for s in shaders if s["shader"]])
    obj = None
    return bytes(out), stats, (Va, Ia, parts)


def write_obj(path, data):
    Va, Ia, parts = data
    lines, base = [], 1
    for sh, fl, fv, nv, fi, ni, c in parts:
        lines.append(f"o part{sh}")
        lines += [f"v {x:.4f} {y:.4f} {z:.4f}" for x, y, z in Va["p"][fv:fv + nv]]
        ii = Ia[fi:fi + ni].reshape(-1, 3).astype(np.int64)
        lines += [f"f {a + base} {b + base} {c_ + base}" for a, b, c_ in ii]
        base += nv
    Path(path).write_text("\n".join(lines))


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    out = ht.ROOT / "assets_build" / name
    out.mkdir(parents=True, exist_ok=True)
    m = ht.load_map(name)
    tags = m.find("mode")
    infos, blobs, rows = [], bytearray(), []
    for t in tags:
        try:
            blob, stats, data = convert(m, t, "--lod-only-low" in argv)
        except Exception as e:  # noqa: BLE001
            print(f"  FAILED {t}: {e!r}")
            infos.append({"tag": t.index, "name": t.path, "error": repr(e)})
            continue
        if "--obj" in argv:
            (out / "obj").mkdir(exist_ok=True)
            write_obj(out / "obj" / f"{t.index:04d}_{t.path.replace(chr(92), '_')[-40:]}.obj", data)
        while len(blobs) % 32:
            blobs.append(0)
        rows.append((t.index, len(blobs), len(blob)))
        blobs += blob
        infos.append(stats)
    hdr = (8 + 12 * len(rows) + 31) & ~31
    pak = bytearray(b"DCMP" + struct.pack("<I", len(rows)))
    for idx, off, size in rows:
        pak += struct.pack("<III", idx, hdr + off, size)
    pak += b"\0" * (hdr - len(pak)) + blobs
    (out / "models.pak").write_bytes(pak)
    (out / "models.json").write_text(json.dumps(infos, indent=1))
    ok = [i for i in infos if "error" not in i]
    print(f"{len(ok)}/{len(tags)} models, {sum(i['vertices'] for i in ok)} verts, {sum(i['triangles'] for i in ok)} tris, pak {len(pak) / 1048576:.2f} MB")
    for i in sorted(ok, key=lambda i: -i["triangles"])[:8]:
        print(f"  {i['name']:50} tris {i['triangles']:6} nodes {i['nodes']}")


if __name__ == "__main__":
    main(sys.argv[1:])
