"""9c AIM_barrel: where the vehicle guns' shots go (OpenCE items/weapons.c:2477-2538 trigger_create_projectiles).

* tests/vehicle_barrel_test.c on the built b40 / c40 (skipped without them): a player gunner's shot leaves along the POSED barrel (unit_adjust_projectile_ray,
  use_aiming_vector FALSE, :2440-2445) at rest and at the screen's corners; an AI gunner's shot goes at its burst target by actor_aim_projectile
  (ai/actor_combat.c:1093; projectiles.c:2081 projectile_aim, the Wraith mortar's ballistic low arc) within 30 degrees of the weapon vector, and passes the target
  at 8 / 15 / 25 wu and -2 / 0 / +3 wu of height (the mortar within 3 wu: OpenCE's speed hold of a rising projectile, projectiles.c:860-865, carries it past the
  parabola the aim solved).
* level.c wiring: the AI branch aims with vehweapon_projectile_aim and hands the burst target to the shot; the barrel is posed every tick a trigger is held.
Nothing here touches a user directory: the harness lives in a temporary directory and assets_build is only read.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


@unittest.skipUnless(CC, "host compiler unavailable")
class BarrelTests(unittest.TestCase):
    def run_map(self, name):
        built = ROOT / "assets_build" / name
        if not all((built / f).exists() for f in ("vehicles.bin", "models.pak", "anims.pak", "weapons.bin")):
            self.skipTest(f"{name} not built")
        if (built / "vehicles.bin").read_bytes()[4] < 4:
            self.skipTest(f"{name} vehicles.bin is older than v4 (re-export it)")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "vehicle_barrel_test"
            for flags in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]):
                subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags, "-Dmemalign(a,n)=malloc(n)", "-I" + str(ROOT / "src"),
                                "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/vehicle_barrel_test.c"),
                                *[str(ROOT / "src" / s) for s in ("anim.c", "vehweapon.c", "weapon.c", "collision.c")],
                                str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True, capture_output=True, text=True)
                run = subprocess.run([str(exe), str(built)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout[-4000:] + run.stderr)
                self.assertIn(" 0 failures", run.stdout)
        return run.stdout

    def test_b40(self):
        out = self.run_map("b40")
        for gun in ("Warthog", "Scorpion", "c gun turret", "Ghost", "Wraith"):
            self.assertIn(f"{gun} AI gunner:", out)
        self.assertRegex(out, r"Scorpion player aim yaw 0 pitch 35: shot along the barrel 0\.0\d\d deg; the barrel is 25\.0 deg off")   # the posed barrel, not the clipped aim
        self.assertIn("Ghost AI: a target 60 deg off: the shot leaves 30.0 deg off the guns", out)

    def test_c40(self):
        self.run_map("c40")


class WiringTests(unittest.TestCase):
    def test_level_hands_the_burst_target_to_the_shot(self):
        level = (ROOT / "src/level.c").read_text()
        start = re.search(r"\nstatic void vehicle_guns_frame\(float dt\) \{", level).start()
        body = level[start:level.index("\n}\n", start)]
        self.assertIn("f.lob = vehicle_gun_lob(m->weapon, o, vehicle_gun_aim[vi]);", body)   # #272: the high arc past the super ballistic range
        self.assertIn("vehweapon_projectile_aim(m->weapon, 0, o, vehicle_gun_aim[vi], vehicle_gravity_scale(), f.lob, desired)", body)
        self.assertIn("f.ai = 1;", body)
        self.assertIn("memcpy(f.ai_target, vehicle_gun_aim[vi], 12);", body)
        self.assertIn("if (held) vehicle_gun_posed(vi, &f);", body)
        source = (ROOT / "src/vehweapon.c").read_text()
        self.assertIn("else if (f->posed_ok[trigger & 1]) memcpy(out, marker_fwd, 12);", source)   # weapons.c:2497-2502
        self.assertIn("#define VEHWEAPON_AI_CONE_COS 0.8660254f", source)                          # actor_combat.c:233


if __name__ == "__main__":
    unittest.main()
