#!/usr/bin/env python3
"""MULTIPLAYER female Spartan (F-MP-SPARTAN-FEMALE, her b3 item 10; her yes 2026-11-03 "good enough for now"): the cyborg's own low and far meshes, reshaped.

  python tools/assets/mp_spartan_f.py --map bloodgulch      (mp_models.py runs it after convert_models.py: the MP maps' "models" step)

No new art and no Halo data in the repo: the row is made at bake time from the map's baked cyborg blob (models.pak). Per vertex, the same rule as the OUTPOST female
Spartan (outpost_bodies.SPARTAN_V4: slimmer limbs and shoulders, narrower waist, a chest plate), plus a leg taper hip -> knee -> ankle ("feminine, not fat"), a flat groin
plate, a rounded seat and narrower boots. Her +20 triangle allowance: interior edges of the seat and the groin are split first (one split = +1 vertex, +2 triangles, both
triangles of an edge with no UV seam, so no crack). Every vertex keeps its UV, skin and pad byte (a new one takes its edge's), every shader and node is the cyborg's, so
the change colour tint, the armour detail mask and every animation are unchanged.

Output: assets_build/<map>/spartan_f.bin, one DCMD (version 2) laid out like src/model_slim.h's gameplay slice of the cyborg: the header, tables and tail of the cyborg blob
byte for byte, only the lod0 and lod1 geometries' parts kept (the rest emptied, tier rows -1), their vertices and indices reshaped. Report: spartan_f.json.
Knobs (her look, recorded): LEG_SCALE 1.0, BUTT_AMP 0.022 wu, FOOT_Y 0.85.

DEPARTURE (her ask, not OpenCE: Halo CE has one Spartan body, characters\\cyborg\\cyborg; OpenCE player_profile has colour only). Every check is a stop (SystemExit)."""
import json
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import outpost_bodies as ob  # noqa: E402  (SPARTAN_V4, CYB_NAMES, CYB_PARENTS: data only)

ROOT = Path(__file__).resolve().parent.parent.parent
CYBORG = "characters\cyborg\cyborg"
HEAD = struct.Struct("<4s8H2I2f9I2I2I2I")   # convert_models.py DCMD header (96 B): magic, 8 counts, vertex / index counts, u / v scale, 9 offsets, detail, env, tier
V4, NAMES, PARENTS = ob.SPARTAN_V4, ob.CYB_NAMES, ob.CYB_PARENTS
SPINE = {NAMES.index(x) for x in ("bip01 pelvis", "bip01 spine", "bip01 spine1")}
FEET = (NAMES.index("bip01 l foot"), NAMES.index("bip01 r foot"))
LEG_SCALE = 1.0
LEG_TAPER = {"thigh": (0.96, 0.86, 0.84), "calf": (0.88, 0.82, 0.78)}   # radial factor at hip / knee / ankle on top of v4 (her "tree trunks" note)
BUTT_AMP = 0.022
FOOT_Y = 0.85
# groin plate (the low cut's codpiece folds into a V: pull the front centre onto one plate plane), seat bump (Gaussian in height and width), model space wu
PLATE = dict(z=(0.276, 0.365), x=(0.027, 0.040), bulge=0.003, y=0.03, zr=(0.30, 0.39), hang_z=0.36, low_z=0.31)
SEAT = dict(z=0.32, zs=0.03, y=0.045, ys=0.035)
SPLITS = (4, 2)   # edges split per seat side, in the groin (lod1 has room for 4 in all)
VDT = np.dtype([("p", "<f4", 3), ("n", "i1", 3), ("pad", "u1"), ("uv", "<i2", 2), ("n0", "u1"), ("n1", "u1"), ("w", "<u2")])   # convert_models vertex 24 B
assert VDT.itemsize == 24


def models_pak_blob(pak, tag):
    """The DCMD of `tag` in a models.pak ('DCMP' | count | {tag, offset, size} rows)."""
    count, = struct.unpack_from("<I", pak, 4)
    for i in range(count):
        t, off, size = struct.unpack_from("<III", pak, 8 + 12 * i)
        if t == tag:
            return pak[off:off + size]
    raise SystemExit(f"mp_spartan_f: tag {tag} is not in models.pak")


def bind_world(src, off, nodes):
    """Bind world matrices of the blob's nodes (level.c model_node_bind / anim.c anim_mat_from: world = parent x local), 4 x 4, column vector."""
    world = []
    for k in range(nodes):
        parent, = struct.unpack_from("<h", src, off["nodes"] + 44 * k)
        t = struct.unpack_from("<3f", src, off["nodes"] + 44 * k + 8)
        q = struct.unpack_from("<4f", src, off["nodes"] + 44 * k + 20)
        n2 = sum(c * c for c in q)
        s = 2.0 / n2 if n2 > 1e-12 else 0.0
        x, y, z, w = s * q[0], s * q[1], s * q[2], q[3]
        wx, wy, wz, xx, xy, xz, yy, yz, zz = w * x, w * y, w * z, q[0] * x, q[0] * y, q[0] * z, q[1] * y, q[1] * z, q[2] * z
        m = np.array([[1 - (yy + zz), xy + wz, xz - wy, t[0]], [xy - wz, 1 - (xx + zz), yz + wx, t[1]], [xz + wy, yz - wx, 1 - (xx + yy), t[2]], [0, 0, 0, 1]])
        world.append(world[parent] @ m if 0 <= parent < k else m)
    return world


def leg_limbs(scale):
    out = dict(V4["limbs"])
    for side in ("l", "r"):
        for part, t in LEG_TAPER.items():
            name = f"bip01 {side} {part}"
            out[name] = tuple(f * (1 - (1 - g) * scale) for f, g in zip(V4["limbs"][name], t))
    return out


def reshape(P, n0, n1, w, W, leg_scale=LEG_SCALE):
    """SPARTAN_V4 per vertex: each skin bone's rule (limb radial profile about its bone, torso profile + chest plate), blended by the skin weights."""
    xc = W[0][0, 3]
    limbs = leg_limbs(leg_scale)

    def limb(v, b):
        name = NAMES[b]
        hand = name.endswith("hand")
        if hand:
            name = name.replace("hand", "forearm"); b = NAMES.index(name)
        if name not in limbs:
            return v
        child = [c for c in range(len(NAMES)) if PARENTS[c] == b][0]
        a, e = W[b][:3, 3], W[child][:3, 3]
        L = np.linalg.norm(e - a); u = (e - a) / L
        t = (v - a) @ u; c = a + np.outer(t, u)
        f0, f1, f2 = limbs[name]
        tn = np.clip(t / L, 0, 1)
        f = np.where(tn < 0.5, f0 + (f1 - f0) * tn * 2, f1 + (f2 - f1) * (tn - 0.5) * 2)
        if hand:
            f = np.full(len(v), V4["hand"])
        return c + (v - c) * f[:, None]

    def torso(v):
        k = np.array(V4["torso"]); out = v.copy()
        out[:, 1] = v[:, 1] * np.interp(v[:, 2], k[:, 0], k[:, 1])
        out[:, 0] = xc + (v[:, 0] - xc) * np.interp(v[:, 2], k[:, 0], k[:, 2])
        ch = V4["chest"]
        front = np.clip((v[:, 0] - xc) / 0.03, 0, 1)
        dz = v[:, 2] - ch["z"]
        gz = np.clip(1 - np.where(dz > 0, dz / ch["z_up"], -dz / ch["z_dn"]), 0, 1)
        gy = np.clip((ch["y_flat"] + ch["y_fall"] - np.abs(v[:, 1])) / ch["y_fall"], 0, 1)
        uz = np.exp(-((v[:, 2] - ch["under_z"]) / ch["under_zs"]) ** 2)
        out[:, 0] += front * (ch["amp"] * gz * gy + ch["under"] * uz * np.exp(-(v[:, 1] / 0.05) ** 2))
        return out

    n1 = np.where(n1 >= len(NAMES), n0, n1)
    w = np.where(n0 == n1, 1.0, w)
    Q = np.zeros_like(P)
    for bones, wt in ((n0, w), (n1, 1 - w)):
        for b in np.unique(bones):
            sel = (bones == b) & (wt > 0)
            if sel.any():
                Q[sel] += wt[sel, None] * (torso(P[sel]) if b in SPINE else limb(P[sel], b))
    return Q


def female_extras(P, Q, xc, n0, butt_amp=BUTT_AMP, foot_y=FOOT_Y):
    """P: the male positions (region tests), Q: reshaped -> Q with the groin plate, the seat and the boots. -> (Q, groin vertices, seat vertices)."""
    e = PLATE
    Q = Q.copy()
    x, y, z = P[:, 0], P[:, 1], P[:, 2]
    zt = np.clip((z - e["z"][0]) / (e["z"][1] - e["z"][0]), 0, 1)
    plate = e["x"][0] + (e["x"][1] - e["x"][0]) * zt + e["bulge"] * np.sin(np.pi * zt) * (1 - (y / e["y"]) ** 2).clip(0)
    g = (np.abs(y) < e["y"]) & (z > e["zr"][0]) & (z < e["zr"][1]) & (x > -0.02) & (x < plate - 0.005)
    Q[g, 0] = plate[g]
    hi = g & (z > e["hang_z"])   # lod1: the centre sits at belt height, so the plate would hang to the thighs; bring it down to the plate bottom
    Q[hi, 2] = e["low_z"]
    Q[hi, 0] = e["x"][0] + (e["x"][1] - e["x"][0]) * (e["low_z"] - e["z"][0]) / (e["z"][1] - e["z"][0]) + e["bulge"]
    for fb in FEET:   # narrow boots: the feet scaled sideways about their own centre line
        f = n0 == fb
        if f.any():
            cy = Q[f, 1].mean()
            Q[f, 1] = cy + (Q[f, 1] - cy) * foot_y
    back = np.clip((xc - 0.005 - x) / 0.02, 0, 1) * np.where(n0 == 0, 1.0, 0.25)   # full on the pelvis, a quarter where a thigh vertex rides it (thighs keep their line)
    s = SEAT
    bump = butt_amp * back * np.exp(-((z - s["z"]) / s["zs"]) ** 2) * np.exp(-((np.abs(y) - s["y"]) / s["ys"]) ** 2)
    Q[:, 0] -= bump
    return Q, int(g.sum()), int((bump > 0.002).sum())


def pick_edges(P, tris, region, n, used):
    """Up to n interior edges (exactly two triangles by vertex index) whose midpoint is in `region`, longest first, no triangle twice. Deterministic order."""
    edges = {}
    for fi, t in enumerate(tris):
        for k in range(3):
            a, b = int(t[k]), int(t[(k + 1) % 3])
            edges.setdefault((min(a, b), max(a, b)), []).append(fi)
    cand = []
    for (a, b), fs in edges.items():
        if len(fs) == 2 and not any(f in used for f in fs) and region((P[a] + P[b]) / 2):
            cand.append((float(np.linalg.norm(P[a] - P[b])), a, b, fs))
    cand.sort(reverse=True)
    out = []
    for _, a, b, fs in cand:
        if len(out) == n:
            break
        if not any(f in used for f in fs):
            out.append((a, b, fs)); used.update(fs)
    return out


def densify(vt, tris, splits=SPLITS):
    """Split the seat (per side) and groin edges of one geometry. vt: VDT array, tris: (T, 3) indices. -> (vt, tris, source triangle of each added triangle,
    splits); new vertices and triangles appended."""
    P = vt["p"].astype(np.float64)
    used = set()
    picks = []
    for side in (1, -1):
        picks += pick_edges(P, tris, lambda m, s=side: m[0] < -0.03 and 0.22 < m[2] < 0.36 and 0.0 < s * m[1] < 0.085, splits[0], used)
    picks += pick_edges(P, tris, lambda m: m[0] > 0.01 and 0.26 < m[2] < 0.34 and abs(m[1]) < 0.04, splits[1], used)
    tris = [list(map(int, t)) for t in tris]
    extra, parent = [], []
    for a, b, fs in picks:
        va, vb = vt[a], vt[b]
        nv = np.zeros(1, VDT)[0]
        nv["p"] = (va["p"].astype(np.float64) + vb["p"]) / 2
        n = va["n"].astype(np.float64) + vb["n"]
        nv["n"] = np.clip(np.round(n / (np.linalg.norm(n) or 1.0) * 127), -127, 127)
        nv["pad"] = va["pad"]
        nv["uv"] = np.round((va["uv"].astype(np.int32) + vb["uv"]) / 2)
        same = (va["n0"], va["n1"]) == (vb["n0"], vb["n1"])
        nv["n0"], nv["n1"] = va["n0"], va["n1"]
        nv["w"] = round((int(va["w"]) + int(vb["w"])) / 2) if same else va["w"]
        vi = len(vt) + len(extra)
        extra.append(nv)
        for f in fs:
            t = tris[f]
            k = [j for j in range(3) if {t[j], t[(j + 1) % 3]} == {a, b}][0]
            ca, cb, cc = t[k], t[(k + 1) % 3], t[(k + 2) % 3]
            tris[f] = [ca, vi, cc]
            tris.append([vi, cb, cc])
            parent.append(f)
    if extra:
        vt = np.concatenate([vt, np.array(extra, VDT)])
    return vt, np.array(tris, np.int64).reshape(-1, 3), parent, len(picks)


def build_blob(src, leg_scale=LEG_SCALE, butt_amp=BUTT_AMP, splits=SPLITS):
    """The female DCMD from the cyborg's models.pak blob. -> (blob, report)."""
    if len(src) < 96 or src[:4] != b"DCMD":
        raise SystemExit("mp_spartan_f: the source is not a DCMD")
    h = HEAD.unpack_from(src, 0)
    nodes, perms, geoms, parts, version = h[1], h[4], h[6], h[7], h[8]
    sec = list(h[13:22])
    off = dict(zip(("nodes", "regions", "perms", "markers", "shaders", "geoms", "parts", "vertices", "indices"), sec))
    detail_off = h[22]
    env_off, env_count, tier_off, tier_count = h[24], h[25], h[26], h[27]
    if version != 2:
        raise SystemExit(f"mp_spartan_f: source DCMD version {version} (only 2)")
    if nodes != len(NAMES):
        raise SystemExit(f"mp_spartan_f: the cyborg has {nodes} nodes, the rig {len(NAMES)}")
    for k in range(nodes):
        if struct.unpack_from("<h", src, off["nodes"] + 44 * k)[0] != PARENTS[k]:
            raise SystemExit(f"mp_spartan_f: node {k} parent differs from outpost_bodies.CYB_PARENTS")
    if perms != 1:
        raise SystemExit(f"mp_spartan_f: {perms} permutations (one expected)")
    lods = struct.unpack_from("<hh", src, off["perms"] + 32)
    if min(lods) < 0 or max(lods) >= geoms or lods[0] == lods[1]:
        raise SystemExit(f"mp_spartan_f: lod0 / lod1 geometries {lods}")
    W = bind_world(src, off, nodes)
    xc = W[0][0, 3]
    vcount = h[9]
    allv = np.frombuffer(src, VDT, vcount, off["vertices"])
    keep_geom = {g: lod for lod, g in enumerate(lods)}
    keep, new_parts = [False] * parts, {}
    report = {"lod0": {}, "lod1": {}}
    for g, lod in keep_geom.items():
        fp, pc = struct.unpack_from("<HH", src, off["geoms"] + 8 * g)
        if fp + pc > parts:
            raise SystemExit(f"mp_spartan_f: geometry {g} parts {fp}..{fp + pc - 1} of {parts}")
        # densify works on the whole geometry (one index space, as the export), then each part takes its own vertices back
        recs = [struct.unpack_from("<hHIIII", src, off["parts"] + 40 * p) for p in range(fp, fp + pc)]
        base, vt_all, tri_all, owner = 0, [], [], []
        for p, (_, _, fv, vc, fi, ic) in zip(range(fp, fp + pc), recs):
            if fv + vc > vcount or ic % 3:
                raise SystemExit(f"mp_spartan_f: part {p} range")
            vt_all.append(allv[fv:fv + vc].copy())
            idx = np.frombuffer(src, "<u2", ic, off["indices"] + 2 * fi).astype(np.int64)
            if ic and idx.max() >= vc:
                raise SystemExit(f"mp_spartan_f: part {p} index past its vertices")
            tri_all.append(idx.reshape(-1, 3) + base)
            owner += [p] * vc
            base += vc
        vt0 = np.concatenate(vt_all)
        tris0 = np.concatenate(tri_all)
        tri_part = np.concatenate([np.full(len(t), p) for p, t in zip(range(fp, fp + pc), tri_all)])
        vt1, tris1, parent, nsplit = densify(vt0, tris0, splits)
        # an added triangle and its new vertex belong to the part of the triangle split (an edge is shared by index, and indices are per part)
        tri_part = np.concatenate([tri_part, tri_part[np.array(parent, np.int64)]]) if parent else tri_part
        owner = np.concatenate([np.array(owner), np.full(len(vt1) - len(vt0), -1)])
        for t in range(len(tris0), len(tris1)):
            for c in tris1[t]:
                if c >= len(vt0):
                    owner[c] = tri_part[t]
        P = vt1["p"].astype(np.float64)
        n0 = vt1["n0"].astype(np.int64)
        n1 = vt1["n1"].astype(np.int64)
        w = vt1["w"] / 32767.0
        Q = reshape(P, n0, n1, w, W, leg_scale)
        Q, ng, nb = female_extras(P, Q, xc, n0, butt_amp)
        vt1 = vt1.copy()
        vt1["p"] = Q.astype(np.float32)
        for p in range(fp, fp + pc):
            ids = np.nonzero(owner == p)[0]
            remap = np.full(len(vt1), -1, np.int64)
            remap[ids] = np.arange(len(ids))
            pt = tris1[tri_part == p]
            local = remap[pt]
            if (local < 0).any():
                raise SystemExit(f"mp_spartan_f: part {p} triangle crosses parts")
            new_parts[p] = (vt1[ids], local.reshape(-1).astype("<u2"))
            keep[p] = True
        report["lod%d" % lod] = dict(geometry=g, vertices=int(len(vt1)), triangles=int(len(tris1)), splits=nsplit, groin_vertices=ng, seat_vertices=nb,
                                     move_max_wu=round(float(np.linalg.norm(Q - P, axis=1).max()), 4))
    # lay out as model_slim_build does: header + tables to the vertex block, kept parts' vertices then indices, the tail (detail, env, tier) moved with its offsets
    verts, idx, ranges = bytearray(), bytearray(), {}
    nv = ni = 0
    for p in range(parts):
        if keep[p]:
            v, i = new_parts[p]
            ranges[p] = (nv, len(v), ni, len(i))
            verts += v.tobytes(); idx += i.tobytes()
            nv += len(v); ni += len(i)
    vert_off = off["vertices"]
    index_off = (vert_off + len(verts) + 31) & ~31
    tail_off = (index_off + len(idx) + 31) & ~31
    tail = src[detail_off:]
    out = bytearray(tail_off + len(tail))
    out[:vert_off] = src[:vert_off]
    struct.pack_into("<II", out, 20, nv, ni)
    struct.pack_into("<I", out, 36 + 8 * 4, index_off)
    struct.pack_into("<I", out, 72, tail_off)
    if env_off:
        struct.pack_into("<I", out, 80, env_off - detail_off + tail_off)
    if tier_off:
        struct.pack_into("<I", out, 88, tier_off - detail_off + tail_off)
    for p in range(parts):
        r = off["parts"] + 40 * p
        if keep[p]:
            fv, vc, fi, ic = ranges[p]
            struct.pack_into("<IIII", out, r + 4, fv, vc, fi, ic)
        else:
            struct.pack_into("<IIII", out, r + 4, 0, 0, 0, 0)
    for g in range(geoms):
        if g not in keep_geom:
            struct.pack_into("<HH", out, off["geoms"] + 8 * g, 0, 0)
    out[vert_off:vert_off + len(verts)] = verts
    out[index_off:index_off + len(idx)] = idx
    out[tail_off:] = tail
    if tier_off and tier_count & 0xFFFF:   # model_slim_build: every tier row answers none (model_tier_geom falls back to lod0)
        rows, flags = tier_count & 0xFFFF, tier_count >> 16
        words = (flags & 0xFF) or 2
        head = (20 if flags & 0x100 else 8) if flags & 0xFF else 0
        at = tier_off - detail_off + tail_off + head
        out[at:at + rows * words * 2] = b"\xff" * (rows * words * 2)
    report.update(bytes=len(out), vertices=nv, triangles=ni // 3, knobs=dict(leg_scale=leg_scale, butt_amp=butt_amp, foot_y=FOOT_Y))
    return bytes(out), report


def add_row(name, root=ROOT):
    """Write assets_build/<name>/spartan_f.bin and spartan_f.json from the map's baked cyborg. -> report."""
    out = Path(root) / "assets_build" / name
    stats = json.loads((out / "models.json").read_text(encoding="utf-8"))
    tags = [s["tag"] for s in stats if s.get("name") == CYBORG]
    if not tags:
        raise SystemExit(f"mp_spartan_f: {name}: no {CYBORG} in models.json")
    blob, report = build_blob(models_pak_blob((out / "models.pak").read_bytes(), tags[0]))
    (out / "spartan_f.bin").write_bytes(blob)
    report.update(map=name, tag=tags[0])
    (out / "spartan_f.json").write_text(json.dumps(report, indent=1) + "\n", encoding="utf-8")
    print(f"mp_spartan_f: {name}: female Spartan lod0 {report['lod0']['triangles']} t / {report['lod0']['vertices']} v, "
          f"lod1 {report['lod1']['triangles']} t / {report['lod1']['vertices']} v, {report['bytes']} B")
    return report


def main(argv):
    if "--map" not in argv:
        raise SystemExit("usage: mp_spartan_f.py --map <multiplayer map>")
    add_row(argv[argv.index("--map") + 1])


if __name__ == "__main__":
    main(sys.argv[1:])
