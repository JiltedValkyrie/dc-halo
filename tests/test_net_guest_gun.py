"""Guest at a vehicle: turrets, passenger shots, and the host's AI never firing for a guest (source pins; the look and the shots are the paired run's)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="surrogateescape")
GAMEPLAY = (ROOT / "src/gameplay.c").read_text(encoding="utf-8", errors="surrogateescape")


def body(text, head):
    b = text[text.index(head):]
    return b[:b.index("\n}\n")]


class GuestGun(unittest.TestCase):
    def test_turrets_aim_and_never_fire(self):
        b = body(LEVEL, "MP_NV_SMALL static void mp_level_guest_turrets(")
        self.assertIn("vehicle_gun_player_aim", b)      # its own
        self.assertIn("mp_snapshot_local", b)           # another human's, from SNAP
        self.assertIn("vehweapon_aim", b)
        for banned in ("vehweapon_tick", "vehicle_gun_shots", "mp_net_send"):
            self.assertNotIn(banned, b)
        self.assertIn("mp_level_guest_turrets(r, ticks);", body(LEVEL, "MP_NV_SMALL static void mp_level_vehicles_guest("))

    def test_passenger_fires_by_input_and_is_noted(self):
        b = body(LEVEL, "MP_NV_SMALL static void mp_level_remote_passenger_fire(")
        self.assertIn("NET_INPUT_FIRE | NET_INPUT_SECONDARY", b)
        self.assertIn("mp_fire_human_weapon", b)        # calls mp_fx_note
        self.assertIn("mp_fx_note(slot, NET_SNAP_EV_SHOT)", body(LEVEL, "static int mp_fire_human_weapon("))
        self.assertIn("mp_level_remote_passenger_fire(r, o, p, slot, action);", LEVEL)

    def test_no_ai_fire_for_a_guest(self):
        b = body(GAMEPLAY, "static void attack(gameplay_t *g")
        self.assertLess(b.index("GP_AI_REMOTE_HUMAN"), b.index("gunner_attack"))

    def test_gun_effects_only_at_the_gun(self):
        self.assertIn("vehicles.v[player_vehicle].gunner == 0 ? player_vehicle : -1", LEVEL)
        self.assertIn("vehicle_ai_gunner(&vehicles.v[actor_vehicle[slot] - 1]) == slot", LEVEL)


if __name__ == "__main__":
    unittest.main()
