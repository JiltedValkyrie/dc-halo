#!/usr/bin/env python3
"""A shipped disc must carry the files of OpenCE's biped mover for every BSP of every map (K2-C3).

The player and the actors walk on src/bipmove.c over the BSP's collision features (bsp/<name>.dcm, tools/assets/collision_features.py) and, for a map with placed scenery
collision, over campaign/objfeat.pak. src/actor_mover.c amove_load() declines the mover (one printf line, then the FALLBACK mover) when the .dcm is missing, stale or does not
match its .dcc, and src/level.c declines it when objcoll.pak has parts but objfeat.pak is missing or stale. The fallback mover has NO step-up and no edge climb: it cannot leave the
a30 start pod (the rim is only a feature of the OpenCE mover) and stops on the extended torpedo bridge (docs/PERF_NOTES.md "K2-C3"). It exists for a short heap at run time, not for a
disc, so a missing or stale file is a BUILD failure:

    python tools/assets/mover_files.py assets_build/<map> [...]       exit 1 with the problems listed

`problems(bsp_dir, campaign_dir)` mirrors the runtime checks (bipmove.c init_tables, actor_mover.c read_rows, objcoll.c objcoll_load_features); `require` raises ValueError.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import collision_features as cf  # noqa: E402
import convert_object_collision as coc  # noqa: E402

MAX_KINDS = 40        # src/actor_mover.c MAX_KINDS
MAX_VARIANTS = 64     # src/actor_mover.c MAX_VARIANTS
DCC_HEAD = struct.Struct("<4sIII")   # DCCB, version, node_count, plane_count (src/bipmove.c bipmove_part_init)


def dcm_problems(dcc, dcm):
    """Why `dcm` (next to `dcc`) would make amove_load decline: [] when it would load."""
    if not dcm.is_file():
        return [f"{dcm.name}: missing (the OpenCE mover cannot load; the fallback mover cannot leave the a30 start pod)"]
    data, raw = dcm.read_bytes(), dcc.read_bytes()
    if len(raw) < DCC_HEAD.size or raw[:4] != b"DCCB":
        return [f"{dcc.name}: not a DCCB collision file"]
    _, version, nodes, planes = DCC_HEAD.unpack_from(raw, 0)
    if len(data) < 4 + 4 * cf.HEADER_WORDS or data[:4] != cf.MAGIC:
        return [f"{dcm.name}: not a DCMF file"]
    h = dict(zip(cf.H, struct.unpack_from(f"<{cf.HEADER_WORDS}I", data, 4)))
    out = []
    if h["version"] != cf.VERSION:
        out.append(f"{dcm.name}: version {h['version']}, the runtime reads {cf.VERSION} (rebuild with tools/assets/convert_collision.py)")
    if h["file_size"] != len(data):
        out.append(f"{dcm.name}: header says {h['file_size']} bytes, the file has {len(data)} (truncated?)")
    if h["dcc_nodes"] != nodes or h["dcc_planes"] != planes:
        out.append(f"{dcm.name}: built for {h['dcc_nodes']} nodes / {h['dcc_planes']} planes, {dcc.name} has {nodes} / {planes} (stale)")
    # actor_mover.c read_rows: the phys section must be exactly the head + the player information + the rows + the variant pairs
    off, size = h["off_phys"], h["phys_bytes"]
    if not size or off + size > len(data) or size < cf.PHYS_HEAD:
        out.append(f"{dcm.name}: no biped rows (phys section absent)")
    else:
        count, row_size, _, variants = struct.unpack_from("<4I", data, off)
        need = cf.PHYS_HEAD + cf.PHYS_PLAYER_BYTES + count * row_size + variants * 8
        if not 1 <= count <= MAX_KINDS or variants > MAX_VARIANTS or need != size:
            out.append(f"{dcm.name}: biped rows {count} x {row_size} B + {variants} variants need {need} B, the section is {size} (an older layout: rebuild)")
    return out


def objfeat_problems(campaign):
    """objcoll.pak with parts needs a usable objfeat.pak of the same part count (objcoll.c objcoll_load_features)."""
    pak, feat = campaign / "objcoll.pak", campaign / "objfeat.pak"
    if not pak.is_file():
        return []
    try:
        parts = sum(len(model[3]) for model in coc.read_pak(pak.read_bytes()))
    except (ValueError, struct.error) as error:
        return [f"objcoll.pak: unreadable ({error})"]
    if not parts:
        return []
    if not feat.is_file():
        return [f"objfeat.pak: missing, objcoll.pak has {parts} scenery collision parts (the OpenCE mover would be declined: rebuild with convert_object_collision.py)"]
    try:
        have = len(coc.read_feature_pak(feat.read_bytes()))
    except (ValueError, struct.error) as error:
        return [f"objfeat.pak: unreadable ({error})"]
    return [] if have == parts else [f"objfeat.pak: {have} parts, objcoll.pak has {parts} (stale)"]


def problems(bsp_dir, campaign_dir=None):
    """Every problem of a map's mover files; each .dcc needs its .dcm."""
    bsp_dir = Path(bsp_dir)
    out = []
    dccs = sorted(bsp_dir.glob("*.dcc"))
    if not dccs:
        out.append(f"{bsp_dir}: no .dcc collision files")
    for dcc in dccs:
        out += [f"{bsp_dir.parent.name}/bsp/{p}" for p in dcm_problems(dcc, dcc.with_suffix(".dcm"))]
    if campaign_dir is not None:
        out += [f"{bsp_dir.parent.name}/campaign/{p}" for p in objfeat_problems(Path(campaign_dir))]
    return out


def require(bsp_dir, campaign_dir=None):
    """Raise ValueError (a hard build failure) when a BSP of the map has no usable OpenCE mover file."""
    found = problems(bsp_dir, campaign_dir)
    if found:
        raise ValueError("OpenCE mover files missing or stale (a disc without them runs the fallback mover, which cannot leave the a30 start pod):\n  " + "\n  ".join(found))


def main(argv):
    status = 0
    for arg in argv or []:
        root = Path(arg)
        found = problems(root / "bsp", root / "campaign")
        for line in found:
            print(line)
        print(f"{root}: {'FAILED' if found else 'ok'}")
        status |= bool(found)
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
