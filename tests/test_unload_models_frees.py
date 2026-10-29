"""G1 (tester report b8, 2026-10-28): after a level the next BSP could not be allocated. placement_halo (a parallel array load_models callocs beside
placement_light) was freed by neither unload_models nor unload_models_resident, so it stayed pinned in the heap while the next BSP loaded. Every
per-placement array load_models allocates must be freed and NULLed by both unloads."""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class UnloadTests(unittest.TestCase):
    def test_placement_arrays_released(self):
        load = body("static int load_models(const char *name) {")
        arrays = sorted(set(re.findall(r"^\s*(placement_\w+)\s*=\s*(?:c|m)alloc\(", load, re.M)))
        self.assertIn("placement_halo", arrays)
        for fn in ("static void unload_models(void) {", "static void unload_models_resident(void) {"):
            text = body(fn)
            for a in arrays:
                self.assertRegex(text, r"free\(%s\)" % a, "%s: %s not freed" % (fn, a))
                self.assertRegex(text, r"%s = NULL" % a, "%s: %s not NULLed" % (fn, a))


if __name__ == "__main__":
    unittest.main()
