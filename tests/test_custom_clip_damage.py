"""A graph with custom clips keeps its damage table (a50 marine, hunter, captain): src/level.c load_graph_read merges the CUSTOM_KEY clips first, and the DCDA row counts the clips before the merge.  Source pin, and the baked counts of a50.  Playing the deaths needs a boot."""
from pathlib import Path
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
PAK = ROOT / "assets_build/a50/anims.pak"
GRAPH, CUSTOM, DAMAGE = 0x80000000, 0x90000000, 0xA0000000


class CustomClipDamage(unittest.TestCase):
    def test_the_table_is_checked_against_the_count_before_the_merge(self):
        start = LEVEL.index("static graph_t *load_graph_read(uint32_t antr_tag) {")
        body = LEVEL[start:LEVEL.index("\n}\n", start)]
        self.assertLess(body.index("const int baked_clips = g->set.anim_count;"), body.index("custom_clips_merge(g, antr_tag);"))
        self.assertIn("anim_damage_init(&g->damage, g->damage_blob, size, baked_clips) == 0", body)

    @unittest.skipUnless(PAK.exists(), "a50 anims not built")
    def test_a50_rows_count_the_base_graph_and_the_merge_would_differ(self):
        import custom_models
        rows = dict(custom_models.read_anims(PAK.read_bytes()))
        custom = [k & 0x0FFFFFFF for k in rows if k >> 28 == CUSTOM >> 28]
        self.assertTrue(custom)
        for tag in custom:
            base = struct.unpack_from("<H", rows[GRAPH | tag], 6)[0]
            extra = struct.unpack_from("<H", rows[CUSTOM | tag], 6)[0]
            baked = struct.unpack_from("<H", rows[DAMAGE | tag], 6)[0]
            self.assertEqual(baked, base, tag)
            self.assertNotEqual(baked, base + extra, tag)


if __name__ == "__main__":
    unittest.main()
