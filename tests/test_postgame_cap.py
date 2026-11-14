"""PR #222-#226 perf re-review P3: the native postgame drain stops 30 s after the end was first seen (src/postgame_cap.h, host test tests/postgame_cap_test.c) and level.c seals the
report then (lobby finished = 2: the same state a settings or pregame frame sets, opence_lobby.c event()). Wiring pinned in the source."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")


class PostgameCap(unittest.TestCase):
    def test_host_helper(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
        if not cc:
            self.skipTest("host gcc unavailable")
        env = dict(os.environ)
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "postgame_cap_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/postgame_cap_test.c"), "-o", str(exe)], check=True, env=env)
            run = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("postgame_cap_test: ok", run.stdout)

    def test_level_seals_the_report_after_the_cap(self):
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
        self.assertIn('#include "postgame_cap.h"', level)
        poll = level[level.index("const int postgame=mp_native_postgame_poll(mp_run);"):]
        poll = poll[:poll.index("mp_leave=1;")]
        self.assertIn("if (postgame && l->finished==1 && mp_postgame_drain_over(mp_run->last_tick,(uint32_t)timer_ms_gettime64())) l->finished=2;", poll)
        self.assertLess(poll.index("l->finished=2;"), poll.index("if (postgame && !l->failure"))   # sealed before the return that keeps the report up


if __name__ == "__main__":
    unittest.main()
