"""Her ruling 2026-10-28 (after the a10c hall boot): a fully open door is not drawn on any map until it starts to close. Source pins: only doors
(device type 0), only fully open (position 1) and not closing (velocity >= 0), skipped at the top of draw_models' draw loop (both passes), and only
the drawing: the device and its collision are not touched."""
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class DoorOpenHiddenTests(unittest.TestCase):
    def test_rule(self):
        rule = body("static int door_open_hidden(const placement_t *pl) {")
        for term in ("pl->kind != 5", "door_named", "dev->type == 0", "dev->position >= 1.0f", "dev->position_velocity >= 0.0f", "dev->valid", "!(dev->dflags & DEVICE_F_REVERSED)"):
            self.assertIn(term, rule)
        self.assertNotIn("position =", rule.replace("position >=", ""))   # reads the device, never writes it

    def test_only_models_named_door(self):   # device type 0 is also cryotubes, lifepod devices, holo controls, lights
        self.assertIn('strstr(slash + 1, "door") != NULL', LEVEL)

    def test_draw_loop_skips_it(self):
        draw = body("static void draw_models(int translucent) {")
        self.assertIn("if (door_open_hidden(pl)) continue;", draw)


if __name__ == "__main__":
    unittest.main()
