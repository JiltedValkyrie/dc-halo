"""Her 512 px VQ picks (2026-10-29): the a10 command display, Keyes (and his Flood form), Johnson. Converter rules only; the runtime side is texcap_test.c."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cb  # noqa: E402

BS = "\\"


def p(s):
    return s.replace("/", BS)


class Hires512(unittest.TestCase):
    def test_list(self):
        for name in ("characters/captain/bitmaps/captain_head",
                     "characters/captain/bitmaps/captain_body", "characters/flood_captain/bitmaps/flood_captain",
                     "characters/marine_armored/bitmaps/marine_arms_johnson", "characters/marine/bitmaps/marine_body johnson"):
            self.assertIn(p(name), cb.HIRES512_BITMAPS)
        for name in ("levels/a10/devices/command display/bitmaps/command display", "characters/monitor/bitmaps/monitor_base"):
            self.assertNotIn(p(name), cb.HIRES512_BITMAPS)   # her ruling 2026-10-30: the displays and Guilty Spark's base map are back at the b10 size (the 512 VQ looked blocky)
        for name in ("levels/a10/devices/command display/bitmaps/command nos", "levels/a10/devices/command display/bitmaps/static blue-v",
                     "characters/captain/bitmaps/captain_body_multi", "characters/monitor/bitmaps/monitor_multipurpose"):
            self.assertNotIn(p(name), cb.HIRES512_BITMAPS)   # the siblings and the multipurpose maps stay

    def test_sizes_never_upscale(self):
        self.assertEqual(cb.target_size(p("characters/captain/bitmaps/captain_body"), 512, 256, "default", cb.HIRES512_SIDE), (256, 0))
        self.assertEqual(cb.target_size(p("characters/captain/bitmaps/captain_head"), 256, 256, "default", cb.HIRES512_SIDE), (256, 0))
        self.assertEqual(cb.target_size(p("characters/captain/bitmaps/captain_body_multi"), 256, 128, "default", 128), (128, 0))   # unchanged

    def test_choose_gives_512_limit(self):
        bm = {"usage": "default", "type": "2d textures"}
        bd = {"format": "dxt1", "type": "2d texture"}
        self.assertEqual(cb.choose(bm, bd, p("levels/a10/devices/command display/bitmaps/command display")), ("default", 128))   # back at the default limit (her ruling 2026-10-30)
        self.assertEqual(cb.choose(bm, bd, p("levels/a10/devices/command display/bitmaps/command nos")), ("default", 128))

    def test_monitor_full_fidelity(self):
        import convert_models as cm
        self.assertIn(p("characters/monitor/monitor"), cm.FULL_FIDELITY_MODELS)
        src = (ROOT / "tools" / "assets" / "convert_models.py").read_text(encoding="utf-8")
        self.assertIn("if not src and (vehicle or tag.path in FULL_FIDELITY_MODELS or (GALLERY and tag.path not in er.SHEEN_MODELS)):", src)
        menu = (ROOT / "src" / "menu_draw.c").read_text(encoding="utf-8")
        self.assertNotIn("Guilty Spark", menu)   # menu notes say what an option is, never where it is used (AGENTS.md); the guide names him
        self.assertIn("Guilty Spark", (ROOT / "docs" / "GAME_GUIDE.md").read_text(encoding="utf-8"))

    def test_flag_matches_texcap(self):
        text = (ROOT / "src" / "texcap.h").read_text(encoding="utf-8")
        self.assertIn("#define TEXCAP_F_KEEP512 %d" % cb.F_KEEP512, text)
        self.assertNotIn(cb.F_KEEP512, (cb.F_TWIDDLE, cb.F_VQ, cb.F_MIPS))


if __name__ == "__main__":
    unittest.main()
