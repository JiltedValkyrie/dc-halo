"""NaN / infinity checks under the game's -ffast-math (src/finite_f32.h; savegame.c getf, chunkvis.c chunkvis_parse, dmgtarget.c dmgt_load, dynlight.c finite_all, jet_glow.c range_or).

-ffast-math includes -ffinite-math-only: isfinite() / isnan() / isinf() fold to constants (sh-elf-gcc 15.2: isfinite -> `mov #1,r0`), so a load check made with them
refused nothing on the Dreamcast. The same holds for `v == v` (folds to 1) and `!(x >= y)` / `!(x <= y)` (sh-elf-gcc 15.2 emits `y > x` / `x > y`, false for a NaN,
so the NaN is accepted); the strict `!(x > y)` / `!(x < y)` still refuse it. The checks test the exponent bits instead (finite_f32).
  SourcePin   no isfinite / isnan / isinf call left in src/ (comments stripped); the NaN-unsafe idioms do not spread (KNOWN_UNSAFE: the sites left, per file, for Lead).
  HostBehaviour  tests/finite_f32_test.c includes each real source file and feeds it NaN / inf bit patterns, built with the game's float flags and newlib's
                 spelling of the macros (the GCC builtins, which fold the way they do on the SH-4); the unfixed sources fail it.
  Sh4Code     the SH-4 compiler (KOS_CC_BASE, environment or config/config.local; MINGW_BIN for its DLLs) with the Makefile's float flags: a probe shows isfinite folds
              and finite_f32 does not, and each fixed function's code holds the exponent mask 0x7f800000. Skips without the toolchain.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from opence_path import config_value

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
NO_WINDOW = 0x08000000 if os.name == "nt" else 0
GAME_FLOATS = ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]
MASK = "2139095040"   # 0x7f800000 as the assembler's .long
FIXED = (("savegame", None), ("chunkvis", "_chunkvis_parse"), ("dmgtarget", "_dmgt_load"), ("dynlight", "_dynlight_parse"), ("jet_glow", None))   # getf / range_or may be inlined: the whole file
INCLUDES = ["-I" + str(ROOT / d) for d in ("src", "third_party/sh4zam/include", "third_party/sh4dow-dc/include", "third_party/sh4der-core/include")]
# A self compare (`v == v`, `v != v`) or a negated non-strict compare (`!(x >= y)`, `!(x <= y)`): under -ffinite-math-only a NaN passes them. The sites still in src/ (2026-11-08,
# listed for Lead in the tracker row F-FINITE-F32; runtime maths or load checks with another guard): the count per file may only go down.
SELF_COMPARE = re.compile(r"(?<![\w.>\])])([A-Za-z_]\w*(?:(?:\.|->)[A-Za-z_]\w*|\[[^\]]+\])*)\s*(?:==|!=)\s*\1(?![\w\[(.])")
NEGATED_NON_STRICT = re.compile(r"!\s*\(\s*[^()!&|?]+?\s*(?:>=|<=)\s*[^()!&|?]+?\s*\)")
# b10: fix the NaN-unsafe corpse tilt guard (#164, 4920f0c8: level.c corpse tilt `!(t.normal[2] >= CORPSE_TILT_MIN_UP)`), then level.c back to 2 (F-B10-CORPSE-TILT-NAN)
KNOWN_UNSAFE = {"src/anim.c": 1, "src/campaign.c": 6, "src/chunkvis.c": 2, "src/cinematic.c": 3, "src/corpse.c": 1, "src/devices.c": 1, "src/impostor.c": 1, "src/level.c": 3,
                "src/matfx.c": 1, "src/mp_nav.h": 1, "src/objlight.c": 1, "src/shadow_volume.c": 2, "src/start_floor.h": 1, "src/sun_glow.c": 2, "src/vehicle.c": 1, "src/vehsound.c": 2}


def strip_comments(text):
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)


class SourcePin(unittest.TestCase):
    def test_no_float_class_macros_in_src(self):
        call = re.compile(r"\b(?:__builtin_)?(?:isfinite|isnan|isinf|finitef?|isnanf|isinff)\s*\(")
        hits = [str(p.relative_to(ROOT)) for p in sorted((ROOT / "src").rglob("*"))
                if p.suffix in (".c", ".h") and call.search(strip_comments(p.read_text(encoding="utf-8", errors="replace")))]
        self.assertEqual(hits, [], "-ffast-math folds these to constants on the Dreamcast: test the exponent bits (finite_f32.h)")

    def test_nan_unsafe_idioms_do_not_spread(self):
        found = {}
        for p in sorted((ROOT / "src").rglob("*")):
            if p.suffix in (".c", ".h"):
                text = strip_comments(p.read_text(encoding="utf-8", errors="replace"))
                n = len(SELF_COMPARE.findall(text)) + len(NEGATED_NON_STRICT.findall(text))
                if n:
                    found[p.relative_to(ROOT).as_posix()] = n
        grown = {k: v for k, v in found.items() if v > KNOWN_UNSAFE.get(k, 0)}
        self.assertEqual(grown, {}, "a NaN passes `v == v` and `!(x >= y)` under -ffast-math: use finite_f32 (or lower KNOWN_UNSAFE when a site is fixed)")

    def test_the_four_checks_use_the_bits(self):
        for name, needle in (("savegame.c", "if (!finite_f32(v)) { r->bad = 1; return 0.0f; }"),
                             ("chunkvis.c", "!finite_f32(cell) || !finite_f32(ox) || !finite_f32(oy)"),
                             ("chunkvis.c", "!finite_f32(lo) || !finite_f32(hi)"),
                             ("dmgtarget.c", "!finite_f32(t->pos[0])"),
                             ("dynlight.c", "if (!finite_f32(v[i])) return 0;"),
                             ("dmgtarget.c", "!finite_f32(t->radius) || !(t->radius > 0.0f) || !finite_f32(t->max_body) || t->max_body < 0.0f"),
                             ("jet_glow.c", "if (!finite_f32(v)) return def;")):
            self.assertTrue(needle in (ROOT / "src" / name).read_text(encoding="utf-8"), f"{name}: {needle}")


@unittest.skipUnless(CC, "no host compiler")
class HostBehaviour(unittest.TestCase):
    def test_nan_and_inf_are_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            for which, extra in ((1, []), (2, []), (3, []), (4, [str(ROOT / "src/objfunc.c")]), (5, [])):
                exe = Path(folder) / f"f{which}.exe"
                build = subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", *GAME_FLOATS, *INCLUDES,
                                        f"-DWHICH={which}", str(ROOT / "tests/finite_f32_test.c"), *extra, "-lm", "-o", str(exe)],
                                       capture_output=True, text=True, creationflags=NO_WINDOW)
                self.assertEqual(build.returncode, 0, build.stderr[-3000:])
                run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=folder, timeout=60, creationflags=NO_WINDOW)
                self.assertEqual(run.returncode, 0, f"WHICH={which}\n" + run.stdout + run.stderr)
                self.assertIn("finite_f32: ok", run.stdout)


def sh4_gcc():
    base = config_value("KOS_CC_BASE")
    if not base:
        return None
    gcc = Path(base) / "bin" / ("sh-elf-gcc.exe" if os.name == "nt" else "sh-elf-gcc")
    return gcc if gcc.is_file() else None


def makefile_floats():
    """The Makefile's MATHFLAGS float switches (the -I parts need make variables and are not needed here)."""
    line = re.search(r"^MATHFLAGS = (.*)$", (ROOT / "Makefile").read_text(encoding="utf-8"), re.M).group(1)
    return [f for f in line.split() if f.startswith(("-f", "-m"))]


def function_text(asm, label):
    start = asm.index(label + ":\n")
    return asm[start:asm.index("\t.size", start)]


@unittest.skipUnless(sh4_gcc(), "SH-4 compiler unavailable (KOS_CC_BASE in the environment or config/config.local)")
class Sh4Code(unittest.TestCase):
    def compile(self, folder, source, name):
        out = Path(folder) / (name + ".s")
        env = dict(os.environ, LC_ALL="C")
        mingw = config_value("MINGW_BIN")
        if mingw:
            env["PATH"] = mingw + os.pathsep + env.get("PATH", "")
        build = subprocess.run([str(sh4_gcc()), "-O2", "-ml", "-m4-single", *makefile_floats(), *INCLUDES,
                                "-S", str(source), "-o", str(out)], capture_output=True, text=True, env=env, creationflags=NO_WINDOW)
        self.assertEqual(build.returncode, 0, build.stderr[-3000:])
        self.assertTrue(out.is_file(), "sh-elf-gcc wrote no output (MINGW_BIN missing from PATH?)")
        return out.read_text(encoding="utf-8", errors="replace")

    def test_isfinite_folds_and_the_bit_test_does_not(self):
        self.assertIn("-ffast-math", makefile_floats())
        with tempfile.TemporaryDirectory() as folder:
            probe = Path(folder) / "probe.c"
            probe.write_text('#include <math.h>\n#include "finite_f32.h"\nint lib(float v) { return isfinite(v); }\nint bits(float v) { return finite_f32(v); }\n', encoding="utf-8")
            asm = self.compile(folder, probe, "probe")
        lib = function_text(asm, "_lib")
        self.assertIn("mov\t#1,r0", lib)   # the library test is a constant: the bug this file guards
        self.assertNotIn(MASK, lib)
        self.assertIn(MASK, function_text(asm, "_bits"))

    def test_each_fixed_function_tests_the_exponent(self):
        with tempfile.TemporaryDirectory() as folder:
            for name, label in FIXED:
                asm = self.compile(folder, ROOT / "src" / f"{name}.c", name)
                self.assertTrue(MASK in (function_text(asm, label) if label else asm), f"{name}: no exponent mask, the check folded away")


if __name__ == "__main__":
    unittest.main()
