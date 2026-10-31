#!/usr/bin/env python3
"""The CHIEF tuning room's room light table (src/level.c chief_rooms): the object light a Chief standing in a scene takes, from the shipped .dcl grids.

  python tools/assets/chief_room_lights.py [assets_build]   # prints the C initialisers (paste into level.c chief_rooms)

Each room is a scene's cutscene flag (the position OpenCE teleports the Chief to), the BSP whose object light grid covers it, and the sample the game takes there:
export_object_lights.grid_object (the python twin of objlight_object, OpenCE lights_prepare_for_object_static :2574-2693, five points of the bounding sphere;
a miss gives the BSP's default lighting, as the game does). The sphere is the Chief's about: centre 0.55 wu over his feet, radius 0.5 wu (HYPOTHESIS: the game
takes the model box's centre and half diagonal, level.c object_sphere). Needs assets_build/<map>/bsp/*.dcl and assets_build/<map>/campaign/inventory.json
(a map build); nothing is written.
"""
import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_object_lights as eol  # noqa: E402

ROOMS = (   # (name, map, bsp, cutscene flag, why)
    ("x20 BRIDGE", "a10", "a10b", "chief_basea10", "the x20 handover, the Chief at the bridge"),
    ("a30 BRIDGE", "a30", "a30_a", "chief_push_base", "cutscene_bridge: object_teleport chief chief_push_base (the grid has no floor there: the BSP's default lighting)"),
    ("a10 CRYO", "a10", "a10a", "player0_x10_base", "the x10 cryo bay, the player's base"),
    ("x30 LIFEPOD", "a10", "a10g", "chief_x30_base", "the x30 lifepod dock"),
)
CENTRE_Z = 0.55
RADIUS = 0.5


def unit(v):
    n = math.sqrt(sum(c * c for c in v))
    return tuple(c / n for c in v) if n > 1e-9 else tuple(v)


def room_light(build, mp, bsp, flag):
    inventory = json.loads((build / mp / "campaign" / "inventory.json").read_text(encoding="utf-8"))
    pos = next(f["position"] for f in inventory["cutscene flags"] if f["name"] == flag)
    grid = eol.parse_dcl((build / mp / "bsp" / f"{bsp}.dcl").read_bytes())
    return pos, eol.grid_object(grid, (pos[0], pos[1], pos[2] + CENTRE_Z), RADIUS, False)


def c_row(name, why, pos, light):
    f3 = lambda v: "{ " + ", ".join(f"{x:.3f}f" for x in v) + " }"
    l0d, l1d = unit(light["l0dir"]), unit(light["l1dir"])
    return (f"    /* {name}: {why} (flag at {pos[0]:.1f} {pos[1]:.1f} {pos[2]:.1f}) */\n"
            f"    {{ {f3(light['ambient'])}, {f3(light['l0col'])}, {f3(l0d)}, {f3(light['l1col'])}, {f3(l1d)}, {f3(light['tint'])}, {f3(l0d)}, {{ 0.0f, 0.0f, 0.0f }} }},")


def main():
    build = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "assets_build"
    for name, mp, bsp, flag, why in ROOMS:
        pos, light = room_light(build, mp, bsp, flag)
        print(c_row(name, why, pos, light))


if __name__ == "__main__":
    main()
