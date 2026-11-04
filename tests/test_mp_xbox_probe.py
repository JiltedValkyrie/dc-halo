"""F-MP-XBOX-PROBE + F-MP-FIND-HOOKS (MP ELF only): the passive Xbox probe over the mock link (tests/xbox_probe_test.c, strict and with the Dreamcast math flags), and the pins that keep
both modules out of the campaign build, keep the probe from ever joining, and keep the FIND MATCH hooks at their no-service default. No assets needed.
Run: python -m unittest tests.test_mp_xbox_probe"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
BS = chr(92)


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class ProbeHost(unittest.TestCase):
    def run_c(self, flags):
        if not CC:
            self.skipTest("needs a host compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=c11", "-O2", "-DDCE_MULTIPLAYER=1", "-Wundef", *flags, "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/sh4zam/include"), str(ROOT / "tests/xbox_probe_test.c"), "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("xbox_probe: 0 failures", run.stdout)

    def test_probe_strict(self):
        self.run_c([])

    def test_probe_dc_math_flags(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])


class Pins(unittest.TestCase):
    def test_both_modules_are_mp_only_objects(self):
        mk = read("mk/mp.mk")
        self.assertIn("build/mp/xbox_probe.o build/mp/find_hooks.o", mk)
        self.assertIn("MP_ONLY_OBJS = ", mk)
        line = next(l for l in mk.splitlines() if l.startswith("MP_ONLY_OBJS"))
        self.assertIn("build/mp/xbox_probe.o", line)
        self.assertIn("build/mp/find_hooks.o", line)
        self.assertIn("src/net/%.c", mk)
        self.assertNotIn("xbox_probe", read("Makefile"))      # the campaign Makefile never names them
        self.assertNotIn("find_hooks", read("Makefile"))

    def test_no_campaign_source_includes_them(self):
        for path in (ROOT / "src").glob("*.[ch]"):
            text = path.read_text(encoding="utf-8", errors="replace")
            self.assertNotIn("xbox_probe", text, path.name)
            self.assertNotIn("find_hooks.h", text, path.name)

    def test_the_probe_never_joins_and_sends_only_the_search(self):
        c, h = read("src/net/xbox_probe.c"), read("src/net/xbox_probe.h")
        self.assertNotIn("net_play", c)                          # no join code
        self.assertNotIn("net_play", h)
        self.assertEqual(c.count("net_link_send("), 1)
        self.assertIn("net_link_send(XBP_BROADCAST, XBP_SERVER_PORT, pkt, sizeof pkt);", c)
        self.assertIn("#define XBP_BROADCAST 0xFFFFFFFFu", c)
        self.assertIn("#define XBP_SERVER_PORT 5150u", c)
        self.assertIn("net_link_open(NET_PORT_CLIENT, 0)", c)
        self.assertIn("#define XBP_INTERVAL_MS 2000u", h)
        self.assertIn("#define XBP_SENDS 15", h)
        self.assertIn("#define XBP_MAX 4", h)

    def test_serial_rows_are_one_per_reply_and_one_at_the_end(self):
        c = read("src/net/xbox_probe.c")
        self.assertEqual(len(re.findall(r"printf\(", c)), 2)
        self.assertIn(f"XBOX probe: reply from", c)
        self.assertIn(f"XBOX probe: %u sends, %u answered{BS}n", c)

    def test_find_hooks_default_is_no_service(self):
        c = read("src/net/find_hooks.c")
        self.assertEqual(c.count("return MP_FAIL_FIND_SERVICE;"), 2)
        self.assertIn("int find_join(menu_t *m)", c)
        self.assertIn("int find_host(menu_t *m)", c)
        self.assertNotIn("socket", c.replace("Nothing here opens a socket", ""))
        doc = read("docs/archive/multiplayer/NET_START_HERE.md")
        self.assertIn("### FIND MATCH hooks (F-MP-FIND-HOOKS)", doc)
        self.assertIn("src/net/find_hooks.c", doc)


if __name__ == "__main__":
    unittest.main()
