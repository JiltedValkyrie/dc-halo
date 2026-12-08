"""F15.itemrest: a netgame item rests by its model's "ground point" marker (OpenCE items/items.c item_align_to_normal_and_point :503-572, item_update :689-703), not by its origin.
The C rule on a flat floor, slopes, a marker straight down and the retail markers (tests/mp_item_rest_test.c), and the level.c wiring: MP only (the campaign object is byte-identical,
the code sits in #if DCE_MULTIPLAYER), after the point drop of pickups_settle_placed and again for a refill that rolls another weapon."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
HEADER = (ROOT / "src" / "mp_item_rest.h").read_text(encoding="utf-8", errors="replace")


class ItemRestRule(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        sh4zam = os.environ.get("SH4ZAM") or str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "include")
        if not Path(sh4zam, "sh4zam", "shz_sh4zam.h").exists():
            self.skipTest("SH4ZAM headers unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "mir.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", sh4zam, str(ROOT / "tests/mp_item_rest_test.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("mp item rest ok", run.stdout)

    def test_opence_rule_in_the_header(self):
        self.assertIn("scale = shz_sqrtf(2.0f * (shz_vec3_dot(mu, nn) + 1.0f))", HEADER)   # items.c :530
        self.assertIn("if (scale > 0.01f)", HEADER)   # :532
        self.assertIn("shz_vec3_cross(shz_vec3_cross(nn, mf), nn)", HEADER)   # :549-552
        self.assertIn("DEPARTURE F15.itemrest", HEADER)


class Wiring(unittest.TestCase):
    def test_mp_only(self):
        helper = LEVEL.index("static int mp_item_rest_pose(placement_t *p, const float contact[3]) {")
        self.assertEqual(LEVEL[:helper].rindex("#if DCE_MULTIPLAYER"), LEVEL[:helper].rindex("#if DCE_MULTIPLAYER\n/* F15.itemrest"))
        self.assertIn("#include \"mp_item_rest.h\"", LEVEL)
        body = LEVEL[LEVEL.index("static void pickups_settle_placed(void) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("#if DCE_MULTIPLAYER\n        if (mp_mode) mp_item_rest_pose(p, pos);", body)
        self.assertLess(body.index("memcpy(p->pos, pos, 12);"), body.index("mp_item_rest_pose(p, pos);"))
        self.assertLess(body.index("mp_item_rest_pose(p, pos);"), body.index("placement_visibility(p);"))

    def test_marker_and_normal(self):
        body = LEVEL[LEVEL.index("static int mp_item_rest_pose(placement_t *p, const float contact[3]) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn('model_marker(m, "ground point", p->variant, &node, &local)', body)
        self.assertIn("n[2] <= 0.7071f", body)   # items.c :694 collision.plane.n.k > 0.7071
        self.assertIn("mp_item_rest(marker.elem, contact, n, p->r, p->pos);", body)

    def test_refill_poses_the_rolled_weapon(self):
        refill = LEVEL[LEVEL.index("static void mp_item_refill(mp_run_t *r, unsigned s) {"):]
        refill = refill[:refill.index("\n}\n")]
        self.assertLess(refill.index("r->item_model[s] = model;"), refill.index("mp_item_rest_again((uint32_t)sp->placement, p);"))
        again = LEVEL[LEVEL.index("static void mp_item_rest_again(uint32_t i, placement_t *p) {"):]
        again = again[:again.index("\n}\n")]
        self.assertIn("memcpy(p->r, identity, sizeof(identity));", again)   # no ground point on the rolled weapon: upright, not the last weapon's pose


if __name__ == "__main__":
    unittest.main()
