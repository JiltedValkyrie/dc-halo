"""A30 CUT 1 (her a30 report 2026-12-05, z-fighting; DEPARTURE as #460): on a30 in play the self-illumination and planar fog passes take the #460 spread.
Set from the callers (draw_list, draw_planar_fog's chunk loop), never inside the F82 draw_self_illum body (a10 display lock). Campaign only (MP 0 B)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(sig):
    at = LEVEL.index(sig)
    return LEVEL[at:LEVEL.index("\n}\n", at)]


class A30LayerSpread(unittest.TestCase):
    def test_gate_is_a30_play_only_and_campaign(self):
        gate = body("static int a30_layer_spread(void) {")
        self.assertIn("!cinema_mode && map_current() == MAP_A30", gate)
        self.assertIn('printf("A30 CUT 1:', gate)   # one row a boot
        self.assertIn("#if !DCE_MULTIPLAYER", LEVEL[LEVEL.index("static int a30_layer_spread(void) {") - 40:])

    def test_self_illum_set_by_the_caller_not_the_f82_body(self):
        self.assertNotIn("a30_layer_spread", body("static void draw_self_illum(void) {"))
        call = LEVEL.index("PROFILE_JOB(FP_DETAIL, draw_self_illum());")
        self.assertIn("detail_spread_on = a30_layer_spread();", LEVEL[call - 200:call])
        self.assertIn("detail_spread_on = 0; detail_imax = 0.0f;", LEVEL[call:call + 200])

    def test_planar_fog_chunks_only(self):
        fog = body("static void draw_planar_fog(void) {")
        on, off, models = fog.index("detail_spread_on = a30_layer_spread();"), fog.index("detail_spread_on = 0;"), fog.index("pfog_model_count")
        self.assertLess(on, off)
        self.assertLess(off, models)   # the fog's models never take it


if __name__ == "__main__":
    unittest.main()
