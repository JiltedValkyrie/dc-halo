"""F-TORCH-BUMP-B40 (#455, her order 2026-11-20 after the torch walk demo on real hardware): the maps whose BSP floors and walls take a live PVR bump
layer lit by the flashlight (level.c TORCH_BUMP), and the bump maps that go live there with their side. DEPARTURE: reopens F-BUMP-REMOVE for the listed maps.

OFF unless the bake runs with DCE_TORCH_BUMP=1 in the environment: without it every function here answers "nothing", and every map bakes as before.
With it, for a listed map only:
  convert_bitmaps.py  the listed bump maps are made at their side here (not BUMP_SIDE), and the base pictures paired with them keep their clean colour
                      (no baked relief: the live bump is the relief);
  convert_bsp.py      a senv material whose bump map is listed gets the bump as a detail layer in its free slot (its detail maps stay); a bump map that is
                      not listed gets no layer.
DCE_TORCH_BUMP=layers (her NORMAL MAPS row on Balanced, Lead 2026-11-20): the bump maps and the senv detail layer as above, but the base pictures KEEP their baked relief,
so a bake of this kind draws byte for byte as today with the torch bump pass off, and the live bump adds on top when NORMAL MAPS is on (the record says "layers").
The game image must be built with TORCH_BUMP=1 for the same maps, or (mode 1) the clean pictures are drawn with no relief at all. So the switch is kept in the bake
record: each converter writes what it baked a listed map with into assets_build/<map>/bake_record.json ("torch_bump": {"bitmaps": "1", "bsp": "1"}; note()),
and `make disc` refuses an image whose TORCH_BUMP is not what every listed map was baked with (check(); `python tools/assets/torch_bump.py --check 0|1`).
A record without the key (a bake from before this switch) reads as "0".
The lean set (240 KB of VRAM at most, 98 % of b40's bumped triangles): seven metal maps at 128, the two cliff maps at 64 (they repeat 3 to 12 times)."""
import json
import os
import sys
from pathlib import Path

MAPS = {
    "b40": {
        r"levels\b30\bitmaps\metal flat generic bump": 128,
        r"levels\b30\bitmaps\metal strips narrow bump": 128,
        r"levels\b30\bitmaps\metal strips wide 1 bump": 128,
        r"levels\b30\bitmaps\metal panels generator bump": 128,
        r"levels\b30\bitmaps\metal plate floor bump": 128,
        r"levels\b30\bitmaps\metal strips wide bump": 128,
        r"levels\b40\bitmaps\b40_metal panels generator bump": 128,
        r"levels\b40\bitmaps\b40_cliff_wall_bump": 64,
        r"levels\b40\bitmaps\b40_cliff_snow_bump": 64,
    },
}


def mode():
    """"0" (off), "1" (clean base pictures, the live bump is the relief) or "layers" (baked relief kept, the live bump on top)."""
    v = os.environ.get("DCE_TORCH_BUMP")
    return v if v in ("1", "layers") else "0"


def enabled():
    return mode() != "0"


def keeps_relief():
    """True in "layers" mode: the base pictures keep the relief baked from their bump map."""
    return mode() == "layers"


def listed(map_id):
    """True when this map takes the torch bump in this bake."""
    return enabled() and map_id in MAPS


RECORD = "bake_record.json"   # tools/verify_build_inputs.py RECORD: its record_step reads the file and keeps every key it does not own
KEY = "torch_bump"
PARTS = ("bitmaps", "bsp")


def _read(map_dir):
    try:
        return json.loads((Path(map_dir) / RECORD).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def note(map_id, map_dir, part):
    """After a converter wrote a listed map's output (`part`: "bitmaps" or "bsp") into map_dir: what the switch was, into the bake record. A map that is not in
    MAPS is not touched: its record stays byte for byte."""
    if map_id not in MAPS:
        return
    rec = _read(map_dir)
    rec.setdefault(KEY, {})[part] = mode()
    tmp = Path(map_dir) / (RECORD + ".tmp")
    tmp.write_text(json.dumps(rec, indent=1, sort_keys=True) + "\n", encoding="utf-8")
    tmp.replace(Path(map_dir) / RECORD)


def check(want, built):
    """The problems of building an image with TORCH_BUMP = want ("0" or "1") from the bakes under `built` (assets_build): one line each, none = fine.
    A listed map that was never baked is no problem with "0" (nothing to draw wrong) and one with "1" (the pass would find no layer)."""
    want = "1" if str(want) == "1" else "0"   # the image switch is a compile flag: a "layers" bake is built with TORCH_BUMP=1 too
    problems = []
    for map_id in sorted(MAPS):
        map_dir = Path(built) / map_id
        if not map_dir.is_dir():
            if want == "1":
                problems.append(f"{map_id}: TORCH_BUMP=1 but the map is not baked. Fix: bake {map_id} (bitmaps + bsp) with DCE_TORCH_BUMP=1")
            continue
        got = _read(map_dir).get(KEY, {})
        for part in PARTS:
            if (got.get(part, "0") != "0") != (want == "1"):
                problems.append(f"{map_id}: {part} was baked with DCE_TORCH_BUMP={got.get(part, '0')}, this image is built with TORCH_BUMP={want}. "
                                f"Fix: rebake {map_id} {part} with DCE_TORCH_BUMP={want}" + (" (unset)" if want == "0" else "") + f", or build with TORCH_BUMP={got.get(part, '0')}")
    return problems


def side(map_id, bump_path):
    """The side a bump map is made at for this map, or None (not listed, or the switch is off)."""
    if not listed(map_id) or not bump_path:
        return None
    return MAPS[map_id].get(bump_path.lower())


if __name__ == "__main__":
    if len(sys.argv) >= 3 and sys.argv[1] == "--check":
        bad = check(sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else Path(__file__).resolve().parents[2] / "assets_build")
        for line in bad:
            print("torch bump:", line)
        sys.exit(1 if bad else 0)
    sys.exit("usage: torch_bump.py --check 0|1 [assets_build]")
