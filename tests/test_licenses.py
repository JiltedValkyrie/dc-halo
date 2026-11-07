"""S2-9: every image carries current notices, every linked third-party input maps to a manifest entry. No compile."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import make_licenses as M  # noqa: E402
import verify_build_inputs as V  # noqa: E402


def text(kind):
    return M.licenses_text(kind).decode("utf-8")


class Texts(unittest.TestCase):
    def test_each_kind_holds_its_texts(self):
        for needle, kinds in (("Mbed TLS", ("mp", "crossplay")), ("Monocypher", ("mp", "crossplay")), ("KallistiOS", ("campaign", "mp", "crossplay")),
                              ("SIL OPEN FONT LICENSE", ("campaign", "mp", "crossplay")), ("newlib", ("campaign", "mp", "crossplay")),
                              ("GNU AFFERO GENERAL PUBLIC LICENSE", ("crossplay",)), ("Version 3, 29 June 2007", ("crossplay",)),
                              ("Lin Wei", ("crossplay",))):
            for kind in ("campaign", "mp", "crossplay"):
                self.assertEqual(needle in text(kind), kind in kinds, (needle, kind))

    def test_every_manifest_text_exists(self):
        for e in M.manifest()["entries"]:
            self.assertTrue((ROOT / e["text"]).is_file(), e["text"])

    def test_notices_file_is_current(self):
        self.assertEqual((ROOT / "THIRD_PARTY_NOTICES.md").read_text(encoding="utf-8").replace("\r\n", "\n"), M.notices_text())


class Disc(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.d = Path(tmp.name)

    def test_kind_follows_the_stage(self):
        self.assertEqual(M.disc_kind(self.d), "campaign")
        (self.d / "bloodgulch").mkdir()
        (self.d / "bloodgulch/mpgame.bin").write_bytes(b"x")
        self.assertEqual(M.disc_kind(self.d), "mp")
        self.assertEqual(M.disc_kind(self.d, True), "crossplay")

    def test_missing_stale_and_current(self):
        self.assertIn("missing", M.problems(self.d)[0])
        M.write(self.d)
        self.assertEqual(M.problems(self.d), [])
        (self.d / "LICENSES.TXT").write_bytes(b"old")
        self.assertIn("stale", M.problems(self.d)[0])

    def test_licenses_do_not_name_a_commit(self):
        M.write(self.d, commit="f" * 40)
        self.assertNotIn(b"f" * 40, (self.d / "LICENSES.TXT").read_bytes())
        self.assertFalse((self.d / "SOURCE.TXT").exists())

    def test_crossplay_carries_source(self):
        M.write(self.d)
        self.assertTrue(any("LICENSES" in p or "SOURCE" in p for p in M.problems(self.d, True)))
        M.write(self.d, True, "a" * 40)
        self.assertEqual(M.problems(self.d, True), [])
        source = (self.d / "SOURCE.TXT").read_text()
        for needle in ("a" * 40, "899219cc0a14b03bc12f0517a1e9ee4c37158af8", "396e6958dc8c", "a693af691945"):
            self.assertIn(needle, source)
        self.assertTrue(M.problems(self.d, False))   # crossplay files on a default disc
        M.write(self.d)
        self.assertFalse((self.d / "SOURCE.TXT").exists())

    def test_verify_refuses_through_its_main(self):
        original = V.check
        V.check = lambda *a, **k: ([], [])
        self.addCleanup(setattr, V, "check", original)
        self.assertEqual(V.main(["v", str(self.d)]), 1)
        M.write(self.d)
        self.assertEqual(V.main(["v", str(self.d)]), 0)
        self.assertEqual(V.main(["v", str(self.d), "--crossplay", "1"]), 1)
        self.assertEqual(V.main(["v", str(self.d), "--gallery-only"]), 0)


class Links(unittest.TestCase):
    def dry(self, *args):
        env = dict(os.environ, KOS_BASE=os.environ.get("KOS_BASE", "/nokos"), HALO2_XISO="/noxiso", OPENCE_SOURCE="/noopence")
        run = subprocess.run([shutil.which("make"), "-n", "-B", f"PYTHON={Path(sys.executable).as_posix()}", "SH4ZAM_LIB=tools/sh4zam_lib.mk", "PROFILE_BAKED=1", *args],
                             cwd=ROOT, env=env, capture_output=True, text=True, timeout=300)
        self.assertEqual(run.returncode, 0, run.stderr[-800:])
        return run.stdout

    def test_every_linked_input_has_an_entry(self):
        if not shutil.which("make"):
            self.skipTest("needs make")
        for kind, args in (("campaign", ["disc"]), ("mp", ["mp-elf"]), ("crossplay", ["mp-elf", "MP_OPENCE=1", "MP_CHUPATHINGY=1"])):
            out = self.dry(*args)
            entries = [e for e in M.manifest()["entries"] if kind in e["images"]]
            covered = {link for e in entries for link in e["links"]}
            for folder in set(re.findall(r"third_party/([A-Za-z0-9_.-]+)/[^\s\"]*\.(?:c|cpp|s|S|a|o)\b", out)):
                self.assertIn(folder, covered, (kind, folder))
            for lib in set(re.findall(r"(?<=\s)-l([A-Za-z0-9_+]+)", out)):
                self.assertTrue(lib in ("gcc", "stdc++", "supc++") or "-l" + lib in covered, (kind, lib))
            for mark in ("libdirectory-tls.a", "ikcp.o", "directory_monocypher.o"):
                if re.search(rf"\s\S*{re.escape(mark)}", out):
                    self.assertIn(mark, covered, kind)

    def test_default_mp_lists_no_crossplay_entry_and_rules_write_the_file(self):
        make = (ROOT / "Makefile").read_text(encoding="utf-8") + (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
        self.assertEqual(make.count("tools/make_licenses.py"), 2)
        self.assertNotIn("kcp", M.licenses_text("mp").decode().lower().split("=" * 72)[0])


if __name__ == "__main__":
    unittest.main()
