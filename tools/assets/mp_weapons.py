#!/usr/bin/env python3
"""MULTIPLAYER weapons step (F15.k): export_weapons.py for a multiplayer map, plus mpcamo.bin.

  python tools/assets/mp_weapons.py --map bloodgulch    (build_map.steps: the MP maps' "weapons" step)

mpcamo.bin holds each weap tag's `active camo ding` and `active camo regrowth rate` (OpenCE items/weapon_definitions.h:219-220), which a match reads for the shot's
camo decrease and the regrowth after it (game/game_engine.c:5512-5551 game_engine_weapon_fired, units/units.c:5657-5706; src/mp_camo.h). The flag
_weapon_does_not_depower_active_camo_bit (:41, bit 13) is already in weapons.bin (wpn_def_t.flags). Format: "DCMC", u32 row count, rows of u32 weap tag index,
f32 ding, f32 regrowth rate (little endian); only the tags with a non-zero field (a missing tag reads 0 / 0, OpenCE's own fallback 0.1 / 1/120).

A separate module and file, not an edit of export_weapons.py or of weapons.bin: the solo weapons.bin stays byte-identical (Lead, 2026-11-03), and so do the
campaign weapon.c reader and every MP weapons.bin. The campaign maps never run this step."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_weapons  # noqa: E402
import halotags as ht  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
MAGIC = b"DCMC"
ROW = "<Iff"


def camo_rows(m):
    """[(weap tag index, ding, regrowth rate)] of every weap tag of map `m` with a non-zero field, in tag order."""
    rows = []
    for t in m.find("weap"):
        n = t.node
        ding, rate = float(n["active camo ding"]), float(n["active camo regrowth rate"])
        if ding != 0.0 or rate != 0.0:
            rows.append((t.index, ding, rate))
    return rows


def pack(rows):
    return MAGIC + struct.pack("<I", len(rows)) + b"".join(struct.pack(ROW, *r) for r in rows)


def main(argv):
    name = argv[argv.index("--map") + 1]
    export_weapons.main(argv)
    import mp_h2_weapons
    import mp_maps
    if mp_h2_weapons.enabled():   # src/weapon.h WPN_H2_ON 1: this ELF reads one weapon kind more than the campaign's eight (#530)
        variants = mp_h2_weapons.read_header((ROOT / "assets_build" / name / "weapons.bin").read_bytes())["variant_count"]
        if variants > 8:   # src/weapon.c MAX_VARIANTS in the match ELF: more and the game refuses the file
            raise SystemExit(f"mp_weapons: {name}: {variants} actor variants, the match holds 8 (src/weapon.c MAX_VARIANTS)")
        size = mp_h2_weapons.apply(name, ROOT / "assets_build" / name / "weapons.bin", [h2 for h2, host in mp_maps.MP_H2_HOSTED.items() if host == name])
        print(f"mp_weapons: {name}: weapons.bin with the Halo 2 kinds, {size} bytes")
    if name in mp_maps.MP_PC_MAPS:
        import pc_weapons
        stats = pc_weapons.append_pc_trailer(name, ROOT / "assets_build" / name / "weapons.bin")
        print(f"mp_weapons: {name}: appended PCW1 trailer ({stats['weapons']}w {stats['triggers']}t {stats['projectiles']}p {stats['damages']}d {stats['responses']}r {stats['items']}i, {stats['bytes']} B)")
    m = ht.load_map(name)
    rows = camo_rows(m)
    data = pack(rows)
    (ROOT / "assets_build" / name / "mpcamo.bin").write_bytes(data)
    print(f"mp_weapons: {name}: mpcamo.bin {len(rows)} weapons, {len(data)} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
