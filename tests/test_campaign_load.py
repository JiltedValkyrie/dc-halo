"""MAP_STARTS gate: every compiled campaign package passes the REAL campaign_load validator.

The converter compiles each of the ten maps (a dry run: nothing is written to assets_build), the package bytes are written to a temp folder and
tests/campaign_load_test.c loads them with src/campaign.c. A map is skipped only when its source data (assets_build/<map>/campaign/inventory.json,
scripts.json and tags.pak) is absent, and the skip names it. This catches a new event aux / field / range the converter writes but validate() refuses
(the Python census tests never run the C validator).
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_maps
import convert_campaign as cc

MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")


def has_data(name):
    base = ROOT / "assets_build" / name
    return all((base / p).is_file() for p in ("campaign/inventory.json", "campaign/scripts.json", "tags.pak"))


class CampaignLoad(unittest.TestCase):
    def test_every_package_loads(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        if not gcc:
            self.skipTest("needs a host gcc (C:/msys64/mingw64/bin)")
        present = [m for m in MAPS if has_data(m)]
        absent = [m for m in MAPS if m not in present]
        if not present:
            self.skipTest("no map source data in assets_build")
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            paths = []
            for name in present:
                report = {}
                module = campaign_maps.load(name)
                try:
                    cc.package(ROOT / "assets_build" / name, None, module, dry_run=True, report=report)
                except SystemExit as error:   # a10's start_override reads the retail map (HALO_XISO in config/config.local)
                    absent.append(f"{name} ({error})")
                    continue
                path = tmp / f"{name}.dccp"
                path.write_bytes(report["files"][f"{name}.dccp"])
                paths.append(str(path))
            if not paths:
                self.fail("NOTHING CHECKED: no package compiled (absent or unreadable: %s)" % ", ".join(absent))
            exe = tmp / "campaign_load_test.exe"
            inc = ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"
            cmd = [gcc, "-std=gnu17", "-Wall", "-Wextra", "-I", str(ROOT / "src"), "-Dmemalign(a,n)=malloc(n)"]
            if inc.is_dir():
                cmd += ["-I", str(inc)]
            subprocess.run(cmd + [str(ROOT / "tests/campaign_load_test.c"), str(ROOT / "src/campaign.c"), "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe), *paths], capture_output=True, text=True)
            self.assertEqual(0, result.returncode, result.stdout + result.stderr)
            for path in paths:
                self.assertIn(f"{Path(path).name}: ok", result.stdout)
        if absent:
            print(f"campaign_load: no source data for {', '.join(absent)}: not checked", file=sys.stderr)


if __name__ == "__main__":
    unittest.main()
