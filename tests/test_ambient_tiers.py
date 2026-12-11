"""AICA tier order for the gameplay ambience (docs/archive/audio/AUDIO_TIERS.md): beds first under a small lazy floor, then variety, then the
ambient details, then chatter. b17 a30_a: ambl0 (124 KB) was refused with 218 KB free because the 128 KB headroom was a tax (resident 1569 KB,
budget 1787 KB), and 130 KB stayed unused at the end of the load."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
AMBIENT = (ROOT / "src" / "ambient.c").read_text(encoding="utf-8")
SFX = (ROOT / "src" / "sfx.c").read_text(encoding="utf-8")


def headroom():
    m = re.search(r"#define AICA_LAZY_HEADROOM \((\d+)u \* 1024u\)", LEVEL)
    return int(m.group(1)) * 1024


def fits(resident, need, budget, room):
    """src/sfx.c make_room with nothing evictable (every preload is pinned at load)."""
    return resident + need <= (budget - room if budget > room else 0)


class AmbientTiers(unittest.TestCase):
    def test_make_room_rule_is_the_model(self):
        self.assertIn("budget = budget > headroom ? budget - headroom : 0;\n    while (resident + bytes > budget) {", SFX)

    def test_b17_a30_a_keeps_its_bed(self):
        kb = 1024
        resident, budget = 1569 * kb, 1787 * kb
        self.assertTrue(fits(resident, 124 * kb, budget, headroom()))                 # ambl0 loads
        self.assertFalse(fits(resident + 124 * kb, 176 * kb, budget, headroom()))     # ambl1 still does not
        self.assertLessEqual(headroom(), 48 * kb)                                     # a floor for lazy clips, not a tax

    def test_load_order(self):
        keys = ["ambient_defer_details(1);", "ambient_init(name, map_file(\"sfx/ambient.bin\"), cluster_at);", "ambient_defer_details(0);",
                "if (details_first) { sfx_set_preload_headroom(mp_mode ? 0u : AICA_DETAIL_HEADROOM); ambient_preload_details();", "for (unsigned i = 0; i < aica_variety_n && (!vcap || sfx_resident_bytes() - aica_first < vcap); i++) {", "if (!details_first) ambient_preload_details();",
                "if (campaign_mode && aivox.loaded && !allies_first) aivox_prepare_allies(&aivox);", "if (campaign_mode && aivox.loaded && !chatter_first) { sfx_set_preload_headroom(chatter_headroom_bytes()); aivox_prepare_chatter(&aivox); }", "sfx_set_preload_headroom(0);\n        load_sound_row(\"variety/chatter\");"]   # d40 loads its chatter before the variety (#45), a30_a its allies before the details (#53; test_aica_tiers.py)
        start = LEVEL.index("sfx_set_preload_headroom(mp_mode ? 0u : AICA_LAZY_HEADROOM);")   # F15.a: a match sets 0, gameplay the lazy headroom
        at = [LEVEL.index(k, start) for k in keys]
        self.assertEqual(at, sorted(at))

    def test_a10_keeps_variety_before_details(self):
        self.assertIn('const int details_first = strncmp(name, "a10", 3) && strcmp(name, "x10hangar");', LEVEL)   # level_view's name is the BSP; every a10 BSP, F78 / F82 frozen

    def test_beds_before_details_in_ambient_init(self):
        body = AMBIENT[AMBIENT.index("int ambient_init("):]
        self.assertLess(body.index("preload_blocks(AMB_BLOCKS_BEDS);"),
                        body.index("preload_blocks(AMB_BLOCKS_DETAILS);"))
        self.assertIn("if (block_kind(name) != kind", AMBIENT)
        # emitters: their own pass
        self.assertIn('if (strncmp(name, "ambs", AMB_BLOCK_PREFIX_BYTES) == 0)', AMBIENT)


if __name__ == "__main__":
    unittest.main()
