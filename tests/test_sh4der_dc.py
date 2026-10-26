"""SH4DER-DC (third_party/sh4der-dc/): the standalone tube / blocker glow library (the energy sword's blades), and the storyboard's reference maths
(tools/sh4der_storyboard.py sh4der_ref, docs/plans/SH4DER_DC.md) that it must equal."""
import importlib.util
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIB = ROOT / "third_party" / "sh4der-dc"
SHZ = ROOT / "third_party" / "sh4zam"


def host_cc():
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    return cc


def build_and_run(sources, shz=False, defines=(), extra=()):
    """Build library sources and run: the plain C path (-DSH4DER_DC_NO_SH4ZAM), or with shz=True the SH4ZAM path on SH4ZAM's software back-end."""
    cc = host_cc()
    mode = ["-I", str(SHZ / "include")] if shz else ["-DSH4DER_DC_NO_SH4ZAM"]
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        srcs = [str(s if Path(s).is_absolute() else LIB / s) for s in sources]
        if shz:
            srcs.append(str(SHZ / "source" / "sw" / "shz_xmtrx_sw.c"))
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *mode, *defines, "-I", str(LIB / "include"), *srcs, "-lm",
                        "-o", str(exe)], check=True)
        return subprocess.run([str(exe), *extra], capture_output=True, text=True, check=True).stdout


def storyboard():
    spec = importlib.util.spec_from_file_location("sh4der_storyboard", ROOT / "tools" / "sh4der_storyboard.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


GRID_C = r"""
#include <stdio.h>
#include "sh4der_dc.h"
int main(void) {
    sh4der_params_t p;
    sh4der_frame_t f;
    unsigned t;
    int i, j;
    sh4der_params_default(&p);
    for (t = 0; t < 192; t += 3) {
        sh4der_prepare(&f, &p, t, 1.0f);
        printf("T %u %.6f %.6f\n", t, f.glow, f.light);
        for (i = 0; i < 20; i++)
            for (j = 0; j < 10; j++) {
                float x = -0.08f + 0.022f * i, z = -0.08f + 0.018f * j, y = (i + j) % 3 == 0 ? 0.0f : 0.006f * ((i + j) % 3) - 0.009f;
                printf("%.6f %.6f %.6f %.6f\n", x, y, z, sh4der_intensity(&f, x, y, z));
            }
    }
    return 0;
}
"""


class LibraryTests(unittest.TestCase):
    def test_sh4der_test(self):
        self.assertIn("sh4der_test: ok", build_and_run(["test/sh4der_test.c", "src/sh4der_dc.c"]))

    def test_sh4der_test_on_the_sh4zam_path(self):
        """SH4ZAM's sines, cosines, FSRRA square roots and reciprocals give the shipped numbers too, bound widened from 2e-4 to 5e-4."""
        self.assertIn("sh4der_test: ok", build_and_run(["test/sh4der_test.c", "src/sh4der_dc.c"], shz=True, defines=["-DSH4DER_TEST_TOL=0.0005f"]))

    def test_example(self):
        out = build_and_run(["example/example.c", "src/sh4der_dc.c"])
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
            out = build_and_run([str(src), "src/sh4der_dc.c"])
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
        header = (LIB / "include" / "sh4der_dc.h").read_text(encoding="utf-8")
        m = {k: float(v) for k, v in re.findall(r"#define (SH4DER_[A-Z0-9_]+)\s+(-?[0-9.]+)f?\b", header)}
        pairs = {"SH4DER_PERIOD": sb.PERIOD, "SH4DER_PULSES": sb.PULSES, "SH4DER_AXIS_Z": sb.AXIS_Z, "SH4DER_LIGHT_SWING": sb.LIGHT_SWING,
                 "SH4DER_GLOW_BASE": sb.GLOW["base"], "SH4DER_GLOW_AMP": sb.GLOW["amp"], "SH4DER_FLOOR": sb.GLOW["floor"],
                 "SH4DER_A_RHO": sb.TUBE_A["rho"], "SH4DER_A_INNER": sb.TUBE_A["inner"], "SH4DER_A_OUTER": sb.TUBE_A["outer"],
                 "SH4DER_B_RHO": sb.TUBE_B["rho"], "SH4DER_B_INNER": sb.TUBE_B["inner"], "SH4DER_B_OUTER": sb.TUBE_B["outer"],
                 "SH4DER_B_WEIGHT": sb.TUBE_B["weight"], "SH4DER_B_PHASE": sb.TUBE_B["phase"],
                 "SH4DER_K_X0": sb.BLOCKER["x0"], "SH4DER_K_X1": sb.BLOCKER["x1"], "SH4DER_K_RHO": sb.BLOCKER["rho"],
                 "SH4DER_K_INNER": sb.BLOCKER["inner"], "SH4DER_K_OUTER": sb.BLOCKER["outer"], "SH4DER_K_DEPTH": sb.BLOCKER["depth"],
                 "SH4DER_K_PASSES": sb.BLOCKER_PASSES}
        for name, value in pairs.items():
            self.assertAlmostEqual(m[name], value, places=6, msg=name)
        self.assertEqual(sb.TUBE_B_TURNS, -2)   # sh4der_params_default: tube A +1 (state() turns it once), tube B -2, the blocker's helix = its passes
        self.assertIn("b->turns = -2;", (LIB / "src" / "sh4der_dc.c").read_text(encoding="utf-8"))

    def test_readme_snippets_compile(self):
        """The quick start block is example/example.c itself (built and run above); the prototype block compiles against the header (-fsyntax-only)."""
        cc = host_cc()
        readme = (LIB / "README.md").read_text(encoding="utf-8")
        blocks = re.findall(r"```c\n(.*?)```", readme, re.S)
        mains = [b for b in blocks if "int main(" in b]
        self.assertEqual(len(mains), 1)
        self.assertEqual(mains[0].rstrip(), (LIB / "example" / "example.c").read_text(encoding="utf-8").rstrip())
        others = [b for b in blocks if "int main(" not in b]
        self.assertEqual(len(others), 1)
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "protos.c"
            src.write_text('#include "sh4der_dc.h"\n' + others[0], encoding="utf-8")
            subprocess.run([cc, "-std=c99", "-Wall", "-Wextra", "-Werror", "-fsyntax-only", "-DSH4DER_DC_NO_SH4ZAM", "-I", str(LIB / "include"), str(src)],
                           check=True)

    def test_readme_tuning_table_matches_header(self):
        readme = (LIB / "README.md").read_text(encoding="utf-8")
        header = (LIB / "include" / "sh4der_dc.h").read_text(encoding="utf-8")
        table = dict(re.findall(r"\| (SH4DER_[A-Z0-9_]+) \| (-?[0-9.]+) \|", readme))
        macros = dict(re.findall(r"#define (SH4DER_(?!TUBE_MAX|BLOCKER_MAX|DC_)[A-Z0-9_]+)\s+(-?[0-9.]+)f?\b", header))
        self.assertEqual(len(macros), 22)
        self.assertEqual(set(table), set(macros))
        for name, value in macros.items():
            self.assertEqual(float(table[name]), float(value), name)
        for word in ("Halo 2", "jiggle", "Cortana", "AGE"):
            self.assertIsNone(re.search(r"\b" + re.escape(word) + r"\b", readme), word)

    def test_standalone(self):
        """No game header, path or data: only the library's own header, the C library and SH4ZAM."""
        for p in [*LIB.rglob("*.c"), *LIB.rglob("*.h")]:
            for inc in re.findall(r'#include\s+[<"]([^>"]+)[>"]', p.read_text(encoding="utf-8")):
                self.assertTrue(inc in ("sh4der_dc.h", "../include/sh4der_dc.h", "stddef.h", "stdint.h", "math.h", "stdio.h", "sh4zam/shz_sh4zam.h"),
                                f"{p.name}: {inc}")
        for name in ("LICENSE", "README.md", "AGENTS.md", "Makefile"):
            self.assertTrue((LIB / name).is_file(), name)
        self.assertIn("SH4DER-DC Copyright (c) 2026 Jilted Valkyrie", (LIB / "README.md").read_text(encoding="utf-8"))
        self.assertTrue((LIB / "LICENSE").read_text(encoding="utf-8").startswith("SH4DER-DC\nCopyright (c) 2026 Jilted Valkyrie"))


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


if __name__ == "__main__":
    unittest.main()
