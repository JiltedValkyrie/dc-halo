"""Native OpenCE session core fixtures. No network, assets or gameplay proof."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

from tools.net import opence_session as reference

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class SessionCore(unittest.TestCase):
    def run_core(self, flags=(), vectors=False):
        if not CC:
            self.skipTest("needs a host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "opence_session.exe"
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                            "-I", str(ROOT / "src"), str(ROOT / "src/net/copyleft/opence_session.c"),
                            str(ROOT / "tests/opence_session_test.c"), "-o", str(exe)],
                           check=True, timeout=60)
            run = subprocess.run([str(exe), *(["--vectors"] if vectors else [])],
                                 capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        return run.stdout

    def test_strict_stream_settings_and_loader_gates(self):
        output = self.run_core()
        self.assertIn("opence_session: 0 failures", output)
        print(output.strip())

    def test_dc_math_flags(self):
        self.assertIn("opence_session: 0 failures", self.run_core(
            ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]))

    def test_requests_match_proven_python_codec(self):
        vectors = {name: bytes.fromhex(value) for name, value in
                   (line.split() for line in self.run_core(vectors=True).splitlines())}
        self.assertEqual(vectors, {
            "join": reference.encode_join("DCE", bytes(range(16))),
            "settings": reference.encode_settings_request("DCE", 1),
            "player": reference.encode_player("Spike", 1),
            "precache": reference.frame(19, b"levels\\test\\bloodgulch\\bloodgulch".ljust(256, b"\0")),
            "start": reference.frame(17, struct.pack("!h", 1)),
            "loaded": reference.frame(24, bytes(4)),
        })

    def test_explicit_mp_opt_in_not_mistaken_for_dn_transport(self):
        self.assertNotIn("opence_session", (ROOT / "Makefile").read_text())
        mk = (ROOT / "mk/mp.mk").read_text()
        self.assertIn("MP_OPENCE ?= 0", mk)
        self.assertRegex(mk, r"ifeq \(\$\(MP_OPENCE\),1\)\nMP_ONLY_OBJS \+=[^\n]*opence_session\.o")
        source = (ROOT / "src/net/copyleft/opence_session.c").read_text()
        for forbidden in ["malloc(", "calloc(", "realloc(", "socket(", "recv(", "send(", "sleep("]:
            self.assertNotIn(forbidden, source)


if __name__ == "__main__":
    unittest.main()
