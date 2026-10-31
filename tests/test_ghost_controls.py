"""9c GC (docs/archive/feature/GHOST_DESIGN.md piece G2): the player's Ghost controls, the strafe sign, the unit-length throttle and the scout's camera marker fallback.

OpenCE: input/input_abstraction.c :643-651 (strafe is +left: D-pad left = +1, -left_stick.x), game/player_control.c :1131-1132 (throttle.i = forward,
throttle.j = strafe), :1593-1598 (a throttle longer than 1 is scaled to unit length), units/units.c :7406-7419 + objects/objects.c :1979-1993 (a named
camera marker the model lacks is node 0). The sign itself is checked by tests/controls_test.c (test_hud.ControlsTests); the Warthog's bit identity by
tests/test_vehicle_ghost.py WarthogIdentity, which these changes do not touch (vehicle.c is unchanged).
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def function(text, name):
    m = re.search(r"^static [^\n]*\b" + name + r"\(", text, re.M)
    if not m:
        raise AssertionError(name)
    start = m.start()
    depth, i = 0, text.index("{", start)
    while True:
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[start:i + 1]
        i += 1


def unit_clamp(i, j):
    """level.c vehicle_seated_input's scout rule, as Python: per axis to [-1, 1], then unit length."""
    i, j = max(-1.0, min(1.0, i)), max(-1.0, min(1.0, j))
    m2 = i * i + j * j
    if m2 > 1.0:
        k = m2 ** -0.5
        i, j = i * k, j * k
    return i, j


class GhostControls(unittest.TestCase):
    def setUp(self):
        self.level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.controls = (ROOT / "src/controls.c").read_text(encoding="utf-8")

    def test_strafe_is_left_positive(self):
        self.assertIn("out->strafe = co->value[ACT_STRAFE_LEFT] - co->value[ACT_STRAFE_RIGHT];", self.controls)

    def test_unit_length_only_for_the_scout(self):
        body = function(self.level, "vehicle_seated_input")
        at = body.index("DCVH_VEHICLE_ALIEN_SCOUT")
        self.assertIn("if (m2 > 1.0f)", body[at:at + 600])
        self.assertIn("player_control.c :1593-1598", body)
        # the Warthog keeps the per axis clamp (her ruling): the clamp lines before the scout block are the old ones
        self.assertIn("c->throttle_i = cv.throttle < -1.0f ? -1.0f : cv.throttle > 1.0f ? 1.0f : cv.throttle;", body)

    def test_unit_length_numbers(self):
        i, j = unit_clamp(1.0, 1.0)
        self.assertAlmostEqual(i, 0.70710678, places=6)
        self.assertAlmostEqual(j, 0.70710678, places=6)
        self.assertEqual(unit_clamp(1.0, 0.0), (1.0, 0.0))
        self.assertEqual(unit_clamp(0.6, -0.8), (0.6, -0.8))   # already unit: unchanged

    def test_scout_camera_marker_falls_back_to_node_0(self):
        body = function(self.level, "vehicle_markers_setup")
        self.assertIn("ty->vehicle_type == DCVH_VEHICLE_ALIEN_SCOUT", body)
        self.assertIn("model_node_bind(m, 0, &bind);", body)
        self.assertIn("objects.c :1979-1993", body)


if __name__ == "__main__":
    unittest.main()
