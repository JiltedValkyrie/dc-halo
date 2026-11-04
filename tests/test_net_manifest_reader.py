"""Producer/actual C reader agreement and rejection using synthetic files only."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
import zlib

from tests.test_pvp_manifest import MAP, make_stage
from tools.net import pvp_manifest as manifest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class NetManifestReader(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not CC:
            raise unittest.SkipTest("needs a host compiler")
        cls.temp = tempfile.TemporaryDirectory(prefix="net-manifest-reader-")
        cls.addClassCleanup(cls.temp.cleanup)
        cls.exe = Path(cls.temp.name) / "reader.exe"
        subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                        str(ROOT / "tests/net_manifest_read_test.c"), str(ROOT / "src/net/net_manifest_io.c"),
                        "-o", str(cls.exe)], check=True)

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="net-map-data-")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.map_dir = make_stage(self.root)
        self.output = manifest.build(self.root, MAP)

    def run_reader(self, expect=0, name=MAP, cancel=None):
        args = [str(self.exe), str(self.root), name]
        if cancel is not None:
            args.append(str(cancel))
        result = subprocess.run(args, capture_output=True, text=True, timeout=20)
        self.assertEqual(result.returncode, expect, result.stdout + result.stderr)
        return int(result.stdout.split("crc=")[1][:8], 16)

    def rewrite_records(self, edit, refresh=True):
        raw = self.output.read_bytes()
        header = list(manifest.HEADER.unpack_from(raw))
        rows = [raw[i:i+136] for i in range(16, len(raw), 136)]
        edit(rows)
        data = b"".join(rows)
        if refresh:
            header[2] = len(rows)
            header[3] = zlib.crc32(data) & 0xFFFFFFFF
            header[4] = sum(struct.unpack_from("<I", r, 128)[0] for r in rows)
        self.output.write_bytes(manifest.HEADER.pack(*header) + data)

    def test_actual_files_match_producer_crc(self):
        expected = manifest.HEADER.unpack_from(self.output.read_bytes())[3]
        self.assertEqual(self.run_reader(), expected)

    def test_batched_read_requests_crc_eof_io_faults_and_cancel(self):
        exe = self.root / "io-faults.exe"
        subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-DDISCIO_REAL=1",
                        "-I", str(ROOT / "src"), str(ROOT / "tests/net_manifest_io_fault_test.c"),
                        "-o", str(exe)], check=True)
        result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("manifest_io_faults: 0 failures", result.stdout)

    def scoped_stage(self, name, **files):
        root = self.root / name
        make_stage(root)
        for rel, value in files.items():
            (root / rel.replace("__", ".")).write_bytes(value)
        return manifest.build(root, MAP)

    def test_out_of_scope_files_not_listed_and_do_not_change_map_crc(self):
        a = self.scoped_stage("a", gallery__pak=b"one", gallery_shadow_proxy__pak=b"one", scene__bin=b"one")
        b = self.scoped_stage("b", gallery__pak=b"two!", gallery_shadow_proxy__pak=b"two!", scene__bin=b"two!")
        self.assertEqual(a.read_bytes(), b.read_bytes())
        for name in (b"gallery.pak", b"gallery_shadow_proxy.pak", b"scene.bin"):
            self.assertNotIn(name, a.read_bytes())

    def test_in_scope_root_file_difference_changes_map_crc(self):
        a = self.scoped_stage("c", fonts__pak=b"one")
        b = self.scoped_stage("d", fonts__pak=b"two")
        self.assertNotEqual(manifest.HEADER.unpack_from(a.read_bytes())[3], manifest.HEADER.unpack_from(b.read_bytes())[3])

    def test_manifest_listing_out_of_scope_file_refused(self):
        for name in (b"gallery.pak", b"gallery_shadow_proxy.pak", b"scene.bin"):
            value = b"payload"
            (self.root / name.decode()).write_bytes(value)
            self.output.unlink()
            self.output = manifest.build(self.root, MAP)
            row = struct.pack("<128sII", name, len(value), zlib.crc32(value))
            self.rewrite_records(lambda rows: (rows.append(row), rows.sort()))
            self.run_reader(2)

    def test_network_match_turns_alternate_chief_off(self):
        source = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        body = source.split("int level_multiplayer_online(", 1)[1]
        self.assertIn("level_set_alt_chief(0);", body[:body.index("level_multiplayer_run")])

    def test_changed_file_same_size_rejected(self):
        path = self.map_dir / "weapons.bin"
        path.write_bytes(b"X" * path.stat().st_size)
        self.run_reader(3)

    def test_changed_collision_size_rejected(self):
        (self.map_dir / "bsp" / f"{MAP}.dcc").write_bytes(b"other")
        self.run_reader(3)

    def test_missing_file_rejected(self):
        (self.map_dir / "map.bin").unlink()  # own synthetic fixture
        self.run_reader(1)

    def test_valid_crc_does_not_allow_missing_required_record(self):
        self.rewrite_records(lambda rows: rows.__setitem__(slice(None), [r for r in rows if not r.startswith(f"{MAP}/weapons.bin\0".encode())]))
        self.run_reader(2)

    def test_traversal_rejected_before_open(self):
        self.rewrite_records(lambda rows: rows.__setitem__(0, b"../escape.bin\0".ljust(128, b"\0") + rows[0][128:]))
        self.run_reader(2)

    def test_other_map_record_rejected(self):
        self.rewrite_records(lambda rows: rows.__setitem__(0, b"bloodgulch/map.bin\0".ljust(128, b"\0") + rows[0][128:]))
        self.run_reader(2)

    def test_duplicate_record_rejected_even_with_correct_crc(self):
        self.rewrite_records(lambda rows: rows.insert(1, rows[0]))
        self.run_reader(2)

    def test_bad_record_crc_and_trailing_bytes_rejected(self):
        raw = self.output.read_bytes()
        changed = bytearray(raw)
        changed[8] ^= 1
        self.output.write_bytes(changed)
        self.run_reader(2)
        self.output.write_bytes(raw + b"trailing")
        self.run_reader(2)

    def test_nonzero_padding_and_unterminated_path_rejected(self):
        raw = self.output.read_bytes()
        changed = bytearray(raw)
        changed[16+127] = ord("a")
        self.output.write_bytes(changed)
        self.run_reader(2)
        changed[16:16+128] = b"a" * 128
        self.output.write_bytes(changed)
        self.run_reader(2)

    def test_cancel_mid_file_then_reopen(self):
        self.run_reader(4, cancel=3)
        self.run_reader()

    def test_boot_bytes_not_display_label_define_build(self):
        first = self.run_reader(name="--boot")
        (self.root / "1ST_READ.BIN").write_bytes(b"other executable")
        second = self.run_reader(name="--boot")
        self.assertNotEqual(first, second)
        (self.root / "1ST_READ.BIN").write_bytes(b"")
        self.run_reader(2, name="--boot")

    @unittest.skipUnless(os.name == "nt", "worker shim uses Windows threads")
    def test_production_worker_map_table_and_thread_lifecycle(self):
        exe = self.root / "worker.exe"
        subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1",
                        "-DMP_DATA_ROOT=mp_data_test_root()", "-I", str(ROOT / "tests/fixtures/mp_data_kos"),
                        "-I", str(ROOT / "src"), str(ROOT / "tests/mp_data_worker_test.c"),
                        str(ROOT / "src/net/mp_data_kos.c"), str(ROOT / "src/net/net_manifest_io.c"),
                        str(ROOT / "src/map.c"), "-o", str(exe)], check=True)
        result = subprocess.run([str(exe), str(self.root)], capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("mp_data_worker: 0 failures", result.stdout)


if __name__ == "__main__":
    unittest.main()
