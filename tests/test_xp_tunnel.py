"""Invite tunnel joiner against a synthetic network and host. Live interop is a separate gate."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from opence_path import opence_source  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc"))


def monocypher_dir():
    source = opence_source()
    if not source:
        return None
    for root in (Path(source).parent, Path(source)):
        path = root / "port/third_party/monocypher"
        if (path / "monocypher.c").exists():
            return path
    return None


class TunnelJoiner(unittest.TestCase):
    def test_joiner_host_suite(self):
        mono = monocypher_dir()
        if not CC or not mono:
            self.skipTest("needs gcc and the OpenCE Monocypher")
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / "t"
            subprocess.run([CC, "-g", "-O1", "-Wno-parentheses", f"-I{mono}", f"-I{ROOT / 'third_party/kcp'}",
                            f"-I{ROOT / 'src/net'}", str(ROOT / "tests/xp_tunnel_test.c"),
                            str(ROOT / "src/net/xp_tunnel.c"), str(ROOT / "third_party/kcp/ikcp.c"),
                            str(mono / "monocypher.c"), "-Wl,--wrap=malloc,--wrap=free,--wrap=calloc",
                            "-o", str(exe)], check=True, capture_output=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("PASS", out.stdout)

    def test_route_failures_do_not_read_as_transport_errors(self):
        """XP_FAIL_HOST_LEFT and OPENCE_TRANSPORT_IN_GAME are both 8: a host leaving must not show GAME ALREADY RUNNING."""
        lobby = (ROOT / "src/net/opence_lobby.c").read_text(encoding="utf8")
        self.assertEqual(lobby.count("l->transport_error = OPENCE_LOBBY_ROUTE_ERROR(xp_route_failure());"), 2)
        self.assertNotIn("(uint8_t)xp_route_failure()", lobby)
        menu = (ROOT / "src/net/menu_net.c").read_text(encoding="utf8")
        self.assertIn("transport_error == OPENCE_LOBBY_ROUTE_ERROR(XP_FAIL_ENTROPY)", menu)
        self.assertIn("transport_error == OPENCE_TRANSPORT_IN_GAME", menu)
        header = (ROOT / "src/net/opence_lobby.h").read_text(encoding="utf8")
        self.assertIn("128u + (unsigned)(xp_fail)", header)

    def test_xproute_row_names_the_why(self):   # D4: the row and its counters (the host suite above asserts the counters)
        src = (ROOT / "src/net/xp_route_kos.c").read_text(encoding="utf8")
        self.assertIn("brokers=%u/%u bfail=%u stun=%u/%u answered=%u", src)
        self.assertIn("(unsigned)r->state", src)
        head = (ROOT / "src/net/xp_tunnel.h").read_text(encoding="utf8")
        self.assertIn("uint8_t broker_n, broker_bad, stun_n, stun_ok;", head)

    def test_route_only_behind_the_feature(self):
        make = (ROOT / "mk/mp.mk").read_text(encoding="utf8")
        depth, inside = 0, False
        for line in make.splitlines():
            if line.startswith("ifeq ($(MP_CHUPATHINGY),1)") and not inside:
                inside, depth = True, 1
            elif inside and line.startswith(("ifeq", "ifneq", "ifdef", "ifndef")):
                depth += 1
            elif inside and line.startswith("endif"):
                depth -= 1
                inside = depth > 0
            if "build/mp/xp_tunnel.o build/mp/xp_route_kos.o" in line and "+=" in line:
                self.assertTrue(inside)
                return
        self.fail("tunnel objects not listed")

    def test_never_the_relay_and_no_row_addresses(self):
        source = (ROOT / "src/net/xp_route_kos.c").read_text(encoding="utf8")
        self.assertNotIn("directory_relay", source)
        route = (ROOT / "src/net/crossplay_route.c").read_text(encoding="utf8")
        self.assertIn("row->invite", route)
        self.assertNotRegex(route, r"\bip\b|\bport\b")


if __name__ == "__main__":
    unittest.main()
