#!/usr/bin/env python3
"""Per-BSP object placement lists for the viewer: which model goes where.

  python tools/assets/convert_placements.py [--map a10]

Reads the scenario's scenery / biped / vehicle / equipment / weapon / machine / control / light fixture placements, resolves each
palette entry to the object tag's `model` dependency (-> models.pak) and keeps the placements that lie inside the BSP's render
chunks (bsp/<name>.dcb).  Output: assets_build/<map>/bsp/<name>.pl
  'DCPL' | count u32 | count x 32 bytes: model_tag_index u32, x y z f32, yaw pitch roll f32 (radians), kind u8, pad 3
kind: 0 scenery, 1 biped, 2 vehicle, 3 equipment, 4 weapon, 5 machine, 6 control, 7 light fixture
Placements are at rest pose (no animation): nodes are not posed, vertices are used as stored."""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402
import sfx_areas as sa  # noqa: E402  (chunk_boxes: placement-in-BSP test)

KINDS = [("scenery", "scenery palette"), ("bipeds", "biped palette"), ("vehicles", "vehicle palette"),
         ("equipment", "equipment palette"), ("weapons", "weapon palette"), ("machines", "machine palette"),
         ("controls", "control palette"), ("light fixtures", "light fixture palette")]


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    root = ht.ROOT / "assets_build" / name
    m = ht.load_map(name)
    scn = m.find("scnr")[0].node
    models = {t.index for t in m.find("mode")}
    palettes = {}
    for _, pk in KINDS:
        row = []
        for e in scn[pk]:
            dep = e["name"]
            obj = dep.tag.node if dep else None
            model = obj["model"].tag.index if obj is not None and "model" in obj and obj["model"] else None
            row.append(model if model in models else None)
        palettes[pk] = row
    total = 0
    for entry in scn["structure bsps"]:
        short = entry["structure bsp"].path.split("\\")[-1]
        lo, hi = sa.chunk_boxes(root / "bsp" / f"{short}.dcb")
        rows = []
        for kind, (obj, pk) in enumerate(KINDS):
            for p in scn[obj]:
                t = p["type"]
                model = palettes[pk][t] if 0 <= t < len(palettes[pk]) else None
                if model is None:
                    continue
                pos = np.array(p["position"], np.float32)
                if not ((lo - 0.5 <= pos) & (pos <= hi + 0.5)).all(1).any():
                    continue
                yaw, pitch, roll = p["rotation"]
                rows.append(struct.pack("<I6fB3x", model, *pos, yaw, pitch, roll, kind))
        (root / "bsp" / f"{short}.pl").write_bytes(b"DCPL" + struct.pack("<I", len(rows)) + b"".join(rows))
        total += len(rows)
        print(f"{short:10} {len(rows):4} placements, {len({r[:4] for r in rows}):3} models")
    print("total", total)


if __name__ == "__main__":
    main(sys.argv[1:])
