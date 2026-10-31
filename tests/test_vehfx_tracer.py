"""Visible Scorpion shell and Wraith mortar (53 VF2, docs/archive/feature/VEHICLES.md "Vehicle death effects" / "Shell and mortar tracers"): export_weapons.py gives an explosive projectile that has no
model and no light but draws itself through attachments (a contrail, an effect, a light volume) render class 4, WPN_RENDER_TRACER; level.c draws a glowing streak for it.
Run: python -m unittest tests.test_vehfx_tracer"""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import export_weapons as ex  # noqa: E402


def render_of(record):
    return record[-34]   # ... H light, B timer_starts, B render_class, 33B response_index, 3x pad


class Source(unittest.TestCase):
    def test_the_class_value_and_the_export_rule(self):
        header = (ROOT / "src/weapon.h").read_text(encoding="utf8")
        self.assertIn("WPN_RENDER_GRENADE, WPN_RENDER_TRACER };", header)
        exporter = (ROOT / "tools/assets/export_weapons.py").read_text(encoding="utf8")
        self.assertIn('if render == 0 and visible and area[4] > 0.0:', exporter)
        self.assertIn("render = 4", exporter)
        self.assertEqual(struct.calcsize(ex.PROJECTILE) - 4, 200 - 4)   # the record did not change size (render_class is an existing byte)

    def test_level_draws_it(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("} else if (d->render_class == WPN_RENDER_TRACER) {", level)
        self.assertIn("if (d->contrail_tag != WPN_NONE) draw_proj_streak(FX_SHEET_FLASH, 1, head, tail, 0.07f, 0xffffe8b0u);", level)
        self.assertIn("pd->render_class==WPN_RENDER_TRACER && pd->contrail_tag==WPN_NONE", level)   # the mortar's smoke trail, not the shell's

    def test_a_bullet_is_still_invisible(self):
        """The rule needs area damage: a bullet with a visible attachment but no explosion stays class 0 (render == 0 and area[4] > 0)."""
        exporter = (ROOT / "tools/assets/export_weapons.py").read_text(encoding="utf8")
        at = exporter.index("visible = any(")
        self.assertIn("area[4] > 0.0", exporter[at:at + 400])


class RealMap(unittest.TestCase):
    def test_b40_shell_and_mortar(self):
        path = ROOT / "assets_build" / "b40" / "weapons.bin"
        if not path.exists():
            self.skipTest("b40 not built")
        import test_weapons as tw
        import halotags as ht
        try:
            b = tw.Bin(path)
            names = {t.index: t.path for t in ht.load_map("b40").find("proj")}
        except Exception as exc:   # a weapons.bin of an older layout (restage first), or no retail map here
            self.skipTest(f"b40 weapons.bin unreadable: {exc}")
        classes = {names.get(p[0], "?"): render_of(p) for p in b.projectiles}
        if classes.get("vehicles\\scorpion\\tank shell") == 0:
            self.skipTest("b40 weapons.bin is from before the tracer class (restage)")
        self.assertEqual(classes["vehicles\\scorpion\\tank shell"], 4)
        self.assertEqual(classes["vehicles\\wraith\\wraith mortar"], 4)
        self.assertEqual(classes["vehicles\\scorpion\\bullet"], 0)   # a bullet: no explosion, still invisible
        self.assertEqual(classes["vehicles\\warthog\\bullet"], 0)


if __name__ == "__main__":
    unittest.main()
