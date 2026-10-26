"""SH4DER-CORE (third_party/sh4der-core/): the breathing chest core glow of the cortana2 look (docs/plans/SH4DER_CORTANA.md), and the storyboard's
reference maths (tools/sh4der_cortana_storyboard.py core_weight / core_ref / Breath) that it must equal."""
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
LIB = ROOT / "third_party" / "sh4der-core"
SHZ = ROOT / "third_party" / "sh4zam"
# SHA-256 of the secret feature names (exact case, whole words) that must never appear in the README; digests only, so this file
# does not name them either.
SECRET_WORDS = {"6a66adc36ceeb4100f1cd6a97795f5e6d0fc79252d4a6c4098f5904d2cacf4c2",
                "ab864bbd60c5c26b560d20e36107bf5c61e7eeb7c08c1fa751ad92eb210bc0c9"}


def host_cc():
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    return cc


def build_and_run(sources, shz=False, defines=()):
    """The plain C path (-DSH4DER_CORE_NO_SH4ZAM), or with shz=True the SH4ZAM path on SH4ZAM's software back-end."""
    cc = host_cc()
    mode = ["-I", str(SHZ / "include")] if shz else ["-DSH4DER_CORE_NO_SH4ZAM"]
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        srcs = [str(s if Path(s).is_absolute() else LIB / s) for s in sources]
        if shz:
            srcs.append(str(SHZ / "source" / "sw" / "shz_xmtrx_sw.c"))
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *mode, *defines, "-I", str(LIB / "include"), *srcs, "-lm",
                        "-o", str(exe)], check=True)
        return subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout


def storyboard():
    spec = importlib.util.spec_from_file_location("sh4der_cortana_storyboard", ROOT / "tools" / "sh4der_cortana_storyboard.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


GRID_C = r"""
#include <math.h>
#include <stdio.h>
#include "sh4der_core.h"
int main(void) {
    static sh4der_breath_t b;
    sh4der_core_params_t p;
    sh4der_core_frame_t f;
    float v[3];
    uint8_t w;
    unsigned t, i, j, k;
    sh4der_core_params_default(&p);
    for (t = 0; t <= 60; t++) {
        sh4der_core_prepare(&f, &p, (float)t / 60.0f, 1.0f);
        printf("T %u", t);
        for (i = 0; i < SH4DER_CORE_LEVELS; i++)
            printf(" %lu", (unsigned long)(f.argb[i] & 255));
        printf("\n");
    }
    for (i = 0; i < 12; i++)
        for (j = 0; j < 12; j++)
            for (k = 0; k < 12; k++) {
                v[0] = p.center[0] - 0.066f + 0.012f * i;
                v[1] = p.center[1] - 0.066f + 0.012f * j;
                v[2] = p.center[2] - 0.066f + 0.012f * k;
                sh4der_core_weights(&p, v, sizeof v, &w, 1);
                printf("W %.6f %.6f %.6f %u\n", v[0], v[1], v[2], w);
            }
    for (i = 0; i < 400; i++) {
        float raw = 0.0007f * sinf((float)i * 6.28318530718f / 90.0f) + 0.0004f * sinf((float)i * 0.31f) + (i > 200 ? 0.003f : 0.0f);
        printf("B %.9g %.6f\n", raw, sh4der_breath_push(&b, raw));
    }
    return 0;
}
"""


class CoreTests(unittest.TestCase):
    def test_core_test(self):
        self.assertIn("sh4der_core_test: ok", build_and_run(["test/sh4der_core_test.c", "src/sh4der_core.c"]))

    def test_core_test_on_the_sh4zam_path(self):
        """SH4ZAM's FSRRA square root gives the shipped numbers too (one weight step of slack)."""
        self.assertIn("sh4der_core_test: ok", build_and_run(["test/sh4der_core_test.c", "src/sh4der_core.c"], shz=True,
                                                            defines=["-DSH4DER_TEST_TOL=0.0005f"]))

    def test_matches_the_storyboard_reference(self):
        """Every table entry at 61 breaths equals core_ref (x 255, rounded), 1728 grid weights equal core_weight (one step at rounding ties),
        and the tracker equals the storyboard's Breath over 400 frames of breathing, wobble and a lean."""
        sb = storyboard()
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "grid.c"
            src.write_text(GRID_C, encoding="utf-8")
            out = build_and_run([str(src), "src/sh4der_core.c"])
        tables = weights = breaths = 0
        tracker = sb.Breath()
        for line in out.splitlines():
            w = line.split()
            if w[0] == "T":
                s = sb.state(int(w[1]) / 60.0)
                for i, got in enumerate(map(int, w[2:])):
                    self.assertLessEqual(abs(got - min(255, int(sb.core_ref(s, i)[0] * 255 + 0.5))), 1 if 0 < int(w[1]) < 60 else 0, (w[1], i))
                tables += 1
            elif w[0] == "W":
                x, y, z, got = float(w[1]), float(w[2]), float(w[3]), int(w[4])
                self.assertLessEqual(abs(got - sb.core_weight(x, y, z)), 1, (x, y, z))
                weights += 1
            else:
                self.assertAlmostEqual(float(w[2]), tracker.push(float(w[1])), places=4)
                breaths += 1
        self.assertEqual((tables, weights, breaths), (61, 12 ** 3, 400))

    def test_breath_of_the_real_idle_clip(self):
        """With the built map present: the storyboard's reading of Cortana's idle clip breathes in at clip frame 35 with 0.0013 wu of chest travel."""
        if not (ROOT / "assets_build" / "b40" / "anims.pak").is_file():
            self.skipTest("assets_build/b40 not built")
        sb = storyboard()
        import sys
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        names, _parents, _bind, frames, clip = sb.idle_pose("b40")
        raw = [sb.chest_forward(W, names) for W in frames]
        self.assertEqual((clip, len(frames)), ("stand unarmed idle%1", 90))
        self.assertEqual(max(range(90), key=raw.__getitem__), 35)
        self.assertAlmostEqual(max(raw) - min(raw), sb.BREATH_SPAN, places=4)

    def test_storyboard_constants_are_the_header(self):
        sb = storyboard()
        header = (LIB / "include" / "sh4der_core.h").read_text(encoding="utf-8")
        m = {k: float(v) for k, v in re.findall(r"#define (SH4DER_(?:CORE|GLINT)_[A-Z0-9_]+)\s+(-?[0-9.]+)f?\b", header)}
        pairs = {"SH4DER_CORE_LEVELS": sb.LEVELS, "SH4DER_CORE_BREATH_WINDOW": sb.BREATH_WINDOW, "SH4DER_CORE_BREATH_SPAN": sb.BREATH_SPAN,
                 "SH4DER_CORE_GLOW_BASE": sb.GLOW["base"],
                 "SH4DER_CORE_GLOW_AMP": sb.GLOW["amp"], "SH4DER_CORE_BASE": sb.CORE["base"], "SH4DER_CORE_AMP": sb.CORE["amp"],
                 "SH4DER_CORE_BODY": sb.BODY, "SH4DER_CORE_ADD": sb.CORE_ADD, "SH4DER_CORE_X": sb.CHEST[0], "SH4DER_CORE_Y": sb.CHEST[1],
                 "SH4DER_CORE_Z": sb.CHEST[2], "SH4DER_CORE_INNER": sb.CORE_INNER, "SH4DER_CORE_OUTER": sb.CORE_OUTER,
                 "SH4DER_GLINT_RADIUS": sb.GLINT["radius"], "SH4DER_GLINT_SCALE_X": sb.GLINT["scale"][0],
                 "SH4DER_GLINT_SCALE_Y": sb.GLINT["scale"][1], "SH4DER_GLINT_BRIGHTNESS": sb.GLINT["brightness"],
                 "SH4DER_GLINT_NEAR": sb.GLINT["near"], "SH4DER_GLINT_FAR": sb.GLINT["far"], "SH4DER_GLINT_OFFSET": sb.GLINT["offset"]}
        self.assertEqual(set(m), set(pairs))
        for name, value in pairs.items():
            self.assertAlmostEqual(m[name], value, places=6, msg=name)

    def test_readme(self):
        """The tuning table is the header's macros; the prototype block compiles; no secret words; the credit line."""
        readme = (LIB / "README.md").read_text(encoding="utf-8")
        header = (LIB / "include" / "sh4der_core.h").read_text(encoding="utf-8")
        table = dict(re.findall(r"\| (SH4DER_(?:CORE|GLINT)_[A-Z0-9_]+) \| (-?[0-9.]+) \|", readme))
        macros = dict(re.findall(r"#define (SH4DER_(?:CORE|GLINT)_[A-Z0-9_]+)\s+(-?[0-9.]+)f?\b", header))
        self.assertEqual(len(macros), 21)
        self.assertEqual(set(table), set(macros))
        for name, value in macros.items():
            self.assertEqual(float(table[name]), float(value), name)
        for word in ("Halo 2", "Cortana"):   # the library stays generic
            self.assertIsNone(re.search(r"\b" + re.escape(word) + r"\b", readme), word)
        words = {hashlib.sha256(w.encode()).hexdigest() for w in re.findall(r"\w+", readme)}
        self.assertFalse(words & SECRET_WORDS, "a secret feature name in the README")
        self.assertIn("SH4DER-DC Copyright (c) 2026 Jilted Valkyrie", readme)
        blocks = re.findall(r"```c\n(.*?)```", readme, re.S)
        self.assertEqual(len(blocks), 1)
        cc = host_cc()
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "protos.c"
            src.write_text('#include "sh4der_core.h"\n' + blocks[0], encoding="utf-8")
            subprocess.run([cc, "-std=c99", "-Wall", "-Wextra", "-Werror", "-fsyntax-only", "-DSH4DER_CORE_NO_SH4ZAM", "-I", str(LIB / "include"),
                            str(src)], check=True)

    def test_standalone(self):
        """No game header, path or data: only its own header, the C library and SH4ZAM."""
        for p in [*LIB.rglob("*.c"), *LIB.rglob("*.h")]:
            for inc in re.findall(r'#include\s+[<"]([^>"]+)[>"]', p.read_text(encoding="utf-8")):
                self.assertIn(inc, ("sh4der_core.h", "../include/sh4der_core.h", "stddef.h", "stdint.h", "math.h", "stdio.h",
                                    "sh4zam/shz_sh4zam.h"), f"{p.name}: {inc}")


if __name__ == "__main__":
    unittest.main()
