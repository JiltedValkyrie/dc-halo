"""OUTPOST / FIREFIGHT bot bodies (Halo: DCE DEPARTURE, not OpenCE): the seed rule of src/outpost_bodies.h (CRC-32 = zlib's, HEAD ID, classes, companions,
twins, the walk-ins' 90 / 10), the body rows' tool (tools/assets/outpost_bodies.py) and the FIREFIGHT wiring in src/level.c."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class Seed(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_bodies_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_bodies_test: ok", out.stdout)
        crcs = dict((l.split()[1] if len(l.split()) == 3 else "", l.split()[-1]) for l in out.stdout.splitlines() if l.startswith("crc "))
        for name, got in crcs.items():
            self.assertEqual(int(got, 16), zlib.crc32(name.encode("ascii")), name)
        walk = next(l for l in out.stdout.splitlines() if l.startswith("walkin 7 3"))
        self.assertEqual(int(walk.split()[-1], 16), zlib.crc32(bytes([7, 0, 3])))
        head = next(l for l in out.stdout.splitlines() if l.startswith("headid REEF"))
        self.assertEqual(head.split()[-1], "%02X" % ((zlib.crc32(b"REEF") >> 16) & 0xFF))

    def test_names_list(self):
        """53's list (tools/assets/outpost_names.json, its own patch): when present, no walk-in name is a companion, and every class has names."""
        p = ROOT / "tools/assets/outpost_names.json"
        if not p.exists():
            self.skipTest("outpost_names.json is 53's patch")
        names = json.loads(p.read_text())["names"]
        self.assertFalse({n["callsign"] for n in names} & {"REEF", "KILN", "QUILL"})
        self.assertEqual({(n["gender"], n["kind"]) for n in names}, {("M", "SP"), ("F", "SP"), ("M", "MAR"), ("F", "MAR")})


class Tables(unittest.TestCase):
    def test_tool_and_header_agree(self):
        import re
        h = read("src/outpost_bodies.h")
        import outpost_bodies as ob
        rows = re.findall(r'\{ "([A-Z ]+)", OB_CLASS_\w+, (\d+|OB_NO_ROW), (\d+) \}', h)
        self.assertEqual([r[0] for r in rows[:len(ob.BODIES)]], [b[0] for b in ob.BODIES])
        self.assertEqual([int(r[1]) for r in rows[:len(ob.BODIES)]], list(range(len(ob.BODIES))))
        self.assertIn("#define OB_ROW_CATALOG 0xFE00u", h)
        self.assertEqual(ob.CATALOG_BODY, 0xFE00)
        bg = read("tools/assets/build_gallery.py")
        self.assertIn("ROW_BODY = 64", bg)
        self.assertIn('Ids(stats.get("id_base", LOCAL_BASE))', bg)
        self.assertEqual(ob.ROW_BODY, 64)
        self.assertIn("#define GALLERY_ROW_BODY 64u", read("src/level.c"))

    def test_companions(self):
        h = read("src/outpost_bodies.h")
        for line in ('{ "REEF", OB_MARINE_F_LORRAINE, OB_BLUE },', '{ "KILN", OB_SPARTAN_M, OB_RED },', '{ "QUILL", OB_SPARTAN_F, OB_WHITE },'):
            self.assertIn(line, h)
        allies = read("src/firefight_allies.h")
        self.assertIn("0xff4f8cffu, 0xffe05050u, 0xfff0f0f0u", allies)   # the bot colours the companions use

    def test_marine_cut_data(self):
        d = json.loads(read("tools/assets/outpost_bodies_marine.json"))
        tris = {}
        for p in d["parts"]:
            tris[p["region"]] = tris.get(p["region"], 0) + len(p["tris"])
            self.assertEqual(len(p["positions"]), len(p["uvs"]))
            self.assertEqual(len(p["positions"]), len(p["n0"]))
            self.assertLess(max(max(p["n0"]), max(p["n1"])), 20)
        body = tris["arms"] + tris["legs"] + tris["torso"]
        self.assertEqual([body + tris[h] for h in ("head_marcus", "head_charles", "head_marcus_cap")], [558, 558, 542])


class Wiring(unittest.TestCase):
    def test_level(self):
        level = read("src/level.c")
        for needle in ('#include "outpost_bodies.h"', "static void ff_bodies_prepare(void) {", "static void ff_bodies_load(void) {",
                       "    if (firefight_mode) ff_bodies_prepare();\n    alt_chief_prepare();\n    make_glass_header();", "if (firefight_mode && player_body >= 0) ff_bodies_load();",
                       "const int bm = ff_body_model[i] >= 0 ? ff_body_model[i] : player_body;"):
            self.assertIn(needle, level, needle)
        # the campaign never reads the rows: every caller is behind firefight_mode
        self.assertEqual(level.count("if (firefight_mode) ff_bodies_prepare();"), 2)   # load_assets and load_assets_firefight
        self.assertEqual(level.count("ff_bodies_load();"), 1)


if __name__ == "__main__":
    unittest.main()
