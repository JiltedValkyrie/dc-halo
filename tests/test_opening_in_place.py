"""F-D20-OPENING: d20's opening runs with no level loaded (a DEPARTURE for load cost), d20 only; the save stays in BSP 0."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
CAMPAIGN = (ROOT / "src/campaign.c").read_text(encoding="utf-8", errors="replace")
ASSETS = Path(os.environ.get("OPENING_ASSETS", ROOT / "assets_build"))


class Gate(unittest.TestCase):
    def test_d20_only(self):
        self.assertEqual(1, len(re.findall(r"opening_in_place\s*=", LEVEL)))
        self.assertIn("campaign.opening_in_place=map_current()==8u;", LEVEL)
        self.assertIn("if(opening!=CAMPAIGN_NONE) campaign.state.bsp=opening;", LEVEL)   # NONE in place: the BSP is the start's

    def test_only_spawn_actor(self):
        self.assertIn("if((int)e.value!=AI_OP_SPAWN_ACTOR || !ai_data.storage) return;", LEVEL)
        self.assertIn("case CAMP_AI: if (!c->opening_in_place || e->value != (float)CAMP_AI_OP_SPAWN_ACTOR) done = 1; break;", CAMPAIGN)


class Package(unittest.TestCase):
    def probe(self, name, *extra):
        path = ASSETS / name / "campaign" / (name + ".dccp")
        if not path.is_file():
            self.skipTest("needs the baked " + name)
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
        if not cc:
            self.skipTest("no gcc")
        env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-w", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/opening_in_place_test.c"), str(ROOT / "src/campaign.c"),
                            "-o", str(exe), "-lm"], check=True, env=env)
            result = subprocess.run([str(exe), str(path), *extra], capture_output=True, text=True, env=env)
        self.assertEqual(0, result.returncode, result.stdout)
        return re.search(r"start (-?\d+) off (-?\d+) (-?\d+) on (-?\d+) (-?\d+)", result.stdout).groups()

    def test_d20_in_place_keeps_bsp_0(self):
        start, off, off_h, on, on_h = self.probe("d20")
        self.assertEqual(("0", "-1", "0", "-1", "1"), (start, off, off_h, on, on_h))

    def test_every_other_map_keeps_its_result(self):
        # with the flag off, which is all they ever run: c40 the one F61 opening, the rest none
        for name in ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d40"):
            result = self.probe(name)
            self.assertEqual(("2", "1") if name == "c40" else ("-1", "0"), result[1:3], name)

    def test_revert_lands_in_bsp_0_with_enc1_1_once(self):
        # the harness returns non-zero on a second placing, a second intro, or another BSP; needs the d20 bake with the skip window (F-D20-BOOT)
        self.probe("d20", "revert")


if __name__ == "__main__":
    unittest.main()
