"""The sentinel's two hum loops (Halo: DCE port of the lsnd attachments of OpenCE's bipd characters\\sentinel\\sentinel; src/sentinel_hum.h, src/vehsound.c actor rows,
tools/assets/vehicle_audio.py actor_census, level.c vehicle_sound_frame). Numbers are host tested in C (tests/sentinel_hum_test.c, tests/vehsound_test.c test_actors); the glue is pinned
as source text; the tag names and numbers the header cites are checked against the real tags of c10, c20, c40 and d40 when the cache is there.
Run: python -m unittest tests.test_sentinel_hum"""
import importlib.util
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
sys.path.insert(0, str(ROOT / "tools/audio"))
MAPS = ("c10", "c20", "c40", "d40")


def read(rel):
    return (ROOT / rel).read_text(encoding="utf8").replace("\r\n", "\n")


def load(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools/assets" / f"{name}.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


va = load("vehicle_audio")


class Numbers(unittest.TestCase):
    def test_c_header(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "sentinel_hum_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-ffp-contract=fast", "-fno-math-errno", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"),
                                    "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/sentinel_hum_test.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("sentinel_hum_test: ok", run.stdout)

    def test_the_enum_numbers_agree_between_the_baker_and_the_runtime(self):
        header = read("src/vehsound.h")
        self.assertIn("#define VEHSND_VT_ACTOR 0xFE", header)
        self.assertEqual(va.ACTOR, 0xFE)
        self.assertIn(f"VEHSND_OBJ_ALIVE = {va.OBJ_ALIVE}", header)
        self.assertIn(f"VEHSND_UNIT_AIMING_CHANGE = {va.UNIT_AIMING_CHANGE}", header)
        self.assertIn(f"VEHSND_BIPED_FLYING_VELOCITY = {va.BIPED_FLYING_VELOCITY}", header)

    def test_the_header_cites_the_tags_and_the_source(self):
        hum = read("src/sentinel_hum.h")
        for text in ("sent_laser", "sent_engine", "objects/objects.c :2362", "units/units.c :5883", ":1154", "units/bipeds.c :982", "aiming change", "flying velocity", "alive", "HYPOTHESIS"):
            self.assertIn(text, hum)


class Wiring(unittest.TestCase):
    level = read("src/level.c")
    vehsound = read("src/vehsound.c")

    def test_the_frame_hands_the_nearest_sentinels_over(self):
        fn = self.level[self.level.index("static void vehicle_sound_frame(float dt) {"):]
        fn = fn[:fn.index("vehsound_update(dt, &view, src, count);")]
        self.assertIn("if (vehsound_actor_count() && !cinema_mode)", fn)
        self.assertIn("a->kind != GP_SENTINEL_K", fn)
        self.assertIn("vehsound_actor_type(a->model_tag)", fn)                              # the type row of the actor's model tag (the spawn rows' model_tag)
        self.assertIn("vehsound_machine_reach((unsigned)type, view.cam, a->pos)", fn)       # the distance cull: the loops' maximum distance + 8 wu
        self.assertIn("sh_nearest(d2, n, 1.0e30f, pick, SH_MAX_SOURCES)", fn)
        self.assertIn("s->serial = 0x40000000u | a->id;", fn)                               # not a vehicle serial, not a machine's 0x80000000 | object
        self.assertIn("s->in.actor_alive = a->state == GP_DEAD ? 0.0f : 1.0f;", fn)
        self.assertIn("s->in.actor_aim_change = sh_track(&track[slot], a->id, a->yaw, gameplay.tick);", fn)
        self.assertIn("s->in.actor_fly = sh_fly_speed(a->vel);", fn)
        self.assertIn("count < VEHSND_MAX_SOURCES", fn)                                     # the source table is never overrun
        gate = self.level[self.level.index("static void vehicle_sound_frame(float dt) {"):][:300]
        self.assertIn("!vehsound_actor_count()", gate)                                      # a map with sentinels and no vehicle still runs the frame
        self.assertIn('#include "sentinel_hum.h"', self.level)

    def test_firefight_loads_the_hum_best_effort_after_the_weapons(self):
        self.assertIn("#define FF_HUM (firefight_mode && (ff_ros.groups >> FF_GROUP_SENTINEL & 1u))", self.level)
        self.assertIn("vehsound_set_actors(FF_HUM);", self.level)                          # at every run's vehicle load
        self.assertEqual(self.level.count("if (firefight_mode && (vehicle_ready || FF_HUM))"), 2)   # the early load (the loops first) and the late preload (the one-shots, then the hum)
        self.assertEqual(self.level.count("if (firefight_mode && (vehicle_ready || FF_HUM)) {   /* 9c FFVSND"), 1)
        late = self.level[self.level.index("if (firefight_mode && (vehicle_ready || FF_HUM)) {   /* 9c FFVSND"):][:900]
        self.assertIn("hum_bytes = vehsound_preload_actors()", late)                        # after the weapons, with the one-shots
        self.assertIn("vehsound_set_actors(0);", self.level)                               # the campaign's area rule again

    def test_the_runtime_keeps_actor_rows_apart_from_machines(self):
        self.assertIn("vt != VEHSND_VT_MACHINE && vt != VEHSND_VT_ACTOR", self.vehsound)    # a machine row names a machine or an actor type, never a vehicle's
        self.assertIn("ty->vehicle_type == VEHSND_VT_ACTOR", self.vehsound)
        self.assertIn("(ty->vehicle_type == VEHSND_VT_MACHINE || ty->vehicle_type == VEHSND_VT_ACTOR) && !vehsound_machine_reach", self.vehsound)
        self.assertIn("int vehsound_machine_type(uint32_t tag) { return vs_row_type(tag, VEHSND_VT_MACHINE); }", self.vehsound)


def tags_available():
    try:
        import halotags as ht
        for name in MAPS:
            ht.load_map(name)
            if not (ROOT / "assets_build" / name / "models.pak").exists():
                return False
        return True
    except (Exception, SystemExit):   # halotags exits when the game image is not configured
        return False


@unittest.skipUnless(tags_available(), "cache tags / models.pak of c10 c20 c40 d40 not available")
class RealTags(unittest.TestCase):
    """The sentinel's biped in the four maps that place one."""

    @classmethod
    def setUpClass(cls):
        import halotags as ht
        import sfx_areas as sa
        cls.ht = ht
        cls.defs = ht.schema().defs
        cls.census = {}
        for name in MAPS:
            m = ht.load_map(name)
            scn = m.find("scnr")[0].node
            base = ROOT / "assets_build" / name
            index = json.loads((base / "bsp" / "bsp_index.json").read_text(encoding="utf-8"))
            boxes = []
            for e in scn["structure bsps"]:
                short = e["structure bsp"].path.split("\\")[-1]
                path = base / "bsp" / f"{short}.dcb"
                boxes.append(sa.chunk_boxes(path) if path.exists() else None)
            cls.census[name] = (m, va.actor_census(m, name, index, boxes), index)

    def test_the_enum_indices_are_the_schema_s(self):
        self.assertEqual(self.defs["ObjectFunctionIn"]["options"].index("alive"), va.OBJ_ALIVE)
        self.assertEqual(self.defs["UnitFunctionIn"]["options"].index("aiming change"), va.UNIT_AIMING_CHANGE)
        self.assertEqual(self.defs["BipedFunctionIn"]["options"].index("flying velocity"), va.BIPED_FLYING_VELOCITY)

    def test_one_actor_type_with_the_two_loops_on_the_right_functions(self):
        for name, (m, c, index) in self.census.items():
            self.assertEqual(len(c["types"]), 1, name)
            t = c["types"][0]
            self.assertEqual((t["vehicle_type"], t["att_count"], t["fn_count"]), (va.ACTOR, 2, 4), name)
            self.assertEqual(t["modes"], [[4, 0, 0], [0, va.UNIT_AIMING_CHANGE, 0], [0, 0, va.BIPED_FLYING_VELOCITY], [va.OBJ_ALIVE, 0, 0]], name)   # a in = recent shield damage (no sound reads it)
            laser, engine = c["atts"]
            self.assertEqual((laser["path"], laser["function"]), ("sound\\sfx\\vehicles\\sent_laser", 1), name)    # f1: b in = aiming change
            self.assertEqual((engine["path"], engine["function"]), ("sound\\sfx\\vehicles\\sent_engine", 2), name)  # f2: c in = flying velocity
            f = c["fns"]
            self.assertEqual((f[1]["scale_by"], f[1]["turn_off"], f[1]["flags"]), (2, 3, 0), name)                   # b in, off with f3, deactivates at 0 (a still sentinel does not hum its laser)
            self.assertEqual((f[2]["scale_by"], f[2]["turn_off"], f[2]["flags"]), (3, 3, 4), name)                   # c in, off with f3, never deactivates by itself (always audible while alive)
            self.assertEqual((f[3]["scale_by"], f[3]["turn_off"]), (4, -1), name)                                    # d in = alive

    def test_the_machine_row_is_keyed_by_the_bipeds_model_tag(self):
        for name, (m, c, index) in self.census.items():
            (row,) = c["machines"]
            sentinel = next(t for t in m.tags if t.cls == "bipd" and t.path == "characters\\sentinel\\sentinel")
            self.assertEqual(row["tag"], sentinel.node["model"].tag.index, name)
            self.assertEqual(row["type"], 0, name)

    def test_the_numbers_of_the_header_are_the_tags(self):
        import re
        hum = read("src/sentinel_hum.h")
        flying = float(re.search(r"#define SH_FLYING_VELOCITY ([0-9.]+)f", hum).group(1))
        aiming = float(re.search(r"#define SH_AIMING_VELOCITY_MAX ([0-9.]+)f", hum).group(1))
        for name, (m, c, index) in self.census.items():
            v = next(t for t in m.tags if t.cls == "bipd" and t.path == "characters\\sentinel\\sentinel").node
            self.assertAlmostEqual(v["max velocity"], flying, places=4, msg=name)                                   # biped flying_velocity (the editor's `max velocity` of a flying biped)
            self.assertAlmostEqual(v["aiming velocity maximum"], aiming, places=4, msg=name)
            n = {s["priority"]: s for s in c["snds"].values()}
            for snd in c["snds"].values():
                self.assertEqual((snd["priority"], round(snd["max_dist"], 3), round(snd["min_dist"], 3)), (3, 8.0, 1.4), name)   # vehicle engine class, 8 wu
            self.assertEqual(sorted(round(s["one_pitch"], 3) for s in c["snds"].values()), [1.3, 1.5], name)

    def test_the_baked_bank_has_the_actor_row_and_the_two_clips(self):
        """assets_build/<map>/sfx/vehsfx.bin as the baker wrote it (skipped for a map whose data predates the hum): the actor row, both loops resolved, the blocks in the
        sentinel's areas, 20,792 + 13,304 bytes of mono ADPCM at 11,025 Hz (the AICA bytes the hum costs a BSP that has a sentinel)."""
        checked = 0
        for name, (m, c, index) in self.census.items():
            path = ROOT / "assets_build" / name / "sfx" / "vehsfx.bin"
            if not path.exists():
                continue
            bank = va.unpack(path.read_bytes())
            actors = [r for r in bank["machines"] if bank["types"][r["type"]]["vehicle_type"] == va.ACTOR]
            if not actors:
                continue
            checked += 1
            (row,) = actors
            self.assertEqual(row["tag"], c["machines"][0]["tag"], name)
            t = bank["types"][row["type"]]
            atts = bank["atts"][t["att_first"]:t["att_first"] + t["att_count"]]
            self.assertEqual([a["function"] for a in atts], [1, 2], name)
            self.assertTrue(all(a["loop"] >= 0 for a in atts), name)                                   # both clips were baked and resolved
            self.assertEqual([round(a["max_dist"], 3) for a in atts], [8.0, 8.0], name)
            self.assertEqual([a["tier"] for a in atts], [3, 3], name)
            report = json.loads((ROOT / "assets_build" / name / "vehicle_audio" / "vehicle_audio_report.json").read_text(encoding="utf-8"))
            sizes = sorted(e["size"] for b in json.loads((ROOT / "assets_build" / name / "sfx" / "play_blocks_vehsfx.json").read_text(encoding="utf-8"))["blocks"]
                           for e in b["entries"] if e["tag"] in {a["track"]["snd"] for a in c["atts"] if a["track"]})
            self.assertEqual(sizes, [13304, 20792], name)
            for att in c["atts"]:
                for area in att["bsps"]:
                    self.assertGreaterEqual(report["resident_bytes_per_area"][area], 34096, (name, area))   # the two clips are part of every sentinel BSP's loop blocks
        if not checked:
            self.skipTest("no baked bank with an actor row (data not rebuilt since the hum)")

    def test_the_areas_are_the_bsps_with_a_sentinel(self):
        for name, (m, c, index) in self.census.items():
            areas = {a for att in c["atts"] for a in att["bsps"]}
            self.assertTrue(areas and areas <= set(index), (name, areas))
        self.assertIn("c40_a", self.census["c40"][1]["atts"][0]["bsps"])


if __name__ == "__main__":
    unittest.main()
