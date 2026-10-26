#!/usr/bin/env python3
"""Stage a Halo 2 map's arena files into a FIREFIGHT / OUTPOST host folder (H2b P5; Halo: DCE DEPARTURE, no OpenCE counterpart).

  python tools/assets/stage_h2_arena.py <convert_h2bsp.py output folder> <host folder> [--bsp lockout] [--check]

The arena of a Halo 2 map is a BSP of the HOST map's disc folder (src/level.c firefight_bsp_arena_find: /cd/<host or ffc40>/bsp/<name>.dcb, the enemies, weapons,
sound and sky come from the host's tags). So the converter's output goes into that folder:
  <name>.dcb .dco .dcn .dcc   -> <host>/bsp/                     as they are
  <name>.dcm                  -> <host>/bsp/, its biped physics section replaced by the HOST's (the OpenCE mover reads the bipeds' radius, height and slopes and the
                                 player's speeds there; a Halo 2 level has no such tags). The host's own .dcm is the source: any <host>/bsp/*.dcm (the rows are per map)
  <name>.h2bm                 -> merged into <host>/bitmaps.pak: the texture entries (synthetic tag ids, convert_h2bsp.py --tag-base) are appended; every host
                                 entry keeps its bytes, only the table grows (and every blob offset moves by the table's growth)
It refuses a tag id the host already uses and a host with more tags than the first Halo 2 id (the BSP material names its base bitmap by that u32; level.c find_entry
matches it against the pak). Nothing is deleted; an existing <name>.* file or a merged pak is overwritten only with --force (a re-stage of the same arena)."""
import argparse
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import collision_features as cf  # noqa: E402

ENTRY = struct.Struct("<IIIHHHBBBBH8x")   # tag, offset, size, orig w, orig h, side, fmt, flags, mips, data index, height (convert_bitmaps.py pack_pak)
BSP_SUFFIXES = (".dcb", ".dco", ".dcn", ".dcc")


def read_pak(data: bytes):
    if data[:4] != b"DCBM":
        raise ValueError("not a DCBM bitmaps pak")
    count = struct.unpack_from("<I", data, 4)[0]
    return [list(ENTRY.unpack_from(data, 8 + 32 * i)) for i in range(count)]


def merge_bitmaps(host: bytes, h2: bytes) -> bytes:
    """host pak + the entries of the Halo 2 pak: the host's bytes unchanged (offsets moved by the table's growth), the new blobs after them."""
    he, ne = read_pak(host), read_pak(h2)
    used = {e[0] for e in he}
    clash = sorted(used & {e[0] for e in ne})
    if clash:
        raise ValueError(f"tag ids {clash[:5]} are in the host's bitmaps.pak already: convert again with another --tag-base")
    old_hdr = (8 + 32 * len(he) + 31) & ~31
    new_hdr = (8 + 32 * (len(he) + len(ne)) + 31) & ~31
    h2_hdr = (8 + 32 * len(ne) + 31) & ~31
    body = bytearray(host[old_hdr:])
    while len(body) % 32:
        body.append(0)
    base = new_hdr + len(body)
    rows = [e[:1] + [e[1] - old_hdr + new_hdr] + e[2:] for e in he]
    rows += [e[:1] + [base + e[1] - h2_hdr] + e[2:] for e in ne]
    body += h2[h2_hdr:]
    out = bytearray(b"DCBM" + struct.pack("<I", len(rows)))
    for r in rows:
        out += ENTRY.pack(*r)
    out += b"\0" * (new_hdr - len(out))
    return bytes(out + body)


def splice_phys(dcm: bytes, phys: bytes) -> bytes:
    """The .dcm with its biped physics section (the last section: collision_features.encode) replaced by `phys`."""
    d = cf.Dcm(dcm)
    h = dict(d.h)
    head = dcm[:h["off_phys"]]
    body = bytearray(head + phys)
    while len(body) % 4:
        body.append(0)
    words = list(struct.unpack_from(f"<{cf.HEADER_WORDS}I", dcm, 4))
    words[cf.H.index("file_size")] = len(body)
    words[cf.H.index("phys_bytes")] = len(phys)
    struct.pack_into(f"<{cf.HEADER_WORDS}I", body, 4, *words)
    return bytes(body)


def host_phys(host: Path) -> bytes:
    """The biped physics section of the first .dcm in <host>/bsp (every BSP of a map carries the same rows)."""
    for p in sorted((host / "bsp").glob("*.dcm")):
        d = cf.Dcm(p.read_bytes())
        if d.h["phys_bytes"]:
            return d.data[d.h["off_phys"]:d.h["off_phys"] + d.h["phys_bytes"]]
    raise ValueError(f"{host}/bsp has no .dcm with biped rows: stage the host map first")


def stage(src: Path, host: Path, name: str, force: bool = False, objects: bool = False) -> dict:
    """Stage `name` from the converter output `src` into the host folder. objects: the variant with the placed scenery, machines and crates (<name>.objects.{dcb,dco,dcn,h2bm}, convert_h2bsp.py
    --objects) instead of the plain level; the collision files are the same either way. The staged files are named <name>.* in both cases."""
    src, host = Path(src), Path(host)
    out = {}
    stem = name + (".objects" if objects else "")
    if not force and (host / "bsp" / (name + ".dcb")).exists():
        raise FileExistsError(f"{host}/bsp/{name}.dcb exists: --force to stage the arena again")
    phys = host_phys(host)
    check_tag_ids(host, src / f"{stem}.h2bm")
    merged = None
    if (src / f"{stem}.h2bm").exists():
        pak = host / "bitmaps.pak"
        if not pak.exists():
            raise FileNotFoundError(f"{pak}: the host has no bitmaps.pak")
        merged = merge_bitmaps(pak.read_bytes(), (src / f"{stem}.h2bm").read_bytes()) if not force or not _already(pak, src / f"{stem}.h2bm") else None
    own = lambda s: stem if s in (".dcb", ".dco", ".dcn") or (objects and (src / f"{stem}{s}").exists()) else name   # the objects variant brings its own .dcc / .dcm when it has them (convert_h2bsp.py --objects)
    missing = [own(s) + s for s in BSP_SUFFIXES + (".dcm",) if not (src / (own(s) + s)).exists()]
    if missing:   # nothing is written unless every file is there: the host offers an arena on its .dcb alone, so a lone .dcb would be a load failure
        raise FileNotFoundError(f"{src}: converter output incomplete, missing {', '.join(missing)}")
    (host / "bsp").mkdir(parents=True, exist_ok=True)
    for s in BSP_SUFFIXES:
        shutil.copyfile(src / (own(s) + s), host / "bsp" / (name + s))
        out[name + s] = (host / "bsp" / (name + s)).stat().st_size
    dcm = splice_phys((src / f"{own('.dcm')}.dcm").read_bytes(), phys)
    (host / "bsp" / f"{name}.dcm").write_bytes(dcm)
    out[f"{name}.dcm"] = len(dcm)
    if merged is not None:
        (host / "bitmaps.pak").write_bytes(merged)
        out["bitmaps.pak"] = len(merged)
    return out


def check_tag_ids(host: Path, h2bm: Path):
    """The Halo 2 tag ids must lie above the host's own tags (its tagindex.bin count) and under 65536 (a detail layer keeps 16 bits of the id)."""
    if not h2bm.exists() or not (host / "tagindex.bin").exists():
        return
    ids = [e[0] for e in read_pak(h2bm.read_bytes())]
    count = struct.unpack_from("<I", (host / "tagindex.bin").read_bytes(), 4)[0]
    if ids and (min(ids) < count or max(ids) >= 65536):
        raise ValueError(f"Halo 2 tag ids {min(ids)}..{max(ids)} against the host's {count} tags: convert again with --tag-base {count + 1000}")


def _already(pak: Path, h2bm: Path) -> bool:
    """A re-stage: the host's pak already holds this arena's tag ids (same set), so it is left as it is."""
    have = {e[0] for e in read_pak(pak.read_bytes())}
    new = {e[0] for e in read_pak(h2bm.read_bytes())}
    return new <= have


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("src", help="the folder convert_h2bsp.py wrote")
    ap.add_argument("host", help="the host's staged folder (disc/c40, disc/ffc40, ...)")
    ap.add_argument("--bsp", default=None, help="the arena's name (default: the only <name>.dcb in src)")
    ap.add_argument("--force", action="store_true")
    ap.add_argument("--objects", action="store_true", help="the variant with the placed scenery, machines and crates (convert_h2bsp.py --objects)")
    a = ap.parse_args(argv)
    src = Path(a.src)
    name = a.bsp or next(p.stem for p in src.glob("*.dcb"))
    for k, v in stage(src, Path(a.host), name, a.force, a.objects).items():
        print(f"  {k}: {v / 1024:.0f} KB")


if __name__ == "__main__":
    main()
