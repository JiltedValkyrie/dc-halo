"""OUTPOST walk-in names (Halo: DCE DEPARTURE, not OpenCE; docs/archive/outpost/OUTPOST.md 8.2, 8.3): tools/assets/outpost_names.json, its generated C table
src/outpost_names.h, and the pick rule (tests/outpost_names_test.c) against a Python reading of the same rule."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

# the 20 roster callsigns (docs/archive/outpost/OUTPOST.md section 8): no walk-in may take one
ROSTER = ("REEF", "KILN", "QUILL", "FLINT", "SALVE", "TORQUE", "SLOE", "HASP", "LANTERN", "BRIGAND", "TALLOW", "GANTRY", "BISCUIT", "HOLLER", "SPUD",
          "MOTHBALL", "NAILS", "PAPER", "JUNEBUG", "CINDER")


def names():
    return json.loads((ROOT / "tools/assets/outpost_names.json").read_text(encoding="utf-8"))["names"]


class List(unittest.TestCase):
    def test_counts(self):
        n = names()
        self.assertEqual(len(n), 65)
        self.assertEqual(sum(e["gender"] == "M" for e in n), 50)
        self.assertEqual(sum(e["gender"] == "F" for e in n), 15)
        classes = {}
        for e in n:
            classes[(e["gender"], e["kind"])] = classes.get((e["gender"], e["kind"]), 0) + 1
        self.assertEqual(classes, {("M", "SP"): 22, ("M", "MAR"): 28, ("F", "SP"): 7, ("F", "MAR"): 8})

    def test_callsigns(self):
        n = names()
        calls = [e["callsign"] for e in n]
        self.assertEqual(len(set(calls)), len(calls))
        for c in calls:
            self.assertRegex(c, r"^[A-Z]{1,8}$")
        self.assertFalse(set(calls) & set(ROSTER))
        fulls = [e["full"] for e in n]
        self.assertEqual(len(set(fulls)), len(fulls))
        for f in fulls:
            self.assertRegex(f, r"^[A-Za-z][A-Za-z' .-]+$")

    def test_header_is_the_json(self):
        import outpost_names as on
        self.assertEqual((ROOT / "src/outpost_names.h").read_text(encoding="utf-8"), on.header(on.load()))


class Rule(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_names_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_names_test: ok", out.stdout)
        rolls = [int(l.split()[2]) for l in out.stdout.splitlines() if l.startswith("roll ")]
        self.assertEqual(len(rolls), 10)
        self.assertEqual(sum(rolls), 1)   # her 90 / 10: one pick value in ten is female
        # each name's look is the seed rule's: crc32 of the callsign, head (seed >> 16) & 0xFF % heads, colour (seed >> 8) % the palette
        h = (ROOT / "src/outpost_bodies.h").read_text(encoding="utf-8")
        palette = re.search(r"ob_recruit_palette\[\] = \{([^}]*)\}", h).group(1)
        colours = len(re.findall(r"0x[0-9a-f]+u", palette))
        first = {("SP", "M"): 7, ("SP", "F"): 6, ("MAR", "M"): 0, ("MAR", "F"): 3}
        heads = {("SP", "M"): 1, ("SP", "F"): 1, ("MAR", "M"): 3, ("MAR", "F"): 3}
        looks = {l.split()[1]: (int(l.split()[2]), int(l.split()[3])) for l in out.stdout.splitlines() if l.startswith("look ")}
        for e in names():
            seed = zlib.crc32(e["callsign"].encode("ascii"))
            k = (e["kind"], e["gender"])
            body = first[k] + ((seed >> 16) & 0xFF) % heads[k]
            colour = (seed >> 8) % colours if e["kind"] == "SP" else 0xFF
            self.assertEqual(looks[e["callsign"]], (body, colour), e["callsign"])


if __name__ == "__main__":
    unittest.main()
