"""Source pins for the sky depth fix and the planar fog gate (2026-10-23); the numbers are in sky_depth_test.c."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


class SkyDepthPins(unittest.TestCase):
    def test_sky_goes_through_sky_depth(self):
        self.assertIn("sky_depth(depth, sky_depth_legacy)", LEVEL)   # space_emit: every mesh / planet / glow triangle
        self.assertIn("sky_depth(z, sky_depth_legacy)", LEVEL)       # space_quad: the a10 fallback strips

    def test_zclip_set_after_pvr_init(self):
        i = LEVEL.index("pvr_init(&p);")
        self.assertIn("pvr_set_zclip(sky_zclip(sky_depth_legacy))", LEVEL[i:i + 200])

    def test_planar_fog_only_fidelity_and_up(self):
        i = LEVEL.index("const int has = PLANAR_FOG_ENABLED && sky_cluster")   # her ruling 2026-10-25: the whole pass is behind PLANAR_FOG_ENABLED (0); the tier gate stays for when it comes back
        self.assertIn("hero_tier >= MODEL_TIER_FIDELITY", LEVEL[i:i + 300])
        self.assertIn("#define PLANAR_FOG_ENABLED 0", LEVEL)

    def test_host_depth_rules(self):   # F-SKY-PARALLAX: the near part band, the uv invariance and the order, sky_depth_test.c
        import shutil
        import subprocess
        import tempfile
        cc = shutil.which("gcc") or shutil.which("cc")
        if not cc:
            self.skipTest("no host C compiler")
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "sky_depth_test.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests" / "sky_depth_test.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout)
            self.assertIn("sky_depth_test: ok", out.stdout)

    def test_docs_say_it(self):
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        controls = (ROOT / "docs" / "CONTROLS.md").read_text(encoding="utf-8")
        self.assertIn("High and Super high only**;", readme)   # her call 2026-11-15: no FIDELITY / XTREME in the player's text
        self.assertIn("planar fog", controls)


if __name__ == "__main__":
    unittest.main()
