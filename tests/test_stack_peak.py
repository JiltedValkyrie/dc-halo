"""STACK PEAK row (src/stack_peak.h, main.c stack_peak_start, level.c HEAP after load): the main thread's stack high-water mark in the PARITYTEST image only. The pattern logic runs on the
host (tests/stack_peak_test.c); the source pins hold the guard (SERIAL_VERBOSE, 0 B in a release image), the once-per-load print, the exact row text Parity greps, and the KOS thread fields."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(p):
    return (ROOT / p).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class StackPeak(unittest.TestCase):
    def test_host_pattern_logic(self):
        gcc = shutil.which("gcc") or shutil.which("cc")
        if not gcc:
            self.skipTest("no host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            env = dict(os.environ, PATH=str(Path(gcc).parent) + os.pathsep + os.environ.get("PATH", ""))   # MinGW: cc1 and its DLLs sit beside gcc
            built = subprocess.run([gcc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/stack_peak_test.c"), "-o", str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(built.returncode, 0, built.stderr)
            out = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("stack_peak_test: ok", out.stdout)

    def test_guard_and_row(self):
        head = read("src/stack_peak.h")
        self.assertIn("#define STACK_PEAK_ROW SERIAL_VERBOSE", head)         # a release image (SERIAL_VERBOSE 0): none of it compiled
        main, level = read("src/main.c"), read("src/level.c")
        self.assertRegex(main, r"#if STACK_PEAK_ROW\n/\*[^\n]*\*/\nstatic __attribute__\(\(noinline\)\) void stack_peak_start\(void\) \{")
        self.assertIn("#if STACK_PEAK_ROW\n    stack_peak_start();", main)
        self.assertIn("thd_get_current()", main)                          # the KOS thread's own stack base and size
        at_paint = main.index("stack_peak_paint(t->stack")
        self.assertLess(main.index("irq_disable()"), at_paint)           # interrupts off around the 64 KB paint (Parity 11-12)
        self.assertLess(at_paint, main.index("irq_restore(irq)"))
        self.assertIn("SATURATED", head)                                  # painted 0: the stack reached the bottom, 64 KB is a floor
        self.assertIn("FIRST level load after boot", head)                # the mark is the high-water since main()
        self.assertIn("stack_peak_paint(t->stack, t->stack_size, (uintptr_t)&here)", main)
        row = 'printf("STACK PEAK: used %lu B (%lu KB) of %lu KB, painted %d\\n"'
        self.assertEqual(level.count(row), 1)                              # one row, in the load path
        at = level.index(row)
        heap = level.index('printf("HEAP after load:')
        self.assertLess(heap, at)
        self.assertLess(at - heap, 1200)                                   # right after the HEAP after load row
        self.assertEqual(level[heap:at].count("#if STACK_PEAK_ROW"), 1)
        self.assertIn("stack_peak_used(st->stack, st->stack_size)", level)
        # nothing in a per-frame path: the row text and the used scan appear only there
        self.assertEqual(len(re.findall(r"stack_peak_used\(", level)), 1)

    def test_pattern_is_not_in_a_release_object(self):
        for path in ("src/main.c", "src/level.c"):
            text = read(path)
            for m in re.finditer(r"stack_peak_(paint|used|start)\(", text):
                before = text[:m.start()]
                self.assertGreater(before.rfind("#if STACK_PEAK_ROW"), before.rfind("#endif"), path)   # every call sits inside the guard


if __name__ == "__main__":
    unittest.main()
