"""#267 (her c40 boot: no generator marker, no Cortana line, the marker jumps to the Banshee ledge, "the banshee never shows up").
Fix: vehicle_models_load loads the flyable alien fighter (vehicle_runs_over: the Banshee player_fighter_pass flies) even when the map has no Banshee path;
c40 has no vehpaths.bin, so its 19 Banshee placements (fly_away_1, the one e5_a's vehicle_load_magic fills) were never drawn or created.
Diag: SCRIPT CONV / SOUND / NAV rows, verbose (PARITYTEST) images only, one a script event, 64 a level; release objects differ by one call target only."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


def body(src, head):
    i = src.index(head)
    return src[i:src.index("\n}\n", i)]


class BansheeGate(unittest.TestCase):
    def test_fighter_model_loads_without_a_path(self):
        load = body(LEVEL, "static void vehicle_models_load(")
        self.assertIn("if (!(vehicle_runs_over(ty) && (vehicle_type_simulated(ty) || map_current() != MAP_B40)) && !vehicle_type_kinematic(&vehicle_defs, t) && !vehicle_type_fixed(ty)) continue;", load)
        self.assertIn("#define MAP_B40 4", (ROOT / "src/map.h").read_text(encoding="utf-8"))   # b40 DEPARTURE (RAM): the old gate there
        self.assertIn('{ "b40", "ASSAULT ON THE CONTROL ROOM"', (ROOT / "src/map.c").read_text(encoding="utf-8"))
        veh = (ROOT / "src/vehicle.c").read_text(encoding="utf-8")
        runs = body(veh, "int vehicle_runs_over(const dcvh_type_t *t) {")
        self.assertIn("t->vehicle_type == DCVH_VEHICLE_ALIEN_FIGHTER && !(t->type_flags & DCVH_TYPE_PHYS_OLD)", runs)   # the lifepods (old physics) stay out
        fighter = body(veh, "static void player_fighter_pass(vehicles_t *vs, const vehicle_defs_t *d, const vehicle_control_t ctl[VEHICLE_MAX], const vehicle_world_t *world) {")
        self.assertIn("if (t->vehicle_type != 5 || (t->type_flags & DCVH_TYPE_PHYS_OLD)) continue;", fighter)   # the same set the gate now loads


class ScriptRows(unittest.TestCase):
    def test_verbose_only_and_capped(self):
        i = LEVEL.index("static int script_diag_ok(void) {")
        self.assertGreater(i, LEVEL.rindex("#if SERIAL_VERBOSE", 0, i))
        ok = body(LEVEL, "static int script_diag_ok(void) {")
        self.assertIn("return script_diag_rows < 64 ? (script_diag_rows++, 1) : 0;", ok)
        for row in ('"SCRIPT NAV %s %s %lu tick %lu\\n"', '"SCRIPT CONV %lu status %u tick %lu\\n"', '"SCRIPT SOUND tag %lu %s %lu ms conv %lu tick %lu\\n"',
                    '"SCRIPT SOUND tag %lu queue full (32)\\n"'):
            at = LEVEL.index(row)
            self.assertGreater(at, LEVEL.rindex("#if SERIAL_VERBOSE", 0, at), row)
            self.assertLess(at, LEVEL.index("#endif", at), row)

    def test_rows_after_the_event_is_applied(self):
        rows = LEVEL.index('"SCRIPT CONV %lu status %u tick %lu\\n"')
        self.assertGreater(rows, LEVEL.index("campaign.state.conv_status[e.arg]=(uint8_t)ai_conversation_begin(&ai_state,&ai_data,&campaign,e.arg);"))
        self.assertLess(rows, LEVEL.index("        uint8_t placed_fresh[CAMPAIGN_MAX_SPAWNS/8];"))


if __name__ == "__main__":
    unittest.main()
