"""OUTPOST / FIREFIGHT enemies at their lowest tier (her ruling 2026-10-27): source pins; the look needs a boot."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Pins(unittest.TestCase):
    def test_roster_models_skip_the_side_pak(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        row = level.split("static void model_row(")[1].split("static int load_model(")[0]
        self.assertIn("const int enemy_low = (firefight_mode && ff_roster_enemy_model(asset_tag_name(tag))) || (ram_l2_char_base && !gallery_on && campaign_enemy_model_name(asset_tag_name(tag))) || (cinema_mode && !cine_hero_name(asset_tag_name(tag)));", row)
        self.assertIn("tier_pak && !base && !enemy_low ?", row)

    def test_enemies_draw_their_super_low_far_mesh(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("m->ff_low_far = firefight_mode && ff_roster_enemy_model(name) && model_far_lighter(m);", level)
        self.assertIn("if (mode == IMPOSTOR_DRAW_NEAR && firefight_mode && m->ff_low_far && !cinema_mode)", level)
        self.assertIn(".exempt = m->hero || (firefight_mode && m->ff_low_far && !cinema_mode) ||", level)

    def test_elite_special_outpost_row_is_super_low(self):
        conv = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn(r'OUTPOST_SLOT_LODS = {"characters\\elite\\elite_special\\elite_special": ("low", "super low")}', conv)
        self.assertIn("arena_rows.append((t.index, o_blob, zlib.crc32(blob)))", conv)

    def test_no_ally_on_a_roster(self):
        waves = (ROOT / "src/firefight_waves.h").read_text(encoding="utf-8")
        models = set(re.findall(r'\{ (?:"([^"]+)"|(FF_\w+)), ', waves.split("ff_roster_flood[] = {")[1].split("ff_roster_group(")[0]))
        names = " ".join(a or b for a, b in models)
        for ally in ("cyborg", "marine", "captain", "johnson"):
            self.assertNotIn(ally, names)


if __name__ == "__main__":
    unittest.main()
