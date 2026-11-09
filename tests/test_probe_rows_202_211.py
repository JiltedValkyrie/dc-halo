"""PARITYTEST probe rows (Lead 2026-11-09, her b6 log): #202 VEHSND prints again when the ride changes (a driver gets in), #211 B one RUMBLE row a match. SERIAL_VERBOSE only. Source pins."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
RUMBLE = (ROOT / "src" / "rumble.c").read_text(encoding="utf-8")


def body(text, head):
    fn = text[text.index(head):]
    return fn[:fn.index("\n}")]


class ProbeRows(unittest.TestCase):
    def test_vehsnd_counts_from_each_ride(self):
        b = body(LEVEL, "static void vehsound_probe_row(void) {")
        self.assertIn("player_vehicle * 64 + (player_seat & 15) * 2 + (vehicles.v[player_vehicle].driver >= 0)", b)   # vehicle, seat, a driver in or out
        self.assertIn("seated_frames = seated && now == ride ? seated_frames + 1 : seated ? 1 : 0;", b)
        self.assertIn("rows < 12 && (seated_frames == 1 || seated_frames == 150)", b)
        at = LEVEL.index("static void vehsound_probe_row(void) {")
        self.assertEqual(LEVEL.rfind("#if SERIAL_VERBOSE", 0, at), LEVEL.rfind("#if", 0, at))

    def test_rumble_row_once_a_match(self):
        b = body(LEVEL, "static void mp_rumble_row(uint32_t source, const char *what) {")
        self.assertIn("if (mp_rumble_said) return;", b)
        self.assertIn("rumble_mp_hit_sent ? \"impulse to the pack\" : \"no damage effect, no rumble\"", b)
        self.assertIn("    rumble_mp_weapons();   /* #211 B", LEVEL)
        self.assertIn("#if SERIAL_VERBOSE && DCE_MULTIPLAYER\n    mp_rumble_said = 0;", LEVEL)
        self.assertIn("#if SERIAL_VERBOSE && DCE_MULTIPLAYER\n    if(kind==GP_EVENT_PLAYER_HURT && mp_mode) mp_rumble_row(id, \"bot hit\");\n#endif", LEVEL)
        self.assertIn("#if SERIAL_VERBOSE && DCE_MULTIPLAYER\n                mp_rumble_row(e->effect, \"remote hit\");\n#endif", LEVEL)
        for head in ("static uint8_t mp_rumble_said;",):
            at = LEVEL.index(head)
            self.assertEqual(LEVEL.rfind("#if SERIAL_VERBOSE && DCE_MULTIPLAYER", 0, at), LEVEL.rfind("#if", 0, at))

    def test_rumble_records_mp_only(self):
        dmg = body(RUMBLE, "void rumble_player_damage(uint32_t source, float effect_scale) {")
        self.assertIn("rumble_mp_hit_tag = damage_tag; rumble_mp_hit_sent = 0;", dmg)
        self.assertIn("#if DCE_MULTIPLAYER\n    rumble_mp_hit_sent = 1;\n#endif", dmg)


if __name__ == "__main__":
    unittest.main()
