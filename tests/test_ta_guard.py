"""The RT audit (2026-11-18, Junior's rt_audit, the b6 real-DC finds #434 / #436 / #439): what a real PVR / tile accelerator stops on while an emulator carries on.
src/ta_guard.[ch]: every pvr_prim goes through a link wrap that refuses a command word that is not a user clip, a polygon / sprite header or a vertex (a zero header is type 0 = end of list) and sends an
unaligned source from an aligned copy; level.c clip_emit drops the zero-area triangles its fan makes (SH4DER-PVR sh4der_guard.h, vendored)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


C_TEST = r'''
#include <stdio.h>
#include "ta_guard.h"
static int fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s\n", #c); fail = 1; } } while (0)
int main(void) {
    CHECK(!ta_cmd_ok(0x00000000u));   /* end of list: a header nobody compiled */
    CHECK(!ta_cmd_ok(0x00ffffffu));   /* end of list with junk */
    CHECK(ta_cmd_ok(0x20000000u));    /* user tile clip (pvr_fx.c) */
    CHECK(!ta_cmd_ok(0x40000000u));   /* object list set */
    CHECK(!ta_cmd_ok(0x60000000u));   /* reserved */
    CHECK(ta_cmd_ok(0x80000000u));    /* polygon / modifier header */
    CHECK(ta_cmd_ok(0x80840012u));    /* a compiled one, with flag bits */
    CHECK(ta_cmd_ok(0xa0000000u));    /* sprite header */
    CHECK(!ta_cmd_ok(0xc0000000u));   /* reserved */
    CHECK(ta_cmd_ok(0xe0000000u));    /* vertex */
    CHECK(ta_cmd_ok(0xf0000000u));    /* vertex, end of strip */
    if (!fail) printf("ta_guard_test: ok\n");
    return fail;
}
'''


class TaGuard(unittest.TestCase):
    def test_command_words(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc and Path("C:/msys64/mingw64/bin/gcc.exe").exists():
            cc = "C:/msys64/mingw64/bin/gcc.exe"
        if not cc:
            self.skipTest("no host compiler")
        env = dict(os.environ)
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "t.c"
            src.write_text(C_TEST)
            exe = Path(d) / "t.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(src), "-o", str(exe)], check=True, env=env)
            out = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(out.returncode, 0, out.stdout)
            self.assertIn("ta_guard_test: ok", out.stdout)

    def test_the_link_wraps_pvr_prim_in_both_elves(self):
        self.assertIn("kos-cc -Wl$(comma)--wrap=pvr_prim ", read("Makefile"))
        self.assertIn("kos-cc -Wl$(comma)--wrap=pvr_prim ", read("mk/mp.mk"))
        c = read("src/ta_guard.c")
        self.assertIn("int __real_pvr_prim(const void *data, size_t size);", c)
        self.assertIn("int __wrap_pvr_prim(const void *data, size_t size) {", c)
        self.assertIn("if (!ta_cmd_ok(word)) {", c)
        self.assertIn("if (((uintptr_t)data & 7u) && size <= 128u) {", c)   # alignment: KOS sq_fast_cpy wants 8 bytes
        self.assertIn("memcpy(&word, data, sizeof(word));", c)   # alignment: the command word is read without a cast

    def test_clip_emit_fan_has_the_area_guard(self):
        level = read("src/level.c")
        self.assertIn('#include "sh4der_guard.h"', level)
        fan = level[level.index("static void clip_emit(const float *p0"):]
        fan = fan[:fan.index("\n}\n")]
        self.assertIn("if (!sh4der_tri_area_ok(poly[0], poly[i], poly[i + 1], near_z, SH4DER_GUARD_MIN_AREA2)) continue;", fan)
        self.assertLess(fan.index("sh4der_tri_area_ok"), fan.index("emit(poly[0], poly[i], poly[i + 1]);"))
        self.assertTrue((ROOT / "third_party/sh4der-core/include/sh4der_guard.h").exists())
        self.assertIn("#define SH4DER_GUARD_MIN_AREA2   1.0e-7f", read("third_party/sh4der-core/include/sh4der_guard.h"))


if __name__ == "__main__":
    unittest.main()
