"""Shader texture animation (CE fidelity plan Phase C): src/texanim.h against the OpenCE formula (shaders.c:563-697) through tests/texanim_test.c,
and the converter side (tools/assets/texanim.py): records, DCMD v3 extend, DCBS v7 pack, the readers that must keep reading them."""
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import texanim as ta  # noqa: E402
import convert_bsp as cb  # noqa: E402
import refresh_materials as rmat  # noqa: E402


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def build(tmp):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        return None
    exe = Path(tmp) / "texanim_test.exe"
    subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                    str(ROOT / "tests/texanim_test.c"), str(ROOT / "src/objfunc.c"), "-lm", "-o", str(exe)], check=True)
    return exe


def record(**kw):
    r = dict(index=0, flags=ta.UV, fade_src=0, func=[0, 0, 0], src=[0, 0, 0], period=[1.0, 1.0, 1.0], phase=[0.0, 0.0, 0.0],
             scale=[0.0, 0.0, 0.0], center=(0.0, 0.0), map_scale=(1.0, 1.0), map_offset=(0.0, 0.0), map_rotation=0.0)
    r.update(kw)
    return r


def oracle(r, values, t, periodic):
    """OpenCE shader_texture_animation_evaluate (shaders.c:563-697), periodic = objfunc_periodic from the driver."""
    x = []
    for a in range(3):
        period = r["period"][a] or 1.0
        inp = 1.0 if values is None or r["src"][a] == 0 else values[r["src"][a] - 1]
        x.append(periodic(r["func"][a], (r["phase"][a] + t) / period) * r["scale"][a] * inp)
    ui = (r["map_offset"][0] - r["center"][0]) + x[0]
    vi = (r["map_offset"][1] - r["center"][1]) + x[1]
    ang = x[2] + r["map_rotation"]
    c, s = (math.cos(math.radians(ang)), math.sin(math.radians(ang))) if ang else (1.0, 0.0)
    su, sv = r["map_scale"]
    gain = values[r["fade_src"] - 1] if values is not None and r["fade_src"] else 1.0
    return [c * su, -(s * sv), c * ui - s * vi + r["center"][0], s * su, c * sv, c * vi + s * ui + r["center"][1], gain]


@unittest.skipUnless(XISO, xiso_config.REASON)
class DriverTests(unittest.TestCase):
    def test_eval_matches_opence(self):
        recs = [
            record(func=[6, 0, 0], period=[-5.0, 1, 1], scale=[1.0, 0, 0], map_rotation=270.0),                       # poa engine exhaust map 0
            record(func=[0, 6, 0], period=[1, 0.5, 1], scale=[0, -1.0, 0], fade_src=1, flags=ta.UV | ta.GAIN),     # pelican hover thrusters
            record(func=[0, 0, 6], period=[1, 1, 1.8], scale=[0, 0, 360.0], center=(0.5, 0.5)),                   # lifepod heat flame rotation
            record(func=[9, 0, 0], src=[0, 1, 0], period=[3.0, 1, 1], scale=[0.006, -0.06, 0]),                   # marine eyes (jitter, a out)
            record(func=[6, 6, 4], phase=[1.0, 2.0, 0.5], period=[8.0, 20.0, 3.0], scale=[1, 1, 30.0], center=(0.5, 0.5),
                   map_scale=(0.2, 0.3), map_offset=(0.3, 0.1), map_rotation=90.0, src=[1, 2, 0]),                 # a50 holo, everything at once
        ]
        with tempfile.TemporaryDirectory() as tmp:
            exe = build(tmp)
            if not exe:
                self.skipTest("host gcc unavailable")
            path = Path(tmp) / "recs.bin"
            path.write_bytes(b"".join(ta.pack_record(r) for r in recs))
            times = [0.0, 0.5, 1.0 / 30.0, 7.25, 123.4]
            vals = [0.25, 0.8, 0.0, 1.0]
            lines, keys = [], []
            for i in range(len(recs)):
                for t in times:
                    lines.append(f"E {i} {t} none"); keys.append((i, t, None))
                    lines.append(f"E {i} {t} {' '.join(map(str, vals))}"); keys.append((i, t, vals))
            probes = sorted({(w, (r["phase"][a] + t) / (r["period"][a] or 1.0)) for r in recs for t in times for a, w in enumerate(r["func"])})
            lines += [f"P {w} {x!r}" for w, x in probes]
            run = subprocess.run([str(exe), str(path)], input="\n".join(lines) + "\n", capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        out = run.stdout.strip().splitlines()
        self.assertEqual(out[-1], "ok")
        periodic_vals = {p: float(v) for p, v in zip(probes, out[len(keys):len(keys) + len(probes)])}
        for (i, t, v), got in zip(keys, out):
            want = oracle(recs[i], v, t, lambda w, x: periodic_vals[(w, x)])
            got = [float(g) for g in got.split()]
            for g, w in zip(got, want):
                self.assertAlmostEqual(g, w, delta=2e-3, msg=f"record {i} t {t} values {v}: {got} vs {want}")

    def test_object_values(self):
        import object_functions as of
        fn = dict(flags=0, inverse_period=0.5, scale_period_by=0, wave=of.WAVES.index("slide"), scale_function_by=0, wobble_wave=0,
                  wobble_period=0.0, wobble_magnitude=0.0, square_threshold=0.0, step_count=0, map_to=0, inverse_step=0.0, inverse_sawtooth=0.0,
                  add=0, scale_result=0, bounds_mode=0, turn_off=-1, lower=0.0, upper=1.0, inverse_bounds=1.0, scale_by=0.0)
        one = dict(fn, wave=0, scale_function_by=2)   # one x b in
        section = ta.MODEL_HEADER.pack(2, 0, 0, 0, ta.IN_MOUTH, 0, 0, 0.0, 0.0, 0.0, 0.0) + of.pack(fn) + of.pack(one)
        with tempfile.TemporaryDirectory() as tmp:
            exe = build(tmp)
            if not exe:
                self.skipTest("host gcc unavailable")
            recs = Path(tmp) / "r.bin"
            recs.write_bytes(ta.pack_record(record()))
            model = Path(tmp) / "m.bin"
            model.write_bytes(section)
            run = subprocess.run([str(exe), str(recs), str(model)], input="O 0 30 0.6\nO 0 30 0.6 0.1 0.2 0.3 0.4\n", capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        rest, veh = [list(map(float, ln.split())) for ln in run.stdout.strip().splitlines()[:2]]
        self.assertAlmostEqual(rest[0], 0.35, delta=0.01)   # slide of 1 s x 0.5 / s x 0.7 cycles
        self.assertAlmostEqual(rest[1], 0.6, delta=1e-5)    # one x b in = the mouth
        for g, w in zip(veh, [0.1, 0.2, 0.3, 0.4]):
            self.assertAlmostEqual(g, w, places=6)


def fake_shader(cls, path, node):
    tag = SimpleNamespace(node=node, index=7)
    return SimpleNamespace(cls=cls, path=path, tag=tag)


def fmap(bitmap, **kw):
    d = {"map": SimpleNamespace(tag=SimpleNamespace(index=bitmap)), "map u scale": 1.0, "map v scale": 1.0, "map u offset": 0.0,
         "map v offset": 0.0, "map rotation": 0.0, "rotation animation center": (0.0, 0.0)}
    for a in ("u animation", "v animation", "rotation animation"):
        d.update({f"{a} source": "none", f"{a} function": "one", f"{a} period": 1.0, f"{a} phase": 0.0, f"{a} scale": 1.0})
    d.update(kw)
    return d


def chicago(maps, fade="none", flags=0, path="vehicles\\x\\shaders\\y"):
    return fake_shader("schi", path, {"maps": maps, "first map type": "2d map", "shader transparent chicago flags": flags,
                                       "framebuffer fade source": fade, "framebuffer blend function": "add"})


def holo_sotr(blend="add"):
    """A synthetic copy of tag 1948's shape (a30 bridge control holo control): sotr, 3 maps, 2 stages. Bitmaps 101 band, 102 face, 103 readout;
    the sotr map has no colour function (only the fields the converter reads)."""
    node = {"maps": [fmap(101, **{"u animation function": "slide", "u animation period": 2.0}), fmap(102),
                     fmap(103, **{"v animation function": "slide", "v animation period": 4.0})],
            "stages": [{}, {}], "first map type": "2d map", "shader transparent generic flags": 4, "framebuffer fade source": "none",
            "framebuffer blend function": blend}
    return fake_shader("sotr", "levels\\b30\\devices\\interior tech objects\\holo control\\holo control", node)


@unittest.skipUnless(XISO, xiso_config.REASON)
class ConverterTests(unittest.TestCase):
    def test_pelican_takes_the_sliding_copy_of_its_drawn_bitmap(self):
        sh = chicago([fmap(64), fmap(64, **{"v animation function": "slide", "v animation period": 0.5, "v animation scale": -1.0,
                                             "map u offset": 0.5})], fade="a out")
        r, note = ta.shader_record(sh, 3, model=True)
        self.assertIn("map 1", note)
        self.assertEqual((r["index"], r["flags"], r["fade_src"]), (3, ta.UV | ta.GAIN, 1))
        self.assertEqual(r["func"][1], ta.WAVES.index("slide"))
        self.assertEqual(r["map_offset"], (0.5, 0.0))
        self.assertEqual(len(ta.pack_record(r)), 80)

    def test_other_bitmap_slide_is_not_drawn(self):
        sh = chicago([fmap(10), fmap(11, **{"u animation function": "slide"})])
        self.assertIsNone(ta.shader_record(sh, 0, model=True)[0])

    def test_screen_space_first_map_skipped(self):
        sh = chicago([fmap(10, **{"u animation function": "slide"})], flags=8)
        self.assertIsNone(ta.shader_record(sh, 0)[0])

    def test_fade_only_is_a_gain_record_on_models_only(self):
        sh = chicago([fmap(10)], fade="d out")
        r, _ = ta.shader_record(sh, 0, model=True)
        self.assertEqual((r["flags"], r["fade_src"]), (ta.GAIN, 4))
        self.assertIsNone(ta.shader_record(sh, 0, model=False)[0])   # a BSP has no render animation

    def test_soso_and_senv(self):
        soso = fake_shader("soso", "scenery\\halo\\shaders\\ring", fmap(1, **{"u animation function": "slide", "u animation period": 240.0,
                                                                             "map u scale": 2.0}))
        r, _ = ta.shader_record(soso, 1)
        self.assertEqual((r["func"][0], r["period"][0], r["map_scale"]), (ta.WAVES.index("slide"), 240.0, (2.0, 1.0)))
        senv = fake_shader("senv", "levels\\x\\shaders\\y", {"u animation function": "cosine", "u animation period": 4.0, "u animation scale": 0.5,
                                                             "v animation function": "one", "v animation period": 1.0, "v animation scale": 1.0})
        r, _ = ta.shader_record(senv, 2)
        self.assertEqual((r["func"][0], r["phase"], r["src"]), (ta.WAVES.index("cosine"), [0.0, 0.0, 0.0], [0, 0, 0]))
        static = fake_shader("senv", "levels\\x\\shaders\\z", {"u animation function": "one", "u animation period": 1.0, "u animation scale": 1.0,
                                                               "v animation function": "one", "v animation period": 1.0, "v animation scale": 1.0})
        self.assertIsNone(ta.shader_record(static, 0)[0])

    def test_rest_incoming(self):
        node = {"a in": "body vitality", "b in": "none", "c in": "random constant", "d in": "none",
                "unit a in": "none", "unit b in": "mouth aperture", "unit c in": "none", "unit d in": "can blink",
                "vehicle a in": "hover", "vehicle b in": "none", "vehicle c in": "none", "vehicle d in": "none"}
        kinds, values, _ = ta.rest_incoming(SimpleNamespace(node=node))
        self.assertEqual(kinds, [ta.IN_VEHICLE, ta.IN_MOUTH, ta.IN_REST, ta.IN_REST])
        self.assertEqual(values, [0.0, 0.0, 0.5, 1.0])
        dev = {"a in": "none", "b in": "none", "c in": "none", "d in": "none", "device a in": "power", "device b in": "position",
               "device c in": "none", "device d in": "none"}
        kinds, values, modes = ta.rest_incoming(SimpleNamespace(node=dev))
        self.assertEqual(values, [1.0, 0.0, 0.0, 0.0])
        self.assertEqual(kinds, [ta.IN_REST, ta.IN_DEVICE, ta.IN_REST, ta.IN_REST])   # power keeps the rest value; position reads the live device
        self.assertEqual(modes, [0, ta.DEVICE_MODES.index("position"), 0, 0])


def dcmd_v2(with_env=True, with_tier=True):
    """A synthetic version 2 blob: 9 one-row sections, detail, env and tier tables, every offset 32 B aligned after the 96 B header."""
    secs = [bytes([i + 1]) * (8 + 4 * i) for i in range(13)]
    pos, offs = 96, []
    for s in secs:
        pos = (pos + 31) & ~31
        offs.append(pos)
        pos += len(s)
    hdr = b"DCMD" + struct.pack("<8H2I2f9I2I", 1, 0, 0, 0, 1, 0, 0, 2, 3, 6, 1.0, 1.0, *offs[:9], offs[9], 1)
    out = bytearray(hdr)
    for s, o in zip(secs, offs):
        out += bytes(o - len(out)) + s
    if with_env:
        out[80:88] = struct.pack("<II", offs[10], 1)
    if with_tier:
        out[88:96] = struct.pack("<II", offs[12], 1 | 3 << 16)
    return bytes(out), offs, secs


@unittest.skipUnless(XISO, xiso_config.REASON)
class LayerTests(unittest.TestCase):
    """The viewer's CE layers (texanim.py layer_rows / extend_layers; level.c load_model_texanim, draw_regions behind BRIDGE > CE PULSE)."""

    def test_bridge_like_shader_gives_its_three_pulse_layers(self):
        def pulse(v_scale, period):
            return fmap(1933, **{"color function": "add", "map v scale": v_scale, "v animation function": "slide", "v animation period": period})
        sh = chicago([dict(fmap(1932), **{"color function": "add"}), pulse(5.0, 10.0), pulse(3.0, 6.0), pulse(1.0, -16.0)], fade="a out")
        rows = ta.layer_rows([{"shader": sh}])
        self.assertEqual([t for t, _ in rows], [1933, 1933, 1933])
        self.assertEqual([r["period"][1] for _, r in rows], [10.0, 6.0, -16.0])
        self.assertEqual([r["map_scale"] for _, r in rows], [(1.0, 5.0), (1.0, 3.0), (1.0, 1.0)])
        self.assertTrue(all(r["flags"] == ta.UV | ta.GAIN and r["fade_src"] == 1 and r["index"] == 0 for _, r in rows))

    def test_no_layers_for_static_other_colour_function_or_the_drawn_bitmap(self):
        static = chicago([fmap(10), dict(fmap(11), **{"color function": "add"})])
        multiply = chicago([fmap(10), fmap(11, **{"color function": "multiply", "u animation function": "slide"})])
        same = chicago([fmap(10), fmap(10, **{"color function": "add", "u animation function": "slide"})])
        blend = chicago([fmap(10), fmap(11, **{"color function": "add", "u animation function": "slide"})])
        blend.tag.node["framebuffer blend function"] = "alpha blend"
        for sh in (static, multiply, same, blend):
            self.assertEqual(ta.layer_rows([{"shader": sh}]), [])

    def test_holo_sotr_readout_is_an_additive_layer(self):
        """Tag 1948 shape (a30 bridge control, holo control): sotr, blend add, 3 maps (band u slide, static face, readout v slide), 2 stages.
        Fix B: the still face (map 1) is the base map, band and readout are the two additive layers."""
        import convert_bsp as cb
        sh = holo_sotr()
        self.assertEqual(ta.drawn_map(sh), (1, False))
        self.assertEqual(cb.base_map(sh)[0], 102)   # parity with drawn_map
        r, note = ta.shader_record(sh, 3, model=True)
        self.assertIsNotNone(r)   # the face does not move (flags 0, no UV) but still gets a no-op record: it makes the model DCMD v3 so the band and readout layers can ride (2026-10-30)
        self.assertEqual((r["flags"], note), (0, "drawn map"))
        self.assertEqual(ta.shader_record(sh, 3, model=False), (None, "drawn map static"))   # a BSP material: no record
        rows = ta.layer_rows([{"shader": sh}])
        self.assertEqual([t for t, _ in rows], [101, 103])
        index, lr = rows[1][1]["index"], rows[1][1]
        self.assertEqual((index, lr["flags"], lr["fade_src"]), (0, ta.UV, 0))
        self.assertEqual((lr["func"][1], lr["period"][1]), (ta.WAVES.index("slide"), 4.0))
        self.assertEqual(lr["map_scale"], (1.0, 1.0))
        self.assertEqual(len(ta.pack_record(lr)), 80)
        # the gate: alpha blend gives no layer; a chicago with the same maps but no colour function gives none either (sotr only)
        alpha = holo_sotr(blend="alpha blend")
        self.assertEqual(ta.layer_rows([{"shader": alpha}]), [])
        self.assertEqual(ta.drawn_map(alpha), (0, False))   # fix B is additive only
        no_colour = chicago([fmap(101, **{"u animation function": "slide"}), fmap(102), fmap(103, **{"v animation function": "slide"})])
        self.assertEqual(ta.layer_rows([{"shader": no_colour}]), [])

    def test_holo_component_max_face_is_base(self):
        """b30 room display / ring (tags 2167, 2170, 2248, 2251, 2252): sotr, component max, band u slide + still picture. The picture is the
        base (drawn additive, convert_bsp.base_map), the band is the one layer."""
        import convert_bsp as cb
        sh = holo_sotr(blend="component max")
        sh.tag.node["maps"] = sh.tag.node["maps"][:2]
        self.assertEqual(ta.drawn_map(sh), (1, False))
        self.assertEqual(cb.base_map(sh), (102, 2))
        self.assertEqual([t for t, _ in ta.layer_rows([{"shader": sh}])], [101])

    def test_command_display_band_is_multiplied_in_not_added(self):
        """F78 (her a10b bridge shots: white cloudy screens, a scrolling extra pass on the round display): the a10 command display's shaders are ONE stage, map color 0 x map color 1
        (face x `static blue-v`, the band sliding with `b out`). OpenCE has no additive term for the band, so it is no layer; the same shape elsewhere and every other combiner keep today's rule."""
        def command_shader(path, stages, blend="add"):
            node = {"maps": [fmap(201), fmap(202, **{"u animation source": "b out", "u animation function": "slide", "u animation period": 3.0})],
                    "stages": stages, "first map type": "2d map", "shader transparent generic flags": 4, "framebuffer fade source": "none", "framebuffer blend function": blend}
            return fake_shader("sotr", path, node)
        product = [{"input a": "map color 0", "input b": "map color 1", "input c": "zero", "input d": "zero", "output ab function": "multiply"}]
        path = "levels\\a10\\devices\\command display\\shaders\\indicators"
        self.assertEqual(ta.layer_rows([{"shader": command_shader(path, product)}]), [])                       # the multiply only: no layer
        self.assertEqual(ta.layer_rows([{"shader": command_shader(path, product, "component max")}]), [])      # the round display's `poa peremeter grid`
        self.assertTrue(ta.multiplied_only(command_shader(path, product), 0, 1))
        elsewhere = command_shader("levels\\a30\\devices\\x\\shaders\\y", product)                              # same combiner, another family: not changed (beams: left until she sees them)
        self.assertEqual([t for t, _ in ta.layer_rows([{"shader": elsewhere}])], [202])
        for stages in ([product[0], product[0]],                                                                # two stages
                       [dict(product[0], **{"input c": "map color 0"})],                                        # a sum term
                       [dict(product[0], **{"output ab function": "dot product"})],
                       [dict(product[0], **{"input b": "map color 2"})],                                        # not this map
                       [{}], []):                                                                               # the tag states nothing: today's rule
            self.assertEqual([t for t, _ in ta.layer_rows([{"shader": command_shader(path, stages)}])], [202], stages)

    def test_the_loader_drops_the_old_command_display_layers(self):
        """Paks baked 2026-10-29 / 30 carry the seven rows: level.c drops that model's table at load (both name hooks) until a10's models are rebaked."""
        level = (Path(__file__).resolve().parents[1] / "src/level.c").read_text(encoding="utf-8")
        self.assertIn('"levels\\\\a10\\\\devices\\\\command display\\\\command display"', level)
        self.assertEqual(level.count("ta_layers_multiplied_drop("), 3)   # the definition and the two loaders' hooks (load_slot, the BSP model loop)
        self.assertIn("free(m->ta_layer); m->ta_layer = NULL; m->ta_layer_count = 0;", level)
        self.assertEqual(ta.MULTIPLIED_ONLY_PATHS, ("levels\\a10\\devices\\command display\\shaders\\",))

    def test_library_holo_band_is_a_multiplied_layer(self):
        """#107: the b40 / c40 Library holograms (ring, solar system, control) multiply the scrolling band into the face; each band is a LAYER_MUL row (pad[1] 1, level.c
        ta_mul_layers screen x band); the control's readout stays out; the a30 / b30 holo control keeps its two added layers."""
        node = holo_sotr().tag.node
        node["maps"][0]["map"].path = ta.MULTIPLIED_BAND_MAP
        node["maps"][2]["map"].path = "levels\b30\devices\interior tech objects\holo control\bitmaps\holo readout"
        control = fake_shader("sotr", ta.MULTIPLIED_BAND_SHADERS[3], node)
        rows = ta.layer_rows([{"shader": control}])
        self.assertEqual([(t, r["mul"]) for t, r in rows], [(ta.NO_LAYER_TAG, ta.LAYER_MUL)])   # #145: the control keeps the row for its gain, no band bitmap
        self.assertTrue(ta.holo_display(control))   # a no-op record: the model is v3 for the layer
        self.assertEqual([r.get("mul") for _, r in ta.layer_rows([{"shader": holo_sotr()}])], [None, None])   # b30 holo control: unchanged
        blob, _, _ = dcmd_v2()
        v3 = ta.extend_dcmd(blob, ta.MODEL_HEADER.pack(0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0) + ta.pack_record(record()))
        out = ta.extend_layers(v3, rows + [(1933, record())])
        off = struct.unpack_from("<I", out, 104)[0]
        self.assertEqual(struct.unpack_from("<Iiii", out, off), (ta.NO_LAYER_TAG, 0, ta.LAYER_MUL, ta.pack_gain((0.8, 0.8, 0.8))))
        self.assertEqual(struct.unpack_from("<Iiii", out, off + ta.LAYER_SIZE), (1933, 0, 0, 0))   # an added layer: pad stays 0
        level = (Path(__file__).resolve().parents[1] / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("#define TA_LAYER_MUL(L) ((L)->pad[1] == 1)", level)
        self.assertIn("&& !TA_LAYER_MUL(L) ? texture_for(L->pad[0]) : NULL;", level)   # never the added-layer loop's
        self.assertIn("const pvr_poly_hdr_t mh = multiply_header(GPU_TEXTURE_HDR(lt, tr));", level)
        self.assertIn("TA_LAYER_MUL(&m->ta_layer[0])) ta_mul_layers(m, part, use_lighting, m->cull[shader], shader);", level)

    def test_library_holo_control_gain_only(self):
        """#145 (her b8 c40 x10 banding; Gouache FIX+): the control's row has no bitmap, so level.c draws no screen x band over the room (find_entry -1, ta_mul_layers
        skips it) but ta_mul_gain still tints the face 0.8; the rings and the planet keep their band rows."""
        self.assertEqual(ta.NO_LAYER_TAG, 0xFFFFFFFF)
        self.assertEqual(list(ta.MULTIPLIED_BAND_GAIN_ONLY), [ta.MULTIPLIED_BAND_SHADERS[3]])
        self.assertTrue(all(p not in ta.MULTIPLIED_BAND_GAIN_ONLY for p in ta.MULTIPLIED_BAND_SHADERS[:3]))
        level = (Path(__file__).resolve().parents[1] / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("m->ta_layer[i].pad[0] = find_entry(m->ta_layer[i].tag, 0);", level)
        self.assertIn("TA_LAYER_MUL(ml) && ml->rec.index == (uint16_t)shader && ml->pad[0] >= 0 ? texture_for(ml->pad[0]) : NULL;", level)
        self.assertIn("if (TA_LAYER_MUL(ml) && ml->rec.index == (uint16_t)shader && ml->pad[2]) {", level)   # the gain reads no texture

    def test_gallery_skips_the_gain_only_row(self):
        """#145: the viewer's pak build (build_gallery.bitmap_ids) takes no bitmap for a NO_LAYER_TAG row (the HOLO HALO CONTROL entry crashed in encode_maps)."""
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "assets"))
        import build_gallery as bg
        blob, _, _ = dcmd_v2()
        v3 = ta.extend_dcmd(blob, ta.MODEL_HEADER.pack(0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0) + ta.pack_record(record()))
        out = ta.extend_layers(v3, [(ta.NO_LAYER_TAG, dict(record(), mul=ta.LAYER_MUL, gain=ta.pack_gain((0.8, 0.8, 0.8)))), (1933, record())])
        ids = bg.bitmap_ids(out)
        self.assertNotIn(ta.NO_LAYER_TAG, ids)
        self.assertIn(1933, ids)
        self.assertEqual(bg.Ids(0x100)(ta.NO_LAYER_TAG), ta.NO_LAYER_TAG)   # renumber keeps it

    def test_library_holo_gain_rides_pad2(self):
        """#108: the ring / solar system rows carry the stage constant in pad[2] (a byte a channel x 200); the control none; level.c tints the base pass with it."""
        self.assertEqual(ta.pack_gain((0.5, 0.8, 0.85)), 100 | 160 << 8 | 170 << 16)
        self.assertEqual(ta.pack_gain(None), 0)
        node = holo_sotr().tag.node
        node["maps"][0]["map"].path = ta.MULTIPLIED_BAND_MAP
        node["maps"][2]["map"].path = "x"
        rows = ta.layer_rows([{"shader": fake_shader("sotr", ta.MULTIPLIED_BAND_SHADERS[2], node)}])
        self.assertEqual([r["gain"] for _, r in rows], [ta.pack_gain(ta.MULTIPLIED_BAND_GAIN[ta.MULTIPLIED_BAND_SHADERS[2]])])
        control = ta.layer_rows([{"shader": fake_shader("sotr", ta.MULTIPLIED_BAND_SHADERS[3], node)}])
        self.assertEqual([r["gain"] for _, r in control], [ta.pack_gain((0.8, 0.8, 0.8))])   # #145 Gouache FIX+: the face at the band's mean
        blob, _, _ = dcmd_v2()
        v3 = ta.extend_dcmd(blob, ta.MODEL_HEADER.pack(0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0) + ta.pack_record(record()))
        out = ta.extend_layers(v3, rows)
        off = struct.unpack_from("<I", out, 104)[0]
        self.assertEqual(struct.unpack_from("<Iiii", out, off), (101, 0, ta.LAYER_MUL, rows[0][1]["gain"]))
        level = (Path(__file__).resolve().parents[1] / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("TA_LAYER_MUL(&m->ta_layer[0])) draw_tint = ta_mul_gain(m, shader);", level)

    def test_library_holo_planet_glow_band_only(self):
        """#108: the holo planet's rim glow: b40 / c40's solar system model only, the disc's band (no centre fan), after its translucent parts."""
        level = (Path(__file__).resolve().parents[1] / "src/level.c").read_text(encoding="utf-8")
        name = '"levels\\\\b40\\\\devices\\\\holo halo solar system\\\\holo halo solar system"'
        self.assertIn("m->holo_planet = name && !strcmp(name, " + name + ");", level)
        self.assertIn("nm->holo_planet = tn && !strcmp(tn, " + name + ");", level)
        self.assertIn("if (translucent && m->holo_planet && !pose_skip && mode != IMPOSTOR_DRAW_FAR) holo_planet_glow_draw(m);", level)
        self.assertIn("for (unsigned t = GALLERY_HALO_RIM; t < nt; t++)   /* the band only", level)
        self.assertEqual(level.count("holo_planet_glow_draw(m);"), 1)

    def test_library_holo_control_adds_full(self):
        """#108: the control's additive parts are ONE x ONE (OpenCE 'add'), the circuit field in its map's colour, not its alpha's one trace; that model only."""
        level = (Path(__file__).resolve().parents[1] / "src/level.c").read_text(encoding="utf-8")
        name = '"levels\\\\b40\\\\devices\\\\holo halo control\\\\holo halo control"'
        self.assertIn("m->add_full = name && !strcmp(name, " + name + ");", level)
        self.assertIn("nm->add_full = tn && !strcmp(tn, " + name + ");", level)
        self.assertIn("(m->cortana || m->add_full || (kind == 2 && shader < 32 && (m->add_glow >> shader & 1u)) ? GPU_TEXTURE_HDR(t, add_full) : GPU_TEXTURE_HDR(t, add))", level)
        self.assertEqual(level.count("m->add_full = n") + level.count("nm->add_full = t"), 2)

    def test_extend_layers(self):
        blob, _, _ = dcmd_v2()
        self.assertEqual(ta.extend_layers(blob, []), blob)   # no rows: byte identical
        with self.assertRaises(ValueError):
            ta.extend_layers(blob, [(1, record())])   # needs the v3 texanim section first
        v3 = ta.extend_dcmd(blob, ta.MODEL_HEADER.pack(0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0) + ta.pack_record(record()))
        out = ta.extend_layers(v3, [(1933, record(index=2)), (1933, record(index=2))])
        off, count = struct.unpack_from("<II", out, 104)
        self.assertEqual((off % 32, count, len(out) - off), (0, 2, 2 * ta.LAYER_SIZE))
        self.assertEqual(struct.unpack_from("<I", out, off)[0], 1933)
        self.assertEqual(out[:104], v3[:104])

    def test_device_driven_models_carry_layers_and_the_game_draws_them(self):
        conv = (Path(__file__).resolve().parents[1] / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn("if ta.IN_DEVICE in ta.MODEL_HEADER.unpack_from(texanim_sec, 0)[3:7] or any(ta.holo_display(s[\"shader\"]) for s in shaders):", conv)   # every build: device-driven models and the holo displays
        self.assertNotIn("if GALLERY:   # the viewer's CE layers", conv)
        level = (Path(__file__).resolve().parents[1] / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("if (ta_layers_on && m->ta_layer && translucent && (texanim_device_driven(&m->ta_hdr) || draw_holo_screen || TA_LAYER_ALWAYS(&m->ta_layer[0])))", level)
        self.assertIn("static int ta_layers_on = 1;", level)   # the game draws them
        self.assertEqual(level.count("ta_layers_on = gallery_halo[GH_B_CE] > 0.5f;"), 1)   # the viewer's toggle around its own draw
        self.assertIn("ta_layers_on = 1;   /* CE PULSE back to the game's rule */", level)
        self.assertIn("m->ta_layer[i].pad[0] = find_entry(m->ta_layer[i].tag, 0);", level)
        self.assertIn("const float turns = gallery_on ? gallery_pulse_turns : texanim_t * h[GH_B_SPEED];", level)   # her PULSE in the game


@unittest.skipUnless(XISO, xiso_config.REASON)
class FormatTests(unittest.TestCase):
    def test_extend_dcmd(self):
        blob, offs, secs = dcmd_v2()
        self.assertEqual(ta.extend_dcmd(blob, b""), blob)   # nothing animates: byte identical
        section = ta.MODEL_HEADER.pack(0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0) + ta.pack_record(record(index=0))
        v3 = ta.extend_dcmd(blob, section)
        self.assertEqual(struct.unpack_from("<H", v3, 18)[0], 3)
        new = list(struct.unpack_from("<9I", v3, 36)) + [struct.unpack_from("<I", v3, 72)[0]]
        self.assertEqual(new, [o + 32 for o in offs[:10]])
        self.assertEqual(struct.unpack_from("<I", v3, 80)[0], offs[10] + 32)
        self.assertEqual(struct.unpack_from("<I", v3, 88)[0], offs[12] + 32)
        self.assertEqual(struct.unpack_from("<I", v3, 92)[0], 1 | 3 << 16)   # the tier count word is not an offset
        for s, o in zip(secs, offs):
            self.assertEqual(v3[o + 32:o + 32 + len(s)], s)
        off, count = struct.unpack_from("<II", v3, 96)
        self.assertEqual((off % 32, count, v3[off:]), (0, 1, section))
        self.assertEqual(v3[104:128], bytes(24))
        bare, _, _ = dcmd_v2(False, False)
        v3b = ta.extend_dcmd(bare, section)
        self.assertEqual(struct.unpack_from("<4I", v3b, 80), (0, 0, 0, 0))   # absent tables stay 0
        with self.assertRaises(ValueError):
            ta.extend_dcmd(v3, section)

    def test_dcmd_v3_readers(self):
        import refresh_materials as rm
        blob, _, _ = dcmd_v2()
        v3 = ta.extend_dcmd(blob, ta.MODEL_HEADER.pack(0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0) + ta.pack_record(record()))
        pak = b"DCMP" + struct.pack("<I", 1) + struct.pack("<III", 5, 32, len(v3))
        pak += bytes(32 - len(pak)) + v3
        try:
            rm.refresh_models(pak, {})
        except (KeyError, ValueError) as e:   # a synthetic shader table: only the version gate matters here
            self.assertNotIn("version", str(e))

    def test_pack_dcbs_v6_unchanged_v7_grown(self):
        blobs = {k: bytes([i + 1]) * (16 + i) for i, k in enumerate(cb.DCBS_ORDER)}
        blobs["materials"] = struct.pack("<IhHIHH", 0xFFFFFFFF, -1, 0, 0xFFFFFFFF, 0, 0)   # no shader: the refresh leaves it
        counts = [1, 1, 1, 1, 1, 1, 1]
        args = (blobs, counts, (0, 0, 0), (1, 1, 1), 0xFFFFFFFF, (0, 0, 0, 0))
        v6 = cb.pack_dcbs(*args)
        self.assertEqual(bytes(cb.pack_dcbs(*args, b"")), bytes(v6))
        self.assertEqual(struct.unpack_from("<I", v6, 4)[0], 6)
        table = ta.pack_record(record(index=0))
        v7 = cb.pack_dcbs(*args, table)
        self.assertEqual(struct.unpack_from("<I", v7, 4)[0], 7)
        self.assertEqual(bytes(v7[8:64]), bytes(v6[8:64]))           # counts, bounds, lightmap: @0..@123 keep their meaning
        self.assertEqual(bytes(v7[92:108]), bytes(v6[92:108]))
        o6, o7 = struct.unpack_from("<7I", v6, 64), struct.unpack_from("<7I", v7, 64)
        self.assertEqual([b - a for a, b in zip(o6, o7)], [32] * 7)
        off, count = struct.unpack_from("<II", v7, 128)
        self.assertEqual((off % 32, count, bytes(v7[off:])), (0, 1, table))
        for k, o in zip(cb.DCBS_ORDER[:7], o7):
            self.assertEqual(bytes(v7[o:o + len(blobs[k])]), blobs[k])
        self.assertEqual(struct.unpack_from("<II", v7, 108)[1], 1)
        out, changed = rmat.refresh_bsp(bytes(v7), {})   # the material refresh reads v7 (no shader in the lookup: nothing to change)
        self.assertEqual((out, changed), (bytes(v7), 0))

    def test_mapeditor_reads_v7(self):
        try:
            from mapeditor import formats
        except Exception as e:  # noqa: BLE001  (the editor needs PySide6 / numpy)
            self.skipTest(f"map editor formats unavailable: {e!r}")
        blobs = {k: b"" for k in cb.DCBS_ORDER}
        blobs["materials"] = struct.pack("<IhHIHH", 0xFFFFFFFF, -1, 0, 0xFFFFFFFF, 0, 0)
        blobs["detail_layers"] = cb.DETAIL_LAYER.pack(*cb.DETAIL_NONE) * 2
        blobs["world_env"] = cb.WORLD_ENV.pack(*cb.world_env(None, 0))
        v7 = bytes(cb.pack_dcbs(blobs, [1, 0, 0, 0, 0, 0, 0], (0, 0, 0), (1, 1, 1), 0xFFFFFFFF, (0, 0, 0, 0), ta.pack_record(record())))
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "x.dcb"
            p.write_bytes(v7)
            with open(p, "rb") as f:
                version, counts, *_ = formats.read_dcb_header(f)
        self.assertEqual((version, counts[0]), (7, 1))
        self.assertEqual(len(formats.read_dcb_world_env(v7, 7, 1)), 1)


@unittest.skipUnless(XISO, xiso_config.REASON)
class RealMapTests(unittest.TestCase):
    """drawn_map must name the map convert_bsp.base_map draws (the record animates the texture the Dreamcast shows)."""
    def test_drawn_map_matches_base_map(self):
        try:
            import halotags as ht
            m = ht.load_map("a10")
        except Exception as e:  # noqa: BLE001  (needs the user's xiso)
            self.skipTest(f"a10 map unavailable: {e!r}")
        from halotags import Dep
        checked = 0
        for cls in ("schi", "scex", "sotr"):
            for t in m.find(cls):
                sh = Dep(t.cls, t.path, t.id, t)
                drawn = ta.drawn_map(sh)
                bm, _ = cb.base_map(sh)
                if not drawn or cb.sky_composite(sh) or cb.surf_scroll(sh):
                    continue
                maps = ta._maps(sh)
                self.assertEqual(maps[drawn[0]]["map"].tag.index, bm, t.path)
                checked += 1
        self.assertGreater(checked, 50)


@unittest.skipUnless(XISO, xiso_config.REASON)
class BridgeDeckTests(unittest.TestCase):
    """The a30 torpedo bridge deck fades with the machine's position (BRIDGE.md): the section the converter writes for model 1924, evaluated at positions
    0 / 0.5 / 0.75 / 1 through tests/texanim_device_test.c with the live device input, gives gain 0 / 0 / 0.5 / 1."""
    def test_gain_follows_the_device_position(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        try:
            import halotags as ht
            m = ht.load_map("a30")
        except Exception as e:  # noqa: BLE001  (needs the user's xiso)
            self.skipTest(f"a30 map unavailable: {e!r}")
        tag = next((t for t in m.find("mode") if t.index == 1924), None)
        if tag is None:
            self.skipTest("a30 model 1924 not found")
        shaders = [s for s in tag.node["shaders"] if s["shader"]]
        section = ta.model_section(m, tag, shaders)
        self.assertTrue(section)
        with tempfile.TemporaryDirectory() as tmp:
            blob, exe = Path(tmp) / "bridge.bin", Path(tmp) / "device.exe"
            blob.write_bytes(section)
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/texanim_device_test.c"), str(ROOT / "src/objfunc.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe), str(blob)], capture_output=True, text=True, cwd=tmp)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertTrue(run.stdout.rstrip().endswith("ok"), run.stdout)

    def _gain_run(self, section):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            blob, exe = Path(tmp) / "bridge.bin", Path(tmp) / "device.exe"
            blob.write_bytes(section)
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/texanim_device_test.c"), str(ROOT / "src/objfunc.c"), "-lm", "-o", str(exe)], check=True)
            return subprocess.run([str(exe), str(blob)], capture_output=True, text=True, cwd=tmp)

    def test_synthetic_bridge_power_function_without_the_xiso(self):
        """A hand built `bridge power` (a in = position, scale by a in, clip and normalize [0.5, 1]) and a record fading by A out: gain 0 / 0 / 0.5 / 1."""
        import object_functions as of
        fn = dict(flags=0, inverse_period=0.0, scale_period_by=0, wave=of.WAVES.index("one"), scale_function_by=1, wobble_wave=0, wobble_period=0.0,
                  wobble_magnitude=0.0, square_threshold=0.0, step_count=0, map_to=0, inverse_step=0.0, inverse_sawtooth=0.0, add=0, scale_result=0,
                  bounds_mode=of.BOUNDS.index("clip and normalize"), turn_off=-1, lower=0.5, upper=1.0, inverse_bounds=2.0, scale_by=0.0)
        head = bytearray(ta.MODEL_HEADER.pack(1, 0, 1, ta.IN_DEVICE, 0, 0, 0, 0.0, 0.0, 0.0, 0.0))
        head[24:28] = bytes([ta.DEVICE_MODES.index("position"), 0, 0, 0])
        section = bytes(head) + of.pack(fn) + ta.pack_record(record(flags=ta.GAIN, fade_src=1))
        run = self._gain_run(section)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertTrue(run.stdout.rstrip().endswith("ok"), run.stdout)

    def test_model_section_writes_the_device_modes_and_leaves_other_objects_alone(self):
        shader = chicago([fmap(5, **{"v animation function": "slide"})], fade="a out")
        shaders = [{"shader": shader}]
        tag = SimpleNamespace(index=5, path="x")

        def section(node):
            obj = SimpleNamespace(cls="mach", path="x", node=dict(node, model=SimpleNamespace(tag=SimpleNamespace(index=5))))
            return ta.model_section(SimpleNamespace(tags=[obj]), tag, shaders)
        none = {"a in": "none", "b in": "none", "c in": "none", "d in": "none"}
        dev = section(dict(none, **{"device a in": "position", "device b in": "change in position", "device c in": "power"}))
        self.assertEqual(list(dev[4:8]), [ta.IN_DEVICE, ta.IN_DEVICE, ta.IN_REST, ta.IN_REST])
        self.assertEqual(list(dev[24:28]), [ta.DEVICE_MODES.index("position"), ta.DEVICE_MODES.index("change in position"), 0, 0])
        power = section(dict(none, **{"device a in": "power"}))   # power keeps the rest value 1: bytes 24..31 stay zero, as a blob made before IN_DEVICE
        old = ta.MODEL_HEADER.pack(0, 0, 1, ta.IN_REST, 0, 0, 0, 1.0, 0.0, 0.0, 0.0)
        self.assertEqual(power[:32], old)
        self.assertEqual(power[24:32], bytes(8))

    def test_the_runtime_feeds_the_device_input(self):
        source = (ROOT / "src/level.c").read_text(encoding="utf-8")
        start = source.index("static void texanim_object(")
        body = source[start:start + 2500]
        self.assertIn("TEXANIM_IN_DEVICE", body)
        self.assertIn("device_function_inputs(&devices.dev[pl->device]", body)
        self.assertIn("cinema_devices", body)   # a baked scene that runs the machines (cutscene_bridge)
        header = (ROOT / "src/texanim.h").read_text(encoding="utf-8")
        self.assertIn("TEXANIM_IN_DEVICE = 5", header)
        self.assertEqual(ta.IN_DEVICE, 5)


if __name__ == "__main__":
    unittest.main()
