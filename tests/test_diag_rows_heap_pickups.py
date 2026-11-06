"""Lead's blockers #8 / row 6 (2026-11-06): PARITYTEST-only diagnostic rows in level.c. HEAPCLASS (in-use chunks by size class at the level load end and every 60 s of play: which class grows
across the HEAPLEAK +395..+625 KB) and PICKUP CENSUS (the weapon / equipment supply of the loaded BSP against what can spawn: d40 THE MAW out of grenades and rockets). A release image carries
neither (#if SERIAL_VERBOSE, 0 B), neither prints per frame, and the pickup decode stays ONE function shared with populate_pickups."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def span(start, end):
    i = LEVEL.index(start)
    return LEVEL[i:LEVEL.index(end, i)]


class DiagRowTests(unittest.TestCase):
    def test_heap_class_row_is_log_full_only_and_once_per_minute(self):
        block = span("enum { HEAP_CLASSES = 10 };", "static void heap_class_tick(void) {}")
        self.assertIn("#if SERIAL_VERBOSE", LEVEL[LEVEL.index("enum { HEAP_CLASSES = 10 };") - 200:LEVEL.index("enum { HEAP_CLASSES = 10 };")])
        self.assertIn("if (!serial_verbose) return;", block)
        self.assertIn(">= 60000u", block)
        self.assertEqual(LEVEL.count('heap_class_row("level loaded");'), 1)
        self.assertEqual(LEVEL.count("heap_class_tick();"), 1)
        gameplay = LEVEL[LEVEL.index("debug_teleport_frame();   /* DEBUG TOOLS: TELEPORT TO CLUSTER */"):][:300]
        self.assertIn("heap_class_tick();", gameplay)   # the gameplay frame, never a menu or a cutscene loop
        self.assertEqual(len(re.findall(r'printf\("HEAPCLASS', block)), 3)   # the head row and the two class rows, no per-chunk spam

    def test_pickup_census_is_capped_and_shares_the_decode(self):
        block = span("#define PICKUP_CENSUS_LINES 96u", "static void pickup_census_row(const char *where) { (void)where; }")
        self.assertIn("if (!serial_verbose) return;", block)
        self.assertIn("lines++ < PICKUP_CENSUS_LINES", block)
        self.assertIn("pickup_item_kind(item, &kind, &amount)", block)
        self.assertEqual(LEVEL.count('pickup_census_row("level loaded");'), 1)
        populate = span("static void populate_pickups(void) {", "static void pickup_census_row") if False else LEVEL[LEVEL.index("static void populate_pickups(void) {"):][:3500]
        self.assertIn("pickup_item_kind(item,&kind,&amount)", populate)
        self.assertEqual(LEVEL.count("WPN_ITEM_POWERUP && item->powerup==3"), 1)   # one decode, not two


if __name__ == "__main__":
    unittest.main()
