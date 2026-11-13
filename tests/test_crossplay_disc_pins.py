"""Crossplay image official servers file: packaged from XP_OFFICIAL_PINS_FILE, missing, refused,
already staged. Fake invites only; the shared asset stage is never changed."""
import os
from pathlib import Path
import shlex
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/net"))
import prepare_crossplay_pins as pins
MKDCDISC = os.environ.get("MKDCDISC")
TOOL = [sys.executable, str(ROOT / "tools/net/prepare_crossplay_pins.py")]
GOOD = ("0123456789abcdef" * 4 + "\tOfficial One\r\n" + "fedcba9876543210" * 4 + "\tOfficial Two\r\n").encode()


class DiscPins(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.source, self.output = self.tmp / "assets", self.tmp / "build"
        self.source.mkdir()
        self.sentinel = self.source / "image.bin"
        self.sentinel.write_bytes(b"unchanged")
        self.file = self.tmp / "private" / "xppins-live.cfg"
        self.file.parent.mkdir()
        self.file.write_bytes(GOOD)

    def assert_source_untouched(self):
        self.assertEqual(sorted(p.name for p in self.source.iterdir()), sorted([self.sentinel.name] + [p.name for p in self.source.glob(pins.NAME)]))
        self.assertEqual(self.sentinel.read_bytes(), b"unchanged")

    def test_file_goes_to_build_output_byte_for_byte(self):
        args = pins.disc_args(self.source, self.output, self.file)
        self.assertEqual(args, ["-f", str(self.output / "XPPINS.CFG")])
        self.assertEqual(Path(args[1]).read_bytes(), GOOD)
        self.assert_source_untouched()

    def test_no_file_warns_once_and_adds_nothing(self):
        run = subprocess.run(TOOL + ["--disc", str(self.source), str(self.output), "--pins", ""], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(run.stdout.strip(), "")
        self.assertEqual(len(run.stderr.strip().splitlines()), 1)
        self.assertIn("no official crossplay servers", run.stderr)
        self.assertFalse(self.output.exists())

    def test_stale_staged_file_with_no_pins_setting_is_refused_from_the_cli(self):
        (self.source / "XPPINS.CFG").write_bytes(GOOD)
        run = subprocess.run(TOOL + ["--disc", str(self.source), str(self.output), "--pins", ""], capture_output=True, text=True)
        self.assertEqual(run.returncode, 1)
        self.assertEqual(run.stdout, "")
        self.assertIn("XP_OFFICIAL_PINS_FILE is unset", run.stderr)
        self.assertNotIn("0123456789abcdef", run.stderr)
        self.assertFalse(self.output.exists())
        self.assertEqual((self.source / "XPPINS.CFG").read_bytes(), GOOD)

    def test_named_file_absent_fails(self):
        with self.assertRaisesRegex(ValueError, "names no file"):
            pins.disc_args(self.source, self.output, self.tmp / "absent.cfg")
        self.assertFalse(self.output.exists())

    def test_bad_file_fails_without_writing(self):
        self.file.write_bytes(GOOD.upper())
        run = subprocess.run(TOOL + ["--disc", str(self.source), str(self.output), "--pins", str(self.file)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 1)
        self.assertEqual(run.stdout, "")
        self.assertIn("line 1", run.stderr)
        self.assertNotIn("0123456789ABCDEF", run.stderr)
        self.assertFalse(self.output.exists())

    def test_staged_file_is_checked_and_not_added_twice(self):
        (self.source / "XPPINS.CFG").write_bytes(GOOD)
        self.assertEqual(pins.disc_args(self.source, self.output, self.file), [])
        with self.assertRaisesRegex(ValueError, "XP_OFFICIAL_PINS_FILE is unset"):   # networking C8: a stale staged file is refused, never shipped
            pins.disc_args(self.source, self.output, None)
        self.assertEqual((self.source / "XPPINS.CFG").read_bytes(), GOOD)   # refused, not deleted
        self.file.write_bytes(GOOD[:79])   # line 1 alone: valid, but not the staged file
        with self.assertRaisesRegex(ValueError, "differs"):
            pins.disc_args(self.source, self.output, self.file)
        (self.source / "XPPINS.CFG").write_bytes(b"not pins")
        with self.assertRaisesRegex(ValueError, "staged"):
            pins.disc_args(self.source, self.output, None)
        with self.assertRaisesRegex(ValueError, "staged"):
            pins.disc_args(self.source, self.output, self.file)
        self.assertEqual((self.source / "XPPINS.CFG").read_bytes(), b"not pins")
        self.assertFalse(self.output.exists())

    def test_cli_check_and_example(self):
        run = subprocess.run(TOOL + ["--check", str(ROOT / "config/xppins.example.cfg")], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertIn("2 official servers", run.stdout)
        run = subprocess.run(TOOL + ["--disc", str(self.source), str(self.output), "--pins", str(self.file)], capture_output=True, text=True, check=True)
        self.assertEqual(run.stdout.strip(), "-f " + str(self.output / "XPPINS.CFG"))

    def test_example_is_placeholder(self):
        example = pins.parse((ROOT / "config/xppins.example.cfg").read_bytes())
        for invite, _ in example:
            self.assertEqual(invite[32:], "0" * 32, "placeholder token only")
            self.assertEqual(len(set(invite[:32])), 1, "placeholder key hash only")

    def test_the_repo_default_pins_file_is_the_official_servers_and_valid(self):
        # her ruling 2026-11-13: config/xppins.cfg ships in the repo so every player's own build has the official servers
        rows = pins.parse((ROOT / "config/xppins.cfg").read_bytes())
        self.assertEqual([name for _, name in rows], ["Dreamcast BBA", "Dreamcast 56k 1", "Dreamcast 56k 2", "Dreamcast 56k 3"])

    def test_config_key_documented_and_ignored(self):
        self.assertIn("\nXP_OFFICIAL_PINS_FILE=\n", (ROOT / "config/paths.example.cfg").read_text(encoding="utf8"))
        self.assertIn("XP_OFFICIAL_PINS_FILE", (ROOT / "docs/BUILD.md").read_text(encoding="utf8"))
        make = (ROOT / "mk/mp.mk").read_text(encoding="utf8")
        self.assertIn("XP_OFFICIAL_PINS_FILE ?= $(or $(shell sed -n 's/^XP_OFFICIAL_PINS_FILE=//p' config/config.local", make)
        self.assertIn("$(wildcard config/xppins.cfg))", make)   # her ruling 2026-11-13: the repo's own file is the default
        ignored = subprocess.run(["git", "check-ignore", "-q", "config/config.local"], cwd=ROOT)
        self.assertEqual(ignored.returncode, 0)

    @unittest.skipUnless(MKDCDISC, "set MKDCDISC for the synthetic disc check")
    def test_mkdcdisc_places_exact_file_at_iso_root(self):
        # Tiny synthetic program, never a game image and never booted.
        boot = self.tmp / "boot.bin"
        boot.write_bytes(bytes(32))
        image = self.tmp / "fixture.gdi"
        subprocess.run([MKDCDISC, "-b", str(boot), "-D", str(self.source),
                        *pins.disc_args(self.source, self.output, self.file), "-o", str(image),
                        "--gdi-truncate", "--gdi-sector-size", "2048"], capture_output=True, check=True)
        tracks = [shlex.split(line) for line in image.read_text().splitlines()[1:]]
        track = next(row for row in tracks if row[2:4] == ["4", "2048"] and int(row[1]) >= 45000)
        session_lba = int(track[1])
        iso = (image.parent / track[4]).read_bytes()
        pvd = iso[16 * 2048:17 * 2048]
        root_lba = struct.unpack_from("<I", pvd, 158)[0]
        root_size = struct.unpack_from("<I", pvd, 166)[0]
        root = iso[(root_lba - session_lba) * 2048:][:root_size]
        found, cursor = [], 0
        while cursor < len(root):
            size = root[cursor]
            if not size:
                cursor = (cursor // 2048 + 1) * 2048
                continue
            record = root[cursor:cursor + size]
            if record[33:33 + record[32]].split(b";")[0] == b"XPPINS.CFG":
                lba, length = struct.unpack_from("<I", record, 2)[0], struct.unpack_from("<I", record, 10)[0]
                found.append(iso[(lba - session_lba) * 2048:][:length])
            cursor += size
        self.assertEqual(found, [GOOD])


if __name__ == "__main__":
    unittest.main()
