"""Official servers file (XPPINS.CFG): the game's parser (src/net/crossplay_official.c, through
tests/crossplay_official_test.c under the address sanitizer) and the build's check
(tools/net/prepare_crossplay_pins.py) take the same files the same way. Fake invites only."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/net"))
import prepare_crossplay_pins as pins
CC = shutil.which(os.environ.get("CC", "gcc"))

A = "0123456789abcdef" * 4
B = "fedcba9876543210" * 4
C = "13579bdf02468ace" * 4
D = "02468ace13579bdf" * 4
E = "9" * 64


def lines(*rows, end="\n", last=True):
    text = end.join(f"{i}\t{n}" for i, n in rows)
    return (text + (end if last else "")).encode()


# (case, file bytes, pins expected or None for refused)
CASES = [
    ("good", lines((A, "Halo DCE TEST 1"), (B, "Halo DCE TEST 2"), (C, "Halo DCE TEST 3")),
     [(A, "Halo DCE TEST 1"), (B, "Halo DCE TEST 2"), (C, "Halo DCE TEST 3")]),
    ("one line", lines((A, "x")), [(A, "x")]),
    ("crlf", lines((A, "One"), (B, "Two"), end="\r\n"), [(A, "One"), (B, "Two")]),
    ("no final newline", lines((A, "One"), (B, "Two"), last=False), [(A, "One"), (B, "Two")]),
    ("four lines, longest file", lines(*[(x, "N" * 15) for x in (A, B, C, D)], end="\r\n"), [(x, "N" * 15) for x in (A, B, C, D)]),
    ("five lines", lines(*[(x, "N") for x in (A, B, C, D, E)]), None),
    ("uppercase hex", lines((A.upper(), "One")), None),
    ("not hex", lines((A[:-1] + "g", "One")), None),
    ("short invite", lines((A[:-1], "One")), None),
    ("long invite", lines((A + "0", "One")), None),
    ("name 16", lines((A, "N" * 16)), None),
    ("empty name", lines((A, "")), None),
    ("tab in name", lines((A, "On\te")), None),
    ("not ascii name", (A + "\tCafé\n").encode(), None),
    ("nul in name", (A + "\tOn\0e\n").encode(), None),
    ("space not tab", (A + " One\n").encode(), None),
    ("blank line", lines((A, "One")) + b"\n" + lines((B, "Two")), None),
    ("trailing blank line", lines((A, "One")) + b"\n", None),
    ("empty file", b"", None),
    ("only newline", b"\n", None),
    ("lone cr at end", (A + "\tOne\r").encode(), None),
    ("cr inside line", (A + "\tOn\re\n").encode(), None),
    ("repeated key hash", lines((A, "One"), (A[:32] + B[32:], "Two")), None),
    ("bad second line", lines((A, "One"), (B[:10], "Two")), None),
    ("over size", lines(*[(x, "N" * 15) for x in (A, B, C, D)], end="\r\n") + b"x", None),
]


def python_pins(data):
    try:
        return pins.parse(data)
    except ValueError:
        return None


class Rules(unittest.TestCase):
    def test_python_check(self):
        for case, data, want in CASES:
            with self.subTest(case=case):
                self.assertEqual(python_pins(data), want)

    def test_limits_match_the_game(self):
        header = (ROOT / "src/net/crossplay_official.h").read_text(encoding="utf8")
        for name, value in (("PIN_MAX", pins.PIN_MAX), ("NAME_MAX", pins.NAME_MAX), ("HASH_HEX", pins.HASH_HEX), ("INVITE_HEX", pins.INVITE_HEX)):
            self.assertIn(f"#define CROSSPLAY_OFFICIAL_{name} {value}u", header)
        self.assertEqual(pins.FILE_MAX, 328)
        self.assertEqual(len(CASES[4][1]), pins.FILE_MAX)

    def test_errors_never_echo_an_invite(self):
        for case, data, want in CASES:
            if want is None and data:
                with self.subTest(case=case):
                    with self.assertRaises(ValueError) as e:
                        pins.parse(data)
                    self.assertNotIn(A[:16], str(e.exception))

    def test_no_invite_in_source(self):
        """Deployment identity lives in the disc file only: no 64-hex literal in the game's crossplay sources."""
        import re
        for path in sorted((ROOT / "src/net").glob("crossplay_*")):
            text = path.read_text(encoding="utf8")
            self.assertIsNone(re.search(r'"[0-9a-f]{64}"', text), path.name)
            self.assertIsNone(re.search(r'[0-9a-f]{64}', text), path.name + ": a bare 64-hex literal (networking C15: quotes are not the only way in)")


@unittest.skipUnless(CC, "requires host C compiler")
class GameParser(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix="crossplay-official-")
        cls.dir = Path(cls.tmp.name)
        cls.exe = cls.dir / "official.exe"
        flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if host_cc.sanitizer_supported() else []   # no libasan here: the same parser tests, unsanitized
        subprocess.run([host_cc.cc_for(flags, CC), "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O1", "-g", *flags,
                        "-I", str(ROOT / "src/net"), str(ROOT / "tests/crossplay_official_test.c"),
                        str(ROOT / "src/net/crossplay_official.c"), "-o", str(cls.exe)],
                       check=True, capture_output=True, text=True, timeout=120)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_driver(self, mode, path):
        out = subprocess.run([str(self.exe), mode, str(path)], capture_output=True, text=True, timeout=30)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        rows = out.stdout.splitlines()
        count = int(rows[0].split("=")[1])
        got = [tuple(r.split(" ", 3)[2:]) for r in rows[1:]]
        self.assertEqual(len(got), count)
        return got or None

    def test_same_answer_as_build_check(self):
        for i, (case, data, want) in enumerate(CASES):
            path = self.dir / f"case{i}.cfg"
            path.write_bytes(data)
            for mode in ("parse", "load"):
                with self.subTest(case=case, mode=mode):
                    self.assertEqual(self.run_driver(mode, path), want)

    def test_missing_file_is_no_official_server(self):
        self.assertIsNone(self.run_driver("load", self.dir / "absent.cfg"))


if __name__ == "__main__":
    unittest.main()
