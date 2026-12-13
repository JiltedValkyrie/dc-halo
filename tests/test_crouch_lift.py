"""GitHub #19: crouching in the air lifts the feet (OpenCE units/bipeds.c:3915-3953 physics.crouch_velocity = (standing - crouching collision height) * the blend's change, air only,
added to the velocity before the pill move :2612 and taken off after :3042; standing up in the air is the reverse). Parity's conditions (issue comment): the tag's heights, the delta
clamped, air only, the velocity unchanged, through the collision, the negative direction kept, exactly CE and no more.

tests/crouch_lift_test.c runs level.c's player pipeline on the real mover (actor_mover.c / bipmove.c / collision.c) at 30 Hz; the rules below pin level.c and the mover to it."""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
sys.path.insert(0, str(ROOT / "tools/assets"))
CC = shutil.which(os.environ.get("CC", "gcc"))
PHYS_DIR = ROOT / "assets_build/c10"
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
MOVER = (ROOT / "src/actor_mover.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def function(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


class CrouchLiftHost(unittest.TestCase):
    """Needs the cyborg's movement row (collision_features.build_phys reads it from the c10 tag pack): there is no host path without assets_build/c10/tags.pak."""

    @classmethod
    def setUpClass(cls):
        if not CC:
            raise unittest.SkipTest("SKIPPED, NOT RUN: the crouch lift host test needs a host C compiler (gcc / CC) and there is none")
        if not (PHYS_DIR / "tags.pak").exists():
            raise unittest.SkipTest(f"SKIPPED, NOT RUN: the crouch lift host test needs assets_build/c10/tags.pak (the c10 tag pack, built by the map bake) and it is missing; the source rules below still ran")
        import bipmove_fixtures as fx
        import collision_features as cf
        cls.tmp = tempfile.TemporaryDirectory()
        d = Path(cls.tmp.name)
        phys = cf.build_phys(PHYS_DIR)[0]

        def write(name, scene):
            b = scene.sbsp()
            nn, npl = len(b.n3), len(b.pl)
            data, _ = cf.encode(cf.build_model(b), nn, npl, phys)
            nodes = b.n3.astype("<u4").tobytes()
            (d / f"{name}.dcc").write_bytes(b"DCCB" + struct.pack("<III", 3, nn, npl) + nodes + b"\0" * (-len(nodes) % 16) + b.pl.astype("<f4").tobytes() + struct.pack("<4I", 0, 0, 0, 0))
            (d / f"{name}.dcm").write_bytes(data)

        for c in (10, 70, 80, 90):
            write(f"step_{c:02d}", fx.room_scene(half=7.0, solid=((1, -6.5, 0), (6.5, 6.5, c / 100)), height=4.0))
        write("ceil", fx.room_scene(half=7.0, height=1.2))
        cls.exe = d / "crouch_lift.exe"
        subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                        str(ROOT / "tests/crouch_lift_test.c"), str(ROOT / "src/actor_mover.c"), str(ROOT / "src/bipmove.c"), str(ROOT / "src/collision.c"),
                        str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_pipeline(self):
        run = subprocess.run([str(self.exe), self.tmp.name], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("crouch_lift: 0 failures", run.stdout)


class CrouchLiftSource(unittest.TestCase):
    def test_level_feeds_the_lift_from_the_blend_change_in_the_air(self):
        body = function(LEVEL, "static int player_walk_bip(")
        self.assertIn("player_crouch_delta=0.0f;", body)                                   # read once, cleared
        self.assertIn("tick_change>0.01f || tick_change<-0.01f", body)                    # bipeds.c:3945 the 0.01 a tick, both directions
        self.assertIn("amove_player_height(0.0f)-amove_player_height(1.0f)", body)        # the tag's heights, no constant
        self.assertIn("if(lift_total!=0.0f && !*grounded) amove_player_crouch_lift(", body)   # air only
        self.assertRegex(LEVEL, r"player_crouch_delta=\(player_head-desired\)\*shz_invf\(COLL_HEAD-COLL_CROUCH_HEAD\);\s*/\*[^\n]*\*/\n\s+player_head=desired;")
        self.assertEqual(1, len(re.findall(r"player_crouch_delta=\(player_head-desired\)", LEVEL)))   # one place moves the head

    def test_a_frame_without_the_walk_drops_its_change(self):
        # #19 leftover: the change is cleared every frame before the crouch block, so a seat / scene frame (no player_walk_bip) never lifts a later frame
        reset = LEVEL.index("player_crouch_delta=0.0f;   /* #19 leftover:")
        crouch = LEVEL.index("if((co.pressed>>ACT_CROUCH)&1) crouch_latched=(uint8_t)!crouch_latched;")
        walk = LEVEL.index("pm_blocked = player_walk_bip(")
        self.assertLess(reset, crouch)
        self.assertLess(crouch, walk)
        self.assertLess(crouch - reset, 1200)   # right before the on-foot block, outside its player_vehicle gate
        self.assertIn("player_crouch_delta=0.0f;   /* #19 leftover: this frame's change only; a frame without the walk (a seat, a scene) drops it instead of lifting a later one */\n            if(campaign_mode && player_vehicle<0) {", LEVEL)

    def test_mover_gates_clamps_and_feeds_bipmove(self):
        step = function(MOVER, "int amove_player_step_aim(")
        self.assertIn("player_crouch_lift = 0.0f;", step)                                   # one call only
        self.assertRegex(step, r"if \(was_airborne\) \{[^\n]*\n\s+const float full = k->height_standing - k->height_crouching;")
        self.assertIn("mi.crouch_velocity = lift_in > full ? full : (lift_in < -full ? -full : lift_in);", step)
        self.assertIn("amove_player_crouch_lift", (ROOT / "src/actor_mover.h").read_text(encoding="utf-8"))

    def test_bipmove_keeps_the_open_ce_lines(self):
        pm = (ROOT / "src/bipmove.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("velocity[2] += p->crouch_velocity;", pm)        # :2612
        self.assertIn("p->new_velocity[2] -= p->crouch_velocity;", pm)  # :3042


if __name__ == "__main__":
    unittest.main()
