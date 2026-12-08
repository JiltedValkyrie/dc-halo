"""SH4DER-PVR (third_party/SH4DER-PVR/: fetched at its pin by tools/fresh_deps.py, git-ignored; docs/archive/graphics/SH4DER_CORE.md): one effect library, SH4DOW-DC in it (since 2026-11-26). The shared parts (the feather is
SH4DOW-DC's), the blade effect (the energy sword: tools/sh4der_storyboard.py sh4der_ref, docs/archive/graphics/SH4DER_DC.md), the holo effect (Cortana's chest
core: tools/sh4der_cortana_storyboard.py, docs/archive/graphics/SH4DER_CORTANA.md), the README, the converter's material groups and the game as the client."""
import hashlib
import importlib.util
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIB = ROOT / "third_party" / "SH4DER-PVR"
SHZ = ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam"
SRC = ["src/sh4der_core.c", "src/sh4der_blade.c", "src/sh4der_holo.c", "src/sh4der_bloom.c", "src/sh4der_torch.c"]   # the game links these five; the rest is #303 (rows OFF), checked by the library's own tests
HEADERS = sorted(p.name for p in (LIB / "include").glob("sh4der_*.h"))   # every effect header of SH4DER-PVR (#303: the public folder, Cortana's handover 2026-11-11; 2026-11-27: SH4DOW-DC folded in, more headers)
NEEDS_KOS = {"sh4der_page.h", "sh4der_qrpage.h"}   # the serial page and the QR page need KallistiOS types and the QR library: not in the host block compile
NEEDS_KOS |= {"sh4der_colour.h", "sh4der_sqsend.h"}   # the game includes neither (Lead 2026-12-01), so they stay out of the host block compile; KOSMOS Maths now carries their colour / sqsend headers
# The library's tests of its own demos: they need its demo/ and tools/ folders or the QR library, which the game neither builds nor checks
DEMO_TESTS = {"ao_bake_test.c", "aobake_test.c", "matchlight_scene_test.c", "ocean_scene_test.c", "psm_mapsrc_test.c", "psm_scene_test.c", "psm_town_test.c", "qrpage_test.c"}
# The secret feature names: SHA-256 digests (exact case, whole words), so this file does not name them
SECRET_WORDS = {"6a66adc36ceeb4100f1cd6a97795f5e6d0fc79252d4a6c4098f5904d2cacf4c2",
                "ab864bbd60c5c26b560d20e36107bf5c61e7eeb7c08c1fa751ad92eb210bc0c9"}


def host_cc():
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    return cc


def build_and_run(sources, shz=False, defines=(), extra=()):
    """Build library sources and run: the plain C path (-DSH4DER_CORE_NO_SH4ZAM), or with shz=True the SH4ZAM path on SH4ZAM's software back-end.
    SH4DOW-DC's header is in the same include directory (the library's own since 2026-11-26)."""
    cc = host_cc()
    mode = ["-I", str(SHZ / "include"), "-I", str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "kosmaths" / "include")]   # 2026-11-30 sync: the library needs SH4ZAM (no plain C path any more)
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        srcs = [str(s if Path(s).is_absolute() else LIB / s) for s in sources]
        if True:
            srcs.append(str(SHZ / "source" / "sw" / "shz_xmtrx_sw.c"))
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *mode, *defines, "-I", str(LIB / "include"),
                        *srcs, "-lm", "-o", str(exe)], check=True)
        return subprocess.run([str(exe), *extra], capture_output=True, text=True, check=True).stdout


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def storyboard():
    return _load("sh4der_storyboard", ROOT / "tools" / "sh4der_storyboard.py")


def cortana_storyboard():
    return _load("sh4der_cortana_storyboard", ROOT / "tools" / "sh4der_cortana_storyboard.py")


def bloom_storyboard():
    return _load("sh4der_bloom_storyboard", ROOT / "tools" / "sh4der_bloom_storyboard.py")


class CoreTests(unittest.TestCase):
    """The shared parts, and the SH4DOW-DC dependency made real."""

    def test_core_test(self):
        self.assertIn("core_test: ok", build_and_run(["test/core_test.c", *SRC]))

    def test_core_test_on_the_sh4zam_path(self):
        self.assertIn("core_test: ok", build_and_run(["test/core_test.c", *SRC], shz=True, defines=["-DSH4DER_TEST_TOL=0.0005f"]))

    def test_includes_sh4dow_dc(self):
        """The feather is SH4DOW-DC's own (sh4dow_feather_in_ from sh4dow_dc.h), referenced, never copied in; SH4DOW-DC is part of the library
        (include/sh4dow_dc.h, src/sh4dow_dc.c, src/sh4dow_foot.c): one copy, no second include directory, the game has no third_party/sh4dow-dc."""
        header = (LIB / "include" / "sh4der_core.h").read_text(encoding="utf-8")
        self.assertIn('#include "sh4dow_dc.h"', header)
        self.assertIn("return sh4dow_feather_in_(d2, inner, inv_feather);", header)
        for rel in ("include/sh4dow_dc.h", "include/sh4dow_heightfield.h", "src/sh4dow_dc.c", "src/sh4dow_foot.c"):   # its licence: the library's LICENSE (test_standalone)
            self.assertTrue((LIB / rel).is_file(), rel)
        self.assertFalse((ROOT / "third_party" / "sh4dow-dc").exists())
        cc = host_cc()
        with tempfile.TemporaryDirectory() as tmp:
            r = subprocess.run([cc, "-std=gnu17", "-fsyntax-only", "-I", str(SHZ / "include"), "-I", str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "kosmaths" / "include"), "-I", str(LIB / "include"), str(LIB / "src" / "sh4der_core.c")],
                               capture_output=True, text=True, cwd=tmp)
        self.assertEqual(r.returncode, 0, r.stderr)   # the library's include directory alone is enough

    def test_standalone(self):
        """No game header, path or data: the library's own headers, SH4DOW-DC's (from sh4der_core.h only), SH4ZAM and the C library. Read over the
        parts the game takes (include/ src/ test/ bench/ example/); the library's demos, tools and the tests of those demos (DEMO_TESTS: they need
        its demo/ and tools/ folders or the QR library) are its own business."""
        std = {"stddef.h", "stdint.h", "math.h", "stdio.h", "string.h", "stdlib.h", "assert.h", "time.h", "stdbool.h", "stdarg.h", "float.h"}
        for p in [q for part in ("include", "src", "test", "bench", "example") for pat in ("*.c", "*.h") for q in (LIB / part).rglob(pat) if q.name not in DEMO_TESTS]:
            for inc in re.findall(r'#include\s+[<"]([^>"]+)[>"]', p.read_text(encoding="utf-8")):
                ok = inc in std or inc == "sh4zam/shz_sh4zam.h" or re.fullmatch(r"ksma(_\w+)?\.h", inc) or inc == "sh4dow_heightfield.h" or inc in HEADERS or inc in ["../include/" + h for h in HEADERS] or \
                    (inc == "sh4dow_dc.h" and p.name in ("sh4der_core.h", "sh4dow_dc.c", "sh4dow_foot.c")) or (inc.endswith("sh4dow_dc.h") and p.name != "sh4der_core.h") or ((inc.startswith("dc/") or inc == "kos.h") and p.name.startswith("sh4der_")) or (re.fullmatch(r"ksma(_\w+)?\.h", inc) and p.name == "sh4der_psm_raster.h") or (inc in ("kos.h", "dc/perfctr.h") and p.name == "bench.c") or (p.parent.name == "test" and (LIB / "test" / inc).is_file())   # (last: a test's own helper header, test/fx_harness.h) the KOS drawing, Dreamcast only (torch, ca, shafts, glow, frame ...)
                self.assertTrue(ok, f"{p.name}: {inc}")
        for name in ("LICENSE", "README.md", "AGENTS.md", "Makefile"):
            self.assertTrue((LIB / name).is_file(), name)
        self.assertTrue((LIB / "LICENSE").read_text(encoding="utf-8").startswith("SH4DER-PVR\nCopyright (c) 2026 Jilted Valkyrie"))
        self.assertFalse((ROOT / "third_party" / "sh4der-dc").exists())   # one library (her ruling 2026-10-26)


class ReadmeTests(unittest.TestCase):
    """One README: the dependency, the effect table, how to add an effect, the tuning tables against the headers, the blocks compile."""

    @classmethod
    def setUpClass(cls):
        cls.readme = (LIB / "README.md").read_text(encoding="utf-8")

    def test_dependency_and_effects(self):
        self.assertIn("**The soft character shadows are part of this library**", self.readme)   # since 2026-11-26: the game keeps ONE copy, this one (no third_party/sh4dow-dc)
        for h in HEADERS:
            if h == "sh4der_bump.h":   # the deprecated forwarder to sh4der_normalmap.h (2026-11-30 sync): the README lists the new name
                self.assertIn("sh4der_normalmap.h", self.readme)
                continue
            self.assertTrue(h in self.readme or f"## The {h[len('sh4der_'):-2]} effect" in self.readme, h)   # 8dcfde3: bloom and holo by their section only
        self.assertIn("## Adding an effect", self.readme)
        self.assertIn("Copyright (c) 2026 Jilted Valkyrie", self.readme)

    def test_tuning_tables_match_the_headers(self):
        table = dict(re.findall(r"\| (SH4DER_[A-Z0-9_]+) \| (-?[0-9.]+) \| (?![0-9.]+ \|)", self.readme))   # not the PL4NAR material table (enum names, five number columns)
        macros = {}
        for h in HEADERS:
            text = (LIB / "include" / h).read_text(encoding="utf-8")
            macros.update(re.findall(r"#define (SH4DER_[A-Z0-9_]+)\s+(-?[0-9.]+(?:[eE][-+]?[0-9]+)?)[fFuUlL]*(?=\s|/|$)", text))   # plain number macros only
        # rows whose macro is an expression of other macros (the table gives its value; the library's own tools/check_tuning.py evaluates them)
        expressions = {"SH4DER_AOMESH_GMAX", "SH4DER_POOL_BEAM_VTX_MAX", "SH4DER_HEXHEAT_FOOT", "SH4DER_MENU_PLACE_MARK", "SH4DER_TIMEBASE_LINES_MAX", "SH4DER_DEPTHFADE_TURN"}
        self.assertEqual(set(table) - set(macros), expressions)   # every other README row is a plain header macro (the headers carry their own "Recommended settings" blocks)
        for name in table:
            if name not in expressions:
                self.assertEqual(float(table[name]), float(macros[name]), name)

    def test_no_secret_names(self):
        for word in ("Halo 2",):   # "Cortana" is the library's credited author since the public folder (#303)
            self.assertIsNone(re.search(r"\b" + re.escape(word) + r"\b", self.readme), word)
        words = {hashlib.sha256(w.encode()).hexdigest() for w in re.findall(r"\w+", self.readme)}   # whole words, exact case
        self.assertFalse(words & SECRET_WORDS, "a secret feature name in the README")

    def test_blocks_compile(self):
        """The quick start is example/blade.c itself (built and run by BladeTests); every other C block compiles against the three headers."""
        cc = host_cc()
        blocks = re.findall(r"```c\n(.*?)```", self.readme, re.S)
        mains = [b for b in blocks if "int main(" in b]
        self.assertEqual([m.rstrip() for m in mains], [(LIB / "example" / "blade.c").read_text(encoding="utf-8").rstrip()])
        with tempfile.TemporaryDirectory() as tmp:
            host_blocks = [b for b in blocks if "int main(" not in b and not any(k in b for k in ("pvr_", "_gpu_t", "clamp(", "scene_"))]   # #303: the PVR call-order sketches are Dreamcast-only pseudo code (the library's own tests build the maths)
            for i, block in enumerate(host_blocks):
                src = Path(tmp) / f"block{i}.c"
                src.write_text("".join(f'#include "{h}"\n' for h in HEADERS if h not in NEEDS_KOS) + block, encoding="utf-8")
                subprocess.run([cc, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-fsyntax-only", "-I", str(SHZ / "include"), "-I", str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "kosmaths" / "include"), "-I", str(LIB / "include"),
                                str(src)], check=True)


GRID_C = r"""
#include <stdio.h>
#include "sh4der_blade.h"
int main(void) {
    sh4der_blade_params_t p;
    sh4der_blade_frame_t f;
    unsigned t;
    int i, j;
    sh4der_blade_params_default(&p);
    for (t = 0; t < 192; t += 3) {
        sh4der_blade_prepare(&f, &p, t, 1.0f);
        printf("T %u %.6f %.6f\n", t, f.glow, f.light);
        for (i = 0; i < 20; i++)
            for (j = 0; j < 10; j++) {
                float x = -0.08f + 0.022f * i, z = -0.08f + 0.018f * j, y = (i + j) % 3 == 0 ? 0.0f : 0.006f * ((i + j) % 3) - 0.009f;
                printf("%.6f %.6f %.6f %.6f\n", x, y, z, sh4der_blade_intensity(&f, x, y, z));
            }
    }
    return 0;
}
"""


class TorchTests(unittest.TestCase):
    """The torch effect: its C test on both paths (the carve, boost, near add, fog bend, gate, power ramp, meshes)."""

    def test_torch_test(self):
        self.assertIn("torch_test: ok", build_and_run(["test/torch_test.c", *SRC]))

    def test_torch_test_on_the_sh4zam_path(self):
        self.assertIn("torch_test: ok", build_and_run(["test/torch_test.c", *SRC], shz=True, defines=["-DSH4DER_TEST_TOL=0.0005f"]))


class BladeTests(unittest.TestCase):
    """The blade effect (the energy sword): its C test on both paths, the example, the storyboard's reference maths."""

    def test_blade_test(self):
        self.assertIn("blade_test: ok", build_and_run(["test/blade_test.c", *SRC]))

    def test_blade_test_on_the_sh4zam_path(self):
        """SH4ZAM's sines, cosines, FSRRA square roots and reciprocals give the shipped numbers too, bound widened from 2e-4 to 5e-4."""
        self.assertIn("blade_test: ok", build_and_run(["test/blade_test.c", *SRC], shz=True, defines=["-DSH4DER_TEST_TOL=0.0005f"]))

    def test_example(self):
        out = build_and_run(["example/blade.c", *SRC])
        self.assertIn("vertex 0: intensity 1.0000 argb ff59d1ff", out)
        self.assertIn("vertex 1: intensity 0.6099", out)
        self.assertIn("vertex 2: intensity 0.4000", out)
        self.assertIn("point light 1.0000", out)

    def test_matches_the_storyboard_reference(self):
        """The C library equals tools/sh4der_storyboard.py sh4der_ref (the storyboard's frames) on a 64-tick x 200-point grid over the blade's box."""
        sb = storyboard()
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "grid.c"
            src.write_text(GRID_C, encoding="utf-8")
            out = build_and_run([str(src), *SRC])
        worst, n, s = 0.0, 0, None
        for line in out.splitlines():
            w = line.split()
            if w[0] == "T":
                s = sb.state(int(w[1]))
                self.assertAlmostEqual(float(w[2]), s["glow"], places=5)
                self.assertAlmostEqual(float(w[3]), s["light"], places=5)
                continue
            x, y, z, got = map(float, w)
            worst = max(worst, abs(got - sb.sh4der_ref(s, x, y, z)))
            n += 1
        self.assertEqual(n, 64 * 200)
        self.assertLess(worst, 1e-4)

    def test_storyboard_constants_are_the_header(self):
        sb = storyboard()
        header = (LIB / "include" / "sh4der_blade.h").read_text(encoding="utf-8")
        m = {k: float(v) for k, v in re.findall(r"#define (SH4DER_[A-Z0-9_]+)\s+(-?[0-9.]+)f?\b", header)}
        pairs = {"SH4DER_BLADE_PERIOD": sb.PERIOD, "SH4DER_BLADE_PULSES": sb.PULSES, "SH4DER_BLADE_AXIS_Z": sb.AXIS_Z, "SH4DER_BLADE_LIGHT_SWING": sb.LIGHT_SWING,
                 "SH4DER_BLADE_GLOW_BASE": sb.GLOW["base"], "SH4DER_BLADE_GLOW_AMP": sb.GLOW["amp"], "SH4DER_BLADE_FLOOR": sb.GLOW["floor"],
                 "SH4DER_BLADE_A_RHO": sb.TUBE_A["rho"], "SH4DER_BLADE_A_INNER": sb.TUBE_A["inner"], "SH4DER_BLADE_A_OUTER": sb.TUBE_A["outer"],
                 "SH4DER_BLADE_B_RHO": sb.TUBE_B["rho"], "SH4DER_BLADE_B_INNER": sb.TUBE_B["inner"], "SH4DER_BLADE_B_OUTER": sb.TUBE_B["outer"],
                 "SH4DER_BLADE_B_WEIGHT": sb.TUBE_B["weight"], "SH4DER_BLADE_B_PHASE": sb.TUBE_B["phase"],
                 "SH4DER_BLADE_K_X0": sb.BLOCKER["x0"], "SH4DER_BLADE_K_X1": sb.BLOCKER["x1"], "SH4DER_BLADE_K_RHO": sb.BLOCKER["rho"],
                 "SH4DER_BLADE_K_INNER": sb.BLOCKER["inner"], "SH4DER_BLADE_K_OUTER": sb.BLOCKER["outer"], "SH4DER_BLADE_K_DEPTH": sb.BLOCKER["depth"],
                 "SH4DER_BLADE_K_PASSES": sb.BLOCKER_PASSES}
        for name, value in pairs.items():
            self.assertAlmostEqual(m[name], value, places=6, msg=name)
        self.assertEqual(sb.TUBE_B_TURNS, -2)   # sh4der_blade_params_default: tube A +1 (state() turns it once), tube B -2, the blocker's helix = its passes
        self.assertIn("b->turns = -2;", (LIB / "src" / "sh4der_blade.c").read_text(encoding="utf-8"))


def convert_models():
    import sys
    tools = str(ROOT / "tools" / "assets")
    if tools not in sys.path:
        sys.path.insert(0, tools)
    import warnings
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", SyntaxWarning)
        import convert_models as cm
    return cm


class _Tag:
    def __init__(self, path, node=None, index=0):
        self.path, self.node, self.index = path, node or {}, index


class _Shader:
    def __init__(self, path):
        self.tag, self.cls = _Tag(path), "schi"


class ConverterTests(unittest.TestCase):
    """tools/assets/convert_models.py: the material groups SH4DER-DC targets (SHADER_SH4DER, by shader name) and their colour."""

    def test_flag_bits_are_free(self):
        cm = convert_models()
        self.assertEqual(cm.SHADER_SH4DER, 64)
        others = [1, 2, cm.SHADER_CC, cm.SHADER_CC_MAP, cm.SHADER_METER, 4, 0xFF00, 3 << 16]   # two sided, digits, CC, CC map, meter, rain, digit limit, cc index
        for o in others:
            self.assertFalse(cm.SHADER_SH4DER & o, o)
            self.assertFalse((15 << 20) & o, o)
        for eff in cm.SH4DER_SHADERS.values():
            self.assertTrue(1 <= eff <= 15)

    def test_only_named_shaders(self):
        cm = convert_models()
        self.assertEqual(cm.sh4der_effect(_Shader("weapons\\energy sword\\shaders\\es blade top")), 1)
        self.assertEqual(cm.sh4der_effect(_Shader("weapons\\energy sword\\shaders\\es blade bottom")), 1)
        self.assertEqual(cm.sh4der_effect(_Shader("weapons\\energy sword\\shaders\\es handle")), 0)
        self.assertEqual(cm.sh4der_effect(_Shader("weapons\\plasma rifle\\shaders\\plasma rifle glow")), 0)
        self.assertEqual(cm.sh4der_effect(None), 0)

    def test_colour_is_the_covered_texels_brightest_one(self):
        """Only the texels the triangles cover count (left half red-ish, right half blue): a triangle in the right half gives the blue; a
        triangle past the edge wraps; an undecodable map gives the sword light's colour."""
        import numpy as np
        from PIL import Image
        cm = convert_models()
        px = np.zeros((16, 16, 4), np.uint8)
        px[:, :8] = (200, 50, 0, 255)
        px[:, 8:] = (0, 64, 128, 255)
        img = Image.fromarray(px, "RGBA")
        m = type("M", (), {"tags": [_Tag("b", {"bitmap data": [{}]})]})()
        Va = np.zeros(3, np.dtype([("p", "<f4", 3), ("n", "i1", 3), ("pad", "u1"), ("uv", "<i2", 2), ("n0", "u1"), ("n1", "u1"), ("w", "<u2")]))
        Ia = np.array([0, 1, 2], np.uint16)
        parts = [(0, 0, 0, 3, 0, 3, (0, 0, 0))]
        old_base, old_decode = cm.cb.base_map, cm.cb.cbm.decode
        cm.cb.base_map = lambda sh: (0, 2)
        cm.cb.cbm.decode = lambda mm, bd: img
        try:
            Va["uv"] = np.array([[0.6, 0.1], [0.9, 0.1], [0.75, 0.9]]) * 32767   # the right half
            self.assertEqual(cm.sh4der_colour(m, _Shader("x"), Va, Ia, parts, 0, 1.0, 1.0), (0.0, 0.5, 1.0))
            Va["uv"] = np.array([[0.55, 0.1], [0.7, 0.1], [0.625, 0.45]]) * 32767   # u 1.1..1.4 at uscale 2: tile 1, the left half once wrapped
            self.assertEqual(cm.sh4der_colour(m, _Shader("x"), Va, Ia, parts, 0, 2.0, 1.0), (1.0, 0.25, 0.0))
            cm.cb.cbm.decode = lambda mm, bd: None
            self.assertEqual(cm.sh4der_colour(m, _Shader("x"), Va, Ia, parts, 0, 1.0, 1.0), cm.SH4DER_FALLBACK)
        finally:
            cm.cb.base_map, cm.cb.cbm.decode = old_base, old_decode

    def test_built_paks(self):
        """Every built models.pak with the energy sword: once rebuilt, exactly its two blade shaders carry SHADER_SH4DER with effect 1, a colour
        with brightest channel 1, and no detail layer; the hilt never. A pak built before the flag is reported, not failed (the image build session rebuilds)."""
        import struct
        seen = 0
        for pak in sorted((ROOT / "assets_build").glob("*/models.pak")):
            d = pak.read_bytes()
            for i in range(struct.unpack_from("<I", d, 4)[0]):
                tag, off, size = struct.unpack_from("<III", d, 8 + 12 * i)
                b = d[off:off + size]
                if b[:4] != b"DCMD":
                    continue
                h = struct.unpack_from("<4s8H2I2f9I", b, 0)
                shaders, so, det = h[5], h[17], struct.unpack_from("<I", b, 72)[0]
                recs = [struct.unpack_from("<IHHII", b, so + 16 * k) for k in range(shaders)]
                flagged = [k for k, r in enumerate(recs) if r[4] & 64]
                if not flagged:
                    continue
                seen += 1
                self.assertEqual(len(flagged), 2, f"{pak.parent.name} model {tag}")
                for k in flagged:
                    self.assertEqual(recs[k][2], 2)   # additive blade
                    self.assertEqual(recs[k][4] >> 20 & 15, 1)
                    entry = struct.unpack_from("<I3fBBH", b, det + 20 * k)
                    self.assertEqual(entry[6] & 1, 0)
                    self.assertAlmostEqual(max(entry[1:4]), 1.0, places=5)
                    self.assertGreaterEqual(min(entry[1:4]), 0.0)
        if not seen:
            self.skipTest("no models.pak rebuilt with SHADER_SH4DER yet")



PUSH_C = r"""
#include <stdio.h>
#include <string.h>
#include "dynlight.h"
int main(void) {
    dynlight_frame_t f;
    dynlight_frame_light_t l;
    const float cam[3] = { 0, 0, 0 };
    memset(&f, 0, sizeof(f));
    memset(&l, 0, sizeof(l));
    for (int k = 0; k < DYNLIGHT_FRAME_MAX; k++) {   /* room: appended in order */
        l.pos[0] = 1.0f + k;
        if (!dynlight_frame_push(&f, &l, cam) || f.count != k + 1) { puts("FAIL append"); return 1; }
    }
    l.pos[0] = 100.0f;   /* full, farther than every light: not kept */
    if (dynlight_frame_push(&f, &l, cam) || f.count != DYNLIGHT_FRAME_MAX) { puts("FAIL far"); return 1; }
    l.pos[0] = 0.5f; l.flags = DYNLIGHT_F_PORT_HELD;   /* nearer: in place of the farthest (x 16) */
    if (!dynlight_frame_push(&f, &l, cam) || f.count != DYNLIGHT_FRAME_MAX) { puts("FAIL near"); return 1; }
    for (int k = 0; k < f.count; k++)
        if (f.l[k].pos[0] == (float)DYNLIGHT_FRAME_MAX) { puts("FAIL farthest kept"); return 1; }
    if (f.l[DYNLIGHT_FRAME_MAX - 1].pos[0] != 0.5f || !(f.l[DYNLIGHT_FRAME_MAX - 1].flags & DYNLIGHT_F_PORT_HELD)) { puts("FAIL slot"); return 1; }
    puts("push ok");
    return 0;
}
"""


class ClientTests(unittest.TestCase):
    """The game as the library's client (docs/archive/graphics/SH4DER_DC.md (e)): the build, the material group, the draw, the sword's light."""

    @classmethod
    def setUpClass(cls):
        cls.level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        cls.make = (ROOT / "Makefile").read_text(encoding="utf-8")

    def test_makefile_builds_the_library(self):
        self.assertEqual(self.make.count("SH4DER_CORE = $(SH4DER_PVR)"), 1)   # one set (the sword and CORTANA2 merged): the fetched SH4DER-PVR
        self.assertEqual(self.make.count("MATHFLAGS += -I$(SH4DER_CORE)/include"), 1)
        self.assertIn("OBJS    += build/sh4der_core.o build/sh4der_blade.o build/sh4der_holo.o", self.make)
        self.assertIn("build/sh4der_%.o: $(SH4DER_CORE)/src/sh4der_%.c", self.make)
        self.assertNotIn("sh4der-dc", self.make)
        self.assertIn('#include "sh4der_bloom.h"', self.level)   # it includes the blade's header
        self.assertIn('#include "sh4der_holo.h"', self.level)

    def test_flag_is_the_converters(self):
        cm = convert_models()
        self.assertEqual(int(re.search(r"#define MODEL_SHADER_SH4DER (\d+)u", self.level).group(1)), cm.SHADER_SH4DER)
        self.assertIn("if ((flags & MODEL_SHADER_SH4DER) && kind == 2 && i < 32) m->sh4der_mask |= 1u << i;", self.level)
        self.assertIn("load_model_sh4der(m, d, size, h[7]);", self.level)

    def test_draw(self):
        """An additive group in the mask: the untextured ONE / ONE header, one prepare per part at the game tick + the holder's phase, the hook after the
        base pass (the colour it writes replaces the lit one); fade 1 (the port has no active camouflage)."""
        self.assertIn("pvr_poly_compile(&sh4der_header, &c);", self.level)
        self.assertIn("sh4der_blade_params_default(&sh4der_params);", self.level)
        self.assertIn("const pvr_poly_hdr_t *header = sh4 ? &sh4der_header : !t ? &glass_header :", self.level)
        self.assertIn("sh4der_blade_prepare(&sh4der_fr, sh4der_blade_params_now(), sh4der_tick() + sh4der_phase, 1.0f);", self.level)
        now = self.level[self.level.index("static const sh4der_blade_params_t *sh4der_blade_params_now(void) {"):]
        now = now[:now.index("\n}\n")]
        self.assertIn("const sh4der_blade_params_t *p = sh4der_white ? &sh4der_params_white : &sh4der_params;", now)   # MAX WHITE: the white-hot params
        self.assertIn("const float *h = sh4der_knobs();", now)   # her tuned sword in the game, the live sliders in the viewer
        knobs = self.level[self.level.index("static const float *sh4der_knobs(void) {"):]
        knobs = knobs[:knobs.index("\n}\n")]
        self.assertIn("if (tuners_live()) return gallery_halo;", knobs)   # the viewer, or the game in DEBUG INFO after a visit
        self.assertIn("if (!sh4der_tuning_ready) { gallery_halo_defaults(sh4der_tuning); sh4der_tuning_ready = 1; }", knobs)   # never read unfilled
        self.assertNotIn("sh4der_tuning[", self.level[self.level.index("static uint32_t sh4der_tick(void) {"):][:400])   # the tick reads the knobs, not the raw array
        ramp = self.level[self.level.index("static void sh4der_ramp_of("):]
        self.assertIn("const float *h = sh4der_knobs();", ramp[:ramp.index("\n}\n")])   # the tint is a per-draw lookup, never baked at load
        self.assertIn('printf("SH4DER RAMP: model %d mask', self.level)   # one line a model load: what the first draw used
        self.assertIn("gallery_halo_defaults(sh4der_tuning);", self.level)   # the game's tuning = the table's defaults (her yes 2026-10-27)
        self.assertIn("v.ripple_depth = h[GH_O_DETAIL] > 0.0f ? h[GH_O_DEPTH] : 0.0f;", now)   # ripples on in the game (DETAIL 16)
        self.assertIn("if (draw_sh4der) sh4der_part_vertices(m, src, vertex_count);", self.level)
        self.assertIn("sh4der_phase = h->actor >= 0 ? 57u * (uint32_t)h->actor : 0u;", self.level)
        self.assertEqual(self.level.count("h->actor = "), 7)   # capture_held, the seat, the bot, the cutscene hand, a drop, a dead unit's grenade (gh->actor), a fallen weapon's card (actor -1)

    def test_light(self):
        """OpenCE's ligh 'energy sword dynamic' (radius 0.875, cyan), at her spot above the grip, breathing with frame.light; a frame light at LIGHTS,
        the ambient at LIGHTMAP; FAIRY casts no cone from it."""
        self.assertIn("#define SWORD_LIGHT_RADIUS 0.875f", self.level)
        self.assertIn("sword_light_at[3] = { 0.04f, 0.0f, 0.008f }", self.level)
        self.assertIn("sword_light_rgb[3] = { 0.0f, 1.0f, 1.0f }", self.level)
        self.assertIn("l->colour[a] = sword_light_rgb[a] * f.light;", self.level)
        self.assertIn("for (int k = 0; k < sword_light_count; k++) dynlight_frame_push(&dyn_frame, &sword_lights[k], cam);", self.level)
        self.assertIn("if (object_lighting_mode == VIDEO_LIGHTING_LIGHTMAP) sword_glow_object(c, r, L);", self.level)
        self.assertIn("if (l->flags & DYNLIGHT_F_PORT_HELD) continue;", self.level)
        self.assertIn("view_to_world(dyn_obj.l[dyn_obj_shadow].pos, f->light);", self.level)

    def test_bloom_and_ramp_hooks(self):
        """docs/archive/graphics/SH4DER_BLOOM.md lane A: the blade on the CE-matched ramp, MAX WHITE on the white-hot params and the white ramp (never a flat
        fill), the bloom once per model draw through the part's own matrix and clip_emit, its object in the Makefile."""
        self.assertIn('#include "sh4der_bloom.h"', self.level)
        self.assertIn("OBJS    += build/sh4der_core.o build/sh4der_blade.o build/sh4der_holo.o build/sh4der_bloom.o", self.make)
        self.assertIn("sh4der_ramp_colours(m->sh4der_rgb, 0.0f, m->sh4der_edge, m->sh4der_core);", self.level)
        part = self.level[self.level.index("void sh4der_part_vertices("):]
        part = part[:part.index("\n}\n")]
        self.assertIn("sh4der_ramp_(edge, core, sh4der_blade_intensity(&sh4der_fr, v[0], v[1], v[2]), c);", part)
        self.assertNotIn("= 1.0f;", part)   # no flat white fill: MAX WHITE keeps the masks
        self.assertIn("sh4der_bloom_params_t bp = sh4der_white ? sh4der_bloom_max : sh4der_bloom_game;", self.level)
        self.assertIn("sh4der_bloom_tune(&bp, sh4der_knobs());", self.level)   # SWORD / TIP / TINT: her tuning in the game too
        self.assertIn("sh4der_bloom_blade(&mesh, &bp, sh4der_blade_params_now(), &sh4der_fr, eye)", self.level)
        ramp = self.level[self.level.index("static void sh4der_ramp_of("):]
        ramp = ramp[:ramp.index("\n}\n")]
        self.assertIn("const float t = h[GH_C_TINT];", ramp)   # her TINT in the game too
        self.assertEqual(self.level.count("sh4der_bloom_draw(m);"), 1)
        self.assertIn("if (sh4 && !sh4der_bloomed && m != viewmodel) {", self.level)   # never on the first person gun (third person bind space)
        b = self.level[self.level.index("static void build_ctx("):]
        b = b[:b.index("\n}\n")]
        unskinned = b[b.index("if (!skin) {"):b.index("return;", b.index("if (!skin) {"))]
        for k, idx in enumerate(("e[0], e[3], e[6], e[9]", "e[1], e[4], e[7], e[10]", "e[2], e[5], e[8], e[11]")):   # row[0] of an unskinned model
            self.assertIn("draw_ctx.row[0][%d] = shz_vec4_init(%s);" % (k, idx), unskinned)   # (sh4der_bloom_draw reads it: a held / dropped sword)
        self.assertIn("clip_emit(vx[sh4der_bloom_tris[t][0]], vx[sh4der_bloom_tris[t][1]], vx[sh4der_bloom_tris[t][2]]);", self.level)

    def test_max_white_never_leaks_into_normal(self):
        """The viewer's GLOW MAX WHITE (sh4der_white) is set only inside the gallery's functions and cleared after each draw and on exit, so a
        game frame never draws a white blade."""
        sets = [(m.start(), m.group(0)) for m in re.finditer(r"\bsh4der_white\s*=\s*[^;]+;", self.level)]
        self.assertTrue(sets)
        starts = [(m.start(), m.group(1)) for m in re.finditer(r"^static [^\n(]*?\b(\w+)\([^;{]*\)\s*\{", self.level, re.M)]
        for pos, text in sets:
            owner = [name for at, name in starts if at < pos][-1]
            if text.replace(" ", "") != "sh4der_white=0;":
                self.assertTrue(owner.startswith("gallery"), f"{owner}: {text}")
        self.assertIn("static int sh4der_white;", self.level)

    def test_dynlight_frame_push(self):
        cc = host_cc()
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "push.c"
            src.write_text(PUSH_C, encoding="utf-8")
            exe = Path(tmp) / "push.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(SHZ / "include"), str(src),
                            str(ROOT / "src" / "dynlight.c"), str(ROOT / "src" / "objfunc.c"), str(SHZ / "source" / "sw" / "shz_xmtrx_sw.c"), "-lm", "-o", str(exe)],
                           check=True)
            self.assertIn("push ok", subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout)

    def test_credit(self):
        text = (ROOT / "src" / "credits_text.c").read_text(encoding="utf-8")
        self.assertIn('N("SH4DER-PVR"), N("(Energy Sword/Hologram Glow)"), N("Copyright (c) 2026 Jilted Valkyrie"), N("Collaborator: cypressru"),', text)   # one library credit (her ruling; SH4DOW-DC is part of it since 2026-11-26, no line of its own: her order 2026-11-27)
        self.assertNotIn('N("SH4DOW-DC (Rockfort', text)
        self.assertEqual(text.count('N("SH4DER-PVR")'), 1)


BLOOM_C = r"""
#include <stdio.h>
#include "sh4der_bloom.h"
int main(void) {
    static const float eyes[3][3] = { { 0.15f, -2.0f, 0.008f }, { 0.4f, 0.7f, 1.5f }, { -1.0f, 0.3f, -0.8f } };
    sh4der_blade_params_t bp;
    sh4der_blade_frame_t f;
    sh4der_bloom_params_t p;
    sh4der_bloom_mesh_t m;
    unsigned t;
    int pre, e, i;
    for (pre = 0; pre < 2; pre++) {
        if (pre) { sh4der_blade_params_white(&bp); sh4der_bloom_params_max(&p); }
        else { sh4der_blade_params_default(&bp); sh4der_bloom_params_default(&p); }
        for (t = 0; t < 192; t += 12)
            for (e = 0; e < 3; e++) {
                sh4der_blade_prepare(&f, &bp, t, 1.0f);
                sh4der_bloom_blade(&m, &p, &bp, &f, eyes[e]);
                for (i = 0; i < SH4DER_BLOOM_VERTS; i++)
                    printf("%d %u %d %d %.6f %.6f %.6f %.6f\n", pre, t, e, i, m.xyz[i][0], m.xyz[i][1], m.xyz[i][2], m.level[i]);
            }
    }
    return 0;
}
"""


class BloomTests(unittest.TestCase):
    """The bloom effect (the energy sword's halo, docs/archive/graphics/SH4DER_BLOOM.md): its C test on both paths, the storyboard's reference maths."""

    def test_bloom_test(self):
        self.assertIn("bloom_test: ok", build_and_run(["test/bloom_test.c", *SRC]))

    def test_bloom_test_on_the_sh4zam_path(self):
        self.assertIn("bloom_test: ok", build_and_run(["test/bloom_test.c", *SRC], shz=True, defines=["-DSH4DER_TEST_TOL=0.0005f"]))

    def test_matches_the_storyboard_reference(self):
        """The C bloom equals tools/sh4der_bloom_storyboard.py bloom_ref (both presets, 16 ticks, 3 eyes, all 24 vertices)."""
        bs = bloom_storyboard()
        eyes = ([0.15, -2.0, 0.008], [0.4, 0.7, 1.5], [-1.0, 0.3, -0.8])
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "bloom.c"
            src.write_text(BLOOM_C, encoding="utf-8")
            out = build_and_run([str(src), *SRC])
        worst, n, cache = 0.0, 0, {}
        for line in out.splitlines():
            pre, t, e, i, x, y, z, lv = line.split()
            key = (int(pre), int(t), int(e))
            if key not in cache:
                s = bs.state(key[1], bs.BLADE_WHITE if key[0] else bs.BLADE_NORMAL)
                cache[key] = bs.bloom_ref(s, bs.MAX_WHITE if key[0] else bs.GAME, eyes[key[2]])
            xyz, level, _ = cache[key]
            i = int(i)
            worst = max(worst, abs(float(lv) - level[i]), *(abs(float(a) - b) for a, b in zip((x, y, z), xyz[i])))
            n += 1
        self.assertEqual(n, 2 * 16 * 3 * 24)
        self.assertLess(worst, 2e-4)

    def test_constants_are_the_header(self):
        bs = bloom_storyboard()
        header = (LIB / "include" / "sh4der_bloom.h").read_text(encoding="utf-8")
        m = {k: float(v) for k, v in re.findall(r"#define (SH4DER_BLOOM_[A-Z0-9_]+)\s+(-?[0-9.]+)f?\b", header)}
        for key, value in bs.GAME.items():
            if key != "white":
                self.assertAlmostEqual(m["SH4DER_BLOOM_" + key.upper()], value, places=6, msg=key)
        for key, value in bs.MAX_WHITE.items():
            if key != "white" and value != bs.GAME[key]:
                self.assertAlmostEqual(m["SH4DER_BLOOM_MAX_" + key.upper()], value, places=6, msg=key)
        blade = (LIB / "include" / "sh4der_blade.h").read_text(encoding="utf-8")
        for key, name in (("glow_base", "GLOW_BASE"), ("glow_amp", "GLOW_AMP"), ("floor", "FLOOR"), ("depth", "K_DEPTH")):
            self.assertAlmostEqual(float(re.search(r"#define SH4DER_BLADE_WHITE_" + name + r"\s+(-?[0-9.]+)f", blade).group(1)), bs.BLADE_WHITE[key], places=6)
        core = (LIB / "include" / "sh4der_core.h").read_text(encoding="utf-8")
        self.assertAlmostEqual(float(re.search(r"#define SH4DER_RAMP_EDGE_SAT\s+([0-9.]+)f", core).group(1)), bs.EDGE_SAT, places=6)
        self.assertAlmostEqual(float(re.search(r"#define SH4DER_RAMP_CORE_SAT\s+([0-9.]+)f", core).group(1)), bs.CORE_SAT, places=6)
        self.assertEqual((m["SH4DER_BLOOM_ROWS"], m["SH4DER_BLOOM_COLS"], m["SH4DER_BLOOM_RIM"]), (bs.ROWS, bs.COLS, bs.RIM))

    def test_triangles_are_the_storyboards(self):
        bs = bloom_storyboard()
        src = (LIB / "src" / "sh4der_bloom.c").read_text(encoding="utf-8")
        table = src[src.index("const uint8_t sh4der_bloom_tris"):src.index("};", src.index("const uint8_t sh4der_bloom_tris"))]
        r0 = bs.ROWS * bs.COLS
        tris = [tuple(eval(c.replace("R0", str(r0))) for c in t.split(",")) for t in re.findall(r"\{ ([^{}]+) \}", table)]
        _, _, want = bs.bloom_ref(bs.state(0), bs.GAME, [0.15, -2.0, 0.008])
        self.assertEqual(tris, [tuple(t) for t in want])
        self.assertLessEqual(len(tris), 24)   # her budget: at most 24 added a sword


class HoloTests(unittest.TestCase):
    """The holo effect (Cortana's chest core, CORTANA2)."""

    def test_holo_test(self):
        self.assertIn("holo_test: ok", build_and_run(["test/holo_test.c", *SRC]))

    def test_holo_test_on_the_sh4zam_path(self):
        """SH4ZAM's FSRRA square root gives the shipped numbers too (one weight step of slack)."""
        self.assertIn("holo_test: ok", build_and_run(["test/holo_test.c", *SRC], shz=True,
                                                            defines=["-DSH4DER_TEST_TOL=0.0005f"]))

    def test_never_off_and_brighter_with_breath_and_core(self):
        """Her rule: breath in = brighter, never off. The level never falls with more breath or more core weight; at breath out the chest
        is still 0.80 and the body 0.558; at breath in the chest is full."""
        sb = cortana_storyboard()
        for b in (i / 10 for i in range(11)):
            levels = [sb.core_ref(sb.state(b), w)[0] for w in range(sb.LEVELS)]
            self.assertEqual(levels, sorted(levels))
            if b < 1.0:
                nxt = sb.state(min(1.0, b + 0.1))
                self.assertTrue(all(sb.core_ref(nxt, w)[0] >= levels[w] for w in range(sb.LEVELS)))
        out = sb.state(0.0)
        self.assertGreaterEqual(sb.core_ref(out, sb.LEVELS - 1)[0], 0.79)
        self.assertGreaterEqual(sb.core_ref(out, 0)[0], 0.55)
        self.assertEqual(sb.core_ref(sb.state(1.0), sb.LEVELS - 1)[0], 1.0)

    def test_breath_of_the_real_idle_clip(self):
        """With the built map present: the storyboard's reading of Cortana's idle clip breathes in at clip frame 35 with 0.0013 wu of chest travel."""
        if not (ROOT / "assets_build" / "b40" / "anims.pak").is_file():
            self.skipTest("assets_build/b40 not built")
        sb = cortana_storyboard()
        import sys
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        names, _parents, _bind, frames, clip = sb.idle_pose("b40")
        raw = [sb.chest_forward(W, names) for W in frames]
        self.assertEqual((clip, len(frames)), ("stand unarmed idle%1", 90))
        self.assertEqual(max(range(90), key=raw.__getitem__), 35)
        self.assertAlmostEqual(max(raw) - min(raw), sb.BREATH_SPAN, places=4)


if __name__ == "__main__":
    unittest.main()
