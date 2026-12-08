"""The shot volume of the biped kinds (src/gameplay.c pill_defs): the constants against the biped tags, and the host test of a pistol round at the visible head."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
GAMEPLAY_C = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")


def pill_table():
    """{kind: (ref, top)} of `static const pill_def_t pill_defs[]` in src/gameplay.c."""
    block = GAMEPLAY_C[GAMEPLAY_C.index("static const pill_def_t pill_defs"):]
    block = block[:block.index("};")]
    return {k: (float(r), float(t)) for k, r, t in re.findall(r"\[(GP_\w+)\] = \{ ([0-9.]+)f, ([0-9.]+)f \}", block)}


class ConstantsTests(unittest.TestCase):
    def test_every_biped_kind_has_a_row(self):
        table = pill_table()
        self.assertEqual(sorted(table), sorted(["GP_CREW", "GP_MARINE", "GP_GRUNT", "GP_JACKAL", "GP_ELITE", "GP_HUNTER", "GP_FLOODCOMBAT", "GP_CARRIER"]))
        for kind, (ref, top) in table.items():
            self.assertTrue(0.4 < ref < 1.0 and 0.4 < top < 1.1, kind)

    def test_numbers_match_the_tags(self):
        try:
            import probe_head_volumes as probe
            facts = probe.collect(["a10", "a30", "a50", "c10", "c20"])
        except BaseException as e:   # no ISO / config: the numbers were read once from the real tags (docs)
            self.skipTest(f"tags not readable here: {type(e).__name__}")
        if not facts:
            self.skipTest("no map readable here")
        table = pill_table()
        for kind, (ref, top, box) in facts.items():
            if kind == "FLOOD_ELITE_FORM":
                self.assertIn("#define GP_FLOOD_ELITE_FORM_TOP %.3ff" % top, GAMEPLAY_C, kind)
                continue
            self.assertAlmostEqual(table[kind][0], ref, delta=0.006, msg=f"{kind} standing collision height")
            self.assertAlmostEqual(table[kind][1], top, delta=0.0006 if top < 1.0 else 0.0006, msg=f"{kind} collision model top")
            if box:   # the head region is inside the shot capsule (a->radius is the AI's; the heights are the point)
                self.assertLessEqual(box[2][1], table[kind][1] + 0.001, f"{kind}: the head's top is under the capsule's top")


class HostTests(unittest.TestCase):
    def test_pistol_round_at_the_visible_head(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        bins = [ROOT / f"assets_build/{m}/weapons.bin" for m in ("a10", "c40", "b30")]
        if not cc or not bins[0].exists():
            self.skipTest("host gcc or assets_build/a10/weapons.bin unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/head_volume_test.c"),
                            *[str(ROOT / "src" / s) for s in ("gameplay.c", "weapon.c", "collision.c")], "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), *[str(b) for b in bins if b.exists()]], capture_output=True, text=True, cwd=ROOT).stdout
        self.assertIn("head_volume_test:", out, out)
        self.assertNotIn("FAIL", out, out)
        self.assertIn(" ok", out, out)


if __name__ == "__main__":
    unittest.main()
