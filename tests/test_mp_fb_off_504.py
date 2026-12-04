"""#504 (her order 12-04): no front-buffer read or effect built on one in a multiplayer match, whatever the settings; the campaign object unchanged."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class MpFbOff504(unittest.TestCase):
    def setUp(self):
        self.level = (ROOT / "src/level.c").read_text(encoding="utf-8")

    def test_gate_defined_both_builds(self):
        self.assertIn("static int mp_mode;\n", self.level.replace("\r\n", "\n"))
        self.assertIn("#define MP_FB_OFF() (mp_mode != 0)", self.level)
        self.assertIn("#if !DCE_MULTIPLAYER\n#define MP_FB_OFF() 0", self.level.replace("\r\n", "\n"))

    def test_every_reader_gated(self):
        for site in ("cinema_mode || pause_active || MP_FB_OFF()) return;",                   # FBPROBE
                     "if (!sh4der_fx_active() || MP_FB_OFF()) { sh4der_fx_draw(",           # SH4DER FX frees its state
                     "if (!MP_FB_OFF()) crt_filter_early(",                                 # VIDEO FILTER bleed / trail read
                     "if (!MP_FB_OFF()) crt_filter_draw(",                                  # VIDEO FILTER draw (the trail texture is the front buffer)
                     "SUN_PROBE_CORE && !MP_FB_OFF() && sun_core_full"):                    # sun core probe
            self.assertIn(site, self.level)


if __name__ == "__main__":
    unittest.main()
