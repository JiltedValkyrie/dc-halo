#!/usr/bin/env python3
"""Export every reachable a10 tag that is not handled by a dedicated converter as a relocatable binary blob.

  python tools/assets/export_tags.py [--map a10]

Covers: scnr (objects, encounters, triggers, cutscene flags/camera tracks, hsc script syntax nodes + string data),
matg, shaders (soso/senv/schi/scex/sotr/sgla/smet/spla/swat), sky, scenery/biped/vehicle/weapon/equipment/etc.,
actors + variants, udlg, animations (antr), collision (coll), effects (effe/part/pctl/cont/ligh/lens/elec/glw!/deca/jpt!),
UI (DeLa/font/str#/ustr/hud#/hmt/wphi/unhi/grhi/hudg), lsnd/snde/foot/phys/pphy/trak/etc., and the sbsp *logic* data
(collision bsp, nodes, leaves, clusters, portals, pathfinding, sound pas, fog, weather; vertex data is in bsp/*.dcb).
Skipped: bitm (bitmaps.pak), mode (models.pak), snd! (audio paks), sbsp render vertices.

Blob = original Xbox cache struct bytes (little endian, the engine can use OpenCE structs directly) with rebasing:
  reflexive {count, pointer}      pointer -> byte offset of the child array from the blob start (0 when count = 0)
  tag data  {size,..,pointer}     pointer -> byte offset of the data copy from the blob start
  dependency {class,_,_,id}       id -> index into the tag index (tagindex.bin), 0xFFFFFFFF when null; pointer/len cleared
  TagID fields                    same mapping
Everything is 4-byte aligned.  tags.pak:  'DCTG' | count | count x {tag_index u32, class[4], offset u32, size u32}, then blobs.
tagindex.bin: 'DCTI' | count | count x {class[4], name_offset u32, flags u32 (bit0 reachable)} | name string table.
"""
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402

SKIP = {"bitm", "mode", "snd!"}
SKIP_FIELDS = {("ScenarioStructureBSPMaterial", "compressed vertices"), ("ScenarioStructureBSPMaterial", "uncompressed vertices")}


class Blob:
    def __init__(self, m, index_of):
        self.m, self.index_of = m, index_of
        self.buf = bytearray()

    def alloc(self, n):
        while len(self.buf) % 4:
            self.buf.append(0)
        off = len(self.buf)
        self.buf += b"\0" * n
        return off

    def struct_at(self, struct_name, src, dst):
        """copy struct bytes at file offset src into the blob at dst (already allocated) and relocate children"""
        sc = ht.schema()
        size = sc.struct_size(struct_name)
        self.buf[dst:dst + size] = self.m.data[src:src + size]
        for k, (off, sz, f) in sc.fields(struct_name).items():
            t = f["type"]
            n = f.get("count", 1) * (2 if f.get("bounds") else 1)
            if t == "TagDependency":
                for i in range(n):
                    o = off + i * 16
                    cls, _, _, tid = struct.unpack_from("<IIII", self.m.data, src + o)
                    idx = self.index_of.get(tid, 0xFFFFFFFF)
                    struct.pack_into("<IIII", self.buf, dst + o, cls, 0, 0, idx)
            elif t == "TagID":
                tid = struct.unpack_from("<I", self.m.data, src + off)[0]
                struct.pack_into("<I", self.buf, dst + off, self.index_of.get(tid, 0xFFFFFFFF))
            elif t == "TagReflexive":
                count, ptr = struct.unpack_from("<II", self.m.data, src + off)
                if not count or (struct_name, k) in SKIP_FIELDS or not f.get("struct"):
                    struct.pack_into("<III", self.buf, dst + off, 0, 0, 0)
                    continue
                es = sc.struct_size(f["struct"])
                base = self.alloc(count * es)
                struct.pack_into("<III", self.buf, dst + off, count, base, 0)
                sbase = self.m.a2o(ptr)
                for i in range(count):
                    self.struct_at(f["struct"], sbase + i * es, base + i * es)
            elif t == "TagDataOffset":
                size_, a, b, ptr = struct.unpack_from("<IIII", self.m.data, src + off)
                if not size_ or (struct_name, k) in SKIP_FIELDS:
                    struct.pack_into("<IIII", self.buf, dst + off, 0, 0, 0, 0)
                    continue
                base = self.alloc(size_)
                self.buf[base:base + size_] = self.m.data[self.m.a2o(ptr):][:size_]
                struct.pack_into("<IIII", self.buf, dst + off, size_, 0, 0, base)


def export_tag(m, tag, index_of, root_off):
    b = Blob(m, index_of)
    name = ht.CLASS_STRUCT[tag.cls]
    size = ht.schema().struct_size(name)
    root = b.alloc(size)
    b.struct_at(name, root_off, root)
    while len(b.buf) % 4:
        b.buf.append(0)
    return bytes(b.buf)


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    out = ht.ROOT / "assets_build" / name
    out.mkdir(parents=True, exist_ok=True)
    m = ht.load_map(name)
    reach = ht.reachable(m)
    index_of = {t.id: t.index for t in m.tags}
    bsp_entries = {e["structure bsp"].id: e for e in m.find("scnr")[0].node["structure bsps"]}
    rows, blobs, report, errors = [], bytearray(), {}, 0
    for t in m.tags:
        if t.cls in SKIP or t.cls not in ht.CLASS_STRUCT or (t.id not in reach and t.cls != "sbsp"):
            continue
        try:
            if t.cls == "sbsp":
                e = bsp_entries[t.id]
                m.regions[:] = [(e["bsp address"], e["bsp address"] + e["bsp size"], e["bsp start"])]
                root = m.a2o(struct.unpack_from("<I", m.data, e["bsp start"])[0])
            else:
                m.regions[:] = []
                root = m.a2o(t.ptr)
            blob = export_tag(m, t, index_of, root)
        except Exception as e:  # noqa: BLE001
            errors += 1
            print(f"  FAILED {t}: {e!r}")
            continue
        while len(blobs) % 32:
            blobs.append(0)
        rows.append((t.index, t.cls, len(blobs), len(blob)))
        blobs += blob
        r = report.setdefault(t.cls, [0, 0])
        r[0] += 1
        r[1] += len(blob)
    hdr = (8 + 16 * len(rows) + 31) & ~31
    pak = bytearray(b"DCTG" + struct.pack("<I", len(rows)))
    for idx, cls, off, size in rows:
        pak += struct.pack("<I4sII", idx, cls.encode("latin-1")[::-1], hdr + off, size)
    pak += b"\0" * (hdr - len(pak)) + blobs
    (out / "tags.pak").write_bytes(pak)
    names = bytearray()
    ti = bytearray(b"DCTI" + struct.pack("<I", len(m.tags)))
    base = 8 + 12 * len(m.tags)
    for t in m.tags:
        ti += struct.pack("<4sII", t.cls.encode("latin-1")[::-1], base + len(names), int(t.id in reach))
        names += t.path.encode("latin-1") + b"\0"
    (out / "tagindex.bin").write_bytes(bytes(ti) + bytes(names))
    (out / "tags_report.json").write_text(json.dumps({c: {"count": v[0], "bytes": v[1]} for c, v in sorted(report.items())}, indent=1))
    print(f"{len(rows)} tags, {errors} errors, tags.pak {len(pak) / 1048576:.2f} MB")
    for c, v in sorted(report.items(), key=lambda kv: -kv[1][1])[:12]:
        print(f"  {c!r:8} {v[0]:4} tags {v[1] / 1024:9.1f} KB")


if __name__ == "__main__":
    main(sys.argv[1:])
