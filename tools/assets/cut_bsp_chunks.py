#!/usr/bin/env python3
"""Cut one baked BSP into resident CHUNKS at a single portal (F-BSP-CHUNKS).

  python tools/assets/cut_bsp_chunks.py [--map a30] [--src assets_build/<map>/bsp] [--dst <dir>] [--check]

The chunk is only WHICH PART of the BSP is resident: campaign.state.bsp stays the base BSP's index (a30_a = 0), so scripts, spawn rows, switch rows and the
sea / sky tests keep their meaning. A chunk is cut from the BAKED <base>.dcb, not re-converted: every vertex byte is copied, so the per-vertex lighting
(and the lightmap fit chosen once per BSP, convert_bsp.py lm_fit_plan) does not move: no new visible look.

Per chunk (SPLITS below), for the clusters on its side of the cut portal plus one SKIRT cluster of the other side (so the arrival spot is solid and the
mouth shows from both chunks):
  <chunk>.dcb  the chunks (render pieces) of those clusters, in the original order; the cluster table KEEPS all clusters and ids (clusters not resident have
               chunk_count 0, like a30_b cluster 9), so DCPV / DCLF (leaf -> cluster), ai.bin positions and the DCO2 owner bits stay valid; only the materials
               the resident chunks use are kept (renumbered, detail / world_env rows with them: a texture no resident chunk draws is not loaded); the portals
               whose both ends are resident; bounds, lightmap tag and start are the base BSP's.
  <chunk>.dco  DCO2 rows of the resident chunks;  <chunk>.dcn  DCNC rows of the resident chunks.
Shared with the base BSP (NOT cut, the loader reads them by the base stem): .dcc .dcm .dcv .dcl. A subset collision tree stays ~688 KB (solids carry no cluster) and
a changed .dcc forces a new bit packed .dcm, so the whole tree is the safe choice; the player cannot reach the missing half without passing the chunk switch.
.pl .dyl .att are re-made per chunk by the placement exporters (convert_placements.py, export_dynamic_lights.py, export_attachments.py): membership by the
chunk's own boxes.

Layout read and written: tools/assets/convert_bsp.py docstring (DCBS v6: 128 B header, 32 B aligned sections), pack_owners (DCO2), pack_cones (DCNC).
"""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# map -> base BSP, the portal the cut goes through, and the two chunk names (cluster side of the portal's FRONT cluster first)
SPLITS = {
    "a30": {"base": "a30_a", "portal": 47, "chunks": ("a30_a_out", "a30_a_cave")},
}
ORDER = ["materials", "clusters", "chunks", "vertices", "indices", "portals", "portal_verts", "detail_layers", "world_env"]
MAT, CLU, CHK, VTX, PORTAL = 16, 32, 48, 32, 28
DETAIL, ENV = 40, 40


class Dcb:
    """The v6 DCBS of one BSP, split into its sections."""

    def __init__(self, raw):
        assert raw[:4] == b"DCBS" and struct.unpack_from("<I", raw, 4)[0] == 6, "DCBS v6 only (a v7 texanim BSP is not cut)"
        self.raw = raw
        self.counts = list(struct.unpack_from("<7I", raw, 8))
        self.lo = struct.unpack_from("<3f", raw, 36)
        self.hi = struct.unpack_from("<3f", raw, 48)
        self.lm_tag = struct.unpack_from("<I", raw, 60)[0]
        self.off = list(struct.unpack_from("<7I", raw, 64))
        self.start = struct.unpack_from("<4f", raw, 92)
        det_off, det_n, env_off, env_n = struct.unpack_from("<4I", raw, 108)
        nm, nc, nk, nv, ni, npo, npv = self.counts
        assert det_n == nm and env_n == nm
        self.mats = [raw[self.off[0] + MAT * i: self.off[0] + MAT * (i + 1)] for i in range(nm)]
        self.clusters = [struct.unpack_from("<IIIIhhhh8x", raw, self.off[1] + CLU * i) for i in range(nc)]
        self.chunks = []
        for i in range(nk):
            c, m, fi, ic, fv, vc = struct.unpack_from("<HHIIII", raw, self.off[2] + CHK * i)
            self.chunks.append(dict(cluster=c, mat=m, fi=fi, ic=ic, fv=fv, vc=vc, rest=raw[self.off[2] + CHK * i + 20: self.off[2] + CHK * (i + 1)]))
        self.verts = raw[self.off[3]: self.off[3] + VTX * nv]
        self.idx = raw[self.off[4]: self.off[4] + 2 * ni]
        self.portals = []
        for i in range(npo):
            f, b, fv, vc = struct.unpack_from("<hhII", raw, self.off[5] + PORTAL * i)
            self.portals.append(dict(front=f, back=b, fv=fv, vc=vc, rest=raw[self.off[5] + PORTAL * i + 12: self.off[5] + PORTAL * (i + 1)]))
        self.pverts = raw[self.off[6]: self.off[6] + 12 * npv]
        self.detail = [raw[det_off + DETAIL * i: det_off + DETAIL * (i + 1)] for i in range(nm)]
        self.env = [raw[env_off + ENV * i: env_off + ENV * (i + 1)] for i in range(nm)]


def sides(d, portal):
    """The two cluster sets the graph falls into when `portal` is removed (flood over the global portal table), as sorted lists."""
    adj = {}
    for i, p in enumerate(d.portals):
        if i == portal or p["front"] < 0 or p["back"] < 0:
            continue
        adj.setdefault(p["front"], set()).add(p["back"])
        adj.setdefault(p["back"], set()).add(p["front"])
    out = []
    for root in (d.portals[portal]["front"], d.portals[portal]["back"]):
        seen, todo = {root}, [root]
        while todo:
            for y in adj.get(todo.pop(), ()):
                if y not in seen:
                    seen.add(y)
                    todo.append(y)
        out.append(sorted(seen))
    assert not set(out[0]) & set(out[1]), "the portal is not a bridge: removing it leaves the BSP connected"
    return out


def cut(d, own, skirt, dco, dcn):
    """One chunk: the clusters `own` plus `skirt`. Returns (dcb bytes, dco bytes, dcn bytes, info)."""
    keep = set(own) | set(skirt)
    kept = [i for i, c in enumerate(d.chunks) if c["cluster"] in keep]
    used = sorted({d.chunks[i]["mat"] for i in kept})
    remap = {m: k for k, m in enumerate(used)}
    verts, idx, chunks = bytearray(), bytearray(), bytearray()
    first = {}
    for i in kept:
        c = d.chunks[i]
        first.setdefault(c["cluster"], len(chunks) // CHK)
        chunks += struct.pack("<HHIIII", c["cluster"], remap[c["mat"]], len(idx) // 2, c["ic"], len(verts) // VTX, c["vc"]) + c["rest"]
        verts += d.verts[VTX * c["fv"]: VTX * (c["fv"] + c["vc"])]
        idx += d.idx[2 * c["fi"]: 2 * (c["fi"] + c["ic"])]
    clusters, run = bytearray(), 0
    for ci, cl in enumerate(d.clusters):
        n = sum(1 for i in kept if d.chunks[i]["cluster"] == ci)
        clusters += struct.pack("<IIIIhhhh8x", len(chunks) // CHK if n == 0 else first[ci], n, cl[2], cl[3], cl[4], cl[5], cl[6], cl[7])
    portals, pverts, pkept = bytearray(), bytearray(), []
    for pi, p in enumerate(d.portals):
        if p["front"] in keep and p["back"] in keep:
            pkept.append(pi)
            portals += struct.pack("<hhII", p["front"], p["back"], len(pverts) // 12, p["vc"]) + p["rest"]
            pverts += d.pverts[12 * p["fv"]: 12 * (p["fv"] + p["vc"])]
    blobs = {
        "materials": b"".join(d.mats[m] for m in used), "clusters": bytes(clusters), "chunks": bytes(chunks), "vertices": bytes(verts),
        "indices": bytes(idx), "portals": bytes(portals), "portal_verts": bytes(pverts),
        "detail_layers": b"".join(d.detail[m] for m in used), "world_env": b"".join(d.env[m] for m in used),
    }
    counts = [len(used), len(d.clusters), len(kept), len(verts) // VTX, len(idx) // 2, len(portals) // PORTAL, len(pverts) // 12]
    out = pack(blobs, counts, d)
    owners = b"".join(dco[8 + 32 * i: 8 + 32 * (i + 1)] for i in kept)
    cones = b"".join(dcn[8 + 40 * i: 8 + 40 * (i + 1)] for i in kept)
    info = dict(chunks=len(kept), materials=len(used), verts=counts[3], idx=counts[4], portals=counts[5], bytes=len(out),
                base_bitmaps=len({struct.unpack_from("<I", d.mats[m], 8)[0] for m in used}), kept=kept, pkept=pkept)
    return (bytes(out), b"DCO2" + struct.pack("<I", len(kept)) + owners, b"DCNC" + struct.pack("<I", len(kept)) + cones, info)


def pack(blobs, counts, d):
    """The convert_bsp.py pack_dcbs layout (v6, no texanim): header 128 B, 32 B aligned sections, the base BSP's bounds / lightmap tag / start."""
    offs, pos = [], 128
    for k in ORDER:
        pos = (pos + 31) & ~31
        offs.append(pos)
        pos += len(blobs[k])
    head = b"DCBS" + struct.pack("<I7I6fI7I4fIIII", 6, *counts, *d.lo, *d.hi, d.lm_tag, *offs[:7], *d.start, offs[7], counts[0], offs[8], counts[0])
    out = bytearray(head)
    out += bytes(128 - len(out))
    for k, off in zip(ORDER, offs):
        out += bytes(off - len(out))
        out += blobs[k]
    return out


def verify(d, parts):
    """Host checks: every vertex byte of a kept chunk is the base's; every base chunk is in exactly one side (skirts in both); triangle strips intact;
    cluster rows consistent. parts = [(name, dcb bytes, info)]. Raises AssertionError."""
    seen = {}
    for name, raw, info in parts:
        c = Dcb(raw)
        assert c.counts[2] == info["chunks"] and len(c.clusters) == len(d.clusters)
        # clusters: contiguous spans that tile the chunk list in order
        pos = 0
        for ci, cl in enumerate(c.clusters):
            if cl[1]:
                assert cl[0] == pos, (name, ci)
                pos += cl[1]
        assert pos == len(c.chunks)
        for k, ch in enumerate(c.chunks):
            base = d.chunks[info["kept"][k]]
            assert ch["cluster"] == base["cluster"] and ch["rest"] == base["rest"] and ch["ic"] == base["ic"] and ch["vc"] == base["vc"]
            assert c.verts[VTX * ch["fv"]: VTX * (ch["fv"] + ch["vc"])] == d.verts[VTX * base["fv"]: VTX * (base["fv"] + base["vc"])]
            assert c.idx[2 * ch["fi"]: 2 * (ch["fi"] + ch["ic"])] == d.idx[2 * base["fi"]: 2 * (base["fi"] + base["ic"])]
            assert c.mats[ch["mat"]] == d.mats[base["mat"]]
            seen.setdefault(info["kept"][k], set()).add(name)
        assert len(c.portals) == len(info["pkept"])
        for p, pi in zip(c.portals, info["pkept"]):
            q = d.portals[pi]
            assert (p["front"], p["back"], p["vc"], p["rest"]) == (q["front"], q["back"], q["vc"], q["rest"])
            assert c.pverts[12 * p["fv"]: 12 * (p["fv"] + p["vc"])] == d.pverts[12 * q["fv"]: 12 * (q["fv"] + q["vc"])]
    assert set(seen) == set(range(len(d.chunks))), "a base chunk is in no side"
    return {len(v) for v in seen.values()}


def plane(d, portal):
    """The portal's plane (nx, ny, nz, w) with n . p + w = 0 on it, n pointing from the FRONT cluster's side to the BACK cluster's (the vertices of the back cluster's chunks lie on average on the
    positive side). Pure Python (Newell normal of the portal polygon); src/level.c bsp_chunk_a30.plane carries the same numbers (tests/test_bsp_chunks.py)."""
    pt = d.portals[portal]
    v = [struct.unpack_from("<3f", d.pverts, 12 * (pt["fv"] + i)) for i in range(pt["vc"])]
    cen = [sum(c[k] for c in v) / len(v) for k in range(3)]
    n = [0.0, 0.0, 0.0]
    for i in range(len(v)):
        a, b = v[i], v[(i + 1) % len(v)]
        n[0] += (a[1] - b[1]) * (a[2] + b[2])
        n[1] += (a[2] - b[2]) * (a[0] + b[0])
        n[2] += (a[0] - b[0]) * (a[1] + b[1])
    ln = sum(c * c for c in n) ** 0.5
    n = [c / ln for c in n]

    def mean_side(cluster):
        tot, cnt = 0.0, 0
        for ch in d.chunks:
            if ch["cluster"] != cluster:
                continue
            for j in range(ch["vc"]):
                x = struct.unpack_from("<3f", d.verts, VTX * (ch["fv"] + j))
                tot += sum((x[k] - cen[k]) * n[k] for k in range(3))
                cnt += 1
        return tot / cnt

    if mean_side(pt["back"]) < mean_side(pt["front"]):
        n = [-c for c in n]
    return n + [-sum(n[k] * cen[k] for k in range(3))]


def owner_masks(plan):
    """[(chunk name, bit mask of its own clusters, skirt cluster)] as bsp_chunk_a30 in src/level.c carries them."""
    return [(chunk, sum(1 << c for c in own), skirt[0]) for chunk, own, skirt in plan]


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a30"
    src = Path(argv[argv.index("--src") + 1]) if "--src" in argv else ROOT / "assets_build" / name / "bsp"
    dst = Path(argv[argv.index("--dst") + 1]) if "--dst" in argv else src
    spec = SPLITS[name]
    base = spec["base"]
    d = Dcb((src / (base + ".dcb")).read_bytes())
    dco = (src / (base + ".dco")).read_bytes()
    dcn = (src / (base + ".dcn")).read_bytes()
    assert dco[:4] == b"DCO2" and struct.unpack_from("<I", dco, 4)[0] == len(d.chunks), "dco does not match the dcb"
    assert dcn[:4] == b"DCNC" and struct.unpack_from("<I", dcn, 4)[0] == len(d.chunks), "dcn does not match the dcb"
    a, b = sides(d, spec["portal"])
    front, back = d.portals[spec["portal"]]["front"], d.portals[spec["portal"]]["back"]
    plan = [(spec["chunks"][0], a, [back]), (spec["chunks"][1], b, [front])]   # the front cluster's side first; its skirt is the back cluster, and vice versa
    parts, report = [], {}
    for chunk, own, skirt in plan:
        raw, o, n, info = cut(d, own, skirt, dco, dcn)
        parts.append((chunk, raw, info))
        report[chunk] = dict(own=own, skirt=skirt, **{k: v for k, v in info.items() if k not in ("kept", "pkept")})
        if "--check" not in argv:
            dst.mkdir(parents=True, exist_ok=True)
            (dst / (chunk + ".dcb")).write_bytes(raw)
            (dst / (chunk + ".dco")).write_bytes(o)
            (dst / (chunk + ".dcn")).write_bytes(n)
    dup = verify(d, parts)
    report["_plane"] = plane(d, spec["portal"])
    report["_masks"] = {n: [hex(m), sk] for n, m, sk in owner_masks(plan)}
    report["_base"] = dict(bytes=len(d.raw), chunks=len(d.chunks), materials=d.counts[0], verts=d.counts[3], portals=d.counts[5], chunk_in_n_sides=sorted(dup))
    print(json.dumps(report, indent=1))


if __name__ == "__main__":
    main(sys.argv[1:])
