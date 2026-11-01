"""F123 (her b14 report: no footsteps on glass, metal, grass, snow): export_footsteps.py cuts the sounds of floor materials under 1% of a map's floor area, and OpenCE plays nothing
for a NONE sound (material_effects.c material_effect_new :99-139). src/footstep.c FOOT_FALLBACK (scholar's table, a DEPARTURE) plays the first listed material's sound instead.
On the real footsteps.bin of every built map: each floor material with a share > 0 (footsteps.json material_share) resolves to a sound for the walk and run events of every
biped foot, except rubber (8), force field (10) and plastic (27), which stay silent as in OpenCE."""
import json
import re
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = (ROOT / "src" / "footstep.c").read_text(encoding="utf-8", errors="replace")
MATERIALS, EVENTS, NO_SND, HEADER = 32, 6, 0xFFFF, 112
WALK, RUN = 0, 1
SILENT = {8, 10, 27}


def fallback_table():
    at = SRC.index("static const uint8_t FOOT_FALLBACK[FOOT_MATERIALS][4] = {")
    body = SRC[SRC.index("{", at) + 1:]
    body = body[:body.index("};")]
    table = {}
    for m, row in re.findall(r"\[(\d+)\] = \{([^}]*)\}", body):
        table[int(m)] = [int(x) for x in (v.strip() for v in row.split(",")) if x != "FOOT_FB_END"]
    return table


def feet(path):
    b = path.read_bytes()
    nfeet = struct.unpack_from("<H", b, 6)[0]
    vehicle = b[13]
    out = []
    for f in range(nfeet):
        if f == vehicle:
            continue
        base = HEADER + f * EVENTS * MATERIALS * 2
        out.append([[struct.unpack_from("<H", b, base + (e * MATERIALS + m) * 2)[0] for m in range(MATERIALS)] for e in range(EVENTS)])
    return out, b[12]


def resolve(foot, event, material, table):
    snd = foot[event][material]
    for fb in table[material]:
        if snd != NO_SND:
            break
        snd = foot[event][fb]
    return snd


class FootstepFallback(unittest.TestCase):
    def test_the_table_is_scholars(self):
        t = fallback_table()
        self.assertEqual(sorted(t), list(range(MATERIALS)))   # every row written: a missing designated row would read { 0, 0, 0, 0 } = dirt
        self.assertEqual(t[9], [31, 7, 2]); self.assertEqual(t[6], [5, 7]); self.assertEqual(t[29], [0, 1]); self.assertEqual(t[3], [0, 1, 2])
        self.assertEqual(t[0], [1, 29, 3, 2]); self.assertEqual(t[28], [0, 1]); self.assertEqual(t[31], [9, 7, 2])
        for m in SILENT | set(range(11, 27)) | {30}:
            self.assertEqual(t[m], [], m)
        self.assertIn("foot_snd_or_fallback((unsigned)foot, (unsigned)event, material)", SRC)

    def test_every_floor_material_of_every_map_has_a_sound(self):
        table, checked = fallback_table(), 0
        for meta in sorted((ROOT / "assets_build").glob("*/footsteps.json")):
            binf = meta.parent / "sfx" / "footsteps.bin"
            if not binf.is_file():
                continue
            share = {int(k): v for k, v in json.loads(meta.read_text(encoding="utf-8")).get("material_share", {}).items()}
            all_feet, player = feet(binf)
            for m, s in share.items():
                if s <= 0 or m in SILENT:
                    continue
                for fi, foot in enumerate(all_feet):
                    for ev in (WALK, RUN):
                        if all(foot[ev][k] == NO_SND for k in range(MATERIALS)):
                            continue   # a foot with no sound for this event at all (OpenCE NONE row)
                        self.assertNotEqual(resolve(foot, ev, m, table), NO_SND, f"{meta.parent.name} foot {fi} event {ev} material {m}")
                        checked += 1
        if not checked:
            self.skipTest("no built maps")


if __name__ == "__main__":
    unittest.main()
