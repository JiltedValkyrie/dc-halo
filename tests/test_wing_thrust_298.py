"""#298: the gameplay Banshee wingtip ribbon reads function C (VEHSND_VEH_BOOST = vel / max x thrust), and vehsound_sample leaves thrust at 0: the level fills it."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class WingThrust(unittest.TestCase):
    def test_gameplay_ribbon_sets_the_thrust(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")
        body = level[level.index("static void draw_wing_ribbons(void) {"):]
        body = body[:body.index("\n}\n")]
        self.assertLess(body.index("vehsound_sample(t, v, &in);"), body.index("in.thrust = shz_fmaxf(shz_saturatef(v->throttle_i)"))
        self.assertLess(body.index("in.thrust = "), body.index("vehsound_mode_value(VEHSND_VEH_BOOST, &in)"))

    def test_sample_leaves_thrust_zero(self):
        sound = (ROOT / "src/vehsound.c").read_text(encoding="utf-8")
        self.assertIn("case VEHSND_VEH_BOOST: r = (in->vel_mag / fwd * in->thrust - 0.05f)", sound)
        sample = sound[sound.index("void vehsound_sample(const dcvh_type_t *t, const vehicle_t *v, vehsnd_in_t *o) {"):]
        self.assertNotIn("thrust", sample[:sample.index("\n}\n")])


if __name__ == "__main__":
    unittest.main()
