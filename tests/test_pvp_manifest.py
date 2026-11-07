"""Synthetic-only tests for the deterministic PvP disc file manifest."""
import struct
import tempfile
import unittest
from pathlib import Path
from unittest import mock
import zlib

from tools.net import pvp_manifest as manifest


MAP = "beavercreek"


def make_stage(root: Path, extra_map: dict[str, bytes] | None = None) -> Path:
    folder = root / MAP
    files = {
        "map.bin": b"map data",
        "mpgame.bin": b"netgame",
        "weapons.bin": b"weapons",
        "tagindex.bin": b"tags",
        f"bsp/{MAP}.dcc": b"collision",
        "bsp/render.dcb": b"render",
    }
    files.update(extra_map or {})
    for name, value in files.items():
        path = folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(value)
    for name, value in {
        "shared.bin": b"shared bin",
        "shared.pak": b"shared pak",
        "HALO.BIN": b"boot",
        "MP.BIN": b"boot",
        "1ST_READ.BIN": b"boot",
        "devmode.bin": b"metadata",
        "image.bin": b"metadata",
        "unrelated.txt": b"ignore",
    }.items():
        (root / name).write_bytes(value)
    return folder


def decode(output: Path):
    raw = output.read_bytes()
    header = manifest.HEADER.unpack_from(raw)
    magic, version, count, record_crc, total = header
    rec_bytes = raw[manifest.HEADER.size:]
    records = [manifest.RECORD.unpack_from(rec_bytes, i * manifest.RECORD.size) for i in range(count)]
    paths = [path.split(b"\0", 1)[0].decode("ascii") for path, _, _ in records]
    return raw, (magic, version, count, record_crc, total), records, paths


class PvpManifestTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="pvp-manifest-")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.map_dir = make_stage(self.root)

    def test_exact_binary_layout_sorted_paths_and_root_exclusions(self):
        output = manifest.build(self.root, MAP)
        raw, header, records, paths = decode(output)
        self.assertEqual(len(raw), manifest.HEADER.size + len(records) * 136)
        self.assertEqual(header[:3], (b"DPM1", 1, len(records)))
        self.assertEqual(header[3], zlib.crc32(raw[manifest.HEADER.size:]) & 0xFFFFFFFF)
        self.assertEqual(header[4], sum(size for _, size, _ in records))
        self.assertEqual(paths, sorted(paths))
        self.assertEqual(len(paths), len(set(paths)))
        self.assertIn(f"{MAP}/bsp/{MAP}.dcc", paths)
        self.assertIn("shared.bin", paths)
        self.assertIn("shared.pak", paths)
        self.assertTrue(all(name not in paths for name in (
            "HALO.BIN", "MP.BIN", "1ST_READ.BIN", "devmode.bin", "image.bin", "unrelated.txt"
        )))
        for record, path in zip(records, paths):
            expected = (self.root / Path(*path.split("/"))).read_bytes()
            self.assertEqual(record[1], len(expected))
            self.assertEqual(record[2], zlib.crc32(expected) & 0xFFFFFFFF)
        self.assertEqual(manifest.RECORD.size, 136)

    def test_empty_file_crc_zero_is_valid(self):
        (self.map_dir / "empty.bin").write_bytes(b"")
        _, _, records, paths = decode(manifest.build(self.root, MAP))
        record = records[paths.index(f"{MAP}/empty.bin")]
        self.assertEqual(record[1:], (0, 0))

    def test_deterministic_and_content_mutation_changes_manifest(self):
        first = manifest.build(self.root, MAP).read_bytes()
        (self.map_dir / "pvp_manifest.bin").unlink()
        second = manifest.build(self.root, MAP).read_bytes()
        self.assertEqual(first, second)
        (self.map_dir / "bsp" / f"{MAP}.dcc").write_bytes(b"changed collision")
        (self.map_dir / "pvp_manifest.bin").unlink()
        third = manifest.build(self.root, MAP).read_bytes()
        self.assertNotEqual(first, third)

    def test_supported_map_set_matches_mp_maps_and_h2_aliases_rejected(self):
        self.assertEqual(set(manifest.MP_MAPS), {
            "beavercreek", "sidewinder", "damnation", "ratrace", "prisoner", "hangemhigh",
            "chillout", "carousel", "boardingaction", "bloodgulch", "wizard", "putput", "longest",
        })
        for alias in ("midship", "lockout", "cyclotron"):
            with self.assertRaises(manifest.ManifestError):
                manifest.build(self.root, alias)

    def test_path_validation(self):
        for bad in ("", "/absolute.bin", "a//b", "a/./b", "a/../b", "a\\b", "a:b", "café", "has space.bin", "a" * 128):
            with self.subTest(path=bad), self.assertRaises(manifest.ManifestError):
                manifest._validate_relpath(bad)
        self.assertEqual(manifest._validate_relpath("map/a-1_b.bin"), b"map/a-1_b.bin".ljust(128, b"\0"))

    def test_required_files_missing_and_output_never_overwritten(self):
        (self.map_dir / "weapons.bin").unlink()
        with self.assertRaisesRegex(manifest.ManifestError, "required map file"):
            manifest.build(self.root, MAP)
        (self.map_dir / "weapons.bin").write_bytes(b"weapons")
        output = self.map_dir / "pvp_manifest.bin"
        output.write_bytes(b"preserve this")
        with self.assertRaises(manifest.ManifestError):
            manifest.build(self.root, MAP)
        self.assertEqual(output.read_bytes(), b"preserve this")

    def test_uppercase_root_payload_extension_is_rejected(self):
        (self.root / "upper.BIN").write_bytes(b"uppercase extension")
        with self.assertRaisesRegex(manifest.ManifestError, "extension must be lowercase"):
            manifest.build(self.root, MAP)
        self.assertFalse((self.map_dir / "pvp_manifest.bin").exists())

    def test_stage_parent_reparse_is_rejected_before_required_file_inspection(self):
        stage = self.root / "stage"
        make_stage(stage)
        stage_parent = self.root
        real_checked_stat = manifest._checked_stat

        def reject_parent(path):
            if Path(path) == stage_parent:
                raise manifest.ManifestError(f"symlink or junction is not allowed: {path}")
            return real_checked_stat(path)

        with mock.patch.object(manifest, "_checked_stat", side_effect=reject_parent) as checked:
            with self.assertRaisesRegex(manifest.ManifestError, "symlink or junction"):
                manifest.build(stage, MAP)
        inspected = [Path(call.args[0]) for call in checked.call_args_list]
        self.assertNotIn(stage / MAP / "map.bin", inspected)
        self.assertFalse((stage / MAP / "pvp_manifest.bin").exists())

    def test_changes_after_hashing_are_rejected_before_output(self):
        original_hash = manifest._hash_file
        cases = ("changed", "new-entry")
        for case in cases:
            with self.subTest(case=case):
                output = self.map_dir / "pvp_manifest.bin"
                output.unlink(missing_ok=True)
                calls = 0

                def mutate_after_hash(path, expected):
                    nonlocal calls
                    result = original_hash(path, expected)
                    calls += 1
                    if calls == 1:
                        if case == "changed":
                            path.write_bytes(b"changed after hashing")
                        else:
                            (self.map_dir / "added-after-hash.bin").write_bytes(b"new")
                    return result

                with mock.patch.object(manifest, "_hash_file", side_effect=mutate_after_hash):
                    with self.assertRaisesRegex(manifest.ManifestError, "census changed|changed while hashing"):
                        manifest.build(self.root, MAP)
                self.assertFalse(output.exists())

    def test_count_and_total_size_overflow(self):
        with mock.patch.object(manifest, "MAX_RECORDS", 2):
            with self.assertRaisesRegex(manifest.ManifestError, "record count"):
                manifest.build(self.root, MAP)
        (self.map_dir / "pvp_manifest.bin").unlink(missing_ok=True)
        with mock.patch.object(manifest, "UINT32_MAX", 12):
            with self.assertRaisesRegex(manifest.ManifestError, "total manifest data"):
                manifest.build(self.root, MAP)
        self.assertFalse((self.map_dir / "pvp_manifest.bin").exists())

    def test_symlink_or_junction_entry_refused(self):
        link = self.map_dir / "linked.bin"
        try:
            link.symlink_to(self.map_dir / "map.bin")
        except (OSError, NotImplementedError) as exc:
            self.skipTest(f"symlink creation unavailable: {exc}")
        with self.assertRaisesRegex(manifest.ManifestError, "symlink or junction"):
            manifest.build(self.root, MAP)
        self.assertFalse((self.map_dir / "pvp_manifest.bin").exists())


if __name__ == "__main__":
    unittest.main()
