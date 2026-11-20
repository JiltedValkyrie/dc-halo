"""Crossplay image trust anchor: missing, already staged, and corrupt inputs. Since 2026-11-19 the game list is plain HTTP and no game code reads XPLISTCA.DER;
the packaging step (tools/net/prepare_crossplay_ca.py) is unchanged and still tested here until it is removed."""
import hashlib
import os
from pathlib import Path
import shlex
import subprocess
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/net"))
import prepare_crossplay_ca as ca
MKDCDISC = os.environ.get("MKDCDISC")


class DiscAnchor(unittest.TestCase):
    def test_the_list_no_longer_reads_the_anchor(self):
        for name in ("crossplay_provider.c", "crossplay_plain.c", "crossplay_warthog.c"):
            self.assertNotIn("XPLISTCA", (ROOT / "src/net" / name).read_text(encoding="utf8"), name)

    def test_missing_anchor_adds_pinned_file_without_editing_assets(self):
        with tempfile.TemporaryDirectory() as tmp:
            source, output = Path(tmp) / "assets", Path(tmp) / "build"
            source.mkdir()
            sentinel = source / "image.bin"
            sentinel.write_bytes(b"unchanged")
            args = ca.disc_args(source, output)
            self.assertEqual(args, ["-f", str(output / "XPLISTCA.DER")])
            der = Path(args[1]).read_bytes()
            self.assertEqual(hashlib.sha256(der).hexdigest(), ca.ROOT_SHA256)
            self.assertLessEqual(len(der), ca.MAX_ANCHOR)
            self.assertEqual(list(source.iterdir()), [sentinel])
            self.assertEqual(sentinel.read_bytes(), b"unchanged")

    def test_existing_pin_is_not_added_twice(self):
        with tempfile.TemporaryDirectory() as tmp:
            source, output = Path(tmp) / "assets", Path(tmp) / "build"
            source.mkdir()
            cert = ca.stage(source)
            self.assertEqual(ca.disc_args(source, output), [])
            self.assertEqual(cert.read_bytes(), ca.anchor())
            self.assertFalse(output.exists())

    def test_unexpected_staged_certificate_fails_without_overwriting_it(self):
        with tempfile.TemporaryDirectory() as tmp:
            source, output = Path(tmp) / "assets", Path(tmp) / "build"
            source.mkdir()
            cert = source / "XPLISTCA.DER"
            cert.write_bytes(b"wrong root")
            with self.assertRaisesRegex(ValueError, "does not match"):
                ca.disc_args(source, output)
            self.assertEqual(cert.read_bytes(), b"wrong root")
            self.assertFalse(output.exists())

    def test_cli_emits_only_disc_arguments_and_keeps_legacy_stage_mode(self):
        with tempfile.TemporaryDirectory() as tmp:
            source, output = Path(tmp) / "assets", Path(tmp) / "build"
            source.mkdir()
            command = [sys.executable, str(ROOT / "tools/net/prepare_crossplay_ca.py")]
            run = subprocess.run(command + ["--disc", str(source), str(output)],
                                 capture_output=True, text=True, check=True)
            self.assertEqual(run.stdout.strip(), "-f " + str(output / "XPLISTCA.DER"))
            run = subprocess.run(command + [str(source)],
                                 capture_output=True, text=True, check=True)
            self.assertEqual(run.stdout.strip(), str(source / "XPLISTCA.DER"))
            run = subprocess.run(command + ["--disc", str(source), str(output)],
                                 capture_output=True, text=True, check=True)
            self.assertEqual(run.stdout.strip(), "")

    @unittest.skipUnless(MKDCDISC, "set MKDCDISC for the synthetic disc check")
    def test_mkdcdisc_places_exact_anchor_at_iso_root(self):
        # Tiny synthetic program, never a game image and never booted.
        with tempfile.TemporaryDirectory() as tmp:
            source, output = Path(tmp) / "assets", Path(tmp) / "build"
            source.mkdir()
            boot = Path(tmp) / "boot.bin"
            boot.write_bytes(bytes(32))
            image = Path(tmp) / "fixture.gdi"
            subprocess.run([MKDCDISC, "-b", str(boot), "-D", str(source),
                            *ca.disc_args(source, output), "-o", str(image),
                            "--gdi-truncate", "--gdi-sector-size", "2048"],
                           capture_output=True, check=True)
            tracks = [shlex.split(line) for line in image.read_text().splitlines()[1:]]
            track = next(row for row in tracks if row[2:4] == ["4", "2048"] and int(row[1]) >= 45000)
            session_lba = int(track[1])
            iso = (image.parent / track[4]).read_bytes()
            pvd = iso[16 * 2048:17 * 2048]
            self.assertEqual(pvd[1:6], b"CD001")
            # Root records use absolute LBAs; this track starts at session_lba.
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
                name = record[33:33 + record[32]].split(b";")[0]
                if name == b"XPLISTCA.DER":
                    lba, length = struct.unpack_from("<I", record, 2)[0], struct.unpack_from("<I", record, 10)[0]
                    found.append(iso[(lba - session_lba) * 2048:][:length])
                cursor += size
            self.assertEqual(found, [ca.anchor()])


if __name__ == "__main__":
    unittest.main()
