"""FISHING ROD (EXP) (her order 2026-11-14, Senior's rod_spec, Gouache's wording): a layer on the player's scheme for a Dreamcast fishing rod (known by its NAME, #351). The layer's numbers are
host tested in tests/controls_test.c (test_rod_layer), the save in tests/settings_test.c, the row in tests/menu_test.c; these pins keep the wiring (controls_dc.c, level.c, menu, serial, docs) together."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


class FishingRodExp(unittest.TestCase):
    def test_level_applies_the_layer_only_when_on(self):
        lv = read("src/level.c")
        call = "        if(ctl->rod_on) controls_rod_apply(&co,&cin,ctl->rod_level ? ctl->rod_rest : NULL);"
        self.assertEqual(lv.count("controls_rod_apply("), 1)
        self.assertIn(call, lv)
        self.assertLess(lv.index("controls_eval(scheme_map,controls_overlay_map(ctl->scheme,&cin),&cin,&cstate,dt,&co)"), lv.index(call))
        self.assertLess(lv.index(call), lv.index("const controls_out_t raw=co;"))   # the scripts' action tests see the rod's look too

    def test_the_readout_is_capped_and_quiet(self):
        c = read("src/controls_dc.c")
        self.assertIn('printf("ROD: type %08lx name \'%.30s\' z %d x %d y %d reel %d stick %d,%d\\n"', c)
        self.assertIn("wait = 1.0f;", c)   # at most once a second
        self.assertIn('"ROD: "', read("src/serial_tier.h"))   # QUIET images leave it out, FULL sends it
        self.assertIn("menu_rod_readout = (s->buttons & CONT_X) != 0;", c)

    def test_the_row(self):
        h = read("src/menu.h")
        self.assertIn("CROW_DEFAULTS, CROW_ROD, CONTROLS_ROWS };", h)
        d = read("src/menu_draw.c")
        self.assertIn('"FISHING ROD (EXP)" };', d)
        self.assertIn('"Experimental: tilt, swing and reel the rod to play."', d)   # Gouache 2026-11-14

    def test_the_save(self):
        h = read("src/settings.h")
        self.assertIn("#define SETTINGS_SIZE 370", h)
        self.assertIn("#define SETTINGS_SIZE_ROD 366", h)

    def test_docs(self):
        c = read("docs/CONTROLS.md")
        self.assertIn("* **Fishing rod (EXP)**", c)
        self.assertIn("Known limitation: Test with the rod alone on port A; with a rod and a pad together the first controller in port order is the pad.", c)
        self.assertIn("F-ROD-EXP", read("docs/plans/FEATURE_GAPS.md"))


if __name__ == "__main__":
    unittest.main()
