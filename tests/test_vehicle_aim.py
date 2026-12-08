"""9c AIM: the vehicle gun turrets turn (OpenCE units/units.c:11528-11603 unit_preprocess_node_orientations -> models/model_animations.c:1756 aiming_screen_apply).

* convert_anims.vehicle_aim picks the `stand` seat's last weapon class with a weapon type (units.c:2637 + :8151) and its aim-still clip (animations[25], units.c:10098),
  and drops a clip aiming_screen_apply would skip (not an overlay, fewer frames than the grid).
* tests/vehicle_aim_test.c on the built b40 / c40 (skipped without them): the v4 aim rows load, vehicle_aim_pose's cell matches aiming_screen_apply (clamps, the fraction
  below 0), and the posed `primary trigger` marker of every turret follows the aim's yaw within 2 degrees, its up row raises it, the rest cell keeps the bind pose.
* level.c wiring: the draw and the seats use vehicle_pose_with_aim, pose_vehicle applies the grid before the steering, an empty gun returns to the hull's forward
  (units.c:5550-5553), and the shots leave the posed barrel.
Nothing here touches a user directory: the harness lives in a temporary directory and assets_build is only read.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None

CC = shutil.which(os.environ.get("CC", "gcc"))


class _Anim:
    def __init__(self, name, type_, frames):
        self.name, self.type, self.frames = name, type_, frames


def graph(classes):
    """a synthetic antr node: one `stand` seat with the given weapon classes (dicts with the Invader field names)"""
    return {"units": [{"label": "stand", "weapons": classes}]}


def weapon_class(aim, types=("gun",), right=2, left=2, down=1, up=1):
    slots = [{"animation": -1} for _ in range(26)]
    slots[25]["animation"] = aim
    return {"animations": slots, "weapon types": [{"label": t} for t in types], "right frame count": right, "left frame count": left,
            "down pitch frame count": down, "up pitch frame count": up, "right yaw per frame": 1.5, "left yaw per frame": 1.5,
            "down pitch per frame": 0.25, "up pitch per frame": 0.5}


@unittest.skipUnless(INVADER, invader_defs.REASON)
class BakeTests(unittest.TestCase):
    def test_the_aim_still_clip_and_its_grid(self):
        anims = [_Anim("idle", 0, 5), _Anim("stand fixed aim-still", 1, 15)]
        out = ca.vehicle_aim(graph([weapon_class(1)]), anims, {0: 0, 1: 1})
        self.assertEqual((out["clip"], out["yaw_neg"], out["yaw_pos"], out["pitch_neg"], out["pitch_pos"]), (1, 2, 2, 1, 1))
        self.assertEqual((out["yaw_neg_delta"], out["pitch_pos_delta"]), (1.5, 0.5))

    def test_the_last_class_with_a_weapon_type_wins(self):
        """units.c:8192: with a NULL label every class with a type matches and the LAST match sets the animation; a class with no type never does"""
        anims = [_Anim("a", 1, 15), _Anim("b", 1, 15)]
        out = ca.vehicle_aim(graph([weapon_class(0), weapon_class(1), weapon_class(0, types=())]), anims, {0: 0, 1: 1})
        self.assertEqual(out["clip"], 1)

    def test_a_clip_aiming_screen_apply_would_skip_is_dropped(self):
        anims = [_Anim("base", 0, 15), _Anim("short", 1, 9)]
        self.assertEqual(ca.vehicle_aim(graph([weapon_class(0)]), anims, {0: 0, 1: 1})["clip"], -1)   # not an overlay
        out = ca.vehicle_aim(graph([weapon_class(1)]), anims, {0: 0, 1: 1})                          # 9 frames for a 5 x 3 grid
        self.assertEqual(out["clip"], -1)
        self.assertIn("aiming_screen_apply would skip it", out["note"])

    def test_no_screen(self):
        self.assertEqual(ca.vehicle_aim(graph([weapon_class(-1)]), [], {})["clip"], -1)                 # the Banshee: no aim-still
        self.assertEqual(ca.vehicle_aim({"units": []}, [], {})["clip"], -1)
        self.assertEqual(ca.vehicle_aim({}, [], {})["clip"], -1)                                       # a synthetic graph without unit seats


@unittest.skipUnless(CC, "host compiler unavailable")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealTurretTests(unittest.TestCase):
    def run_map(self, name):
        built = ROOT / "assets_build" / name
        if not all((built / f).exists() for f in ("vehicles.bin", "models.pak", "anims.pak")):
            self.skipTest(f"{name} not built")
        if (built / "vehicles.bin").read_bytes()[4] < 4:
            self.skipTest(f"{name} vehicles.bin is older than v4 (re-export it)")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "vehicle_aim_test"
            for flags in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]):
                subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags, "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                                str(ROOT / "tests/vehicle_aim_test.c"), str(ROOT / "src/anim.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"),
                                "-lm", "-o", str(exe)], check=True, capture_output=True, text=True)
                run = subprocess.run([str(exe), str(built)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout[-3000:] + run.stderr)
                self.assertIn(" 0 failures", run.stdout)
        return run.stdout

    def test_b40_turrets(self):
        out = self.run_map("b40")
        self.assertIn("type 2 (tank)", out)       # the Scorpion
        self.assertIn("(turret)", out)            # the covenant gun turret
        self.assertIn("(alien scout)", out)       # the Ghost and the Wraith
        self.assertIn("(jeep)", out)              # the Warthog

    def test_c40_turrets(self):
        self.run_map("c40")


@unittest.skipUnless(INVADER, invader_defs.REASON)
class WiringTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.level = (ROOT / "src/level.c").read_text()

    def function(self, name):
        import re
        start = re.search(r"\nstatic void " + name + r"\([^;{]*\)\s*\{", self.level).start()   # the definition, not a prototype
        return self.level[start:self.level.index("\n}\n", start)]

    def test_the_turret_is_posed_before_the_vehicle_overlays(self):
        body = self.function("pose_vehicle")
        self.assertLess(body.index("anim_orient_overlay_grid"), body.index("vp->steer_clip"))   # unit_preprocess before vehicle_preprocess (object_types.c:874-886)
        self.assertIn("vehicle_pose_with_aim(slot, &vp);", self.function("sync_vehicle_placements"))
        self.assertIn("vehicle_pose_with_aim(pl->vehicle - 1, &vp);", self.level)

    def test_an_empty_gun_returns_to_forward(self):
        body = self.function("vehicle_guns_frame")
        self.assertIn("vehweapon_aim(w, m, &f, v->forward)", body)                  # units.c:5550-5553 desired_aiming_vector = object.forward
        self.assertIn(">= VEHICLE_GUN_REST_DOT", body)                                # settled: no per frame cost
        self.assertIn("vehicle_gun_posed(vi, &f)", body)                              # the shots leave the posed barrel


if __name__ == "__main__":
    unittest.main()
