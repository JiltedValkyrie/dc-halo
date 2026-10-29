"""P1 (tester b8 report 2026-10-28, the a10c hall: eight 1008 triangle blast doors were 8064 of 12565 triangles): a shut, still blast door beyond DOOR_FAR_IN_WU is drawn
from Halo's own 'door blast closed' (424 triangles). Source pins for the rule, the hysteresis and what must never change (the placement, its device, a posed door, cutscenes)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class DoorFarModelTests(unittest.TestCase):
    def test_models_are_halos_own_pair(self):
        self.assertIn('"levels\\\\a10\\\\devices\\\\doors\\\\door blast\\\\door blast"', LEVEL)
        self.assertIn('"levels\\\\a10\\\\devices\\\\doors\\\\door blast closed\\\\door blast closed"', LEVEL)

    def test_hysteresis_band(self):
        inn = float(re.search(r"#define DOOR_FAR_IN_WU ([0-9.]+)f", LEVEL).group(1))
        out = float(re.search(r"#define DOOR_FAR_OUT_WU ([0-9.]+)f", LEVEL).group(1))
        self.assertGreater(inn, out)
        self.assertGreaterEqual(inn - out, 1.0)   # a camera bob never flips the model
        self.assertGreaterEqual(out, 5.0)         # the player at a door always sees the full one

    def test_rule_only_for_a_shut_still_door_outside_cutscenes(self):
        rule = body("static const model_t *door_far_model(")
        for term in ("!cinema_mode", "!cinematic_on", "!gallery_on", "!device_posed(m, pl)", "KEPT_DOOR", "translucent"):
            self.assertIn(term, rule)

    def test_only_the_drawn_model_changes(self):
        draw = body("static void draw_models(int translucent) {")
        self.assertIn("m = door_far_model(m, pl, dist2,", draw)
        rule = body("static const model_t *door_far_model(")
        self.assertNotIn("pl->model =", rule)
        self.assertNotIn("devices", rule)

    def test_closed_model_loaded_in_campaign_gameplay_only(self):
        self.assertIn("if (p->kind == 5 && campaign_mode && !cinema_mode) door_far_attach(", LEVEL)
        attach = body("static void door_far_attach(")
        self.assertIn("placement_mesh = 1", attach)   # its textures are requested on a reload too

    def test_kept_door_bit_survives_the_frame_write(self):
        self.assertIn("(*kept & KEPT_DOOR)", LEVEL)


if __name__ == "__main__":
    unittest.main()
