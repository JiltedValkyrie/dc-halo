"""SH4DER-CORE (third_party/sh4der-core/): the breathing chest core glow of the cortana2 look (docs/plans/SH4DER_CORTANA.md): the library's own
C test on both paths, the never-off / monotonic rule of the storyboard's reference maths, and the breath of her real idle clip."""
import importlib.util
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIB = ROOT / "third_party" / "sh4der-core"
SHZ = ROOT / "third_party" / "sh4zam"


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
        srcs = [str(LIB / s) for s in sources]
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


class CoreTests(unittest.TestCase):
    def test_core_test(self):
        self.assertIn("sh4der_core_test: ok", build_and_run(["test/sh4der_core_test.c", "src/sh4der_core.c"]))

    def test_core_test_on_the_sh4zam_path(self):
        """SH4ZAM's FSRRA square root gives the shipped numbers too (one weight step of slack)."""
        self.assertIn("sh4der_core_test: ok", build_and_run(["test/sh4der_core_test.c", "src/sh4der_core.c"], shz=True,
                                                            defines=["-DSH4DER_TEST_TOL=0.0005f"]))

    def test_never_off_and_brighter_with_breath_and_core(self):
        """Her rule: breath in = brighter, never off. The level never falls with more breath or more core weight; at breath out the chest
        is still 0.80 and the body 0.558; at breath in the chest is full."""
        sb = storyboard()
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
        sb = storyboard()
        import sys
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        names, _parents, _bind, frames, clip = sb.idle_pose("b40")
        raw = [sb.chest_forward(W, names) for W in frames]
        self.assertEqual((clip, len(frames)), ("stand unarmed idle%1", 90))
        self.assertEqual(max(range(90), key=raw.__getitem__), 35)
        self.assertAlmostEqual(max(raw) - min(raw), sb.BREATH_SPAN, places=4)


if __name__ == "__main__":
    unittest.main()
