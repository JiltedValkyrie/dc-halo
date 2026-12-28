"""Host unit tests for Rocket Warthog parity & Halo PC 6-map vehicle/item/nav checks.

Run: python -m unittest tests.test_pc_rwarthog
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

CC = shutil.which(os.environ.get("CC", "gcc"))


def sh4zam_include():
    for candidate in (
        ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include",
        Path(os.environ.get("SH4ZAM", "")) / "include",
    ):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


class RocketWarthogCTest(unittest.TestCase):
    def _run_c(self, extra_flags):
        inc = sh4zam_include()
        if not CC or not inc:
            self.skipTest("needs host gcc and SH4ZAM headers")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "pc_rwarthog_test.exe"
            cmd = [
                CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror",
                *extra_flags,
                "-I", str(ROOT / "src"),
                "-I", str(inc),
                str(ROOT / "tests/pc_rwarthog_test.c"),
                "-lm", "-o", str(exe),
            ]
            subprocess.run(cmd, check=True)
            res = subprocess.run([str(exe)], capture_output=True, text=True, check=True)
            self.assertIn("0 failures", res.stdout)

    def test_c_host_mp_pc(self):
        self._run_c(["-DDCE_MULTIPLAYER=1"])

    def test_c_host_vanilla(self):
        self._run_c([])


class PcVehiclesAndItemsAuditTest(unittest.TestCase):
    PC_MAPS = (
        "dangercanyon", "deathisland", "gephyrophobia",
        "icefields", "infinity", "timberland",
    )

    def test_required_enterable_includes_pc_warthogs(self):
        text = (ROOT / "tools/assets/export_vehicles.py").read_text(encoding="utf-8")
        self.assertIn(r'vehicles\\warthog\\mp_warthog', text)
        self.assertIn(r'vehicles\\rwarthog\\rwarthog', text)

    def test_pc_rwarthog_header_dreamcast_style(self):
        hdr = (ROOT / "src/pc_rwarthog.h").read_text(encoding="utf-8")
        self.assertIsNone(re.search(r"\bmemcpy\s*\(", hdr))
        self.assertIsNone(re.search(r"\bmemset\s*\(", hdr))
        self.assertIn("pc_rwarthog_hud_rounds", hdr)
        self.assertIn("pc_rwarthog_reload_started", hdr)
        self.assertIn("pc_rwarthog_needs_chamber_tick", hdr)
        self.assertIn("PC_RWARTHOG_RUMBLE_LOW_FADE", hdr)
        self.assertIn("PC_RWARTHOG_RUMBLE_HIGH_FADE", hdr)
        long_lines = [
            (i + 1, len(line))
            for i, line in enumerate(hdr.splitlines())
            if len(line) > 100
        ]
        self.assertEqual(long_lines, [], f"Lines > 100 chars in pc_rwarthog.h: {long_lines}")

    def test_built_pc_maps_vehicles_and_items(self):
        ab = ROOT / "assets_build"
        if not all((ab / m / "vehicles.bin").is_file() for m in self.PC_MAPS):
            self.skipTest("built PC map assets not present")
        import export_netgame as en
        import export_vehicles as ev

        expected_default_slayer = {
            "dangercanyon": 8,
            "deathisland": 16,
            "gephyrophobia": 14,
            "icefields": 4,
            "infinity": 18,
            "timberland": 6,
        }
        slayer_gt = en.SPAWN_TYPES.index("slayer")
        for m in self.PC_MAPS:
            vb = ev.unpack((ab / m / "vehicles.bin").read_bytes())
            msfs = [p.get("mp_spawn_flags", 0) for p in vb["placements"]]
            self.assertTrue(any(msfs), f"{m}: mp_spawn_flags missing from vehicles.bin")
            slayer_def = sum(1 for f in msfs if f & 1)
            self.assertEqual(slayer_def, expected_default_slayer[m], m)
            self.assertLessEqual(slayer_def, 36, m)
            # Every PC map's item count fits within the PC item cap (112)
            mpg = ab / m / "mpgame.bin"
            if mpg.is_file():
                items = en.unpack(mpg.read_bytes())[2]
                slayer_items = sum(
                    1 for x in items if x[6] >= 0 and en.match_game_type(slayer_gt, x[2])
                )
                self.assertLessEqual(slayer_items, 112, m)


if __name__ == "__main__":
    unittest.main()
