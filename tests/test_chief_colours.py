"""FIREFIGHT's Chief bots in their own colours (convert_bitmaps.py CHIEF_BOT_*, convert_models.py CC_BITMAP_MODELS, level.c cc_colour_prepare / FF_BOT_CC_ROW0): pins, and the real b30 tags when the ISO is readable."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
BS = chr(92)   # a backslash: the tag paths and the sources spell it twice


class Pins(unittest.TestCase):
    def test_rows_and_colours_agree_between_converter_and_game(self):
        bitmaps = (ROOT / "tools/assets/convert_bitmaps.py").read_text(encoding="utf-8")
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        allies = (ROOT / "src/firefight_allies.h").read_text(encoding="utf-8")
        row = int(re.search(r"^CHIEF_BOT_ROW0 = (\d+)", bitmaps, re.M).group(1))
        self.assertEqual(row, int(re.search(r"#define FF_BOT_CC_ROW0 (\d+)", level).group(1)))
        self.assertLessEqual(row + 3, 0x30, "the copy rows end at CC_COPY_ROWS (0x30)")
        colours = [tuple(float(v) for v in m.groups()) for m in re.finditer(r"\((\d\.\d+), (\d\.\d+), (\d\.\d+)\)", re.search(r"^CHIEF_BOT_COLOURS = (.*)$", bitmaps, re.M).group(1))]
        self.assertEqual(len(colours), 3)
        argb = [int(v, 16) for v in re.findall(r"0x([0-9a-f]{8})u", re.search(r"ffa_argb\(int slot\).*", allies).group(0))][1:4]
        self.assertEqual(len(argb), 3)
        for (r, g, b), c in zip(colours, argb):   # Blue, Red, White: the converter's colour is near the chat's armour colour (the bake's gain and saturation make it not the same number)
            self.assertAlmostEqual(r, ((c >> 16) & 255) / 255.0, delta=0.2)
            self.assertAlmostEqual(g, ((c >> 8) & 255) / 255.0, delta=0.2)
            self.assertAlmostEqual(b, (c & 255) / 255.0, delta=0.2)

    def test_the_chief_is_a_step_2_model_and_the_game_picks_the_bot_row(self):
        models = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        listing = models.split("CC_BITMAP_MODELS =")[1].split("_CC_MASKS")[0]
        self.assertIn("characters" + BS * 2 + "cyborg" + BS * 2 + "cyborg", listing)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("if (pl->bot) {", level)
        self.assertIn("const ob_slot_t *s = &ff_slot[pl->bot - 1u];", level)
        self.assertIn("cc_colour.row[c] = s->row;", level)
        self.assertIn("p->bot = (uint8_t)(i + 1);", level)

    def test_only_the_firefight_hosts_carry_the_copies(self):
        text = (ROOT / "tools/assets/convert_bitmaps.py").read_text(encoding="utf-8")
        self.assertIn('CHIEF_BOT_MAPS = ("b30", "c40", "d40", "d20")', text)
        self.assertIn('if "' + BS * 2 + "fp" + BS * 2 + '" in m.tags[base].path:', text)   # not the first person hands

    def test_recruit_rows_are_the_header_palette(self):
        """OUTPOST 8.1: the recruit copy rows are outpost_bodies.h's palette, in its order, below the companions' rows; the VRAM guard counts only the worn ones."""
        import convert_bitmaps as cb
        h = (ROOT / "src/outpost_bodies.h").read_text(encoding="utf-8")
        palette = [int(v, 16) for v in re.findall(r"0x([0-9a-f]{8})u", re.search(r"ob_recruit_palette\[\] = \{([^}]*)\}", h).group(1))]
        self.assertEqual(list(cb.RECRUIT_ARGB), palette)
        self.assertEqual(cb.RECRUIT_ROW0, int(re.search(r"#define OB_RECRUIT_ROW0 (\d+)u", h).group(1)))
        self.assertEqual(cb.CHIEF_BOT_ROW0, int(re.search(r"#define OB_COMPANION_ROW0 (\d+)u", h).group(1)))
        self.assertLessEqual(cb.RECRUIT_ROW0 + len(palette), cb.CHIEF_BOT_ROW0)
        self.assertEqual([r for r, _ in cb.bot_copy_colours()], [45, 46, 47] + list(range(30, 45)))
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("if (row >= OB_RECRUIT_ROW0 && !(firefight_mode && ((ff_cc_rows >> row) & 1u))) continue;", level)
        self.assertIn("ff_cc_rows = ob_rows_mask(ff_slot, bots);", level)
        self.assertIn("    if (firefight_mode) ff_squad_prepare();\n    if (!firefight_mode || gallery_on", level)


class RealTags(unittest.TestCase):
    def test_b30_chief_armour_gets_three_rows(self):
        try:
            import convert_bitmaps as cb
            import halotags as ht
            m = ht.load_map("b30")
        except BaseException as e:   # no ISO / config here
            self.skipTest(f"map not readable here: {type(e).__name__}")
        was = cb.MAP_ID
        try:
            cb.MAP_ID, cb.USE_IMPORT = "b30", True
            cb.TINT.clear()
            cb.TINT.update(cb.tint_table(m))
            table = cb.cc_copy_table(m)
            chief = {b: [r for r in rows if len(r) == 4] for b, rows in table.items() if any(len(r) == 4 for r in rows)}
            self.assertEqual(len(chief), 1, "one base map: the body's armour, not the hands")
            (base, rows), = chief.items()
            self.assertEqual(BS.join(("characters", "cyborg", "bitmaps", "cyborg")), m.tags[base].path)
            self.assertEqual([r[0] for r in rows], [45, 46, 47] + list(range(30, 45)))   # the companions, then the OUTPOST recruit palette
            cb.MAP_ID = "a10"
            self.assertFalse(any(len(r) == 4 for rs in cb.cc_copy_table(m).values() for r in rs), "a map FIREFIGHT does not host carries none")
        finally:
            cb.MAP_ID = was


if __name__ == "__main__":
    unittest.main()
