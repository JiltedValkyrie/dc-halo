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
The lean set (240 KB of VRAM at most, 98 % of b40's bumped triangles): seven metal maps at 128, the two cliff maps at 64 (they repeat 3 to 12 times).
F-TORCH-BUMP-ROLLOUT (her GO 2026-11-21): a10 and d40 join. Their senv materials already carry the normal map layer in the baked BSP (the Pillar of Autumn rule of convert_bsp.py detail_layers), so
only the normal map bitmaps change side and the list below decides which layers are drawn. Her order 2026-11-21: wherever a normal map is used, the baked relief is REPLACED by the clean picture:
every listed map (b40, a10, d40) baked mode "1" (clean base; the live normal map is the relief). F-RELIEF-BAKE-B21 (her order 2026-11-22) reverses it: MODES puts every listed map on "layers" (the baked relief stays, the live normal map lights on top); a clean base ("1") is back only for a map taken out of MODES.
DCE_TORCH_BUMP=layers still forces layers on every listed map. FROZEN: bump maps a listed map must keep drawing exactly as before (a10's monitors screen, F78 / F82): never listed, never dropped by the "only the
listed bump maps" rule of convert_bsp.py. The step stamps do not key on DCE_TORCH_BUMP: switch the mode with DCE_STEP_STAMPS=off for the bitmaps and bsp steps."""
import json
import os
import sys
from pathlib import Path

# F-TORCH-C (#455, her order 2026-11-22: "All maps on the C list now"): these are the normal maps level.c torch_c_list lights (the same tags, tests/test_torch_c.py checks them against assets_build/<map>/bitmaps.json
# where it exists). A normal map that is not here gets no layer and its base picture keeps the baked relief (the clean base only where C lights it). Ranked by the census's share of the baked triangles (strip index count
# under each layer, tools tex_census BUMP_LAYERS); the cut is the VRAM: 20 KB a material (5 grey maps), 32 KB on b40 (one free palette bank), against the old upload of the listed maps (32 KB at 128 px, 8 KB at 64).
MAPS = {
    # the whole baked set (steel 38.9 %, tech rack plate 30.4, panel strip 23.6, panel generic 7.1 of the triangles) + the frozen monitors screen's nav walls (3276, drawn by C as walls, her 11-22) = 5 x 20 KB against 136 KB uploaded
    "a10": {
        r"levels\a10\bitmaps\steel bump": 128,
        r"levels\a10\bitmaps\tech rack plate bump": 128,
        r"levels\a10\bitmaps\panel strip bump": 128,
        r"levels\a10\bitmaps\panel generic bump": 128,
    },
    # tech rack plate 29.0 %, steel 27.9, panel strip 21.0, large lt steel 8.5, panel generic 6.5 = 92.9 % of the triangles; burn panel scuff 4.1 and poa-tile 3.0 keep their baked relief. 5 x 20 KB against 104 KB uploaded
    "d40": {
        r"levels\a10\bitmaps\tech rack plate bump": 128,
        r"levels\a10\bitmaps\steel bump": 128,
        r"levels\a10\bitmaps\panel strip bump": 64,
        r"levels\d40\bitmaps\large lt steel_bump": 64,
        r"levels\a10\bitmaps\panel generic bump": 64,
    },
    # metal flat generic 33.6 %, strips wide 1 16.0, strips narrow 16.0, panels generator 9.3, cliff wall 7.0, cliff snow 6.8, plate floor 4.5 = 93.2 %; strips wide 4.3 and the b40 generator 2.5 keep their baked relief.
    # b40 has ONE free palette bank: 7 x 32 KB = 224 KB against 240 KB uploaded
    "b40": {
        r"levels\b30\bitmaps\metal flat generic bump": 128,
        r"levels\b30\bitmaps\metal strips narrow bump": 128,
        r"levels\b30\bitmaps\metal strips wide 1 bump": 128,
        r"levels\b30\bitmaps\metal panels generator bump": 128,
        r"levels\b30\bitmaps\metal plate floor bump": 128,
        r"levels\b40\bitmaps\b40_cliff_wall_bump": 64,
        r"levels\b40\bitmaps\b40_cliff_snow_bump": 64,
    },
    # bump generic pattern 88.4 % + metal flat generic 11.6 % = 100 % of the listed; 2 x 20 KB against 16 KB uploaded
    "c20": {
        r"levels\c20\bitmaps\bump generic pattern": 64,
        r"levels\b30\bitmaps\metal flat generic bump": 64,
    },
    # a50: covenant plate floor 41.0 %, circuits 31.6 = 72.6 %; the caripace 19.8 and the mothership 7.6 keep their baked relief. 2 x 20 KB against 32 KB uploaded
    "a50": {
        r"levels\a50\bitmaps\covenant plate floor bump": 64,
        r"levels\a50\bitmaps\covenant circuits bump": 64,
    },
    # d20 draws the a50 Covenant pictures under its own tags: plate floor 44.1 %, circuits 30.6 = 74.7 %
    "d20": {
        r"levels\a50\bitmaps\covenant plate floor bump": 64,
        r"levels\a50\bitmaps\covenant circuits bump": 64,
    },
    # b30: panels generator 42.7 %, strips narrow 28.3 = 71.0 %; strips wide 1 and wide (29.0) keep their baked relief
    "b30": {
        r"levels\b30\bitmaps\metal panels generator bump": 64,
        r"levels\b30\bitmaps\metal strips narrow bump": 64,
    },
    # c10: strips narrow 49.3 %, flat generic 25.7 (67 % of the area) = 75.0 %; the generator (25.0) keeps its baked relief
    "c10": {
        r"levels\b30\bitmaps\metal strips narrow bump": 64,
        r"levels\b30\bitmaps\metal flat generic bump": 64,
    },
    # a30: strips narrow 71.0 %, plate floor 29.0 = 100 %
    "a30": {
        r"levels\b30\bitmaps\metal strips narrow bump": 64,
        r"levels\b30\bitmaps\metal plate floor bump": 64,
    },
}
MODES = {m: "layers" for m in MAPS}   # DCE_TORCH_BUMP=1: a map not here takes "1" (clean base); a map here takes its own mode. F-RELIEF-BAKE-B21 (her order 2026-11-22: "bake the 128 normal on the 256"): every listed map takes "layers": the base keeps the relief baked from the SAME normal map (metal_relief.py), C adds the live term on top
FROZEN = {"a10": (r"levels\a10\bitmaps\monitors bump",)}   # F78 / F82: the monitors screen's bump, drawn by level.c BUMP_SCREEN_SHADER exactly as before


def mode(map_id=None):
    """"0" (off), "1" (clean base pictures, the live bump is the relief) or "layers" (baked relief kept, the live bump on top). With DCE_TORCH_BUMP=1 a map in MODES takes its own."""
    v = os.environ.get("DCE_TORCH_BUMP")
    if v not in ("1", "layers"):
        return "0"
    return MODES.get(map_id, v) if v == "1" else v


def enabled():
    return os.environ.get("DCE_TORCH_BUMP") in ("1", "layers")


def keeps_relief(map_id=None):
    """True in "layers" mode: the base pictures keep the relief baked from their bump map."""
    return mode(map_id) == "layers"


def frozen(map_id, bump_path):
    """True for a bump map the map must keep drawing as before (F78 / F82): the listed-maps-only rule never drops it."""
    return bool(bump_path) and bump_path.lower() in FROZEN.get(map_id, ())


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
    rec.setdefault(KEY, {})[part] = mode(map_id)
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
