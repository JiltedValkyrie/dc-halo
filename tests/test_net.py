"""MULTIPLAYER network protocol (src/net_proto.h, F-NET-TRANSPORT): host test over a loopback mock wire (LAN and a 300 +- 100 ms, 5 % loss modem), strict and with
the Dreamcast math flags, plus the pins that keep the net code out of the campaign build. No assets needed.
Run: python -m unittest tests.test_net"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class NetProtoHost(unittest.TestCase):
    def run_c(self, flags, test="net_proto_test.c", tag="net_proto"):
        if not CC:
            self.skipTest("needs a host compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", *flags, "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            str(ROOT / "tests" / test), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn(f"{tag}: 0 failures", run.stdout)
        if tag == "net_codec_play":
            print(next(line for line in run.stdout.splitlines() if " sizes:" in line))

    def test_proto_strict(self):
        self.run_c([])

    def test_proto_dc_math_flags(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])

    def test_play_over_mock_link(self):   # src/net_play.h: session <-> link driver, a mock src/net.h (two consoles, a dial delay, a wire)
        self.run_c([], "net_play_test.c", "net_play")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "net_play_test.c", "net_play")

    def run_codec(self, test, tag):
        if not CC:
            self.skipTest("needs a host compiler")
        include = Path(os.environ.get("SH4ZAM", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam"))) / "include"
        self.run_c(["-I", str(include)], test, tag)
        flags = ["-I", str(include), "-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]
        version = subprocess.check_output([CC, "--version"], text=True, timeout=30).lower()
        if "clang" in version:
            # SH4ZAM's unused complex helpers mention INFINITY. Keep fast-math
            # and Werror; disable only Clang's diagnostic for those declarations.
            flags += ["-Wno-nan-infinity-disabled"]
        self.run_c(flags, test, tag)

    def test_v1_codec_exchange(self):
        self.run_codec("net_codec_play_test.c", "net_codec_play")

    def test_input_codec(self):
        self.run_codec("net_input_test.c", "net_input")

    def test_snapshot_codec(self):
        self.run_codec("net_snap_test.c", "net_snap")

    def test_modem_rate_policy(self):
        self.run_c([], "net_rate_test.c", "net_rate")

    def test_pregame_barrier(self):
        self.run_c([], "net_pregame_test.c", "net_pregame")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "net_pregame_test.c", "net_pregame")

    def test_pc_demo_builds(self):   # tools/net_pc (the network developer's localhost demo, net_demo.py): compiles warning-free; not run here (real ports 5150 / 5151)
        if not CC:
            self.skipTest("needs a host compiler")
        libs = ["-lws2_32", "-lwinmm"] if os.name == "nt" else ["-lm"]
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(Path(os.environ.get("SH4ZAM", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam"))) / "include"),
                            str(ROOT / "tools/net_pc/net_demo.c"), str(ROOT / "tools/net_pc/net_udp_pc.c"), "-o", str(Path(tmp) / "net_demo.exe"), *libs],
                           check=True)


def mp_guarded_lines(text):
    """Line numbers (1-based) that sit inside a block only the MP ELF compiles: an #if / #ifdef naming DCE_MULTIPLAYER, not negated, or the #else of a negated one."""
    stack, out = [], set()
    for no, line in enumerate(text.splitlines(), 1):
        s = line.strip()
        if s.startswith("#if"):
            cond = s.split(None, 1)[1].lstrip() if " " in s else ""
            # True: MP only, False: campaign only (a negated test), None: a block that says nothing about MP (an include guard)
            stack.append((not cond.startswith("!")) if "DCE_MULTIPLAYER" in cond else None)
        elif s.startswith("#else") and stack and stack[-1] is not None:
            stack[-1] = not stack[-1]
        elif s.startswith("#endif") and stack:
            stack.pop()
        elif any(v is True for v in stack):
            out.add(no)
    return out


class NetCampaignPins(unittest.TestCase):
    def test_campaign_sources_never_include_net(self):
        # the net code is MP ELF only: no campaign source or header names a net header outside a DCE_MULTIPLAYER block. The net headers themselves
        # (net*.h) and the MP-only headers (mp_*.h, included under DCE_MULTIPLAYER by their callers) may include each other.
        for path in sorted((ROOT / "src").glob("*.c")) + sorted((ROOT / "src").glob("*.h")):
            if path.suffix == ".h" and (path.name.startswith("net") or path.name.startswith("mp_")):
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            guarded = mp_guarded_lines(text)
            for line_no, line in enumerate(text.splitlines(), 1):
                if ('#include "net' in line or '#include "mp_lobby.h"' in line or
                        '#include "mp_net.h"' in line or "mp_lobby_tick(" in line or "mp_net_" in line):
                    self.assertIn(line_no, guarded, f"{path.name}:{line_no} includes a net header outside #if DCE_MULTIPLAYER")

    def test_net_backend_outside_campaign_wildcard(self):
        # the Makefile compiles src/*.c into the campaign: the Dreamcast link (KOS net, libppp) lives in src/net/, built by mk/mp.mk only
        self.assertFalse(list((ROOT / "src").glob("net*.c")))
        self.assertTrue((ROOT / "src/net/net_kos.c").is_file())
        srcs = next(l for l in (ROOT / "Makefile").read_text(encoding="utf-8").splitlines() if l.startswith("SRCS"))
        self.assertIn("wildcard src/*.c", srcs)   # not src/*/*.c: src/net/ stays out

    def test_guard_scan(self):
        inc = '#include "net.h"'
        text = "\n".join(["#ifndef X_H", inc, "#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER", inc, "#else",
                          inc, "#endif", "#if !(DCE_MULTIPLAYER)", "x", "#else", inc, "#endif", "#endif"])
        self.assertEqual(mp_guarded_lines(text), {4, 11})

    def test_main_init_flags_unchanged(self):
        # INIT_NET would start the net stack in the campaign too (and fail on a modem-only console before the sockets exist, KOS net_core.c net_init)
        # INIT_DEFAULT minus the unused /ram, /pty and /dev drivers only
        main_c = (ROOT / "src/main.c").read_text(encoding="utf-8")
        self.assertIn("(INIT_DEFAULT & ~(", main_c)
        self.assertNotIn("INIT_NET", (ROOT / "src/main.c").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
