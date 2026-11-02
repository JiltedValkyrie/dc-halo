"""F-RING-RELIEF off: scene.bin stays byte-identical to the export before the feature. Needs the game source (HALO_XISO), else that test skips."""
import hashlib
import importlib.util
import os
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GOLDEN = "c51d2ed19aecb759696ad7f29c1556316f3a58e2831d384d8880a9526962e334"
spec = importlib.util.spec_from_file_location("extract_menu_graphics", ROOT / "tools" / "extract-menu-graphics.py")
emg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(emg)


class Off(unittest.TestCase):
    def test_flags(self):
        saved = {k: os.environ.pop(k, None) for k in ("RING_RELIEF", "RING_GLINT")}
        try:
            if not (emg.disc_profile.config_value("RING_RELIEF") or "").strip(): self.assertTrue(emg.ring_flag("RING_RELIEF"))   # unset ships on
            if not (emg.disc_profile.config_value("RING_GLINT") or "").strip(): self.assertFalse(emg.ring_flag("RING_GLINT"))
            os.environ["RING_RELIEF"] = "0"
            self.assertFalse(emg.ring_flag("RING_RELIEF"))
            os.environ["RING_RELIEF"] = "1"
            self.assertTrue(emg.ring_flag("RING_RELIEF"))
        finally:
            os.environ.pop("RING_RELIEF", None)
            for k, v in saved.items():
                if v is not None: os.environ[k] = v

    def test_glint_block(self):
        b = emg.glint_block()
        self.assertEqual(len(b), 4 + 12 + 32 + 512)
        self.assertEqual(b[:4], b"DCGL")
        self.assertEqual(struct.unpack_from("<H", b, 16)[0], 0xf000)

    def test_off_export_byte_identical(self):
        source = emg.audio.load().get("HALO_XISO")
        if not source or not Path(source).exists(): self.skipTest("no game source")
        os.environ["RING_RELIEF"] = "0"
        os.environ["RING_SKY"] = "0"
        try:
            data = emg.Scene(emg.audio.XboxMap(emg.audio.read_ui(Path(source)))).export()
        finally:
            os.environ.pop("RING_RELIEF", None)
            os.environ.pop("RING_SKY", None)
        self.assertEqual(hashlib.sha256(bytes(data)).hexdigest(), GOLDEN)


if __name__ == "__main__":
    unittest.main()
