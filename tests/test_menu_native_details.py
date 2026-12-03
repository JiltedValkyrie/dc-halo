"""The joined lobby keeps the host's game after a page update (#489, src/net/menu_native_details.h).
Run: python3 -m unittest tests.test_menu_native_details"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class NativeDetails(unittest.TestCase):
    def test_details_kept(self):
        if not CC:
            self.skipTest("needs a host compiler")
        for flags in (["-O2"], ["-O1", "-g", "-fsanitize=address,undefined"]):
            host_cc.skip_unless_sanitizer(self, flags)   # MinGW has no sanitizer runtime and no compiler here may: skipped, not an error
            with tempfile.TemporaryDirectory(prefix="native-details-") as tmp:
                exe = Path(tmp) / "t.exe"
                subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-Wall", "-Wextra", "-Werror", *flags, "-I", str(ROOT / "src"),
                                str(ROOT / "tests/menu_native_details_test.c"), "-o", str(exe)], check=True, timeout=60)
                run = host_cc.run([str(exe)], capture_output=True, text=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("menu_native_details: 0 failures", run.stdout)

    def test_no_stale_host_tag(self):
        """#493: a pick whose join never started (the list worker never drained) leaves no tag for the next join; the join takes the pick and clears it."""
        src = (ROOT / "src/net/menu_net.c").read_text(encoding="utf-8")
        tick = src[src.index("static void xp_join_pending_tick"):]
        tick = tick[:tick.index("\n}\n")]
        fail = tick.index("crossplay_provider_fail(DB_ERR_JOIN)")
        self.assertIn("xp_pick_hosting = CP_HOST_NONE", tick[:fail])
        join = src[src.index("int menu_net_join_invite(void *menu"):]
        join = join[:join.index("\n}\n")]
        self.assertIn("pick_hosting = xp_pick_hosting; xp_pick_capacity = 0; xp_pick_hosting = CP_HOST_NONE;", join)
        self.assertLess(join.index("xp_pick_hosting = CP_HOST_NONE"), join.index("return -1"))   # cleared before any refusal
        self.assertLess(join.index("opence_lobby_begin_invite("), join.index("xp_join_hosting = pick_hosting;"))   # Parity: a refused join keeps the live lobby's tag
        # the tag is only drawn while a native lobby exists
        self.assertIn("int menu_xp_host_tag(void) { return native ? menu_native_host_tag(xp_join_hosting) : MENU_HOST_TAG_NONE; }", src)


if __name__ == "__main__":
    unittest.main()
