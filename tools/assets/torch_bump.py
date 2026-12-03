"""F-TORCH-BUMP-B40 (#455, her order 2026-11-20 after the torch walk demo on real hardware): the maps whose BSP floors and walls take a live PVR bump
layer lit by the flashlight (level.c TORCH_BUMP), and the bump maps that go live there with their side. DEPARTURE: reopens F-BUMP-REMOVE for the listed maps.

ALWAYS ON since 2026-12-02 (her order: "that shouldn't even be an option to NOT bake it"): no DCE_TORCH_BUMP, no bake record key, no image check. For a listed map:
  convert_bitmaps.py  the listed bump maps are made at their side here (not BUMP_SIDE); the base pictures keep their baked relief ("layers", F-RELIEF-BAKE-B21);
  convert_bsp.py      a senv material whose bump map is listed gets the bump as a detail layer in its free slot (its detail maps stay); a bump map that is
                      not listed gets no layer.
The campaign ELF always has the pass (src/pvr_fx.h TORCH_BUMP 1); the MULTIPLAYER ELF never (0).
The lean set (240 KB of VRAM at most, 98 % of b40's bumped triangles): seven metal maps at 128, the two cliff maps at 64 (they repeat 3 to 12 times).
F-TORCH-BUMP-ROLLOUT (her GO 2026-11-21): a10 and d40 join. Their senv materials already carry the normal map layer in the baked BSP (the Pillar of Autumn rule of convert_bsp.py detail_layers), so
only the normal map bitmaps change side and the list below decides which layers are drawn. Her order 2026-11-21: wherever a normal map is used, the baked relief is REPLACED by the clean picture:
every listed map was first baked mode "1" (clean base); F-RELIEF-BAKE-B21 (her order 2026-11-22) put every listed map on "layers" (the baked relief stays). FROZEN: bump maps a listed map must keep drawing exactly as before (a10's monitors screen, F78 / F82): never listed, never dropped by the "only the
listed bump maps" rule of convert_bsp.py."""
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
MODES = {m: "layers" for m in MAPS}   # every listed map: "layers". F-RELIEF-BAKE-B21 (her order 2026-11-22: "bake the 128 normal on the 256"): every listed map takes "layers": the base keeps the relief baked from the SAME normal map (metal_relief.py), C adds the live term on top
FROZEN = {"a10": (r"levels\a10\bitmaps\monitors bump",)}   # F78 / F82: the monitors screen's bump, drawn by level.c BUMP_SCREEN_SHADER exactly as before


def mode(map_id=None):
    """"layers" for a listed map (the baked relief kept, the live normal map on top), "0" for any other: no switch since 2026-12-02."""
    return MODES.get(map_id, "0")


def enabled():
    return True


def keeps_relief(map_id=None):
    """True in "layers" mode: the base pictures keep the relief baked from their bump map."""
    return mode(map_id) == "layers"


def frozen(map_id, bump_path):
    """True for a bump map the map must keep drawing as before (F78 / F82): the listed-maps-only rule never drops it."""
    return bool(bump_path) and bump_path.lower() in FROZEN.get(map_id, ())


def listed(map_id):
    """True when this map takes the torch bump in this bake."""
    return enabled() and map_id in MAPS


def side(map_id, bump_path):
    """The side a bump map is made at for this map, or None (not listed)."""
    if not listed(map_id) or not bump_path:
        return None
    return MAPS[map_id].get(bump_path.lower())


