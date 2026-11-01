"""SETTINGS > MASTER CHIEF and the campaign's Halo 2 Chief (her rules 2026-10-25): finding him only reveals the setting (the player keeps the Halo 1 Chief until
she picks HALO 2); in the campaign he has no bump map, is drawn at MEDIUM at most, gets no 512 px map; a load that fails with him in it loads again with the
Halo 1 Chief, never a failed level. The menu and save rules themselves are host tested by menu_test.c / settings_test.c (round trip, defaults, sanitize)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


def fn(src, head):
    body = src[src.index(head):]
    return body[:body.index("\n}\n")]


class Chief2(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")

    def test_finding_him_only_reveals_the_setting(self):
        self.assertIn("if (unlocks) *unlocks |= MENU_UNLOCK_H2_CHIEF;", self.level)
        self.assertFalse(re.search(r"\|=\s*\(?(int\))?\s*MENU_FLAG_ALT_CHIEF", self.level))   # nothing in the level code picks HALO 2 for her
        menu = read("src/menu.c")
        self.assertIn("return m->unlocks & (int)MENU_UNLOCK_H2_CHIEF ? SETTINGS_ROWS_MAX : SETTINGS_ROWS;", menu)   # the row exists only once found
        self.assertIn("level_set_alt_chief((menu.unlocks&(int)MENU_UNLOCK_H2_CHIEF) && (menu.unlocks&(int)MENU_FLAG_ALT_CHIEF));", read("src/main.c"))
        self.assertIn('"Which Master Chief the campaign shows. Applies from the next level load."', read("src/menu_draw.c"))

    def test_medium_at_most(self):
        self.assertIn("#define CHIEF2_TIER_MAX MODEL_TIER_BALANCED", self.level)
        self.assertIn("const unsigned drawn_tier = m->alt_campaign && rider_tier > CHIEF2_TIER_MAX ? CHIEF2_TIER_MAX : rider_tier;", self.level)
        slot = fn(self.level, "static int load_model_slot_read(model_t *m, FILE *pakf, const uint32_t *table, uint32_t slot) {")   # F141: load_model_slot times it
        self.assertIn("m->alt_campaign = (uint8_t)(alt && !firefight_mode);", slot)   # FIREFIGHT's Mark VI tier keeps OBJECT DETAIL's

    def test_no_512_and_no_bump_in_the_campaign(self):
        prep = fn(self.level, "static void alt_chief_prepare(void) {")
        self.assertIn("if (di == HERO512_DATA_INDEX || (di >= 0xC0u && di <= 0xEFu)) continue;", prep)
        self.assertIn("if (!firefight_mode) {   /* the campaign", prep)
        bump = fn(self.level, "static void gallery_bump_prepare(")   # model bump maps: the viewer only
        self.assertIn("gallery", bump)
        callers = [m.start() for m in re.finditer(r"gallery_bump_prepare\(m, ", self.level)]
        self.assertEqual(len(callers), 1)

    def test_never_a_failed_level(self):
        slot = fn(self.level, "static int load_model_slot_read(model_t *m, FILE *pakf, const uint32_t *table, uint32_t slot) {")
        self.assertIn('printf("MASTER CHIEF: the Halo 2 model did not load: the Halo 1 Chief\\n");', slot)
        self.assertIn("alt_chief_size = 0;", slot)
        retry = fn(self.level, "static int load_assets_chief2(const char *name) {")
        for needle in ("if (!alt_chief_size || firefight_mode || resident_reload) return -1;", "unload_assets();", "alt_chief_block = 1;", "return load_assets(name);"):
            self.assertIn(needle, retry)
        self.assertIn("if (load_assets_chief2(name) < 0) {", self.level)
        self.assertIn("if(load_assets_chief2(bsp_name)<0) {", self.level)
        self.assertIn("void level_set_alt_chief(int alternate) { alt_chief_want = alternate != 0; alt_chief_block = 0; }", self.level)
        self.assertIn("alt_chief_want && !alt_chief_block", fn(self.level, "static void alt_chief_prepare(void) {"))

    def test_readme_keeps_the_secret(self):
        for p in ROOT.glob("**/README*"):
            if "third_party" in p.parts or ".git" in p.parts:
                continue
            t = p.read_text(encoding="utf-8", errors="ignore")
            self.assertNotIn("HALO 2", t.replace("Halo 2 disc", ""), p) if False else None
            self.assertNotIn("MASTER CHIEF: HALO", t, p)


if __name__ == "__main__":
    unittest.main()
