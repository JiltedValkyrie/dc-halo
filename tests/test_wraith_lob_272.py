"""#272 (her: "None of the wraiths ever do" fire at the player): (i) the AI gunner lobs (projectiles.c:1939-1992 (lob sign :1987) the high arc) past the bombarding variant's `super ballistic range`
(actor_combat.c:1881-1886 current_fire_target_superballistic -> weapon_aim); (ii) every map whose wraith pilot has a bombardment range (a50, b40, c40) gets the ai.bin tail, version 4:
firing tag u32, bombardment range f32, super ballistic range f32. VEHGUN: why an AI gunner holds (once a vehicle a load) and its first shot, verbose (PARITYTEST) images only."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


def body(src, head):
    i = src.index(head)
    return src[i:src.index("\n}\n", i)]


class Lob(unittest.TestCase):
    def test_projectile_aim_takes_lob(self):
        veh = (ROOT / "src/vehweapon.c").read_text(encoding="utf-8")
        aim = body(veh, "int vehweapon_projectile_aim(unsigned kind, int trigger, const float origin[3], const float target[3], float gravity_scale, int lob, float out[3]) {")
        self.assertIn("shz_divf((lob ? shz_sqrtf(disc) : -shz_sqrtf(disc)) - bd, 2.0f * a);", aim)
        self.assertIn("vehweapon_projectile_aim(w->kind, trigger, origin, f->ai_target, f->gravity_scale, f->lob, v);", veh)
        self.assertIn("uint8_t posed_ok[2], ai, lob;", (ROOT / "src/vehweapon.h").read_text(encoding="utf-8"))   # was a pad: the frame keeps its size

    def test_the_level_lobs_past_the_variants_range(self):
        lob = body(LEVEL, "static int vehicle_gun_lob(unsigned kind, const float o[3], const float target[3]) {")
        self.assertIn("if (!p || !(sb > 0.0f) || p->firing_tag != ai_data.bombard_tag) return 0;", lob)
        self.assertIn("> sb * sb;", lob)


class AiBin(unittest.TestCase):
    def test_every_bombarding_map(self):
        camp = (ROOT / "tools/assets/convert_campaign.py").read_text(encoding="utf-8")
        row = body(camp.replace("\n\n\n", "\n}\n"), "def bombard_row(map_name):")
        self.assertNotIn('map_name != "b40"', row)
        self.assertIn('float(t.node["super ballistic range"])', row)
        ai = (ROOT / "src/ai.c").read_text(encoding="utf-8")
        self.assertIn("if (tail == 12u) memcpy(&d->bombard_super_ballistic, buf + at + gate_bytes + 8, 4);", ai)


class VehgunRow(unittest.TestCase):
    def test_verbose_only_and_once(self):
        for head in ("static void vehgun_row(int vi, const vehicle_t *v, unsigned held, unsigned pulls, float along, int lob) {", "static uint64_t vehgun_rowed, vehgun_fired;"):
            at = LEVEL.index(head)
            self.assertGreater(at, LEVEL.rindex("#if SERIAL_VERBOSE", 0, at), head)
            self.assertLess(at, LEVEL.index("#endif", at), head)
        row = body(LEVEL, "static void vehgun_row(int vi, const vehicle_t *v, unsigned held, unsigned pulls, float along, int lob) {")
        self.assertIn("(vehgun_rowed >> vi & 1u)) return;", row)
        self.assertIn("if (!(vehgun_fired >> vi & 1u)) { vehgun_fired |= 1ull << vi;", row)
        call = LEVEL.index("                    vehgun_row(vi, v, held, vehicle_gun_pulls[vi], along, f.lob);")
        self.assertGreater(call, LEVEL.rindex("#if SERIAL_VERBOSE", 0, call))


if __name__ == "__main__":
    unittest.main()
