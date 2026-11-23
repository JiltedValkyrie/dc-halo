"""Vehicle death data (docs/archive/feature/VEHICLES.md "Vehicle death effects"): the vehfx.bin exporter (tools/assets/export_vehfx.py) and the death effect recipes
export_matfx.py adds (a foot table per `body depleted / destroyed effect`, keyed by the effect's tag index). Synthetic round trip; the real-map checks
skip when the maps are not built.
Run: python -m unittest tests.test_vehfx"""
import json
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
if INVADER:
    import export_matfx as em   # noqa: E402
else:
    em = None
if INVADER:
    import export_vehfx as ev   # noqa: E402
else:
    ev = None


def sample():
    vehicles = [dict(tag=400, depleted=0, destroyed=None, damaged_threshold=0.5, damaged=1), dict(tag=402, depleted=1, destroyed=1, damaged_threshold=0.0, damaged=0)]
    effects = [dict(tag=900, blast=dict(falloff=1.5, cutoff=2.5, lower=55.0, lo=55.0, hi=65.0, flags=0, accel=2.0), sound=77, visual=3.5, shock=8.0),
               dict(tag=901, blast=None, sound=None, visual=0.0, shock=0.0)]
    return vehicles, effects


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RoundTrip(unittest.TestCase):
    def test_sizes_and_round_trip(self):
        vehicles, effects = sample()
        data = ev.pack_vehfx(vehicles, effects)
        self.assertEqual(data[:4], b"DCVD")
        self.assertEqual(len(data), 16 + 2 * 16 + 2 * 48)
        back = ev.read_vehfx(data)
        self.assertEqual(back["vehicles"], vehicles)
        self.assertEqual(back["effects"], effects)

    def test_a_bad_file_is_refused(self):
        vehicles, effects = sample()
        data = ev.pack_vehfx(vehicles, effects)
        with self.assertRaises(ValueError):
            ev.read_vehfx(data[:-1])
        with self.assertRaises(ValueError):
            ev.read_vehfx(b"DCMX" + data[4:])
        bad = bytearray(data)
        bad[4] = 9   # version
        with self.assertRaises(ValueError):
            ev.read_vehfx(bytes(bad))

    def test_the_magic_is_not_the_vehicle_sound_file(self):
        """vehsfx.bin (tools/assets/vehicle_audio.py) is DCVF: this file is DCVD, so one never reads the other."""
        self.assertEqual(ev.MAGIC, b"DCVD")
        self.assertNotEqual(ev.MAGIC, b"DCVF")

    def test_build_map_has_the_step_after_matfx(self):
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf8")
        self.assertIn('"vehfx": [T + "export_vehfx.py", *m]', text)
        self.assertLess(text.index('"matfx": [T + "export_matfx.py"'), text.index('"vehfx": [T + "export_vehfx.py"'))


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RuntimeTests(unittest.TestCase):
    def test_c_runtime(self):
        """src/vehfx.c over a synthetic file, every bad shape refused (tests/vehfx_test.c), and over a real map's file when built."""
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        vehicles, effects = sample()
        good = ev.pack_vehfx(vehicles, effects)
        bad_index = ev.pack_vehfx([dict(vehicles[0], depleted=5)], effects)
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "good.bin").write_bytes(good)
            (tmp / "truncated.bin").write_bytes(good[:-3])
            (tmp / "bad.bin").write_bytes(bad_index)
            exe = tmp / "vehfx_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), str(ROOT / "tests/vehfx_test.c"),
                                    str(ROOT / "src/vehfx.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            args = [str(exe), "good.bin", "truncated.bin", "bad.bin"]
            real = ROOT / "assets_build" / "b40" / "sfx" / "vehfx.bin"
            if real.exists():
                args.append(str(real))
            run = subprocess.run(args, capture_output=True, text=True, cwd=tmp)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("vehfx_test: ok", run.stdout)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class WiringTests(unittest.TestCase):
    """The glue is source text on the host (level.c cannot be built here): pin its places."""

    def test_level_and_gameplay_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("gameplay_vehicle_ops_t vehicle_combat_ops = { vc_ray, vc_info, vc_damage, vc_seat_of, vc_distance, VEHICLE_MAX + DMGT_MAX + SHIELD_GEN_MAX, vc_death, vc_accelerate };", level)   # the ray ids past the vehicle table are d40's damage targets (src/dmgtarget.h)
        self.assertIn("if(kind==GP_EVENT_VEHICLE_DEATH) { vehicle_death_fx((int)id,pos);return; }", level)
        self.assertIn("matfx_effect(e.tag,pos,up);", level)
        self.assertIn("for (int k; (k = vehicle_pop_rider_kill(&vehicles)) >= 0;) vehicle_riders_die(k);", level)
        self.assertIn('vehfx_load(map_file("sfx/vehfx.bin"))', level)
        self.assertEqual(level.count("vehfx_free();"), 4)   # before a load, at both ends of a level, and the kept BSP switch's teardown (F142 level_bsp_switch)
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf8")
        self.assertIn("if (depleted) vehicle_death_blast(g, vehicle, &vi, world);", gp)
        self.assertIn("(b.flags & 9u) | GP_AD_JPT_ONLY", gp)   # the jpt's own owner / friends bits decide, not the port's friendly fire gate
        veh = (ROOT / "src/vehicle.c").read_text(encoding="utf8")
        self.assertIn("vs->rider_kill[i] = (int16_t)vi;", veh)
        self.assertEqual(ev.EFFECT_KEYS, ("body depleted effect", "body destroyed effect"))


def built(name):
    path = ROOT / "assets_build" / name / "sfx" / "vehfx.bin"
    side = ROOT / "assets_build" / name / "vehfx.json"
    if not path.exists() or not side.exists():
        raise unittest.SkipTest(f"{name} is not built with vehfx.bin")
    return ev.read_vehfx(path.read_bytes()), json.loads(side.read_text(encoding="utf-8"))


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealMaps(unittest.TestCase):
    """OpenCE damage.c :1338-1370 and the retail tags (read with halotags): the Ghost, Wraith and Banshee have the death explosion, the Warthog and the Scorpion
    (maximum body vitality 0) have none."""

    def check_blast(self, effect):
        b = effect["blast"]
        self.assertIsNotNone(b)
        self.assertEqual((b["falloff"], b["cutoff"]), (1.5, 2.5))            # jpt vehicles\wraith\effects\destroyed explosion radius
        self.assertEqual((b["lower"], b["lo"], b["hi"]), (55.0, 55.0, 65.0))  # damage lower 55, upper 55..65
        self.assertEqual(b["flags"], 0)                                      # it hurts the owner and friends (flags 0)
        self.assertEqual((effect["visual"], effect["shock"]), (3.5, 8.0))    # the shock wave 3.5 / 8.0

    def test_b30_ghost_and_banshee(self):
        data, report = built("b30")
        ghost = report["vehicles"]["vehicles\\ghost\\ghost"]
        self.assertEqual(ghost["max_body"], 160.0)
        self.assertEqual(ghost["depleted"], "vehicles\\wraith\\effects\\death explosion")
        self.assertIsNone(ghost["destroyed"])
        self.check_blast(data["effects"][list(report["effects"]).index(ghost["depleted"])])
        self.assertNotIn("vehicles\\warthog\\warthog", report["vehicles"])

    def test_b40_wraith_and_scorpion(self):
        data, report = built("b40")
        self.assertEqual(report["vehicles"]["vehicles\\wraith\\wraith"]["max_body"], 450.0)
        self.assertEqual(report["vehicles"]["vehicles\\wraith\\wraith"]["depleted"], "vehicles\\wraith\\effects\\death explosion")
        self.assertNotIn("vehicles\\scorpion\\scorpion", report["vehicles"])   # maximum body vitality 0, no effect: nothing to play
        self.check_blast(data["effects"][list(report["effects"]).index("vehicles\\wraith\\effects\\death explosion")])

    def test_a30_banshee_and_the_pelican_with_no_blast(self):
        data, report = built("a30")
        self.assertEqual(report["vehicles"]["vehicles\\banshee\\banshee"]["max_body"], 100.0)
        e = report["effects"]
        self.assertIsNone(e["vehicles\\pelican\\effects\\pelican explosion"]["blast"])   # no damage part: only a camera effect (and max body 0)
        self.check_blast(data["effects"][list(e).index("vehicles\\wraith\\effects\\death explosion")])

    def test_matfx_has_the_death_recipe_keyed_by_the_effect_tag(self):
        for name in ("b30", "b40"):
            path = ROOT / "assets_build" / name / "sfx" / "matfx.bin"
            vpath = ROOT / "assets_build" / name / "sfx" / "vehfx.bin"
            if not path.exists() or not vpath.exists():
                self.skipTest(f"{name} not built")
            mat = em.read_matfx(path.read_bytes())
            vfx = ev.read_vehfx(vpath.read_bytes())
            keys = {tag: foot for tag, foot in mat["vehis"]}
            for eff in vfx["effects"]:
                self.assertIn(eff["tag"], keys, f"{name}: effect tag {eff['tag']} has no matfx foot")
                recipe = mat["feet"][keys[eff["tag"]]][0][0]
                self.assertIsNotNone(recipe)
            death = [e for e in vfx["effects"] if e["blast"]][0]
            recipe = mat["feet"][keys[death["tag"]]][0][0]
            first, count = mat["recipes"][recipe]
            self.assertGreaterEqual(count, 3)                       # the burst, then two burning events (3 events in the tag)
            for e in mat["events"][first + 1:first + count]:        # the burning events are capped (DEATH_BURN_CAP particles in all)
                total = sum(m["count"][1] for m in mat["emitters"][e["first_emitter"]:e["first_emitter"] + e["emitter_count"]])
                self.assertLessEqual(total, em.DEATH_BURN_CAP + 4)  # rounding: each row keeps at least 1


if __name__ == "__main__":
    unittest.main()
