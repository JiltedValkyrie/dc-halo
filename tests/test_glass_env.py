"""Glass (CE fidelity plan Phase D1, docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Glass"): tools/assets/env_reflect.py glass_env_source / glass_env_entry,
convert_bsp.py glass_env_row, src/env_reflect.h glass_colour / glass_sphere_uv, src/matcap.h matcap_glass_uv, src/env_levels.h glass_refl_mode,
level.c load_model_env glass records and the draw wiring.

OpenCE: rasterizer_xbox_transparent_geometry.c:2846-3296 (tint :2868-2944, reflection :2958-3156, diffuse :3158-3290; dynamic mirror skipped without a
mirror :2848-2853). The reflection combiners are read with port/linux/src/nv2a_psh.c: f = max(N . -forward, 0)^2, lerp(parallel, perpendicular, f)
rgb and alpha, out = rgb x alpha added (the cube^8 term is the port's departure). The last class reads the real tags (skipped without the game data)."""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bsp as cb  # noqa: E402
import env_reflect as er  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def cube_dep(index=69, fmt="dxt1", kind="cube map", side=64):
    return SimpleNamespace(tag=SimpleNamespace(index=index, node={"bitmap data": [{"type": kind, "format": fmt, "width": side, "height": side}]}))


def sgla(tint=(0.447, 0.471, 0.714), perp=(0.45, 0.43, 0.56), perp_b=0.2, para=(0.84, 0.83, 0.87), para_b=1.0, cube=None, rtype="flat cube map",
         tint_map=None, path="vehicles\\lifepod\\shaders\\lifepod_glass"):
    node = {"reflection type": rtype, "background tint color": tint, "background tint map": tint_map,
            "perpendicular tint color": perp, "perpendicular brightness": perp_b, "parallel tint color": para, "parallel brightness": para_b,
            "reflection map": cube_dep() if cube is None else cube}
    return SimpleNamespace(cls="sgla", path=path, tag=SimpleNamespace(node=node, cls="sgla", path=path, index=1925))


def sotr(b="constant color 1", color1=(0.25, 0.302, 0.302, 0.216), first="first map is reflection cube map", path="levels\\a10\\shaders\\cryo glass",
         cube=None, a="map color 0"):
    stage = {"input a": a, "input b": b, "input c": "map color 1", "input d": "constant alpha 1", "color1": color1}
    node = {"first map type": first, "maps": [{"map": cube_dep(1681, "x8r8g8b8") if cube is None else cube}, {"map": None}], "stages": [stage]}
    return SimpleNamespace(cls="sotr", path=path, tag=SimpleNamespace(node=node, cls="sotr", path=path, index=1679))


@unittest.skipUnless(XISO, xiso_config.REASON)
class SourceTests(unittest.TestCase):
    def test_sgla_lifepod(self):
        g = er.glass_env_source(sgla())
        self.assertEqual(g.cube.index, 69)
        self.assertEqual(g.perp, (0.45, 0.43, 0.56, 0.2))
        self.assertEqual(g.para, (0.84, 0.83, 0.87, 1.0))
        self.assertEqual(g.tint, (0.447, 0.471, 0.714))

    def test_sgla_gates(self):
        self.assertIsNone(er.glass_env_source(sgla(rtype="dynamic mirror")))   # :2848-2853: no mirror in the port, no glass record
        self.assertIsNone(er.glass_env_source(sgla(tint=(1.0, 1.0, 1.0))).tint)   # frame x white changes nothing: no tint pass (the Warthog windshield)
        self.assertIsNone(er.glass_env_source(sgla(tint=(0.0, 0.0, 0.0), perp_b=0.0, para_b=0.0)))   # neither pass (:2868-2871, :2958-2962)
        g = er.glass_env_source(sgla(perp_b=0.0, para_b=0.0))   # the tint alone
        self.assertEqual((g.cube, g.perp, g.para), (None, (0.0,) * 4, (0.0,) * 4))
        self.assertIsNone(er.glass_env_source(sgla(cube=cube_dep(kind="2d texture"))).cube)   # not a cube: the record stays, no sphere map
        self.assertEqual(er.glass_env_source(sgla(cube=cube_dep(fmt="r5g6b5"))).cube.index, 69)   # b30's forerunner cube is r5g6b5
        self.assertIsNone(er.glass_env_source(None))

    def test_sotr_cube_glass(self):
        g = er.glass_env_source(sotr())
        self.assertEqual(g.cube.index, 1681)
        self.assertEqual(g.perp, (0.302, 0.302, 0.216, 1.0))   # stage 0: cube x constant color 1, no view angle term
        self.assertEqual(g.para, g.perp)
        self.assertIsNone(g.tint)
        self.assertEqual(er.glass_env_source(sotr(b="constant alpha 1", color1=(0.5, 0, 0, 0))).perp, (0.5, 0.5, 0.5, 1.0))   # monitor glass
        self.assertIsNone(er.glass_env_source(sotr(first="2d map")))
        self.assertIsNone(er.glass_env_source(sotr(path="sky\\clear afternoon\\shaders\\water simple")))
        self.assertIsNone(er.glass_env_source(sotr(a="map color 1")))   # no stage 0 cube term to name

    def test_entry_and_row(self):
        g = er.glass_env_source(sgla())
        row = er.glass_env_entry(g)
        self.assertEqual(len(er.ENV_ENTRY.pack(*row)), 56)
        self.assertEqual(row[:3], (69, er.ENV_ELIGIBLE | er.ENV_FLAG_GLASS_TINT, er.ENV_MAPPING_SPHERE_NEG_Z))
        self.assertEqual(row[3:11], (0.45, 0.43, 0.56, 0.2, 0.84, 0.83, 0.87, 1.0))
        self.assertEqual(row[11:14], (0.0, 0.0, 1.0))
        self.assertEqual(row[14] & 255, 7)   # ENV_LEVEL_GLASS
        self.assertEqual(row[14] >> 8, 114 | 120 << 8 | 182 << 16)   # tint rgb888 (0.447, 0.471, 0.714)
        self.assertEqual(er.env_entry(g, g.cube, er.GLASS_ENV_SPEC), row)   # convert_models passes (GlassEnv, cube, spec) as every env source
        cryo = er.glass_env_entry(er.glass_env_source(sotr()))
        self.assertEqual((cryo[1], cryo[14]), (er.ENV_ELIGIBLE, 7))
        bsp = cb.glass_env_row(g)
        self.assertEqual(len(cb.WORLD_ENV.pack(*bsp)), 40)
        self.assertEqual(bsp[0], 69)
        self.assertEqual(bsp[9], cb.GLASS_ROW | 1 | cb.GLASS_TINT_ROW | 114 << 8 | 120 << 16 | 182 << 24)
        self.assertEqual(bsp[7:9], (0.2, 1.0))
        nocube = cb.glass_env_row(er.glass_env_source(sgla(cube=cube_dep(kind="2d texture"))))
        self.assertEqual((nocube[0], nocube[9] & 1), (cb.WORLD_ENV_NONE, 0))
        for kind in (1, 4):   # a glass row whatever the converter kind (diffuse map: 1, none: 4)
            self.assertEqual(cb.world_env(sgla(), kind)[9] & cb.GLASS_ROW, cb.GLASS_ROW)
        self.assertEqual(cb.world_env(sgla(rtype="dynamic mirror"), 1), (cb.WORLD_ENV_NONE, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0))

    def test_cube_tags(self):
        class M:
            def find(self, cls):
                return {"sgla": [sgla().tag, sgla(rtype="dynamic mirror", cube=cube_dep(70)).tag], "sotr": [sotr().tag]}.get(cls, [])
        self.assertEqual(sorted(er.env_cube_tags(M())), [69, 1681])   # the mirror's cube is not baked

    def test_oracle(self):
        cos = np.array([1.0, 0.5, 0.0, -0.7])
        got = er.glass_reflection_colour((0.45, 0.43, 0.56, 0.2), (0.84, 0.83, 0.87, 1.0), cos)
        np.testing.assert_allclose(got[0], np.array([0.45, 0.43, 0.56]) * 0.2)   # facing: perpendicular
        np.testing.assert_allclose(got[2], [0.84, 0.83, 0.87])                  # grazing: parallel
        np.testing.assert_allclose(got[3], got[2])                              # back facing: stage 1 clamps to 0, the parallel tint
        f = 0.25
        np.testing.assert_allclose(got[1], (np.array([0.84, 0.83, 0.87]) + f * (np.array([0.45, 0.43, 0.56]) - [0.84, 0.83, 0.87])) * (1.0 + f * (0.2 - 1.0)))


C_PROGRAM = r"""
#include <stdio.h>
#include "env_reflect.h"
#include "matcap.h"
int main(void) {
    static const shz_vec3_t ident[3] = { { .x = 1, .y = 0, .z = 0 }, { .x = 0, .y = 1, .z = 0 }, { .x = 0, .y = 0, .z = 1 } };
    glass_shade_t g = { { 0.45f, 0.43f, 0.56f, 0.2f }, { 0.84f, 0.83f, 0.87f, 1.0f } };
    float x, y, z, a, b, c;
    while (scanf("%f %f %f %f %f %f", &x, &y, &z, &a, &b, &c) == 6) {
        shz_vec3_t n = shz_vec3_normalize(shz_vec3_init(x, y, z)), e = shz_vec3_init(a, b, c);
        float rgb[3], u, v, mu, mv, len;
        glass_colour(&g, -n.z, rgb);
        float pole = glass_sphere_uv(n, e, ident, &u, &v);
        float rim = matcap_glass_uv(n, shz_vec3_init(-a, -b, -c), MATCAP_POLE_START, MATCAP_POLE_SLOPE, &mu, &mv, &len);
        env_shade_t s;
        const float one[3] = { 1, 1, 1 };
        env_shade_init(&s, one, 1.0f, one, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
        s.pole_start = MATCAP_POLE_START; s.pole_slope = MATCAP_POLE_SLOPE;
        matcap_vertex_t ref = matcap_vertex(n, shz_vec3_init(-a, -b, -c), NULL, &s, 255);
        printf("%.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f\n", rgb[0], rgb[1], rgb[2], u, v, pole, mu - ref.u, mv - ref.v, rim, ref.r, len - ref.len);
    }
    printf("%d %d %d %d %d\n", glass_refl_mode(0, 3, 1), glass_refl_mode(1, 3, 1), glass_refl_mode(2, 3, 1), glass_refl_mode(3, 3, 1), glass_refl_mode(3, 3, 0));
    return 0;
}
"""


@unittest.skipUnless(XISO, xiso_config.REASON)
class CompiledTests(unittest.TestCase):
    def test_against_oracle(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        rng = np.random.default_rng(7)
        n = rng.normal(size=(400, 3))
        e = rng.normal(size=(400, 3)) * rng.uniform(0.5, 30.0, size=(400, 1))
        text = "\n".join(" ".join(f"{x:.6f}" for x in row) for row in np.hstack([n, e])) + "\n"
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / "glass.c", Path(tmp) / "glass.exe"
            src.write_text(C_PROGRAM, encoding="utf-8")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(src), "-lm", "-o", str(exe)], check=True)
            lines = subprocess.run([str(exe)], input=text, capture_output=True, text=True, check=True).stdout.splitlines()
        self.assertEqual(lines[-1].split(), ["0", "0", "1", "2", "1"])   # OFF, BASIC: none; MEDIUM: matcap; FULL: the sphere map, or the matcap without one
        out = np.array([[float(x) for x in ln.split()] for ln in lines[:-1]])
        nu = n / np.linalg.norm(n, axis=1)[:, None]
        np.testing.assert_allclose(out[:, :3], er.glass_reflection_colour((0.45, 0.43, 0.56, 0.2), (0.84, 0.83, 0.87, 1.0), -nu[:, 2]), atol=2e-4)
        r = 2.0 * (nu * e).sum(1)[:, None] * nu - e   # R = 2 (N.E) N - E, world = identity axes
        uv = np.clip(er.sphere_uv(r), 0.0, 1.0)
        pole = er.pole_fade(r)
        ok = r[:, 2] / np.linalg.norm(r, axis=1) > -0.95   # away from the -Z singularity (env_reflect's own tests cover the cap)
        np.testing.assert_allclose(out[ok, 3:5], uv[ok], atol=5e-4)
        np.testing.assert_allclose(out[:, 5], pole, atol=2e-3)
        self.assertLess(np.abs(out[:, 6:8]).max(), 1e-5)   # the matcap uv is matcap_vertex's own
        self.assertLess(np.abs(out[:, 10]).max(), 1e-3)


def env_row(tag, flags, ext):
    return (tag, flags, 1, 0.45, 0.43, 0.56, 0.2, 0.84, 0.83, 0.87, 1.0, 0.0, 0.0, 1.0, ext)


def env_blob(rows):
    head = bytearray(b"DCMD" + struct.pack("<8H", 0, 0, 0, 0, len(rows), 0, 0, 2) + bytes(96 - 20))
    struct.pack_into("<II", head, 80, 96, len(rows))
    return bytes(head) + b"".join(er.ENV_ENTRY.pack(*r) for r in rows)


@unittest.skipUnless(XISO, xiso_config.REASON)
class LoaderTests(unittest.TestCase):
    def test_glass_records(self):
        """level.c load_model_env on glass records: any kind, no base map needed, the tint word, no sphere map without a cube tag."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        parts = [re.search(r"^typedef struct \{ int tex, mask; float perp_tint\[3\].*?\} model_env_t;", LEVEL, re.M | re.S).group(),
                 re.search(r"^static model_env_t \*load_model_env\(.*?^\}", LEVEL, re.M | re.S).group()]
        rows = [env_row(1005, 3, 7 | 0xB67872 << 8), env_row(0xFFFFFFFF, 3, 7 | 0x112233 << 8), env_row(1005, 1, 7), env_row(1005, 1, 1), env_row(1006, 1, 7)]
        blob = env_blob(rows)
        c = ["#include <stdint.h>", "#include <stdio.h>", "#include <stdlib.h>", "#include <string.h>", '#include "env_levels.h"',
             "#define ENV_ENTRY_BYTES 56", "#define ENV_FLAG_ELIGIBLE 1", "#define ENV_MAPPING_SPHERE_NEG_Z 1",
             "#define ENV_SPHERE_SIDE 128", "#define ENV_SPHERE_SIDE_MAX 256", "#define ENV_SPHERE_FMT_565 1", "#define ENV_SPHERE_BAD_FLAGS 2",
             "typedef struct { uint16_t side, height; uint8_t fmt, flags; } pak_texture;",
             "static pak_texture entries[8] = { [5] = {128, 0, 1, 5}, [6] = {128, 0, 1, 7} };",   # 6: a VQ sphere
             "static int find_entry(uint32_t tag, int data_index) { return data_index == 0 && tag >= 1000 ? (int)(tag - 1000) : -1; }"]
        c += parts
        c.append(f"static const uint8_t blob[] = {{{','.join(str(b) for b in blob)}}};")
        c.append("int main(void) {\n  static const uint8_t kind[5] = { 4, 1, 4, 4, 4 };\n  static const int base[5] = { -1, 3, -1, -1, -1 };\n"
                 "  model_env_t *e = load_model_env(blob, sizeof(blob), 2, 5, kind, base);\n"
                 "  for (int i = 0; e && i < 5; i++) printf(\"%d %u %lu %u\\n\", e[i].tex, e[i].glass, (unsigned long)e[i].tint, e[i].min_level);\n"
                 "  free(e);\n  return 0;\n}")
        with tempfile.TemporaryDirectory() as tmp:
            path, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            path.write_text("\n".join(c) + "\n", encoding="utf-8")
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(path), "-o", str(exe)], check=True)
            out = [ln.split() for ln in subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines()]
        self.assertEqual(out[0], ["5", "1", str(0xB67872 | 1 << 24), "7"])   # kind 4 without a base map: the sphere map and the tint pass
        self.assertEqual(out[1], ["-1", "1", str(0x112233 | 1 << 24), "7"])   # no cube: the tint pass alone
        self.assertEqual(out[2], ["5", "1", "0", "7"])                        # no tint flag: reflection only
        self.assertEqual(out[3], ["-1", "0", "0", "1"])                       # a visor record on a kind 4 shader is still refused
        self.assertEqual(out[4], ["6", "1", "0", "7"])                        # #189: glass keeps its VQ sphere here; a screen pane drops it in load_model (below)

    def test_screen_pane_drops_vq_sphere(self):
        """#189: load_model's screen-pane line, run on the host: a screen pane on a VQ sphere goes back to tint only (a10 command display, fb_monitor: F78 / F82),
        a screen pane on a 565 sphere and any other glass on a VQ sphere keep their map."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        line = re.search(r"^ *if \(shader_screen_name\(m, i\) && m->env\[i\]\.tex >= 0 && \(entries\[m->env\[i\]\.tex\]\.flags & ENV_SPHERE_BAD_FLAGS\)\)\n *m->env\[i\]\.tex = -1;",
                         LEVEL.replace("\r\n", "\n"), re.M).group()
        c = ["#include <stdio.h>", "#include <stdint.h>", "#define ENV_SPHERE_BAD_FLAGS 2",
             "typedef struct { uint8_t flags; } pak_texture;", "typedef struct { int tex; } model_env_t;", "typedef struct { model_env_t *env; } model_t;",
             "static pak_texture entries[8] = { [5] = {5}, [6] = {7} };",   # 5: a 565 sphere, 6: a VQ sphere
             "static const int screen[3] = { 1, 1, 0 };",
             "static int shader_screen_name(const model_t *m, unsigned i) { (void)m; return screen[i]; }",
             "int main(void) {", "  model_env_t env[3] = { {6}, {5}, {6} };", "  model_t mm = { env }, *m = &mm;",
             "  for (unsigned i = 0; i < 3; i++) {", line, "  }", '  for (unsigned i = 0; i < 3; i++) printf("%d\\n", env[i].tex);', "  return 0;", "}"]
        with tempfile.TemporaryDirectory() as tmp:
            path, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            path.write_text("\n".join(c) + "\n", encoding="utf-8")
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", str(path), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split()
        self.assertEqual(out, ["-1", "5", "6"])   # screen + VQ: tint only; screen + 565: its map; glass + VQ: its map


def body(start):
    i = LEVEL.index(start)
    depth, j = 0, LEVEL.index("{", i)
    while True:
        depth += {"{": 1, "}": -1}.get(LEVEL[j], 0)
        j += 1
        if depth == 0:
            return LEVEL[i:j]


@unittest.skipUnless(XISO, xiso_config.REASON)
class WiringTests(unittest.TestCase):
    def test_bsp(self):
        lst = body("static void draw_list(int translucent) {")
        self.assertIn("glass_left = GLASS_VERTEX_BUDGET;", lst)
        tint = lst.index("prim_world(&glass_tint_header);")
        self.assertLess(lst.index("glass_row(c->material)"), tint)
        self.assertLess(tint, lst.index("draw_glass_chunk(c, grow);"))
        self.assertLess(lst.index("draw_chunk_ranked(c);"), lst.rindex("draw_glass_chunk(c, grow);"))   # the reflection after the base pass
        chunk = body("static void draw_glass_chunk(")
        for needle in ("glass_refl_mode(glass_refl, 2, 1)", "env_header(t, &entries[entry], &header);", "matcap_tex_ready()",
                       "world_env_mode = 3;", "world_env_mode = 4;", "c->vertex_count > glass_left"):
            self.assertIn(needle, chunk)
        xform = body("static inline __attribute__((always_inline)) void xform_glass_chunk(")
        self.assertIn("glass_colour(&glass_shade, -shz_vec3_dot(n, fwd), rgb);", xform)   # N . -forward, world space
        self.assertIn("glass_colour(&glass_shade, -nv.z, rgb);", xform)                    # view space: forward is +z
        self.assertNotIn("world_env_fade", xform)                                          # no REFLECTION DISTANCE fade on glass
        self.assertIn("if (kind == 4 || glass_tint_on) xform_chunk(c, src, XF_GLASS, 0, 0);", LEVEL)

    def test_models(self):
        regions = body("static void draw_regions(const model_t *m, int lod, int translucent, int variant) {")
        tint = regions.index("prim_world(&glass_tint_header);")
        self.assertLess(regions.index("pose_part_culled(m, part)"), tint)
        self.assertLess(tint, regions.index("draw_part(m, part, use_lighting, m->cull[shader], !translucent ? header : NULL);"))
        self.assertLess(regions.index("draw_part(m, part, use_lighting, m->cull[shader], !translucent ? header : NULL);"), regions.rindex("draw_glass_part(m, part, glass, m->cull[shader]);"))
        part = body("static void draw_glass_part(")
        self.assertIn("glass_refl_mode(glass_refl, 2, 1)", part)   # every glass follows WALL + GLASS SHINE (v25)
        self.assertIn("vertex_count > glass_left", part)
        self.assertNotIn("pose_part_culled", part)
        load = body("static int load_model(model_t *m")
        self.assertLess(load.index("if (m->env[i].glass)"), load.index("m->has_env = 1;"))   # a glass record never turns on the vehicle / armour pass
        verts = body("static __attribute__((noinline)) void glass_vertices(")
        self.assertIn("glass_colour(&glass_shade, -normal.z, rgb);", verts)
        self.assertNotIn("vb[15]", verts)   # the pad byte is no mask for glass

    def test_settings_docs(self):
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        controls = (ROOT / "docs" / "CONTROLS.md").read_text(encoding="utf-8")
        for text in (readme, controls):
            self.assertRegex(text, r"(?i)glass")


@unittest.skipUnless(XISO, xiso_config.REASON)
class RealTagTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            import halotags as ht
            cls.m = ht.load_map("a10")
        except Exception as exc:  # noqa: BLE001  (no game data on this machine)
            raise unittest.SkipTest(f"a10 tags unavailable: {exc}")

    def find(self, cls, path):
        return next(t for t in self.m.find(cls) if t.path == path)

    def test_a10_values(self):
        hog = er.glass_env_source(self.find("sgla", "vehicles\\warthog\\shaders\\warthog windshield"))
        self.assertEqual((hog.cube.index, hog.tint), (69, None))   # tint white: no pass
        np.testing.assert_allclose(hog.perp, (1.0, 1.0, 1.0, 0.5))
        np.testing.assert_allclose(hog.para, (1.0, 1.0, 1.0, 1.0))
        cryo = er.glass_env_source(self.find("sotr", "levels\\a10\\shaders\\cryo glass"))
        self.assertEqual(cryo.cube.index, 1681)
        np.testing.assert_allclose(cryo.perp, (0.301961, 0.301961, 0.215686, 1.0), atol=1e-5)
        pod = er.glass_env_source(self.find("sgla", "vehicles\\lifepod\\shaders\\lifepod_glass"))
        np.testing.assert_allclose(pod.tint, (0.447059, 0.470588, 0.713726), atol=1e-5)
        self.assertTrue(set([69, 143, 1681]) <= set(er.env_cube_tags(self.m)))


if __name__ == "__main__":
    unittest.main()
