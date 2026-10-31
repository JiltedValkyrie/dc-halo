#!/usr/bin/env python3
"""The per-BSP RAM degrade ladder (docs/archive/campaign/RAM_DEGRADE_LADDER.md): a tight BSP sheds OUR additions by data, never gameplay.

  python tools/assets/ram_ladder.py [map ...]      print each BSP's steps and the main RAM they free (needs the built map)

tools/assets/ram_ladder.json: {"version": 1, "maps": {"a30": {"a30_a": ["light_grid"]}}}.  A BSP that is not listed degrades nothing.
Only steps with working code are accepted (an unknown name is an error, not a silent no-op):

  light_grid   the BSP's object light grid, bsp/<name>.dcl, is not staged (src/level.c: the file is optional, objects get default_object_lighting).

The converters read this through skipped_suffixes() (build_map.py stage_map); campaign_floor.py subtracts the freed bytes and prints the steps.
The Chief's body is NOT a step on a map with vehicles (it is the seated driver, src/ram_policy.h); the shadow proxy rows are already taken at run time only
when the reserve stays free (level.c shadow_proxy_attach), so they are not a step either until a map needs them gone by data.
"""
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = Path(__file__).resolve().with_name("ram_ladder.json")
STEPS = {"light_grid": (".dcl",)}   # step -> the bsp/<name><suffix> files it keeps off the disc


def load(path=None):
    """{map: {bsp: [step, ...]}}; raises ValueError on a bad version, an unknown step or a repeated step."""
    data = json.loads(Path(path or MANIFEST).read_text(encoding="utf-8"))
    if data.get("version") != 1:
        raise ValueError("ram_ladder.json: version must be 1")
    maps = data.get("maps", {})
    for name, bsps in maps.items():
        for bsp, steps in bsps.items():
            if not isinstance(steps, list) or len(set(steps)) != len(steps):
                raise ValueError(f"ram_ladder.json: {name}/{bsp}: steps must be a list without repeats")
            for step in steps:
                if step not in STEPS:
                    raise ValueError(f"ram_ladder.json: {name}/{bsp}: unknown step {step!r} (known: {', '.join(sorted(STEPS))})")
    return maps


def steps_of(map_name, bsp, manifest=None):
    return list((manifest if manifest is not None else load()).get(map_name, {}).get(bsp, []))


def skipped_suffixes(map_name, bsp, manifest=None):
    """The bsp/<bsp><suffix> files stage_map leaves out for this BSP."""
    return {suffix for step in steps_of(map_name, bsp, manifest) for suffix in STEPS[step]}


def freed_bytes(src, map_name, bsp, manifest=None):
    """Main RAM the BSP's steps keep free, from the built files in src (assets_build/<map>)."""
    total = 0
    for suffix in skipped_suffixes(map_name, bsp, manifest):
        f = Path(src) / "bsp" / f"{bsp}{suffix}"
        total += f.stat().st_size if f.exists() else 0
    return total


def main(argv):
    manifest = load()
    for name in argv or sorted(manifest):
        for bsp, steps in sorted(manifest.get(name, {}).items()):
            print(f"{name} {bsp:14} {', '.join(steps):24} frees {freed_bytes(ROOT / 'assets_build' / name, name, bsp, manifest):8d} B")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
