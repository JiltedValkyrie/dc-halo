"""DCESTREAM row (xp_stream_diag, issue #240 C2-1): the row is capped at 160 bytes and exists only in NET_MODEM_DIAG images (the
xp_tunnel.o compile line carries -DNET_MODEM_DIAG=$(NET_MODEM_DIAG); xp_route_stream_diag too). Needs the OpenCE Monocypher (OPENCE_SOURCE);
skips without it, as tests/test_xp_tunnel.py does. Driver: tests/nw_stream_diag_test.c."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from tests.test_mp_makefile import MAKE, dry

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from opence_path import opence_source  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")
NM = shutil.which(os.environ.get("NM", "nm"))


def monocypher_dir():
    source = opence_source()
    if not source:
        return None
    for root in (Path(source).parent, Path(source)):
        path = root / "port/third_party/monocypher"
        if (path / "monocypher.c").exists():
            return path
    return None


@unittest.skipUnless(MAKE, "GNU make unavailable")
class StreamDiagBuildRule(unittest.TestCase):
    def test_tunnel_object_gets_the_diag_switch(self):
        for args, value in ((("MP_CHUPATHINGY=1",), "-DNET_MODEM_DIAG=0"), (("MP_CHUPATHINGY=1", "NET_MODEM_DIAG=1"), "-DNET_MODEM_DIAG=1")):
            with self.subTest(args=args):
                line = [l for l in dry("mp-elf", None, *args).splitlines() if " -o build/mp/xp_tunnel.o" in l]
                self.assertEqual(len(line), 1)
                self.assertIn(value, line[0])


@unittest.skipUnless(CC, "needs host C compiler")
class StreamDiag(unittest.TestCase):
    def build(self, tmp, switch, mono):
        # xp_tunnel.c and the driver with -Werror; ikcp.c is third-party (its own warnings are not ours)
        exe = Path(tmp) / f"diag{switch}.exe"
        flags = [CC, "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror", f"-DNET_MODEM_DIAG={switch}", f"-I{mono}",
                 f"-I{ROOT / 'third_party/kcp'}", f"-I{ROOT / 'src/net'}", "-c"]
        objs = []
        for src in (ROOT / "tests/nw_stream_diag_test.c", ROOT / "src/net/xp_tunnel.c"):
            obj = Path(tmp) / (src.stem + f"_{switch}.o")
            subprocess.run([*flags, str(src), "-o", str(obj)], check=True, capture_output=True, text=True, timeout=120)
            objs.append(str(obj))
        subprocess.run([CC, "-O1", "-w", f"-I{ROOT / 'third_party/kcp'}", "-c", str(ROOT / "third_party/kcp/ikcp.c"), "-o", str(Path(tmp) / f"ikcp_{switch}.o")],
                       check=True, capture_output=True, text=True, timeout=120)
        subprocess.run([CC, "-O1", "-w", "-c", str(mono / "monocypher.c"), "-o", str(Path(tmp) / f"mono_{switch}.o")], check=True, capture_output=True, text=True, timeout=120)
        subprocess.run([CC, *objs, str(Path(tmp) / f"ikcp_{switch}.o"), str(Path(tmp) / f"mono_{switch}.o"), "-o", str(exe)],
                       check=True, capture_output=True, text=True, timeout=120)
        return exe

    def test_row_is_capped_in_diag_images(self):
        mono = monocypher_dir()
        if not mono:
            self.skipTest("needs the OpenCE Monocypher (OPENCE_SOURCE)")
        with tempfile.TemporaryDirectory(prefix="nw-stream-diag-") as tmp:
            out = subprocess.run([str(self.build(tmp, 1, mono))], capture_output=True, text=True, timeout=30)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("STREAM DIAG OK", out.stdout)

    @unittest.skipUnless(NM, "needs nm")
    def test_release_object_has_no_row_code(self):
        mono = monocypher_dir()
        if not mono:
            self.skipTest("needs the OpenCE Monocypher (OPENCE_SOURCE)")
        with tempfile.TemporaryDirectory(prefix="nw-stream-diag-") as tmp:
            obj = Path(tmp) / "xp_tunnel_release.o"
            subprocess.run([CC, "-std=c99", "-O2", "-Wall", "-Wextra", "-DNET_MODEM_DIAG=0", f"-I{mono}", f"-I{ROOT / 'third_party/kcp'}",
                            f"-I{ROOT / 'src/net'}", "-c", str(ROOT / "src/net/xp_tunnel.c"), "-o", str(obj)], check=True, capture_output=True, text=True, timeout=120)
            defined = subprocess.run([NM, "--defined-only", str(obj)], capture_output=True, text=True, timeout=30).stdout.split()
            self.assertNotIn("xp_stream_diag", defined)
            self.assertIn("xp_open_udp", defined)


if __name__ == "__main__":
    unittest.main()
