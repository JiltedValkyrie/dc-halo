#!/usr/bin/env python3
"""FIREFIGHT / OUTPOST buy terminal model (src/ff_terminal.h; Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only, not OpenCE).

  python tools/assets/ff_terminal_model.py --map c40 [--from a10]     # the `ff-terminal` build step (build_map.py)

The terminal at the centre of the spawn ring is the cryo bay's computer bank of The Pillar of Autumn,
levels\\a10\\devices\\h computer bank\\h computer bank (a10 placements in the cryo bay, bsp a10a / a10f; 124 triangles,
three shaders, three bitmaps of about 39 KB together). a10 and d40 carry it in their own tags; every other map that hosts a
FIREFIGHT run or an OUTPOST contract does not, so this step COPIES the built model (its DCMD blob from the donor's models.pak)
and its bitmaps (bitmaps.pak rows) into the map's built files under new tag numbers appended to tagindex.bin:
  tagindex.bin  + one row for the model (class mode) and one for each shader and bitmap the host lacks by name
  models.pak    + the blob, its shader and bitmap tag ids renumbered to the host's (by name, else the new rows)
  bitmaps.pak   + the donor's rows of each bitmap the host lacks, under the new tag
A map that holds the model whole (its tagindex row, its models.pak row and every bitmap it names in bitmaps.pak: a10, d40, or
a second run of this step) is left as it is: the step is idempotent. It must run after the tags, bitmaps and models steps
(build_map.py runs it last); a later `--only models`, `--only bitmaps` or `--only tags` drops part of the copy, and the next run
of this step repairs it by tag id: the rows the host still names are reused, a missing models.pak row or bitmap is put back under
its id, a row of the same id is replaced (never a second one), and an appended row a regenerated tagindex no longer names is
dropped (no dangling id). Without the model the
run simply has no terminal (level.c logs it), nothing else changes. models.json / bitmaps.json are not touched: the copy has
no tags of its own in the map's tag cache, so no other step may look it up there.
"""
from __future__ import annotations

import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import custom_models as cm  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
B = ROOT / "assets_build"
MODEL = "levels\\a10\\devices\\h computer bank\\h computer bank"   # src/ff_terminal.h FFT_MODEL_NAME
DONORS = ("a10", "d40")   # built maps that carry it in their own tags
NONE = 0xFFFFFFFF
MODE, BITM = b"edom", b"mtib"


def sections(blob: bytes):
    """(shader off, count, detail off, count, env off, count) of a DCMD blob (build_gallery.sections)."""
    h = struct.unpack_from("<8H", blob, 4)
    off = struct.unpack_from("<9I", blob, 36)
    detail_off, detail_count = struct.unpack_from("<II", blob, 72)
    env_off, env_count = struct.unpack_from("<II", blob, 80) if len(blob) >= 96 else (0, 0)
    return off[4], h[4], detail_off, detail_count, env_off, env_count


def tag_refs(blob: bytes):
    """[(byte offset, tag id)] of every tag id the blob names: each shader's tag and base bitmap, each detail map. The terminal
    has no env record and no extra layer (checked: a blob with either is refused, its ids would need build_gallery's full renumber)."""
    sh, n, do, dn, eo, en = sections(blob)
    if en or (len(blob) >= 112 and struct.unpack_from("<H", blob, 18)[0] >= 3 and struct.unpack_from("<II", blob, 104)[1]):
        raise SystemExit("ff-terminal: the model has env records or extra layers; extend tag_refs before copying it")
    refs = []
    for i in range(n):
        for rel in (0, 8):
            refs.append((sh + i * 16 + rel, struct.unpack_from("<I", blob, sh + i * 16 + rel)[0]))
    for i in range(dn):
        refs.append((do + i * 20, struct.unpack_from("<I", blob, do + i * 20)[0]))
    return [(o, t) for o, t in refs if t not in (NONE, 0)]


def donor_root(prefer: str | None) -> Path:
    for name in ([prefer] if prefer else []) + list(DONORS):
        root = B / name
        if (root / "models.pak").is_file() and any(n == MODEL for _c, n, _f in cm.read_tagindex((root / "tagindex.bin").read_bytes())):
            return root
    raise SystemExit(f"ff-terminal: no built donor map carries {MODEL} (build a10 or d40 first)")


def apply(root: Path, donor: Path) -> dict:
    """Copy (or repair) the terminal into the built map at root. Returns a report dict."""
    tags = cm.read_tagindex((root / "tagindex.bin").read_bytes())
    by_name = {}
    for i, (cls, name, _flags) in enumerate(tags):
        by_name.setdefault((cls, name), i)
    models = cm.read_models((root / "models.pak").read_bytes())
    bitmaps = cm.read_bitmaps((root / "bitmaps.pak").read_bytes())
    model_ids = {t for t, _b in models}
    have_bitmap = {r[0] for r in bitmaps}
    mtag = by_name.get((MODE, MODEL))
    if mtag is not None and mtag in model_ids:   # whole: the row, the blob and every bitmap it names
        blob = dict(models)[mtag]
        missing = [t for _o, t in tag_refs(blob) if t < len(tags) and tags[t][0] == BITM and t not in have_bitmap]
        if not missing:
            return {"map": root.name, "copied": False, "tag": mtag, "note": "the map carries the model already"}
    dtags = cm.read_tagindex((donor / "tagindex.bin").read_bytes())
    dtag = next(i for i, (c, n, _f) in enumerate(dtags) if c == MODE and n == MODEL)
    blob = dict(cm.read_models((donor / "models.pak").read_bytes())).get(dtag)
    if blob is None:
        raise SystemExit(f"ff-terminal: {donor.name} names the model but its models.pak has no row for tag {dtag}")
    dbitmaps = cm.read_bitmaps((donor / "bitmaps.pak").read_bytes())
    rows = list(tags)
    new_ids, added_bitmaps, added_bytes = {}, [], [0]

    def host_id(src: int) -> int:
        if src in new_ids:
            return new_ids[src]
        cls, name, flags = dtags[src]
        hid = by_name.get((cls, name))
        if hid is None:   # a new row: the host lacks it by name
            hid = len(rows)
            rows.append((cls, name, flags))
            by_name[(cls, name)] = hid
        new_ids[src] = hid
        if cls == BITM and hid not in have_bitmap:   # named but without data (a fresh row, or `--only bitmaps` dropped it): the donor's rows under hid
            src_rows = [r for r in dbitmaps if r[0] == src]
            if not src_rows:
                raise SystemExit(f"ff-terminal: {donor.name} bitmaps.pak has no row for {name}")
            bitmaps[:] = [r for r in bitmaps if r[0] != hid]
            for r in src_rows:
                bitmaps.append((hid,) + tuple(r[1:]))
                added_bytes[0] += len(r[8])
            have_bitmap.add(hid)
            added_bitmaps.append(name)
        return hid

    out = bytearray(blob)
    for off, src in tag_refs(blob):
        struct.pack_into("<I", out, off, host_id(src))
    model_tag = mtag
    if model_tag is None:
        model_tag = len(rows)
        rows.append((MODE, MODEL, dtags[dtag][2]))
    if model_tag >= 65536:
        raise SystemExit(f"ff-terminal: {root.name} tag {model_tag} does not fit 16 bits")
    # replace by id (never a second row of one id), and drop what an earlier copy appended that the tagindex no longer names (a regenerated tagindex)
    models = [(t, b) for t, b in models if t != model_tag and (t < len(tags) or (t < len(rows) and rows[t][0] in (MODE, b"2dom")))]
    bitmaps = [r for r in bitmaps if r[0] < len(tags) or (r[0] < len(rows) and rows[r[0]][0] == BITM)]
    if len(models) + 1 > 1024:
        raise SystemExit(f"ff-terminal: {root.name} models.pak would hold {len(models) + 1} models (the runtime reads at most 1024)")
    models.append((model_tag, bytes(out)))
    (root / "models.pak").write_bytes(cm.write_models(models))
    (root / "bitmaps.pak").write_bytes(cm.write_bitmaps(bitmaps))
    (root / "tagindex.bin").write_bytes(cm.write_tagindex(rows))
    return {"map": root.name, "copied": True, "tag": model_tag, "from": donor.name, "new_rows": len(rows) - len(tags),
            "bitmaps_added": added_bitmaps, "bitmap_bytes": added_bytes[0], "repaired": mtag is not None}


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    name = argv[argv.index("--map") + 1] if "--map" in argv else None
    if not name:
        raise SystemExit("usage: ff_terminal_model.py --map <map> [--from a10]")
    prefer = argv[argv.index("--from") + 1] if "--from" in argv else None
    root = B / name
    report = apply(root, donor_root(prefer))
    (root / "ff_terminal.json").write_text(json.dumps(report, indent=1), encoding="utf-8")   # PC only (build_map.PC_ONLY_SUFFIXES)
    if report["copied"]:
        print(f"ff-terminal: {name}: {MODEL} copied from {report['from']} as tag {report['tag']} ({report['new_rows']} new tag rows, "
              f"bitmaps {', '.join(report['bitmaps_added']) or 'none new'}, {report['bitmap_bytes']} bytes)")
    else:
        print(f"ff-terminal: {name}: {report['note']} (tag {report['tag']})")


if __name__ == "__main__":
    main()
