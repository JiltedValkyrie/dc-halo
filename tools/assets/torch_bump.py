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

# The listed maps and their live bump maps (level.c TORCH_BUMP, the dot3 overlay of F-TORCH-BUMP-B40 / -ROLLOUT; her 2026-11-23: one dot3 pass named Bump, the C grey-term pass F-TORCH-C is retired and #455 closes as a
# DEPARTURE). Back to the census-ranked sets of the rollout; each bump bitmap is made at its side below (the VRAM the fit ladder pays), a bump map that is not here gets no layer.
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
    # census of the baked BSPs (index count under each bump layer, a10a-g): steel 35.5 %, tech rack plate 29.4, panel strip 24.2, panel generic 7.0 = 96.2 %; 4 x 128 = 128 KB VRAM
    "a10": {
        r"levels\a10\bitmaps\steel bump": 128,
        r"levels\a10\bitmaps\tech rack plate bump": 128,
        r"levels\a10\bitmaps\panel strip bump": 128,
        r"levels\a10\bitmaps\panel generic bump": 128,
    },
    # census (d40 terrain + a-h): tech rack plate 26.5 %, steel 25.5, panel strip 19.3, large lt steel 7.5, panel generic 5.8, burn panel scuff 3.8, poa-tile 2.9 = 91.3 %;
    # 2 x 128 + 5 x 64 = 104 KB (the end-of-load headroom of d40 was 121 KB over the reserve, b13: the budget)
    "d40": {
        r"levels\a10\bitmaps\tech rack plate bump": 128,
        r"levels\a10\bitmaps\steel bump": 128,
        r"levels\a10\bitmaps\panel strip bump": 64,
        r"levels\d40\bitmaps\large lt steel_bump": 64,
        r"levels\a10\bitmaps\panel generic bump": 64,
        r"levels\a10\bitmaps\burn panel scuff bump": 64,
        r"scenery\vehicles\poa\bitmaps\poa-tile bump": 64,
    },
    # F-TORCH-BUMP-ROLLOUT 2 (her order 2026-11-21, Lead's plan OK). Census of the baked BSPs (strip index count under each normal map layer): c20 has a layer on 58.7 % of its indices,
    # "bump generic pattern" 85.0 % + "metal flat generic" 9.9 % = 94.9 %; 2 x 64 = 16 KB (1 fit level)
    "c20": {
        r"levels\c20\bitmaps\bump generic pattern": 64,
        r"levels\b30\bitmaps\metal flat generic bump": 64,
    },
    # a50 10.1 % normal-mapped: circuits 39.6 %, rounded caripace 21.5, plate floor 15.1, mothership2 10.1 = 86.3 %; 4 x 64 = 32 KB (2 fit levels)
    "a50": {
        r"levels\a50\bitmaps\covenant circuits bump": 64,
        r"levels\a50\bitmaps\covenant rounded caripace bump": 64,
        r"levels\a50\bitmaps\covenant plate floor bump": 64,
        r"levels\a50\bitmaps\c_mothership2_bump": 64,
    },
    # d20 8.5 % normal-mapped (the a50 Covenant pictures under d20's own tags): circuits 43.3 %, caripace 24.8, plate floor 17.2, mothership2 7.1 = 92.4 %; 4 x 64 = 32 KB (2 fit levels)
    "d20": {
        r"levels\a50\bitmaps\covenant circuits bump": 64,
        r"levels\a50\bitmaps\covenant rounded caripace bump": 64,
        r"levels\a50\bitmaps\covenant plate floor bump": 64,
        r"levels\a50\bitmaps\c_mothership2_bump": 64,
    },
    # F-TORCH-BUMP-ROLLOUT 3 (b30; Lead's GO 2026-11-22): b30 has a layer on 70.5 % of its indices (58.8 % under these four, 41.8 % under the top two); generator 36.3 %, strips narrow 23.0, wide 1 12.3, wide 11.9 of the bumped = 83.5 %; 4 x 64 = 32 KB (2 fit levels; margin unknown, no b30 end-of-load line in any log: the top two, generator + strips narrow, 16 KB, are the fallback if the gate fails)
    "b30": {
        r"levels\b30\bitmaps\metal panels generator bump": 64,
        r"levels\b30\bitmaps\metal strips narrow bump": 64,
        r"levels\b30\bitmaps\metal strips wide 1 bump": 64,
        r"levels\b30\bitmaps\metal strips wide bump": 64,
    },
    # F-TORCH-BUMP-ROLLOUT 3 (c10; Lead's GO 2026-11-22): c10 has a layer on 86.6 % of its indices (68.5 % under these three): strips narrow 39.5 %, generator 19.9, flat generic 19.7 of the bumped = 79.1 %; 3 x 64 = 24 KB (2 fit levels; no c10 end-of-load line in her logs)
    "c10": {
        r"levels\b30\bitmaps\metal strips narrow bump": 64,
        r"levels\b30\bitmaps\metal panels generator bump": 64,
        r"levels\b30\bitmaps\metal flat generic bump": 64,
    },
    # F-TORCH-BUMP-ROLLOUT 3 (a30; Lead's GO 2026-11-22): a30 has a layer on 29.3 % of its indices (12.4 % under these two): strips narrow 27.3 %, plate floor 15.2 of the bumped = 42.5 %; 2 x 64 = 16 KB (1 fit level; a30_a end of load 543 / 541 KB with 46 levels / 652 KB already saved, a30_b 452 / 448: the smallest margin of the campaign)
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
        if want == "1" and got.get("bitmaps", "0") not in ("0", MODES.get(map_id, "1")):   # #490: "layers" keeps the soft baked relief under the live map, "1" bakes the base clean; only the bitmaps differ by mode
            problems.append(f"{map_id}: bitmaps were baked in mode {got['bitmaps']}, this map's mode is {MODES.get(map_id, '1')} (#490: the soft baked relief under the live normal map). "
                            f"Fix: rebake {map_id} bitmaps with DCE_TORCH_BUMP=1")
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
