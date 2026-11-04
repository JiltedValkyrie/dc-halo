"""Production pthread/Windows worker: bounded sleeps, unchanged hashes/lifetime.

Synthetic I/O only; these checks do not establish KOS latency/responsiveness.
"""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
import zlib

from tests.test_pvp_manifest import MAP, make_stage
from tests.test_opence_stage import files, provision, MAP as NATIVE_MAP
from tools.net import pvp_manifest as manifest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


@unittest.skipUnless(CC, "needs host compiler")
class WorkerScheduling(unittest.TestCase):
    def compile(self, root, harness, native, verbose, flags=()):
        exe = root / f"worker-{native}-{verbose}.exe"
        sources = [ROOT / "tests" / harness, ROOT / "src/net/mp_data_kos.c",
                   ROOT / "src/net/net_manifest_io.c", ROOT / "src/map.c"]
        if native:
            sources += [ROOT / "src/net/opence_content_kos.c", ROOT / "src/net/opence_content.c"]
        subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-D_POSIX_C_SOURCE=200809L", "-DDCE_MULTIPLAYER=1", f"-DDCE_OPENCE={native}",
                        f"-DSERIAL_VERBOSE={verbose}", "-DMP_DATA_ROOT=mp_data_test_root()",
                        "-I", str(ROOT / "tests/fixtures/mp_data_kos"), "-I", str(ROOT / "src"),
                        *flags, *map(str, sources), "-pthread", "-o", str(exe)], check=True, timeout=60)
        return exe

    def test_dc_sleep_bound_cancel_and_crc_all_build_modes(self):
        with tempfile.TemporaryDirectory(prefix="mp-worker-scheduling-") as td:
            root = Path(td)
            make_stage(root, {"weapons.bin": bytes(range(256)) * 641})
            boot = bytes(range(251)) * 793
            (root / "1ST_READ.BIN").write_bytes(boot)
            output = manifest.build(root, MAP)
            expected_build = zlib.crc32(b"DCV1" + struct.pack("<I", len(boot)), zlib.crc32(boot))
            expected_map = manifest.HEADER.unpack_from(output.read_bytes())[3]
            for native in (0, 1):
                for verbose in (0, 1):
                    with self.subTest(native=native, verbose=verbose):
                        exe = self.compile(root, "mp_data_worker_test.c", native, verbose, ("-DDISCIO_REAL=1",))
                        result = subprocess.run([str(exe), str(root), f"{expected_build:08x}", f"{expected_map:08x}"],
                                                capture_output=True, text=True, timeout=30)
                        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                        self.assertIn("mp_data_worker: 0 failures; joins=9", result.stdout)
                        print(result.stdout.splitlines()[-1])

    def test_native_worker_lifecycle_remains_unchanged(self):
        with tempfile.TemporaryDirectory(prefix="mp-native-scheduling-") as td:
            root = Path(td); folder = files(root); provision(folder); manifest.build(root, NATIVE_MAP)
            for verbose in (0, 1):
                with self.subTest(verbose=verbose):
                    exe = self.compile(root, "opence_content_worker_test.c", 1, verbose)
                    result = subprocess.run([str(exe), str(root)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertIn("opence_content_worker: 0 failures; joins=8", result.stdout)
                    print(result.stdout.splitlines()[-1])


if __name__ == "__main__":
    unittest.main()
