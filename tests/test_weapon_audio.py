import unittest
import sys as _sys
from pathlib import Path as _Path
_sys.path.insert(0, str(_Path(__file__).resolve().parent))   # tests/ siblings import each other by module name (python -m unittest tests.X)
from test_hud import build_and_run


class WeaponAudioTests(unittest.TestCase):
    def test_charge_lifecycle(self):
        self.assertIn("weapon audio ok", build_and_run("weapon_audio_test.c", ["weapon_audio.c"]))
