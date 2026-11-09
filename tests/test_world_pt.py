"""#92 the alpha-tested world in the PT list on IVORY TOWER (src/world_pt.h), host tested in C (tests/world_pt_test.c). Run: python -m unittest tests.test_world_pt"""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

try:
    from opence_path import config_value
except ImportError:
    from tests.opence_path import config_value

ROOT = Path(__file__).resolve().parents[1]
PVR_H = "kernel/arch/dreamcast/include/dc/pvr.h"


def kos_pvr_h():
    """KOS's pvr.h: KOS_BASE (environment or config/config.local, the KOS the build uses), else third_party/KallistiOS; None when neither has it."""
    for base in (config_value("KOS_BASE"), str(ROOT / "third_party/KallistiOS")):
        if base and (Path(base) / PVR_H).is_file():
            return Path(base) / PVR_H
    return None


class WorldPt(unittest.TestCase):
    def test_c_header(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "world_pt_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), str(ROOT / "tests/world_pt_test.c"), "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("world_pt_test: ok", run.stdout)

    def test_level_wiring(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("world_pt_bin = (uint8_t)world_pt_map(mp_mode && !cinema_mode, world_pt_forced_off, mi ? mi->id : NULL);", text)
        self.assertIn("if (world_pt_bin) p.opb_sizes[PVR_LIST_PT_POLY] = PVR_BINSIZE_8;", text)
        self.assertIn("if (translucent && world_pt_bin && world_pt_takes(c)) continue;", text)   # never drawn twice
        self.assertIn("if (translucent) verts_left -= world_pt_charge;", text)
        self.assertIn("!world_pt_keep((uint32_t)prof_upload_fails, fit_short, fit_levels)", text)
        pt = text.index("PROFILE_JOB(FP_BSP, draw_world_pt());")
        self.assertLess(text.index("draw_list(0);", pt - 2000), pt)   # after the opaque list ...
        self.assertLess(pt, text.index("pvr_list_begin(PVR_LIST_TR_POLY);", pt))   # ... before the translucent one

    def test_kos_bits(self):
        path = kos_pvr_h()
        if path is None:
            self.skipTest("KOS pvr.h unavailable: set KOS_BASE (environment, or config/config.local) to the KallistiOS checkout")
        pvr = path.read_text(encoding="utf-8", errors="replace")
        self.assertIn("#define PVR_TA_CMD_TYPE            GENMASK(26, 24)", pvr)
        self.assertIn("#define PVR_TA_PM1_DEPTHWRITE      BIT(26)", pvr)


if __name__ == "__main__":
    unittest.main()
