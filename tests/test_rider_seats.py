"""9c P2: the AI riders' seat clips and seat weapons (docs/archive/feature/VEHICLES.md "Riders' seats and weapons").

* The bake (tools/assets/convert_anims.py bake_riders, the DCVS kind 1 extension rows) over the a30 marine and grunt graphs, against the OpenCE rules: units.c:8192
  unit_set_or_test_seat_and_weapon_label (a weapon class of the seat with the weapon's type label), :10051 the idle state's aiming screen (weapon class slot 25,
  aiming still) and :11539 its bounds. Needs HALO_XISO and assets_build/a30/tags.pak (skips without them).
* The C reader (src/anim.c anim_rider_find) over the real baked blob, compiled on the host.
* The level.c wiring as source rules (level.c cannot be built on the host): the seat idle, the seat placement, the passenger rule, the transition clips.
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
sys.path.insert(0, str(ROOT / "tools/assets"))
sys.path.insert(0, str(ROOT / "tests"))

MARINE = "characters\\marine\\marine"
GRUNT = "characters\\grunt\\grunt"
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")
CC = shutil.which(os.environ.get("CC", "gcc"))


def available():
    if not (ROOT / "assets_build/a30/tags.pak").exists():
        return False
    try:
        import halotags
        return bool(halotags.config().get("HALO_XISO")) and Path(halotags.config()["HALO_XISO"]).exists()
    except Exception:
        return False


def function(name):
    return re.search(rf"^(?:static )?[^\n(]*\b{name}\([^\n]*\)\s*\{{[ \t]*\n.*?^\}}", LEVEL, re.S | re.M).group()


class Graphs:
    cache = None

    @classmethod
    def get(cls):
        if cls.cache is None:
            import convert_anims as ca
            import halotags as ht
            from convert_collision import read_pak
            m = ht.load_map("a30")
            scn = m.find("scnr")[0].node
            pak = read_pak(ROOT / "assets_build/a30")
            labels = {(seat["label"] or "").lower() for e in scn["vehicle palette"] for seat in e["name"].tag.node["seats"] if seat["label"]} - {"stand", "crouch"}
            out = {"ca": ca, "labels": labels}
            for path in (MARINE, GRUNT):
                t = next(x for x in m.tags if x.cls == "antr" and x.path == path)
                _, anims = ca.al.load_antr(pak[t.index][1])
                index = ca.usable_index(anims)
                names = {index[a]: anims[a].name for a in index}
                out[path] = {"node": t.node, "index": index, "names": names}
            cls.cache = out
        return cls.cache


@unittest.skipUnless(available(), "needs HALO_XISO and assets_build/a30/tags.pak")
class RiderBake(unittest.TestCase):
    def setUp(self):
        self.g = Graphs.get()
        self.ca = self.g["ca"]

    def rows(self, path):
        b = self.g[path]
        blob, _ = self.ca.bake_riders(b["node"], b["index"], self.g["labels"])
        return blob, self.ca.read_riders(blob), b["names"]

    def test_the_layout(self):
        self.assertEqual((self.ca.RIDER_HEAD.size, self.ca.RIDER_ROW.size, self.ca.RIDER_EXT.size), (12, 48, 72))
        blob, rows, _ = self.rows(MARINE)
        self.assertEqual(blob[10:12], (72 | 0x8000).to_bytes(2, "little"))   # the ext word: 72, bit 15 = the #4 sound trailer; a v1 reader ignores both
        self.assertEqual(len(blob), 12 + len(rows) * (48 + 72 + 16))

    def test_the_marine_warthog_seats(self):
        _, rows, names = self.rows(MARINE)
        p = rows["w-passenger"]
        self.assertEqual(p["types"], ["ar", "sg", "sr", "ne", "pr"])                        # the rifle class: no pistol, no plasma pistol
        self.assertEqual((names[p["enter"]], names[p["exit"]], names[p["armed_idle"]]), ("W-passenger enter", "W-passenger exit", "W-passenger rifle idle"))
        self.assertTrue(names[p["aim"]].startswith("W-passenger rifle aim"))                 # weapon class slot 25 (aiming still)
        x0, x1, y0, y1 = p["bounds"]
        self.assertAlmostEqual(x0, -1.5707963, 5); self.assertAlmostEqual(x1, 1.5707963, 5)  # right / left 90 degrees
        self.assertAlmostEqual(y0, -0.3926991, 5); self.assertAlmostEqual(y1, 0.5235988, 5)  # down 22.5, up 30
        for label in ("w-driver", "w-gunner"):                                               # unarmed / fixed '' only: the weapon is put away, the gunner guns the vehicle
            self.assertEqual((rows[label]["types"], rows[label]["armed"], rows[label]["aim"]), ([], 0, -1), label)
            self.assertGreaterEqual(rows[label]["enter"], 0, label)
            self.assertGreaterEqual(rows[label]["idle"], 0, label)

    def test_the_marine_pelican_seats(self):
        _, rows, _ = self.rows(MARINE)
        for label in ("p-riderlf", "p-riderlm", "p-riderlb", "p-riderrf", "p-riderrm", "p-riderrb"):
            self.assertEqual(rows[label]["types"], ["ar", "sg", "sr", "hp"], label)            # the Pelican riders can fire (pistol too)
        for label in ("p-riderrb01", "p-riderrb02", "p-riderlb01", "p-riderlb02"):
            self.assertEqual(rows[label]["types"], [], label)                                  # their rifle class has only the '' type

    def test_the_covenant_dropship_seats_are_unarmed(self):
        _, rows, _ = self.rows(GRUNT)
        cd = [k for k in rows if k.startswith("cd-passenger")]
        self.assertEqual(8, len(cd))
        for label in cd:
            self.assertEqual((rows[label]["types"], rows[label]["armed"]), ([], 0), label)
            self.assertGreaterEqual(rows[label]["exit"], 0, label)                              # they get out with a clip

    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_the_c_reader_agrees(self):
        blob, rows, _ = self.rows(MARINE)
        prog = r'''
#include <stdio.h>
#include <stdlib.h>
#include "anim.h"
int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb"); static unsigned char b[8192]; size_t n = fread(b, 1, sizeof(b), f); fclose(f);
    for (int i = 2; i < argc; i++) {
        anim_rider_t r;
        if (anim_rider_find(b, n, argv[i], &r) < 0) { printf("%s none\n", argv[i]); continue; }
        printf("%s %d %d %d %d %d %d %d", argv[i], r.enter, r.exit, r.idle, r.armed_idle, r.aim, r.armed, r.type_count);
        printf(" %d%d%d\n", anim_rider_weapon_ok(&r, "ar", 4), anim_rider_weapon_ok(&r, "hp", 4), anim_rider_weapon_ok(&r, "pp", 4));
    }
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "r.c").write_text(prog)
            (Path(d) / "m.bin").write_bytes(blob)
            exe = Path(d) / "r.exe"
            subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(Path(d) / "r.c"),
                            str(ROOT / "src/anim.c"), str(ROOT / "src/fp_weapon.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), str(Path(d) / "m.bin"), "W-Passenger", "w-driver", "P-riderLF", "P-riderRB01", "nothing"], capture_output=True, text=True).stdout.split("\n")
        def want(label, ok):
            r = rows[label]
            return f"{r['enter']} {r['exit']} {r['idle']} {r['armed_idle']} {r['aim']} {r['armed']} {len(r['types'])} {ok}"
        self.assertEqual(out[0], "W-Passenger " + want("w-passenger", "100"))
        self.assertEqual(out[1], "w-driver " + want("w-driver", "000"))
        self.assertEqual(out[2], "P-riderLF " + want("p-riderlf", "110"))
        self.assertEqual(out[3], "P-riderRB01 " + want("p-riderrb01", "000"))
        self.assertEqual(out[4], "nothing none")


class LevelWiring(unittest.TestCase):
    def test_rows_are_built_after_the_seat_markers(self):
        self.assertIn("if (campaign_mode && !cinema_mode) vehicle_rider_rows_setup();", LEVEL)
        self.assertLess(LEVEL.index("if (campaign_mode && !cinema_mode) vehicle_seats_setup();"), LEVEL.index("if (campaign_mode && !cinema_mode) vehicle_rider_rows_setup();"))
        setup = function("vehicle_rider_rows_setup")
        self.assertIn("anim_rider_find(blob, size, seat->label, &r)", setup)
        self.assertIn("anim_rider_weapon_ok(&r, d->label, sizeof(d->label))", setup)
        self.assertIn("free(blob);", setup)

    def test_the_rider_pose_and_weapon(self):
        self.assertIn("*idle = actor_seat_idle(a, r); *move = -1; return;", function("actor_locomotion"))
        self.assertIn("if ((a->ai_flags & GP_AI_SEATED) && actor_seat_animate(slot, a, m)) return;", function("actor_animate"))
        self.assertIn("vehicle_seat_world(svi,sseat,&sw)", function("sync_actor_models"))
        self.assertIn("if (r && !actor_seat_armed(a, r)) return;", function("capture_held"))
        self.assertIn("if (a->ai_flags & GP_AI_SEATED) return;", function("actor_fire_start"))

    def test_the_passenger_rule(self):
        self.assertIn("{ vg_weapon_of, vg_fire, vg_passenger }", LEVEL)
        p = function("vg_passenger")
        self.assertIn("if (!r || !actor_seat_armed(a, r) || rider_busy(slot, a)) return 0;", p)
        self.assertIn("if (v->pilot == VEH_PILOT_SEATED && v->pilot_seat == seat) return 0;", p)
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        attack = re.search(r"^static void attack\(.*?^\}", gp, re.S | re.M).group()
        self.assertLess(attack.index("if (gunner_attack(g, a, slot, world)) return;"), attack.index("gunner_ops->passenger(world->user, slot, &seat)"))
        self.assertIn("if (seated) gameplay_seat_clip_aim(&seat, from, aim);", attack)

    def test_the_transition_clips(self):
        tick = function("vehicle_riders_tick")
        self.assertIn("const int phase=rider_phase_tick(slot,a);", tick)
        self.assertIn("if(!(stimulus || enemy_player ? vehicle_actor_begin_exit(slot) : vehicle_actor_try_exit(slot))) continue;", tick)   # F47-C (f31849c): a stimulus or an enemy player also begins the exit
        self.assertLess(tick.index("if(eject) {"), tick.index("const int phase=rider_phase_tick(slot,a);"))   # the ejection does not wait for a clip
        self.assertIn("if(seated) rider_enter_mark(spawn);", function("board_done"))
        self.assertIn("rider_enter_start(slot, a, vi, seat);", function("vehicle_riders_frame"))
        self.assertIn("vehicle_actor_try_exit(k);", function("vehicle_script_event"))

    def test_math_is_sh4zam(self):
        for name in ("vehicle_rider_rows_setup", "vehicle_seat_world", "seat_world_point", "vg_passenger"):
            self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f|asinf|fmodf|powf|fabsf)\(", function(name)), name)
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        clip = re.search(r"^int gameplay_seat_clip_aim\(.*?^\}", gp, re.S | re.M).group()
        self.assertIn("shz_atan2f", clip)
        self.assertIn("shz_sincosf", clip)
        self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f)\(", clip))


if __name__ == "__main__":
    unittest.main()
