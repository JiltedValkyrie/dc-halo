import unittest
from test_hud import build_and_run


class WeaponAudioTests(unittest.TestCase):
    def test_charge_lifecycle(self):
        self.assertIn("weapon audio ok", build_and_run("weapon_audio_test.c", ["weapon_audio.c"]))
