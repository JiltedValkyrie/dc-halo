"""9c_hog_passenger_fire: the PLAYER's own weapon in a vehicle seat (her playtest 2, item 5; docs/archive/feature/VEHICLES.md "The player's weapon in a seat").

* src/seat_fire.h on the host (tests/seat_fire_test.c, with gameplay.c's gameplay_seat_clip_aim copied in): the seat rule picks fire / no fire per seat and weapon class
  (units.c:2399 / :8151 / :3105-3127), the aim clip (units.c:7579) and FIREFIGHT's unlimited ammo with the campaign's spending unchanged (weapons.c:1558, :2636, :2793).
* The cyborg's (the player's) a30 seat rows from the real graph (needs HALO_XISO and assets_build/a30/tags.pak; skips without them).
* The level.c wiring as source rules (level.c cannot be built on the host).
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
import test_rider_seats as trs  # noqa: E402  (the a30 graph loader and its availability rule)

LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")
GAMEPLAY = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
CC = shutil.which(os.environ.get("CC", "gcc"))
CYBORG = "characters\\cyborg\\cyborg"


def function(name):
    return re.search(rf"^(?:static )?[^\n(]*\b{name}\([^\n]*\)\s*\{{[ \t]*\n.*?^\}}", LEVEL, re.S | re.M).group()


@unittest.skipUnless(CC, "host compiler unavailable")
class SeatFireHost(unittest.TestCase):
    def test_the_rule_the_clip_and_the_ammo(self):
        clip = re.search(r"^int gameplay_seat_clip_aim\(.*?^\}", GAMEPLAY, re.S | re.M).group()
        src = (ROOT / "tests/seat_fire_test.c").read_text(encoding="utf-8")
        prog = "#include <sh4zam/shz_sh4zam.h>\n#include \"gameplay.h\"\n" + clip + "\n" + src
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "t.c").write_text(prog)
            exe = Path(d) / "t.exe"
            subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(Path(d) / "t.c"),
                            str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("seat_fire_test: ok", out.stdout)


@unittest.skipUnless(trs.available(), "needs HALO_XISO and assets_build/a30/tags.pak")
class CyborgSeats(unittest.TestCase):
    """The player's rows: the same bake the AI riders' come from (vehicle_rider_rows_setup now reads the Chief's graph too)."""

    @classmethod
    def setUpClass(cls):
        import convert_anims as ca
        import halotags as ht
        from convert_collision import read_pak
        g = trs.Graphs.get()
        m = ht.load_map("a30")
        pak = read_pak(ROOT / "assets_build/a30")
        t = next(x for x in m.tags if x.cls == "antr" and x.path == CYBORG)
        _, anims = ca.al.load_antr(pak[t.index][1])
        index = ca.usable_index(anims)
        blob, _ = ca.bake_riders(t.node, index, g["labels"])
        cls.rows = ca.read_riders(blob)

    def test_the_passenger_seat_lists_the_hand_weapons(self):
        p = self.rows["w-passenger"]
        self.assertEqual(11, len(p["types"]))                                  # every label of the cyborg's W-passenger classes
        for label in ("ar", "hp", "pp", "pr", "sg", "sr"):
            self.assertIn(label, p["types"], label)
        self.assertEqual(1, p["armed"])
        self.assertGreaterEqual(p["armed_idle"], 0)                            # the rifle class' idle (the first armed class with clips; the empty flamethrower class is last)
        self.assertGreaterEqual(p["aim"], 0)                                   # an aiming screen: the shot is clipped to it (units.c:10098)
        x0, x1, y0, y1 = p["bounds"]
        self.assertAlmostEqual(x0, -1.5707963, 5); self.assertAlmostEqual(x1, 1.5707963, 5)   # right / left 90 degrees
        self.assertAlmostEqual(y0, -0.3839724, 5); self.assertAlmostEqual(y1, 0.5235988, 5)   # the rifle class: down 22, up 30

    def test_the_driver_and_gunner_seats_list_none(self):
        for label in ("w-driver", "w-gunner"):
            self.assertEqual([], self.rows[label]["types"], label)              # no own weapon: the driver drives, the gunner guns the vehicle


class LevelWiring(unittest.TestCase):
    def test_the_chief_has_seat_rows(self):
        setup = function("vehicle_rider_rows_setup")
        self.assertIn("if (!m->graph || !m->rig) continue;", setup)
        self.assertNotIn("player_body) continue;", setup)
        self.assertIn("vehicle_rider_row(&models[player_body], v->type, (unsigned)player_seat)", function("player_seat_row"))

    def test_the_seat_rule(self):
        upd = function("player_seat_fire_update")
        self.assertIn("seat_fire_allowed(r->weapons, weapon.kind, v->driver == 0, v->gunner == 0, v->seat_phase == VEHICLE_PHASE_SEATED)", upd)
        self.assertIn("seat_fire_frame(player_vehicle, player_seat, r, &player_seat_aim)", upd)
        self.assertIn("seat_fire_ready(r->weapons, weapon.kind, player_other_weapon())", upd)
        self.assertIn("return seat_fire_frame(vi, seat, r, out);", function("vg_passenger"))   # the AI riders' frame is the same code
        self.assertIn("seat_fire_switch_ok(r->weapons, player_other_weapon())", function("player_seat_switch"))

    def test_the_frame_wiring(self):
        view = function("level_view")
        self.assertLess(view.index("player_seat_fire_update();"), view.index("if(campaign_mode && gameplay.player.dead) {"))
        self.assertLess(view.index("player_seat_switch()"), view.index("vehicle_seated_input(&co,dt,look_scale,pitch_sign,entered_now);"))
        start = view.index("if (walk_mode && (player_vehicle<0 || player_seat_fire)")
        block = view[start:view.index("weapon_audio_silence();", start)]
        self.assertIn("seat_fire_clip_dir(&player_seat_aim, fire_dir);", block)                                    # units.c:7579
        self.assertIn("aim_projectile(&ap, &aim_cur, cam, aim_base, hit, fire_dir);", block)                      # the autoaim bends the clipped aim
        self.assertIn("!control_latch && !seated_fire && !(firefight_mode && ff_term.offer), dt)", block)                                               # players.c:4984-4992: seated, the action press is the exit
        self.assertIn("seated_fire ? player_seat_aim.muzzle : cam, fire_dir)", block)
        # weapons.c:2462-2502 + units.c:5030-5040: the shot leaves the hand moved onto the seat camera's line (the cyborg fires from camera), its tracer the hand
        self.assertIn("fire_player_shot(fire_dir, seated_fire ? seat_origin : NULL, seated_fire ? player_seat_aim.muzzle : NULL);", block)
        self.assertIn("aim_line_origin_on_camera(marker, aim_base, player_seat_aim.muzzle, seat_origin);", block)
        self.assertIn("aim_projectile(&ap, aim_has ? &aim_cur : NULL, seat_origin, aim_base, point, fire_dir);", block)   # aim_line.h: always toward the reticle's point
        self.assertIn("if (seat_fire_unlimited(firefight_mode, seated_fire)) seat_fire_keep_ammo(&ammo_before, &weapon.mag, &weapon.reserve, &weapon.age);", block)
        self.assertIn("if (!seated_fire) PROFILE_JOB(FP_ANIMATION, viewmodel_update(", block)
        shot = function("fire_player_shot")
        self.assertIn("const float *from=origin_in ? origin_in : cam;", shot)
        self.assertIn("if(origin_in) memcpy(origin,origin_in,sizeof(origin));", shot)
        self.assertIn("if(muzzle) memcpy(start,muzzle,sizeof(start));", shot)   # the tracer from the hand

    def test_the_hud_and_the_held_weapon(self):
        self.assertIn("(!campaign_armed || player_vehicle >= 0 || skull_hand_view()) && !player_seat_fire ? -1", function("draw_weapon_effects"))   # the weapon HUD and reticle while the seat allows fire
        sync = function("sync_vehicle_placements")
        self.assertIn("player_seat_placement = (int)(placement_count - 1);", sync)
        self.assertIn("firefight_mode && player_seat_fire && player_vehicle == slot ? player_seat_armed_idle() : -1", sync)
        held = function("capture_player_held")   # was capture_player_seat_held: since 2026-10-26 also the third person player on foot (seated = 0)
        self.assertIn("if (!firefight_mode || (seated && !player_seat_fire)", held)                                  # FIREFIGHT third person only; a seat only while it allows fire
        self.assertIn("capture_player_held(&models[pl->model], pl, posed ? skin : NULL, 1);", LEVEL)

    def test_math_is_sh4zam(self):
        for name in ("seat_fire_frame", "player_seat_fire_update", "player_seat_switch", "capture_player_held", "fire_player_shot"):
            self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f|asinf|fmodf|powf|fabsf)\(", function(name)), name)
        header = (ROOT / "src/seat_fire.h").read_text(encoding="utf-8")
        self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f|asinf|fmodf|powf|fabsf)\(", header))
        self.assertIn("gameplay_seat_clip_aim(s, from, aim)", header)


if __name__ == "__main__":
    unittest.main()
