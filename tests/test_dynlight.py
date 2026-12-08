"""Dynamic lights (CE fidelity plan B2/B3): src/objfunc.c (OpenCE periodic / transition / object functions), src/dynlight.c (the .dyl file, the
frame list, the per object pick, the per vertex term, the gel) and tools/assets/export_dynamic_lights.py. The oracles below are the OpenCE formulas
(math/periodic_functions.c, objects/objects.c object_compute_function_values, objects/object_lights.c, bitmaps/bitmap_utilities.c)."""
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_dynamic_lights as edl  # noqa: E402
import object_functions as of  # noqa: E402


def build(exe_name, sources):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    tmp = tempfile.mkdtemp()
    exe = Path(tmp) / exe_name
    subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                    *[str(ROOT / s) for s in sources], "-lm", "-o", str(exe)], check=True)
    return tmp, exe


def run(exe, lines, *args):
    out = subprocess.run([str(exe), *map(str, args)], input="\n".join(lines) + "\n", capture_output=True, text=True, check=True).stdout
    return out.strip().splitlines()


# ---- the OpenCE oracles ----
def periodic_table(kind):
    """periodic_function_build_table for the deterministic types (one, zero, cosine, diagonal wave, slide, jitter / wander)."""
    i = np.arange(1024, dtype=np.float32)
    x = i * np.float32(0.027343748)
    if kind == 2:
        v = np.cos(x * np.float32(6.2831855))
    elif kind == 6:
        v = np.fmod(x, 1.0)
    elif kind == 4:
        v = np.fmod(x, 1.0)
        v = np.where(v < 0.5, v * 2.0, 1.0 - (v - 0.5) * 2.0)
    elif kind == 1:
        v = np.zeros(1024)
    else:
        raise ValueError(kind)
    if kind != 6:
        lo, hi = v.min(), v.max()
        v = (v - lo) / (hi - lo) if hi != lo else v
    return np.clip((v * 255.0).astype(np.int64), 0, 255)


def periodic(kind, t):
    if kind == 0:
        return 1.0
    table = periodic_table(kind)
    t *= 25.6
    frac = math.fmod(t, 1.0)
    i = int(t - frac) & 1023
    a, b = table[i] / 255.0, table[(i + 1) & 1023] / 255.0
    if kind == 6:
        if a > 0.75 and b < 0.25:
            b += 1.0
        r = (1 - frac) * a + b * frac
        return r - 1.0 if r > 1.0 else r
    return (1 - frac) * a + b * frac


def fn(**k):
    d = {"flags": 0, "inverse_period": 1.0, "scale_period_by": 0, "wave": 0, "scale_function_by": 0, "wobble_wave": 0, "wobble_period": 0.0,
         "wobble_magnitude": 0.0, "square_threshold": 0.0, "step_count": 0, "map_to": 0, "inverse_step": 0.0, "inverse_sawtooth": 0.0, "add": 0,
         "scale_result": 0, "bounds_mode": 0, "turn_off": -1, "lower": 0.0, "upper": 1.0, "inverse_bounds": 1.0, "scale_by": 0.0}
    d.update(k)
    return d


class ObjfuncTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp, cls.exe = build("objfunc_test.exe", ["tests/objfunc_test.c", "src/objfunc.c"])

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def records(self, fns):
        path = Path(self.tmp) / "fns.bin"
        path.write_bytes(b"".join(of.pack(f) for f in fns))
        return path

    def test_record_is_64_bytes_and_packs_the_tag_fields(self):
        node = {"flags": 4, "period": 0.5, "scale period by": "none", "function": "cosine", "scale function by": "a in", "wobble function": "one",
                "wobble period": 0.0, "wobble magnitude": 0.0, "square wave threshold": 0.0, "step count": 0, "map to": "early", "sawtooth count": 0,
                "add": "b out", "scale result by": "none", "bounds mode": "clip and normalize", "bounds": (0.5, 1.0), "turn off with": 2,
                "scale by": 0.0, "inverse bounds": 2.0, "inverse sawtooth": 0.0, "inverse step": 0.0, "inverse period": 2.0, "usage": ""}
        d = of.function_dict(node)
        self.assertEqual((d["wave"], d["scale_function_by"], d["add"], d["map_to"], d["bounds_mode"], d["turn_off"]), (2, 1, 6, 1, 1, 2))
        self.assertEqual(len(of.pack(d)), 64)

    def test_periodic_matches_the_opence_tables(self):
        ts = [0.0, 0.013, 0.2, 0.5, 0.71, 1.37, 3.9, 17.25, 39.99]
        lines = [f"P {k} {t}" for k in (0, 1, 2, 4, 6) for t in ts]
        got = [float(v) for v in run(self.exe, lines)]
        want = [periodic(k, t) for k in (0, 1, 2, 4, 6) for t in ts]
        for g, w in zip(got, want):
            self.assertAlmostEqual(g, w, delta=1.5 / 255)

    def test_one_and_unknown_types_read_one(self):
        self.assertEqual(run(self.exe, ["P 0 3.3", "P 99 1", "P -1 0.5"]), ["1", "1", "1"])

    def test_slide_stays_in_unit_range_and_spark_noise_are_bounded(self):
        vals = [float(v) for v in run(self.exe, [f"P {k} {t / 7.0}" for k in (6, 7, 8, 11, 3, 5, 9, 10) for t in range(200)])]
        self.assertTrue(all(0.0 <= v <= 1.0 + 1e-6 for v in vals))

    def test_transition_tables(self):
        got = [float(v) for v in run(self.exe, ["T 0 0.3", "T 1 0.25", "T 3 0.5", "T 5 0.5", "T 1 2.0", "T 4 -1", "T 9 0.4"])]
        want = [0.3, 0.5, 0.25, 0.5, 1.0, 0.0, 0.4]
        for g, w in zip(got, want):
            self.assertAlmostEqual(g, w, delta=1.5 / 255)

    def test_scaled_by_device_power_clip(self):
        """The alert light's function: one, scaled by a in (the device power), clip 0..1; inactive at 0 (lower + epsilon)."""
        path = self.records([fn(wave=0, scale_function_by=1)])
        out = run(self.exe, ["C 0 0 0 0 0 0", "C 0 1 1 0 0 0", "C 0 2 0.4 0 0 0"], path)
        self.assertEqual([o.split()[0] for o in out], ["0", "1", "0.400000006"])
        self.assertEqual([o.split()[-1] for o in out], ["0", "1", "1"])

    def test_clip_and_normalize_bounds(self):
        """a30 torpedo bridge: bounds 0.5..1 clip and normalize (inverse bounds 2)."""
        path = self.records([fn(scale_function_by=1, bounds_mode=1, lower=0.5, upper=1.0, inverse_bounds=2.0)])
        out = run(self.exe, ["C 0 0 0.75 0 0 0", "C 0 0 0.3 0 0 0", "C 0 0 1 0 0 0"], path)
        self.assertAlmostEqual(float(out[0].split()[0]), 0.5, places=5)
        self.assertEqual(out[1].split()[0], "0")
        self.assertEqual(out[1].split()[-1], "0")
        self.assertAlmostEqual(float(out[2].split()[0]), 1.0, places=5)

    def test_turn_off_invert_add_and_phase(self):
        path = self.records([fn(scale_function_by=1), fn(wave=1, flags=1, turn_off=0), fn(wave=2, inverse_period=1.0, add=5)])
        out = run(self.exe, ["C 0 0 0 0 0 0", "C 3 15 1 0 0 0"], path)
        a = out[0].split()
        self.assertEqual(a[1], "1")                # zero inverted -> 1, but function 0 is inactive: function 1 is turned off with it
        self.assertEqual(int(a[-1]) & 2, 0)
        b = out[1].split()
        huh = (57 * 3 + 15) * 0.033333335
        self.assertAlmostEqual(float(b[2]), min(1.0, periodic(2, huh) + 1.0), delta=2 / 255)   # cosine + a out (1), clipped to 1

    def test_scale_to_fit(self):
        path = self.records([fn(wave=0, bounds_mode=2, lower=0.25, upper=0.75)])
        self.assertAlmostEqual(float(run(self.exe, ["C 0 0 0 0 0 0"], path)[0].split()[0]), 0.75, places=5)


def light(**k):
    d = {"object": 0, "function": 0, "change_color": -1, "flags": 1, "interp": 0, "radius": 2.0, "rmod": (1.0, 1.0), "cos_falloff": -1.0,
         "cos_cutoff": -1.0, "col_lo": (0.0, 0.0, 0.0, 0.0), "col_hi": (0.0, 1.0, 0.17, 0.19), "gel": -1, "gel_fn": (0, 0, 0),
         "gel_period": (1.0, 1.0, 1.0), "marker": "light"}
    d.update(k)
    return d


def obj(**k):
    d = {"model_tag": 7, "pos": (0.0, 0.0, 0.0), "kind": 5, "fn_first": 0, "fn_count": 1, "in_mode": (1, 0, 0, 0), "in_const": (0.0, 0.0, 0.0, 0.0),
         "cc_first": 0, "cc_count": 0}
    d.update(k)
    return d


def colour(L, i, cc=(1.0, 1.0, 1.0)):
    """rgb_colors_interpolate_and_scale (bitmap_utilities.c:2753)."""
    lo, hi = np.array(L["col_lo"]), np.array(L["col_hi"])
    c = (1 - i) * lo[1:] + i * hi[1:]
    if lo[0] > 0.0001 or hi[0] > 0.0001:
        a = (1 - i) * lo[0] + i * hi[0]
        c = a * c + (1 - a) * np.array(cc)
    else:
        c = c * np.array(cc)
    return np.clip(c, 0, 1)


class DynlightTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp, cls.exe = build("dynlight_test.exe", ["tests/dynlight_test.c", "src/dynlight.c", "src/objfunc.c"])

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def write(self, name, objects, fns, ccs, lights, gels=(), lit=()):
        path = Path(self.tmp) / name
        path.write_bytes(edl.pack_dyl(objects, [of.pack(f) for f in fns], ccs, lights, list(gels), list(lit)))
        return path

    def test_load_counts_and_damage(self):
        path = self.write("a.dyl", [obj()], [fn(scale_function_by=1)], [], [light()], lit=[42])
        self.assertEqual(run(self.exe, [], path)[0], "load 0 1 1 1 0 1 0")
        bad = Path(self.tmp) / "bad.dyl"
        bad.write_bytes(path.read_bytes()[:-3])
        self.assertTrue(run(self.exe, [], bad)[0].startswith("load -"))
        wrong = Path(self.tmp) / "wrong.dyl"
        blob = bytearray(path.read_bytes())
        blob[32 + 48 + 64] = 9   # the light's object index past the objects
        wrong.write_bytes(bytes(blob))
        self.assertTrue(run(self.exe, [], wrong)[0].startswith("load -"))
        self.assertEqual(run(self.exe, ["L 42", "L 41"], path)[1:], ["1", "0"])

    def test_alert_light_follows_the_device_power(self):
        """ligh 1739: colour 0 -> (1, .17, .19) by power; power 0 submits nothing (black)."""
        L = light()
        path = self.write("b.dyl", [obj()], [fn(scale_function_by=1)], [], [L])
        out = run(self.exe, ["B 0 3 1", "P 0 1 2 3 0 0 1 1 0 0", "I 0 0 0 0 0", "U 10", "F 0 0 0 0", "I 0 0.5 0 0 0", "U 11", "F 0 0 0 0"], path)
        self.assertEqual(out[5], "0")
        parts = out[8].split(" | ")
        self.assertEqual(parts[0], "1")
        vals = [float(v) for v in parts[1].split()]
        np.testing.assert_allclose(vals[1:4], colour(L, 0.5), atol=1e-5)
        self.assertAlmostEqual(vals[4], 2.0, places=5)
        self.assertEqual(vals[5:7], [0.0, 1.0])   # omni: no cone

    def test_full_is_the_lamp_switched_on(self):
        """level.c lamp_bake (FIXED SUN / ROOM LIGHT): dynlight_full is the light at intensity 1 whatever its function: the unpowered alert light is
        black live but its upper colour and radius baked. A light without its pose gives nothing."""
        L = light()
        path = self.write("f.dyl", [obj()], [fn(scale_function_by=1)], [], [L])
        out = run(self.exe, ["B 0 3 1", "A 0", "P 0 1 2 3 0 0 1 1 0 0", "I 0 0 0 0 0", "U 10", "F 0 0 0 0", "A 0"], path)
        self.assertEqual(out[2], "0")   # not placed yet
        self.assertEqual(out[6], "0")   # live, unpowered: black, nothing submitted
        vals = [float(v) for v in out[7].split()]
        self.assertEqual(vals[0], 1.0)
        np.testing.assert_allclose(vals[1:4], colour(L, 1.0), atol=1e-5)

    def test_level_bakes_the_lamps_below_room_lamps(self):
        """The bake's wiring: at BSP load after dyn_bind below ROOM + LAMPS, out again at ROOM + LAMPS, dropped with the BSP; the walls take
        dyn_chunk's own term at OBJ_LIGHT_GAIN (the bytes are scaled by brightness when drawn); ROOM LIGHT objects and hands take the glow."""
        text = (ROOT / "src/level.c").read_text(encoding="utf8")

        def body(signature):
            start = text.index(signature)
            depth, i = 0, text.index("{", start)
            while True:
                depth += {"{": 1, "}": -1}.get(text[i], 0)
                i += 1
                if depth == 0:
                    return text[start:i]
        self.assertIn("dyn_bind();   /* the dynamic lights' placements and creation poses (the static placements exist now) */\n"
                      '    if (object_lighting_mode < VIDEO_LIGHTING_LIGHTS) LOAD_FILE("lamp bake (cpu)", lamp_bake_apply());', text)
        self.assertIn("lamp_bake_drop();", body("static void unload_bsp(void) {"))
        apply = body("static void lamp_bake_apply(void) {")
        self.assertIn("dynlight_full(&dyn_set, i, &lamp_bake.lights[lamp_bake.light_count])", apply)
        self.assertIn("dynlight_draw_world(&dyn_set, fl, OBJ_LIGHT_GAIN, &d.l[d.count++]);", apply)
        self.assertIn("dynlight_light_affects(fl->flags, DYNLIGHT_CLASS_WORLD)", apply)   # #299: a light whose object mask leaves the level out does not bake into the walls
        self.assertIn("world_oct_normal(s->lu, s->lv)", apply)
        options = body("static void video_apply_options(const video_t *video) {")
        self.assertIn("if (lamp_bake.on) lamp_bake_revert();", options)
        self.assertIn("lamp_bake_apply();", options)
        self.assertEqual(body("static const objlight_lighting_t *placement_lighting(").count("lamp_glow_object(c, r, &L->desired, live, dyn_class_of(m, pl));"), 2)   # #318: live = this frame's cutscene pick (cine_lit_mark)
        self.assertIn("lamp_glow_object(cam, 0.25f, &fp_lit, 0, DYNLIGHT_CLASS_WEAPON);", body("static void draw_viewmodel(int translucent) {"))
        self.assertIn("if (live_lights || object_lighting_mode != VIDEO_LIGHTING_LIGHTMAP || !lamp_bake.light_count) return;",
                      body("static void lamp_glow_object(const float c[3], float r, objlight_lighting_t *L, int live_lights, uint32_t cls) {"))   # live_lights: WORLD_LOOK #4, a character on the cutscene point lights

    def test_radius_modifiers_alpha_blend_and_cone(self):
        L0 = light(function=-1, rmod=(0.5, 1.5), col_lo=(1.0, 1.0, 0.0, 0.0), col_hi=(0.0, 0.2, 0.2, 1.0))   # NONE: intensity 1
        L1 = light(function=-1, cos_falloff=math.cos(0.35), cos_cutoff=math.cos(0.79), col_hi=(1.0, 0.5, 0.5, 0.5))
        path = self.write("c.dyl", [obj(fn_count=0, in_mode=(0, 0, 0, 0))], [], [], [L0, L1])
        out = run(self.exe, ["B 0 0 1", "P 0 0 0 0 1 0 0 0 0 1", "P 1 5 0 0 1 0 0 0 0 1", "U 0", "F 0 0 0 0"], path)
        parts = out[-1].split(" | ")
        a = [float(v) for v in parts[1].split()]
        np.testing.assert_allclose(a[1:4], colour(L0, 1.0), atol=1e-5)
        self.assertAlmostEqual(a[4], 3.0, places=5)
        b = [float(v) for v in parts[2].split()]
        scale = 1 / (math.cos(0.35) - math.cos(0.79))
        self.assertAlmostEqual(b[5], scale, places=3)
        self.assertAlmostEqual(b[6], -scale * math.cos(0.79), places=3)

    def test_pick_two_brightest_reaching_and_not_its_own(self):
        lights = [light(function=-1, radius=4.0, col_hi=(0, 1.0, 1.0, 1.0)), light(function=-1, object=1, radius=4.0, col_hi=(0, 0.2, 0.2, 0.2)),
                  light(function=-1, object=2, radius=4.0, col_hi=(0, 0.6, 0.6, 0.6)), light(function=-1, object=3, radius=1.0, col_hi=(0, 1, 1, 1),
                                                                                             flags=1 | 4)]
        objects = [obj(fn_count=0, in_mode=(0, 0, 0, 0)) for _ in range(4)]
        path = self.write("d.dyl", objects, [], [], lights)
        cmds = [f"B {k} {10 + k} 1" for k in range(4)]
        cmds += ["P 0 1 0 0 1 0 0 0 0 1", "P 1 0 1 0 1 0 0 0 0 1", "P 2 0 0 1 1 0 0 0 0 1", "P 3 0 0 0.2 1 0 0 0 0 1", "U 0", "F 0 0 0 0",
                 "K 0 0 0 0.5 13", "K 0 0 0 0.5 -1", "K 9 0 0 0.5 -1"]
        out = run(self.exe, cmds, path)
        n, i0, i1 = map(int, out[-3].split())
        self.assertEqual(n, 2)
        self.assertEqual({i0, i1}, {0, 2})    # the 0.2 light loses to the brighter two; light 3 does not light its own object 13
        n, i0, i1 = map(int, out[-2].split())
        self.assertEqual({i0, i1}, {0, 3})    # another object: light 3 (brightness 1, nearest) and light 0
        self.assertEqual(out[-1].split()[0], "0")   # nothing reaches 9 wu away

    def test_299_a_light_mask_leaves_a_class_out(self):
        """#299: bits 8..15 of a light's flags are its object mask, a SET bit = the light does not affect that class (1 characters, 2 vehicles, 4 scenery / devices, 8 weapons /
        pickups, 16 the level); 0 = every class (the default, nothing changes). dynlight_pick_for / dynlight_reach_for take the class of the object being lit; class 0 is no filter."""
        base = 1
        lights = [light(function=-1, object=0, radius=4.0, col_hi=(0, 1.0, 1.0, 1.0), flags=base | (1 << 8)),            # not on characters
                  light(function=-1, object=1, radius=4.0, col_hi=(0, 0.8, 0.8, 0.8), flags=base | (2 << 8)),            # not on vehicles
                  light(function=-1, object=2, radius=4.0, col_hi=(0, 0.6, 0.6, 0.6), flags=base)]                      # on everything
        objects = [obj(fn_count=0, in_mode=(0, 0, 0, 0)) for _ in range(3)]
        path = self.write("m299.dyl", objects, [], [], lights)
        cmds = [f"B {k} {10 + k} 1" for k in range(3)]
        cmds += ["P 0 1 0 0 1 0 0 0 0 1", "P 1 0 1 0 1 0 0 0 0 1", "P 2 0 0 1 1 0 0 0 0 1", "U 0", "F 0 0 0 0",
                 "M 0 0 0 0.5 99 1", "M 0 0 0 0.5 99 2", "M 0 0 0 0.5 99 4", "M 0 0 0 0.5 99 0",
                 "R 0 0 0 0.5 99 1", "R 0 0 0 0.5 99 2", "R 0 0 0 0.5 99 0",
                 "A 256 1", "A 256 2", "A 0 1", "A 4352 16", "A 4352 1", "A 256 0", "A 65793 4"]
        out = run(self.exe, cmds, path)
        pick = [list(map(int, line.split())) for line in out[-14:-10]]
        self.assertEqual(pick[0][0], 2)
        self.assertEqual(set(pick[0][1:]), {1, 2})        # a character: light 0 is left out
        self.assertEqual(set(pick[1][1:]), {0, 2})        # a vehicle: light 1 is left out
        self.assertEqual(set(pick[2][1:]), {0, 1})        # scenery: the two brightest, nothing masked there
        self.assertEqual(set(pick[3][1:]), {0, 1})        # class 0 = no filter: the old call
        reach = [list(map(int, line.split())) for line in out[-10:-7]]
        self.assertEqual(reach[0], [2, 1, 2, -1])         # brightest first, light 0 out
        self.assertEqual(reach[1], [2, 0, 2, -1])
        self.assertEqual(reach[2], [3, 0, 1, 2])
        self.assertEqual([int(v) for v in out[-7:]], [0, 1, 1, 0, 0, 1, 1])   # dynlight_light_affects: 256 = characters out; 4352 = 0x1100 = characters + the level out; 65793 = 0x10101: scenery

    def test_vertex_term(self):
        L = light(function=-1, radius=2.0, col_hi=(0, 1.0, 0.5, 0.25))
        path = self.write("e.dyl", [obj(fn_count=0, in_mode=(0, 0, 0, 0))], [], [], [L])
        out = run(self.exe, ["B 0 0 1", "P 0 0 0 1 1 0 0 0 0 1", "U 0", "F 0 0 0 0", "S 0 0 0 0 0 5", "S 0 0 0 0 0 -1", "S 0.5 0 0 0 0 1",
                             "S 0 0 -2 0 0 1"], path)
        a = [float(v) for v in out[-4].split()]
        np.testing.assert_allclose(a, np.array([1.0, 0.5, 0.25]) * (1 - 1 / 4), atol=1e-4)   # d = 1, facing: (1 - d^2 / r^2)
        self.assertEqual([float(v) for v in out[-3].split()], [0, 0, 0])                     # facing away
        d2 = 0.25 + 1.0
        want = (1 - d2 / 4) * (1.0 / math.sqrt(d2))
        np.testing.assert_allclose([float(v) for v in out[-2].split()], np.array([1.0, 0.5, 0.25]) * want, atol=1e-3)
        self.assertEqual([float(v) for v in out[-1].split()], [0, 0, 0])                     # 3 wu: past the radius

    def test_gel_faces_and_rotation_function(self):
        gel = np.zeros((6, 16, 16, 3), np.uint8)
        gel[4] = 255                                   # +z face white
        gel[0, :, :, 0] = 128                          # +x face half red
        L = light(function=-1, gel=0, gel_fn=(6, 0, 0), gel_period=(4.0, 1.0, 1.0))
        path = self.write("f.dyl", [obj(fn_count=0, in_mode=(0, 0, 0, 0))], [], [], [L], gels=[gel])
        out = run(self.exe, ["G 0 0 0 1", "G 0 1 0 0.1", "G 0 0 1 0.1"], path)
        self.assertEqual([float(v) for v in out[1].split()], [1, 1, 1])
        np.testing.assert_allclose([float(v) for v in out[2].split()], [128 / 255, 0, 0], atol=1e-5)
        self.assertEqual([float(v) for v in out[3].split()], [0, 0, 0])

    def test_self_illum_rows(self):
        """rasterizer_xbox_environment.c :838-866: primary = off x (1 - v) + on x v."""
        rows = [{"shader": 3274, "bitmap": 9, "scale": 2.0, "flags": 0, "on": (1, 1, 1), "off": (0, 0, 0), "function": 0, "period": 1.0, "phase": 0.0},
                {"shader": 3278, "bitmap": 9, "scale": 1.0, "flags": 0, "on": (0.75, 0.75, 0.75), "off": (0.23, 0.23, 0.23), "function": 2,
                 "period": 1.0, "phase": 0.5}]
        path = Path(self.tmp) / "si.dyl"
        path.write_bytes(edl.pack_dyl([], [], [], [], [], [5], rows))
        out = run(self.exe, ["X 3274 7", "X 3278 1.25", "X 1 0"], path)
        self.assertEqual(out[0], "load 0 0 0 0 0 1 0")
        self.assertEqual([float(v) for v in out[1].split()], [1, 1, 1, 2])
        v = periodic(2, (1.25 + 0.5) / 1.0)
        np.testing.assert_allclose([float(x) for x in out[2].split()[:3]], [0.23 * (1 - v) + 0.75 * v] * 3, atol=2 / 255)
        self.assertEqual(out[3].split()[-1], "-1")

    def test_absent_object_has_no_light(self):
        path = self.write("g.dyl", [obj(fn_count=0, in_mode=(0, 0, 0, 0))], [], [], [light(function=-1)])
        out = run(self.exe, ["B 0 0 0", "P 0 0 0 0 1 0 0 0 0 1", "U 0", "F 0 0 0 0"], path)
        self.assertEqual(out[-1], "0")

    def test_change_colour_scaled_by(self):
        """shield charge: change colour b scaled by b out; light colour bounds alpha 0 -> multiplied by the change colour."""
        ccs = [{"lower": (0, 0, 0), "upper": (1, 1, 1), "scaled_by": 5, "darken_by": 0, "flags": 0},
               {"lower": (1, 1, 1), "upper": (1, 0.443, 0.443), "scaled_by": 6, "darken_by": 0, "flags": 0}]
        L = light(function=0, change_color=1, col_lo=(0, 0, 0, 0), col_hi=(0, 1, 1, 0.99))
        path = self.write("h.dyl", [obj(fn_count=2, cc_count=2, in_mode=(1, 0, 0, 0))], [fn(scale_function_by=1), fn(scale_function_by=1)], ccs, [L])
        out = run(self.exe, ["B 0 0 1", "P 0 0 0 0 1 0 0 0 0 1", "I 0 1 0 0 0", "U 0", "F 0 0 0 0"], path)
        vals = [float(v) for v in out[-1].split(" | ")[1].split()]
        np.testing.assert_allclose(vals[1:4], colour(L, 1.0, (1, 0.443, 0.443)), atol=1e-4)


def flare(**k):
    """alert_light2 (levels\\a10\\devices\\alert_light\\alert_light2): fade 10 -> 5 wu, brightness 0.7, 'rotation and strafing' with a 30 degree falloff."""
    d = {"light": 0, "scale_fn": 2, "rot_fn": 1, "refl_flags": 0, "near": 5.0, "far": 10.0, "radius": (0.2, 0.2), "bright": (0.7, 0.7), "rot_scale": 12.566,
         "rot_offset": 0.0, "cos_falloff": 0.8660254, "cos_cutoff": 0.0, "tint": (0.0, 0.0, 0.0)}
    d.update(k)
    return d


class FlareTest(unittest.TestCase):
    """Lens flares (OpenCE rasterizer_lights.c :532-644, :984-1045): the .dyl flare section and the brightness law."""

    @classmethod
    def setUpClass(cls):
        cls.tmp, cls.exe = build("dynlight_test.exe", ["tests/dynlight_test.c", "src/dynlight.c", "src/objfunc.c"])

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def write(self, name, flares, **k):
        path = Path(self.tmp) / name
        # a flare row is a NON dynamic light (flags 0): no lighting loop may pick it up
        row = light(flags=0, function=-1, radius=1.0, col_lo=(0.0, 0.0, 0.0, 0.0), col_hi=(0.9, 1.0, 0.2, 0.2))
        row.update(k)
        path.write_bytes(edl.pack_dyl([obj(fn_count=0, in_mode=(0, 0, 0, 0))], [], [], [row], [], [], (), flares))
        return path

    def test_section_is_counted_and_old_files_have_none(self):
        path = self.write("fl.dyl", [flare()])
        self.assertEqual(edl.HEADER.unpack_from(path.read_bytes())[9], 1)
        self.assertEqual(run(self.exe, ["C"], path)[:2], ["load 0 1 1 0 0 0 0", "1"])
        old = Path(self.tmp) / "old.dyl"
        old.write_bytes(edl.pack_dyl([obj(fn_count=0, in_mode=(0, 0, 0, 0))], [], [], [light(function=-1)], [], []))
        self.assertEqual(run(self.exe, ["C"], old)[1], "0")

    def test_damage(self):
        path = self.write("fd.dyl", [flare(light=3)])   # the light row past the lights
        self.assertTrue(run(self.exe, [], path)[0].startswith("load -"))
        blob = self.write("fe.dyl", [flare()]).read_bytes()
        bad = Path(self.tmp) / "ff.dyl"
        bad.write_bytes(blob[:-5])
        self.assertTrue(run(self.exe, [], bad)[0].startswith("load -"))

    def test_flare_row_never_lights(self):
        path = self.write("fn.dyl", [flare()])
        out = run(self.exe, ["B 0 0 1", "P 0 0 0 0 1 0 0 0 0 1", "U 0", "F 0 0 0 0", "A 0"], path)
        self.assertEqual(out[4], "0")   # dynlight_frame: no light
        self.assertEqual(out[5], "0")   # dynlight_full: no light

    def test_eval_colour_alpha_and_presence(self):
        path = self.write("fv.dyl", [flare()])
        out = run(self.exe, ["E 0", "B 0 0 0", "P 0 5 6 7 1 0 0 0 0 1", "E 0", "B 0 0 1", "E 0"], path)
        self.assertEqual(out[1], "0")   # not placed
        self.assertEqual(out[4], "0")   # placed, object absent
        v = [float(x) for x in out[6].split()]
        self.assertEqual(v[0], 1.0)
        self.assertEqual(v[1:4], [5.0, 6.0, 7.0])
        self.assertEqual(v[4:7], [1.0, 0.0, 0.0])
        # the colour: upper bound at intensity 1 (no function), its alpha 0.9 blending toward white (the change colour of NONE)
        np.testing.assert_allclose(v[7:10], np.clip(0.9 * np.array([1.0, 0.2, 0.2]) + 0.1, 0, 1), atol=1e-5)
        self.assertAlmostEqual(v[10], 0.9, places=5)   # the colour alpha
        self.assertAlmostEqual(v[11], 1.0, places=5)   # light scale = intensity

    def test_black_or_zero_alpha_submits_nothing(self):
        path = self.write("fb.dyl", [flare()], col_hi=(0.0, 0.0, 0.0, 0.0))
        self.assertEqual(run(self.exe, ["B 0 0 1", "P 0 0 0 0 1 0 0 0 0 1", "E 0"], path)[3], "0")
        path = self.write("fz.dyl", [flare()], col_hi=(0.0, 1.0, 1.0, 1.0), col_lo=(0.0, 0.0, 0.0, 0.0))
        self.assertEqual(run(self.exe, ["B 0 0 1", "P 0 0 0 0 1 0 0 0 0 1", "E 0"], path)[3], "0")

    def test_brightness_law(self):
        """:984-995 fade (0 past far, 1 inside near), :1037-1045 bounds x scale function, :1018-1021 saturate(cos x k + offset)."""
        path = self.write("fb2.dyl", [flare(), flare(scale_fn=0, far=0.0), flare(bright=(0.2, 0.8))])
        w = lambda i, d, s, c: float(run(self.exe, [f"W {i} {d} {s} {c}"], path)[1])   # noqa: E731
        self.assertAlmostEqual(w(0, 3.0, 1.0, 1.0), 0.7, places=5)        # inside the near fade
        self.assertAlmostEqual(w(0, 7.5, 1.0, 1.0), 0.35, places=5)       # halfway through the fade
        self.assertEqual(w(0, 12.0, 1.0, 1.0), 0.0)                        # past far
        self.assertAlmostEqual(w(0, 3.0, 1.0, 0.4330127), 0.35, places=4)  # half way up the cone: cos .433 = falloff / 2
        self.assertEqual(w(0, 3.0, 1.0, 0.0), 0.0)                         # at the cutoff
        self.assertEqual(w(0, 3.0, 1.0, -0.5), 0.0)                        # behind the light
        self.assertAlmostEqual(w(1, 100.0, 1.0, -1.0), 0.7, places=5)      # no far fade, scale function none: constant
        self.assertAlmostEqual(w(2, 3.0, 0.5, 1.0), 0.5, places=5)         # bounds .2 .. .8 at light scale .5


class FakeTag:
    def __init__(self, cls, path, index, node):
        self.cls, self.path, self.index, self.node = cls, path, index, node


class FakeDep:
    def __init__(self, tag):
        self.tag, self.path, self.cls = tag, tag.path if tag else None, tag.cls if tag else None

    def __bool__(self):
        return self.tag is not None


class FakeNode(dict):
    def get(self, k, default=None):
        return super().get(k, default)


class ExporterTest(unittest.TestCase):
    def fake_map(self, marker="light", flags=1, lens=None, markers=("light", "lens flare")):
        ligh = FakeTag("ligh", "levels\\a10\\devices\\alert_light\\alert_light", 1739, FakeNode({
            "flags": flags, "radius": 2.0, "radius modifer": (1.0, 1.0), "cos falloff angle": -1.0, "cos cutoff angle": -1.0,
            "interpolation flags": 0, "color lower bound": (0, 0, 0, 0), "color upper bound": (0, 1.0, 0.17, 0.19), "primary cube map": FakeDep(None),
            "yaw function": "one", "pitch function": "one", "roll function": "one", "yaw period": 1.0, "pitch period": 1.0, "roll period": 1.0,
            "lens flare": FakeDep(lens)}))
        mode = FakeTag("mode", "levels\\a10\\devices\\alert_light\\alert_light", 1731, FakeNode({"markers": [{"name": n} for n in markers],
                                                                                                 "regions": []}))
        func = {"flags": 0, "period": 1.0, "scale period by": "none", "function": "one", "scale function by": "a in", "wobble function": "one",
                "wobble period": 0.0, "wobble magnitude": 0.0, "square wave threshold": 0.0, "step count": 0, "map to": "linear", "sawtooth count": 0,
                "add": "none", "scale result by": "none", "bounds mode": "clip", "bounds": (0.0, 1.0), "turn off with": -1, "scale by": 0.0,
                "inverse bounds": 1.0, "inverse sawtooth": 0.0, "inverse step": 0.0, "inverse period": 1.0, "usage": "dynamic light"}
        mach = FakeTag("mach", "levels\\a10\\devices\\alert_light\\alert_light", 1730, FakeNode({
            "model": FakeDep(mode), "attachments": [{"type": FakeDep(ligh), "marker": marker, "primary scale": "a out", "change color": "none"}],
            "functions": [FakeNode(func)], "change colors": [], "a in": "none", "b in": "none", "c in": "none", "d in": "none",
            "device a in": "power", "device b in": "power", "device c in": "power", "device d in": "none"}))
        shader_lit = FakeTag("sotr", "lit", 900, FakeNode({"shader flags": 4}))
        shader_unlit = FakeTag("schi", "unlit", 901, FakeNode({"shader flags": 0}))
        palettes = {p: [] for _, (_, _, p) in edl.cp.PLACEMENT_KINDS.items()}
        palettes["machine palette"] = [{"name": FakeDep(mach)}]

        class M:
            tags = [shader_lit, shader_unlit, mach]

            def find(self, cls):
                return [FakeTag("scnr", "s", 0, FakeNode(palettes))]
        return M()

    def records(self):
        return [{"id": "machine:0", "kind": "machine", "kind_id": 5, "palette_index": 0, "model_tag": 1731, "pos": [1.0, 2.0, 3.0],
                 "bsps": ["a10a"], "pl_offset": [0.5, 0, 0]}]

    def test_export_alert_light_row(self):
        res = edl.export(self.fake_map(), self.records(), ["a10a", "a10b"])
        blob, report = res["a10a"]
        self.assertEqual(report["objects"], 1)
        self.assertEqual(len(report["lights"]), 1)
        self.assertEqual(report["lit_shaders"], 1)
        hdr = edl.HEADER.unpack_from(blob)
        self.assertEqual(hdr[:9], (b"DCDL", 1, 1, 1, 1, 0, 1, 0, 0))
        o = edl.OBJECT.unpack_from(blob, 32)
        self.assertEqual(o[0], 1731)
        self.assertEqual(o[1:4], (1.5, 2.0, 3.0))   # the .pl position: the editor offset added
        self.assertEqual(o[7:11], (1, 1, 1, 0))     # device a/b/c in = power
        L = edl.LIGHT.unpack_from(blob, 32 + 48 + 64)
        self.assertEqual(L[:4], (0, 0, -1, 1))
        self.assertEqual(L[-1].rstrip(b"\0"), b"light")
        self.assertEqual(res["a10b"][1]["objects"], 0)
        self.assertEqual(struct.unpack_from("<I", blob, len(blob) - 4)[0], 900)

    def test_missing_marker_lights_at_node_0(self):
        """objects.c object_get_marker_by_name :1952-1990: no such marker -> node 0's matrix (light_reconnect_to_map uses it)."""
        blob, report = edl.export(self.fake_map(marker="no such marker"), self.records(), ["a10a"])["a10a"]
        self.assertEqual(len(report["marker_missing"]), 1)
        self.assertEqual(edl.LIGHT.unpack_from(blob, 32 + 48 + 64)[-1].rstrip(b"\0"), b"")

    def test_non_dynamic_light_is_skipped(self):
        blob, report = edl.export(self.fake_map(flags=0), self.records(), ["a10a"])["a10a"]
        self.assertEqual(report["objects"], 0)
        self.assertEqual(len(report["skipped"]), 1)

    def lens_tag(self):
        refl = {"flags": 0, "bitmap index": 0, "rotation offset": 0.0, "radius": (0.2, 0.2), "brightness": (0.7, 0.7), "brightness scaled by": "rotation and strafing",
                "tint color": (0.0, 0.0, 0.0, 0.0)}
        return FakeTag("lens", "levels\\a10\\devices\\alert_light\\alert_light2", 1700, FakeNode({
            "cos falloff angle": 0.866, "cos cutoff angle": 0.0, "near fade distance": 5.0, "far fade distance": 10.0, "rotation function": "rotation a",
            "rotation function scale": 12.5, "reflections": [refl]}))

    def test_dynamic_beam_flare_exports_a_second_row_and_the_beam_byte(self):
        """#171 a30 beam emitter: a DYNAMIC ligh at 'beam flare' keeps its lighting row and gets a non-dynamic flare row with the beam byte set (58)."""
        blob, report = edl.export(self.fake_map(marker="beam flare", flags=1, lens=self.lens_tag(), markers=("beam flare", "lens flare")),
                                  self.records(), ["a10a"])["a10a"]
        self.assertEqual((len(report["lights"]), len(report["flares"]), report["marker_missing"]), (1, 1, []))
        hdr = edl.HEADER.unpack_from(blob)
        self.assertEqual((hdr[3], hdr[9]), (2, 1))   # two light rows (the dynamic one, then the flare's), one flare
        dyn_row = edl.LIGHT.unpack_from(blob, 32 + 48 + 64)
        flare_row = edl.LIGHT.unpack_from(blob, 32 + 48 + 64 + 128)
        self.assertEqual((dyn_row[3] & 1, flare_row[3] & 1), (1, 0))   # only the first row lights
        F = edl.FLARE.unpack_from(blob, len(blob) - 64)
        self.assertEqual(F[0], 1)                        # the flare's light is the second row
        self.assertEqual(blob[len(blob) - 64 + 58], 1)   # the beam byte

    def test_dynamic_light_at_another_marker_gets_no_flare_row(self):
        """#171 narrowness: only the 'beam flare' marker opts in; a dynamic light with a lens flare elsewhere exports as before (no flare row)."""
        blob, report = edl.export(self.fake_map(marker="light", flags=1, lens=self.lens_tag()), self.records(), ["a10a"])["a10a"]
        self.assertEqual((len(report["lights"]), len(report["flares"])), (1, 0))
        self.assertEqual(edl.HEADER.unpack_from(blob)[9], 0)

    def test_non_dynamic_light_with_a_lens_flare_exports_a_flare(self):
        """alert_light flare (ligh 1737, flags 0): the object gets a flare-only row, never a lighting candidate, plus the corona record."""
        blob, report = edl.export(self.fake_map(flags=0, lens=self.lens_tag()), self.records(), ["a10a"])["a10a"]
        self.assertEqual((report["objects"], len(report["lights"]), len(report["flares"]), len(report["skipped"])), (1, 0, 1, 0))
        hdr = edl.HEADER.unpack_from(blob)
        self.assertEqual((hdr[2], hdr[3], hdr[9]), (1, 1, 1))   # one object, one light row, one flare
        L = edl.LIGHT.unpack_from(blob, 32 + 48 + 64)
        self.assertEqual(L[3] & 1, 0)    # no dynamic bit
        self.assertEqual(L[5:8], (1.0, 1.0, 1.0))   # radius and modifiers: a bare 1 for dynlight_colour
        F = edl.FLARE.unpack_from(blob, len(blob) - 64)
        self.assertEqual(F[:4], (0, 2, 1, 0))       # light row 0, scale fn rotation and strafing, rotation a
        np.testing.assert_allclose(F[4:14], (5.0, 10.0, 0.2, 0.2, 0.7, 0.7, 12.5, 0.0, 0.866, 0.0), rtol=1e-6)   # float32
        self.assertEqual(F[14:17], (0.0, 0.0, 0.0))
        self.assertEqual(F[17], 0)   # the beam byte (#171): 0 for every flare but the a30 beam emitter

    def test_dynamic_light_without_a_lens_flare_has_none(self):
        blob, report = edl.export(self.fake_map(), self.records(), ["a10a"])["a10a"]
        self.assertEqual((len(report["flares"]), edl.HEADER.unpack_from(blob)[9]), (0, 0))

    def test_object_in_constants(self):
        self.assertEqual(edl.object_in_constant("body vitality", "x"), 1.0)
        self.assertEqual(edl.object_in_constant("region 3", "x"), 1.0)
        r = edl.object_in_constant("random constant", "scenery:4")
        self.assertTrue(0.0 <= r < 1.0)
        self.assertEqual(r, edl.object_in_constant("random constant", "scenery:4"))


def xiso_available():
    try:
        import halotags as ht
        image = ht.config().get("HALO_XISO")
        return bool(image) and Path(image).exists()
    except Exception:
        return False


@unittest.skipUnless(xiso_available(), "the user's xiso (config/config.local HALO_XISO) is not available")
class RealTagTest(unittest.TestCase):
    """The tag values the phase depends on (read from the user's own xiso, cached)."""

    @classmethod
    def setUpClass(cls):
        import halotags as ht
        cls.m = ht.load_map("a10")

    def test_alert_light_ligh(self):
        L = self.m.tags[1739].node
        self.assertEqual(self.m.tags[1739].path, "levels\\a10\\devices\\alert_light\\alert_light")
        self.assertEqual(int(L["flags"]) & 1, 1)
        self.assertEqual(L["radius"], 2.0)
        self.assertEqual(L["yaw function"], "one")   # the gel does not turn: OpenCE's wall light is static (periodic_function_evaluate one = 1)
        self.assertTrue(L["primary cube map"])

    def test_alert_flare_is_not_dynamic(self):
        self.assertEqual(int(self.m.tags[1737].node["flags"]) & 1, 0)

    def test_self_illum_rows_and_mask(self):
        import convert_bitmaps as cbm
        rows = {r["path"]: r for r in edl.self_illum_rows(self.m)}
        mon = rows["levels\\a10\\shaders\\monitors"]
        self.assertEqual((mon["on"], mon["function"]), ((1.0, 1.0, 1.0), 0))
        tag = self.m.tags[mon["bitmap"]]
        self.assertTrue(tag.path.endswith("monitors glow"))
        e = cbm.self_illum_entry(self.m, tag)
        self.assertEqual(e[2], 128)                 # square at the default size
        self.assertEqual(e[4], cbm.FMT_565)

    def test_command_display_light(self):
        L = self.m.tags[1722].node
        self.assertEqual((int(L["flags"]) & 1, L["radius"]), (1, 1.0))


if __name__ == "__main__":
    unittest.main()
