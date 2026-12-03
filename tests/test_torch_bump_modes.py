"""Normal maps are not a switch (her order 2026-12-02: "that shouldn't even be an option to NOT bake it"; Lead: a clean checkout, no environment, no make argument,
tools/build-game.ps1 bakes the layers and builds the normal-map ELF). The real default path: tools/assets/torch_bump.py with DCE_TORCH_BUMP absent (or set: ignored),
src/pvr_fx.h through the preprocessor without -DTORCH_BUMP (campaign 1, MULTIPLAYER 0), the Makefile / build-game.ps1 / bake_reuse with no switch left."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import torch_bump  # noqa: E402

BUMP = chr(92).join(["levels", "b40", "bitmaps", "b40_cliff_wall_bump"])


def text(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class BakeDefault(unittest.TestCase):
    def setUp(self):
        self.old = os.environ.pop("DCE_TORCH_BUMP", None)

    def tearDown(self):
        os.environ.pop("DCE_TORCH_BUMP", None)
        if self.old is not None:
            os.environ["DCE_TORCH_BUMP"] = self.old

    def test_no_environment_bakes_the_layers(self):
        for m in torch_bump.MAPS:
            self.assertEqual("layers", torch_bump.mode(m), m)
            self.assertTrue(torch_bump.listed(m), m)
            self.assertTrue(torch_bump.keeps_relief(m), m)
        self.assertEqual(64, torch_bump.side("b40", BUMP))
        self.assertEqual("0", torch_bump.mode("c40"))   # not a listed map
        self.assertIsNone(torch_bump.side("c40", BUMP))

    def test_the_old_variable_changes_nothing(self):
        for v in ("0", "1", "layers", ""):
            os.environ["DCE_TORCH_BUMP"] = v
            self.assertEqual("layers", torch_bump.mode("b40"), v)
            self.assertEqual(64, torch_bump.side("b40", BUMP), v)

    def test_no_switch_left_in_the_bake(self):
        code = text("tools/assets/torch_bump.py").split('"""', 2)[2]   # the code, not the history in the docstring
        for gone in ("DCE_TORCH_BUMP", "def note(", "def check(", "--check", "os.environ"):
            self.assertNotIn(gone, code, gone)
        for f in ("tools/assets/convert_bitmaps.py", "tools/assets/convert_bsp.py"):
            self.assertNotIn("torch_bump.note(", text(f), f)
        self.assertNotIn('"DCE_TORCH_BUMP"', text("tools/assets/bake_reuse.py"))   # never a "settings changed" reason
        for f in ("tools/build-game.ps1", "tools/verify_build_inputs.py"):
            self.assertNotIn("TORCH_BUMP", text(f), f)


class ElfDefault(unittest.TestCase):
    def test_makefile_has_no_switch(self):
        mk = text("Makefile")
        for gone in ("TORCH_BUMP ?=", "TORCH_BUMP_STAMP", "-DTORCH_BUMP", "torch_bump.py --check"):
            self.assertNotIn(gone, mk, gone)
        self.assertNotIn("TORCH_BUMP=", text("mk/mp.mk"))

    def preprocess(self, *flags):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no host gcc")
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "t.c"
            src.write_text('#include "pvr_fx.h"\nint torch_bump_is = TORCH_BUMP;\nint torch_c_is = TORCH_C;\n', encoding="utf-8")
            return subprocess.run([cc, "-E", "-P", "-I", str(ROOT / "src"), "-DDCE_PVR_FX=2", *flags, str(src)], capture_output=True, text=True)

    def test_campaign_has_it_multiplayer_not(self):
        r = self.preprocess()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("int torch_bump_is = 1;", r.stdout)   # the release campaign ELF (PVR_FX 2): the normal maps
        self.assertIn("int torch_c_is = (1 && 1);", r.stdout)   # and the multi-pass engine
        r = self.preprocess("-DDCE_MULTIPLAYER=1")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("int torch_bump_is = 0;", r.stdout)   # F-MP-TORCHBUMP-BUILD: the match ELF stays without

    def test_a_compile_line_switch_is_refused(self):
        for v in ("0", "1"):
            r = self.preprocess("-DTORCH_BUMP=" + v)
            self.assertNotEqual(r.returncode, 0)
            self.assertIn("TORCH_BUMP is not a build switch", r.stderr)


if __name__ == "__main__":
    unittest.main()
