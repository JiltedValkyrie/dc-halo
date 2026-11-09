"""S2-2, S2-3, S3-31: a clean MP build finds OPENCE_SOURCE, says plainly when the pin is missing, and orders its generated headers. No compile."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

from tools.net.prepare_directory_crypto import prepare as crypto_prepare
from tools.net.prepare_directory_tls import prepare as tls_prepare

ROOT = Path(__file__).resolve().parents[1]


class Setup(unittest.TestCase):
    def test_powershell_exports_the_key(self):
        text = (ROOT / "tools/build-game.ps1").read_text(encoding="utf-8")
        exported = re.search(r"\^\(([A-Z0-9_|]+)\)=\(\.\+\)\$", text)
        self.assertIn("OPENCE_SOURCE", exported[1].split("|"))

    def test_make_reads_config_local_only_when_unset(self):
        make = shutil.which("make")
        if not make:
            self.skipTest("needs make")
        line = next(l for l in (ROOT / "mk/directory.mk").read_text(encoding="utf-8").splitlines() if l.startswith("OPENCE_SOURCE ?="))
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "config").mkdir()
            (Path(tmp) / "config/config.local").write_text("OTHER=1\nOPENCE_SOURCE=/from/config\n")
            (Path(tmp) / "Makefile").write_text(line + "\nshow:\n\t@echo [$(OPENCE_SOURCE)]\n")
            env = {k: v for k, v in os.environ.items() if k != "OPENCE_SOURCE"}
            run = lambda e: subprocess.run([make, "-s", "show"], cwd=tmp, env=e, capture_output=True, text=True, check=True).stdout.strip()
            self.assertEqual(run(env), "[/from/config]")
            self.assertEqual(run(dict(env, OPENCE_SOURCE="/from/env")), "[/from/env]")

    def test_missing_pin_names_the_fetch(self):
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "clone"
            source.mkdir()
            subprocess.run(["git", "init", "-q", str(source)], check=True)
            for prepare in (tls_prepare, crypto_prepare):
                with self.assertRaises(SystemExit) as caught:
                    prepare(source, Path(tmp) / prepare.__module__)
                self.assertIn("fetch origin 899219cc", str(caught.exception))
                self.assertFalse((Path(tmp) / prepare.__module__).exists())

    def test_tunnel_objects_wait_for_generated_monocypher(self):
        text = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
        for obj in ("build/mp/xp_tunnel.o", "build/mp/xp_route_kos.o"):
            rule = next(l for l in text.splitlines() if l.startswith(obj + ":"))
            self.assertIn("$(DIRECTORY_NATIVE)/directory_native_crypto.c", rule, obj)

    def test_docs_name_the_requirement(self):
        self.assertIn("899219cc", (ROOT / "docs/MULTIPLAYER_BUILD.md").read_text(encoding="utf-8"))
        self.assertNotRegex((ROOT / "config/paths.example.cfg").read_text(encoding="utf-8"), r"(?m)^# OpenCE.*Optional\.$")


if __name__ == "__main__":
    unittest.main()
