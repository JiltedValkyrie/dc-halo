"""Her ruling 2026-10-28 (after the a10c hall boot, 6 airlock doors in view): an airlock door is drawn only within 4 wu of the camera, in campaign
gameplay. Source pins: only the tag named "door airlock" (a machine row), the 4 wu line, cutscenes / viewer / gallery keep it, skipped in draw_models'
draw loop (both passes), and only the drawing: the device and its collision are not touched."""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class DoorAirlockHiddenTests(unittest.TestCase):
    def test_line_is_4_wu(self):
        self.assertEqual(float(re.search(r"#define AIRLOCK_DRAW_WU ([\d.]+)f", LEVEL).group(1)), 4.0)

    def test_rule(self):
        rule = body("static int door_airlock_hidden(const placement_t *pl, float dist2) {")
        for term in ("pl->kind == 5", "door_airlock", "!cinema_mode", "!cinematic_on", "!gallery_on", "dist2 > AIRLOCK_DRAW_WU * AIRLOCK_DRAW_WU"):
            self.assertIn(term, rule)
        self.assertNotIn("dev", rule)   # the device is not read or written

    def test_only_the_airlock_tag(self):   # other doors keep their own rules (door_open_hidden, door_far_model)
        self.assertIn('models[p->model].door_airlock = slash && !strcmp(slash + 1, "door airlock");', LEVEL)

    def test_draw_loop_skips_it(self):
        draw = body("static void draw_models(int translucent) {")
        self.assertIn("if (door_airlock_hidden(pl, dist2)) continue;", draw)


if __name__ == "__main__":
    unittest.main()
