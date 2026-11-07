#!/usr/bin/env python3
"""Evidence for the shot volume numbers compiled into src/gameplay.c (pill_defs, GP_FLOOD_ELITE_FORM_TOP).

  python tools/assets/probe_head_volumes.py [MAP...]        (default: a10 a30 a50 c10 c20)

OpenCE tests a shot against the unit's collision model (physics/collisions.c collision_model_test_vector, the model's regions), which stands as tall as the
drawn model: `top` here is the highest vertex of the biped's collision model in the bind pose. The damage material is read at the struck z
(objects/damage.c:1238-1268, _damage_material_head_bit); weapons.bin's height bands (export_weapons.py Bodies) are fractions of the bipd `standing collision
height` (`ref`). The head region's bind pose box is printed for reference (x forward). tests/test_head_volume.py asserts the constants against these numbers.
"""
import gc
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402
import export_weapons as ew  # noqa: E402

# gameplay.h kind -> the biped tag whose numbers the kind takes (the commonest unit of the kind)
UNITS = {
    "GP_CREW": "characters\\crewman\\crewman",
    "GP_MARINE": "characters\\marine\\marine",
    "GP_GRUNT": "characters\\grunt\\grunt",
    "GP_JACKAL": "characters\\jackal\\jackal",
    "GP_ELITE": "characters\\elite\\elite",
    "GP_HUNTER": "characters\\hunter\\hunter",
    "GP_FLOODCOMBAT": "characters\\floodcombat_human\\floodcombat_human",
    "GP_CARRIER": "characters\\floodcarrier\\floodcarrier",
    "FLOOD_ELITE_FORM": "characters\\floodcombat elite\\floodcombat elite",
}


def facts(m, path):
    """(standing collision height, collision model top, head box or None) of one biped tag of the map."""
    tag = next((t for t in m.find("bipd") if t.path.lower() == path.lower()), None)
    if tag is None:
        return None
    unit = tag.node
    coll_dep = unit["collision model"]
    coll = coll_dep.tag.node
    triangles = ew.bind_triangles(unit, coll)
    points = [p for _, t in triangles for p in t]
    heads = {i for i, mat in enumerate(coll["materials"]) if int(mat["flags"]) & 1}
    head_points = [p for mat, t in triangles if mat in heads for p in t]
    box = [(min(p[k] for p in head_points), max(p[k] for p in head_points)) for k in range(3)] if head_points else None
    return float(unit["standing collision height"]), max(p[2] for p in points), box


def collect(maps):
    out = {}
    for name in maps:
        try:
            m = ht.load_map(name)
        except Exception:   # no ISO / config on this machine
            continue
        for key, path in UNITS.items():
            if key not in out:
                f = facts(m, path)
                if f:
                    out[key] = f
        del m   # a map is hundreds of MB: one at a time
        gc.collect()
    return out


def main(argv):
    maps = argv[1:] or ["a10", "a30", "a50", "c10", "c20"]
    for key, (ref, top, box) in collect(maps).items():
        head = "" if box is None else "  head box " + " ".join(f"{lo:.3f}..{hi:.3f}" for lo, hi in box)
        print(f"{key:18s} ref {ref:.2f}  top {top:.3f}{head}")


if __name__ == "__main__":
    main(sys.argv)
