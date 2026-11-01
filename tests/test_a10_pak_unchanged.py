"""P-B1 gate: a10 models.pak is byte-identical to the golden captured at the start of the phase (vehicles spec D5 / P-B1); a10 anims.pak too, EXCEPT on purpose since 2026-11-01 (F116, scholar PASS):
the actor and body graphs are trimmed like every other map (-1120 KB), so an anims.pak golden captured before this change no longer matches: capture it again on purpose (the runner below, from the trimmed bake).

The vehicle work is behind --vehicle-lod (convert_models.py) and --vehicles (convert_anims.py), passed by build_map.py for a map whose campaign
module declares VEHICLES (a30 only).  a10 runs without either flag, so its output must not move a byte.

* Structural, always: a10's built paks hold no vehicle data (no DCVS blob, no vehicle_lod stat, no vehicles.bin).
* Regeneration, only with A10_PAK_GOLDEN=<dir holding models.pak and anims.pak> (skipped, never passed, when unset): the two converters are run for
  a10 into a scratch root (assets_build is untouched, HALO_XISO must be set in config/config.local) and compared by SHA-256 with the golden.
  Capture a golden from a tree you trust with the same runner; regenerate it only on purpose."""
import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
A10 = ROOT / "assets_build" / "a10"

RUNNER = r'''
import os, shutil, sys
from pathlib import Path
repo = Path(sys.argv[1]); scratch = Path(sys.argv[2]); which = sys.argv[3]
sys.path.insert(0, str(repo / "tools" / "assets"))
cfg = {}
for line in (repo / "config" / "config.local").read_text().splitlines():
    if "=" in line and not line.startswith("#"):
        k, v = line.split("=", 1); cfg[k.strip()] = v.strip()
os.environ["HALO_XISO"] = cfg["HALO_XISO"]
import halotags as ht
out = scratch / "assets_build" / "a10"
out.mkdir(parents=True, exist_ok=True)
if which == "anims":   # reads tags.pak and the models.pak the models run just wrote
    shutil.copy2(repo / "assets_build" / "a10" / "tags.pak", out / "tags.pak")
ht.ROOT = scratch
if which == "models":
    import convert_models as c
else:
    import convert_anims as c
c.main(["--map", "a10"])
'''


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


@unittest.skipUnless((A10 / "models.pak").exists() and (A10 / "anims.pak").exists(), "a10 not built")
class A10HasNoVehicleData(unittest.TestCase):
    def test_anims_pak_has_no_dcvs_blob(self):
        data = (A10 / "anims.pak").read_bytes()
        count = struct.unpack_from("<I", data, 4)[0]
        for i in range(count):
            key, offset, size = struct.unpack_from("<III", data, 8 + 12 * i)
            self.assertNotEqual(data[offset:offset + 4], b"DCVS", hex(key))

    def test_no_vehicle_policy_in_models_json_or_a_vehicles_bin(self):
        stats = json.loads((A10 / "models.json").read_text())
        self.assertEqual([r["name"] for r in stats if "vehicle_lod" in r], [])
        self.assertFalse((A10 / "vehicles.bin").exists())
        self.assertFalse((A10 / "vehicles.json").exists())

    def test_a10_staging_has_no_vehicles_bin(self):
        disc = ROOT / "assets_build" / "disc" / "a10"
        if not disc.is_dir():
            self.skipTest("a10 not staged")
        self.assertFalse((disc / "vehicles.bin").exists())


class A10Regeneration(unittest.TestCase):
    def test_regenerated_paks_match_the_golden(self):
        golden = os.environ.get("A10_PAK_GOLDEN")
        if not golden:
            self.skipTest("A10_PAK_GOLDEN is not set")
        golden = Path(golden)
        if not (ROOT / "config" / "config.local").exists() or not (A10 / "tags.pak").exists():
            self.skipTest("config.local or the a10 tags.pak is missing")
        with tempfile.TemporaryDirectory() as tmp:
            script = Path(tmp) / "run.py"
            script.write_text(RUNNER, encoding="utf-8")
            scratch = Path(tmp) / "root"
            subprocess.run([sys.executable, str(script), str(ROOT), str(scratch), "models"], check=True, capture_output=True)
            subprocess.run([sys.executable, str(script), str(ROOT), str(scratch), "anims"], check=True, capture_output=True)
            for name in ("models.pak", "anims.pak"):
                self.assertEqual(sha(scratch / "assets_build" / "a10" / name), sha(golden / name), name)


if __name__ == "__main__":
    unittest.main()
