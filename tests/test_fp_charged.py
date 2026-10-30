"""F42: the charged / overcharged first-person states (OpenCE interface/first_person_weapons.c: _first_person_weapon_state_charged :154, the message from weapons.c:1640
weapon_trigger_fully_charged, the state's animation = _first_person_weapon_animation_overcharged :2287, the overcharged jitter overlay :1328-1343 and :1940-1980).
Wiring checks of the port: fp_weapon.c holds CHARGED on its last frame, a fire may leave it, the jitter overlay is dropped when the state leaves; level.c sends the message on
WPN_EV_CHARGED and the overcharge fraction every frame; weapon.c weapon_overcharged is 1 - charge time left / charged time."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class Charged(unittest.TestCase):
    def test_fp_weapon(self):
        c, h = read("src/fp_weapon.c"), read("src/fp_weapon.h")
        self.assertIn("FP_STATE_CHARGED", h)
        self.assertIn("FP_MSG_CHARGED", h)
        self.assertIn("case FP_STATE_CHARGED: return ANIM_SLOT_OVERCHARGED;", c)
        self.assertIn("fp->state != FP_STATE_CHARGED)", c)   # a fire leaves a charged state (:994)
        self.assertIn("if (fp->state == FP_STATE_CHARGED && fp->frame + 1 >= frames) {", c)   # holds the last frame
        self.assertIn("(fp->overcharged + 1.0f) * 2.0f + fp->jitter_frame", c)   # :1972
        self.assertIn("anim_orient_overlay_continuous(set, fp->jitter_anim, fp->jitter_frame, fp->overcharged + 0.5f, o);", c)   # :1341
        self.assertIn("fp->jitter_anim = -1;\n    fp->rng", c)

    def test_level_and_weapon(self):
        lv = read("src/level.c")
        self.assertIn("if (ev & WPN_EV_CHARGED) fp_message(&fp, FP_MSG_CHARGED);", lv)
        self.assertIn("fp_set_overcharged(&fp, weapon_overcharged(&weapon));", lv)
        w = read("src/weapon.c")
        self.assertIn("float weapon_overcharged(const weapon_t *w) {", w)
        self.assertIn("1.0f - w->charge_t / total", w)


if __name__ == "__main__":
    unittest.main()
