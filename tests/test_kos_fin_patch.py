"""F-MP-CONSOLE-FIN: the KOS net_tcp.c patch still fits the checked out KOS, and only the MP link carries it."""
import os
from tests.opence_path import config_value
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
PATCH = ROOT / "tools" / "kos-patches" / "net_tcp-early-fin.patch"


class KosFinPatch(unittest.TestCase):
    def test_the_rule(self):
        text = PATCH.read_text()
        self.assertIn("seq + sz != s->data.rcv.nxt", text)
        self.assertEqual(sum(line.startswith("+") and not line.startswith("+++") for line in text.splitlines()), 9)

    def test_only_the_mp_link(self):
        self.assertIn("build/mp/kos_net_tcp.o", (ROOT / "mk" / "mp.mk").read_text())
        self.assertNotIn("kos_net_tcp", (ROOT / "Makefile").read_text())

    def test_applies_to_kos(self):
        kos = config_value("KOS_BASE")
        source = Path(kos) / "kernel" / "net" / "net_tcp.c" if kos else None
        if not source or not source.exists():
            self.skipTest("no KOS checkout")
        with tempfile.TemporaryDirectory() as tmp:
            copy = Path(tmp) / "net_tcp.c"
            copy.write_bytes(source.read_bytes())
            patch = host_cc.find_patch()
            if not patch:
                self.skipTest("GNU patch not found (PATH, MSYS2 or Git for Windows usr/bin)")
            subprocess.run([patch, "-s", str(copy), str(PATCH)], check=True)
            self.assertIn(b"seq + sz != s->data.rcv.nxt", copy.read_bytes())


if __name__ == "__main__":
    unittest.main()
