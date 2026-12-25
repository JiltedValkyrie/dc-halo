"""Regression tests for GitHub #697: failed XISO extract must not leave a 0-byte map file, and 0-byte cached maps are re-extracted."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))


class XisoExtractEmptyFile(unittest.TestCase):
    def test_failed_extract_does_not_create_empty_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            bad_iso = Path(tmp) / "bad.iso"
            bad_iso.write_bytes(b"not an xiso")
            out = Path(tmp) / "01b_spacestation.map"
            done = subprocess.run(
                [sys.executable, str(ROOT / "tools" / "audio" / "xiso.py"), "extract", str(bad_iso), "maps/01b_spacestation.map", str(out)],
                capture_output=True, text=True,
            )
            self.assertNotEqual(done.returncode, 0)
            self.assertFalse(out.exists())
            self.assertFalse(Path(str(out) + ".part").exists())

    def test_prepare_map_reextracts_empty_cached_map(self):
        import h2_cortana
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cached = root / "export" / "01b_spacestation.map"
            cached.parent.mkdir(parents=True)
            cached.write_bytes(b"")
            disc = root / "disc"
            (disc / "maps").mkdir(parents=True)
            (disc / "maps" / "01b_spacestation.map").write_bytes(b"head" + b"\x00" * 60)
            with mock.patch.object(h2_cortana, "H2_SOURCE", cached):
                got = h2_cortana.prepare_map(str(disc))
            self.assertEqual(got, cached)
            self.assertEqual(cached.stat().st_size, 64)

    def test_h2_maps_present_ignores_empty_file(self):
        import h2_maps
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp)
            empty = dest / "01b_spacestation.map"
            empty.write_bytes(b"")
            with mock.patch.dict("os.environ", {"DCE_H2_MAPS": ""}):
                self.assertFalse(h2_maps.present("01b_spacestation.map", dest))
                empty.write_bytes(b"x")
                self.assertTrue(h2_maps.present("01b_spacestation.map", dest))


if __name__ == "__main__":
    unittest.main()
