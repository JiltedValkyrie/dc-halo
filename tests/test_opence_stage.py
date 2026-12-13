"""Real staged I/O and exclusive provisioning; no network/readiness acceptance."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
from unittest import mock
import zlib

from tools.net import opence_content as content, opence_stage as stage, pvp_manifest as manifest
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
MAP = "bloodgulch"


def files(root):
    folder = root / MAP
    for path, data in {
        "map.bin": b"map", "mpgame.bin": b"game", "tagindex.bin": b"tag bytes",
        "weapons.bin": b"weapons bytes", "bsp/bloodgulch.dcc": b"collision",
    }.items():
        target = folder / path; target.parent.mkdir(parents=True, exist_ok=True); target.write_bytes(data)
    (root / "shared.bin").write_bytes(b"shared")
    (root / "1ST_READ.BIN").write_bytes(b"boot")
    return folder


def fixture(source, tags, weapons, info=None, definitions=None, map_name=None):
    return content.encode([(0x12340000, 0, b"bipd"), (0x12340001, 1, b"jpt!"), (0x12340002, 2, b"proj")],
                          [0x12340001], [(0x12340002, [0x12340001, content.NONE, content.NONE, content.NONE])],
                          [hashlib.sha256(x).digest() for x in (source, tags, weapons)])


def provision(folder):
    source = b"synthetic source identity"
    (folder / stage.IDENTITY_NAME).write_bytes(stage.source_identity(source))
    (folder / stage.CONTENT_NAME).write_bytes(fixture(source, (folder / "tagindex.bin").read_bytes(),
                                                  (folder / "weapons.bin").read_bytes()))


def rehash_manifest(path, remove=None):
    data = path.read_bytes(); rows = [data[i:i+136] for i in range(16, len(data), 136)]
    if remove:
        rows = [r for r in rows if r.split(b"\0", 1)[0].decode() != remove]
    for i, row in enumerate(rows):
        rel = row.split(b"\0", 1)[0].decode()
        value = (path.parent.parent / rel).read_bytes()
        rows[i] = row[:128] + struct.pack("<II", len(value), zlib.crc32(value))
    payload = b"".join(rows)
    path.write_bytes(manifest.HEADER.pack(b"DPM1", 1, len(rows), zlib.crc32(payload),
                                         sum(struct.unpack_from("<I", row, 128)[0] for row in rows)) + payload)


class Provisioning(unittest.TestCase):
    def test_exclusive_order_and_independent_identity(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); disc = root / "disc"; disc.mkdir(); folder = files(disc)
            source = root / "source.map"; source.write_bytes(b"native private bytes")
            info = root / "weapons.json"; info.write_text("{}")
            with mock.patch.object(content, "export", side_effect=fixture):
                receipt = stage.build(disc, MAP, source, info)
                with self.assertRaisesRegex(ValueError, "already exists"):
                    stage.build(disc, MAP, source, info)
            identity = stage.IDENTITY.unpack((folder / stage.IDENTITY_NAME).read_bytes())
            self.assertEqual(identity, (b"OCID", 1, 48, source.stat().st_size, hashlib.sha256(source.read_bytes()).digest()))
            rows = (folder / manifest.MANIFEST_NAME).read_bytes()[16:]
            for name in (stage.CONTENT_NAME, stage.IDENTITY_NAME):
                self.assertIn(f"{MAP}/{name}".encode(), rows)
            self.assertEqual(receipt["source_sha256"], identity[-1].hex())
            self.assertFalse(any(disc.rglob("*.map")))

    def test_source_on_disc_failed_export_and_preexisting_outputs(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); disc = root / "disc"; disc.mkdir(); folder = files(disc)
            source = root / "source.map"; source.write_bytes(b"native")
            info = root / "weapons.json"; info.write_text("{}")
            with mock.patch.object(content, "export", side_effect=ValueError("bad source")):
                with self.assertRaisesRegex(ValueError, "bad source"):
                    stage.build(disc, MAP, source, info)
            self.assertFalse((folder / stage.CONTENT_NAME).exists())
            self.assertFalse((folder / stage.IDENTITY_NAME).exists())
            (folder / "source.map").write_bytes(b"private")
            with self.assertRaisesRegex(ValueError, "outside"):
                stage.build(disc, MAP, folder / "source.map", info)
            with self.assertRaisesRegex(ValueError, "do not belong"):
                stage.build(disc, MAP, source, info)


class RuntimeContent(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not CC:
            raise unittest.SkipTest("needs host C compiler")
        cls.temp = tempfile.TemporaryDirectory(prefix="opence-io-"); cls.addClassCleanup(cls.temp.cleanup)
        cls.exes = []
        for name, flags in (("strict", []), ("fast", ["-ffast-math", "-ffp-contract=fast"]),
                            ("sanitize", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])):
            if "-fsanitize=address,undefined" in flags and not host_cc.sanitizer_supported(CC):
                print("opence_stage: sanitize variant not built: " + host_cc.SANITIZER_REASON)   # the strict and fast variants still run every test
                continue
            exe = Path(cls.temp.name) / (name + ".exe")
            subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                            "-I", str(ROOT / "src"), str(ROOT / "tests/opence_content_io_test.c"),
                            str(ROOT / "src/net/opence_content.c"), str(ROOT / "src/net/net_manifest_io.c"),
                            "-o", str(exe)], check=True, timeout=60)
            cls.exes.append(exe)

    def run_c_any(self, args):
        codes = {subprocess.run([str(exe), *map(str, args)], capture_output=True, text=True, timeout=60).returncode for exe in self.exes}
        self.assertEqual(len(codes), 1)
        return codes.pop()

    def run_c(self, args, expect=0):
        results = []
        for exe in self.exes:
            result = subprocess.run([str(exe), *map(str, args)], capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, expect, result.stdout + result.stderr)
            results.append(result.stdout.strip())
        return results

    def test_sidecars_refuse_and_cancel_without_a_crash(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); folder = files(root); provision(folder); manifest.build(root, MAP)
            completed = self.run_c([root, MAP])
            count = int(completed[0].split("calls=")[1])
            for cancel_at in range(1, count + 1):
                self.run_c([root, MAP, cancel_at], 4)
            self.run_c([root, "../bloodgulch"], 2)
            for name in (stage.CONTENT_NAME, stage.IDENTITY_NAME, manifest.MANIFEST_NAME):
                path = folder / name; raw = path.read_bytes(); path.unlink()
                self.assertNotIn(self.run_c_any([root, MAP]), (0, 97, 98, 99), name)   # a missing one is a refusal
                path.write_bytes(raw[:7])
                self.assertIn(self.run_c_any([root, MAP]), (2, 3), name)   # as is a cut one
                path.write_bytes(raw)
            self.run_c([root, MAP])

    def test_the_console_checks_tag_and_weapon_bytes_on_join(self):
        # Restored with the SHA-256 of tagindex.bin and weapons.bin against OCCT's copies (opence_content_kos.c, B-1):
        # same length, other bytes = mismatch (3); the bytes back = accepted. map.bin is not read on join.
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); folder = files(root); provision(folder); manifest.build(root, MAP)
            for name in ("weapons.bin", "tagindex.bin"):
                path = folder / name; raw = path.read_bytes()
                path.write_bytes(b"X" * len(raw))
                self.assertEqual(self.run_c_any([root, MAP]), 3, name)
                path.write_bytes(raw)
            (folder / "map.bin").unlink()
            self.run_c([root, MAP])

    def test_image_step_refuses_what_the_console_stopped_checking(self):
        from tools.net import net_version
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); folder = files(root); provision(folder); output = manifest.build(root, MAP)
            net_version.check_map(root, MAP)
            weapons = folder / "weapons.bin"; original = weapons.read_bytes()
            weapons.write_bytes(b"X" * len(original))
            with self.assertRaises(net_version.VersionError):   # the manifest row
                net_version.check_map(root, MAP)
            raw = output.read_bytes(); rehash_manifest(output)
            with self.assertRaises(net_version.VersionError):   # a valid manifest cannot excuse the OCCT hash
                net_version.check_map(root, MAP)
            weapons.write_bytes(original); output.write_bytes(raw)
            net_version.check_map(root, MAP)
            (folder / stage.IDENTITY_NAME).unlink()
            with self.assertRaises(net_version.VersionError):   # one sidecar without the other
                net_version.check_map(root, MAP)

    def test_independent_source_record_and_sidecar_failure(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); folder = files(root); provision(folder); output = manifest.build(root, MAP)
            identity = folder / stage.IDENTITY_NAME; original = identity.read_bytes()
            changed = bytearray(original); changed[16] ^= 1; identity.write_bytes(changed); rehash_manifest(output)
            self.run_c([root, MAP], 3)
            identity.write_bytes(original)
            sidecar = folder / stage.CONTENT_NAME; changed = bytearray(sidecar.read_bytes()); changed[-1] ^= 1
            sidecar.write_bytes(changed); rehash_manifest(output)
            self.run_c([root, MAP], 3)

    def test_production_worker_single_slot_cancel_and_join(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); folder = files(root); provision(folder); manifest.build(root, MAP)
            exe = root / "worker.exe"
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-D_POSIX_C_SOURCE=200809L",
                            "-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=1", "-DSERIAL_VERBOSE=1", "-DMP_DATA_ROOT=mp_data_test_root()",
                            "-I", str(ROOT / "tests/fixtures/mp_data_kos"), "-I", str(ROOT / "src"),
                            str(ROOT / "tests/opence_content_worker_test.c"), str(ROOT / "src/net/mp_data_kos.c"),
                            str(ROOT / "src/net/opence_content_kos.c"), str(ROOT / "src/net/opence_content.c"),
                            str(ROOT / "src/net/net_manifest_io.c"),
                            str(ROOT / "src/map.c"), "-pthread", "-o", str(exe)], check=True, timeout=60)
            result = subprocess.run([str(exe), str(root)], capture_output=True, text=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            # Fake monotonic clock advances1000s at each read, deliberately trying
            # to flood diagnostics. Every worker must still cap progress at8.
            counts = []; current = None
            for line in result.stdout.splitlines():
                if line.startswith("MPDATA start"):
                    current = 0
                elif line.startswith("MPDATA progress"):
                    self.assertIsNotNone(current); current += 1
                elif line.startswith("MPDATA done"):
                    self.assertIsNotNone(current); counts.append(current); current = None
            self.assertEqual(len(counts), 6)
            self.assertTrue(all(n <= 8 for n in counts), counts)
            self.assertIn(8, counts)
            print(result.stdout.splitlines()[-1])


if __name__ == "__main__":
    unittest.main()
