"""Synthetic dependency/staging checks. No retail assets required."""
import importlib.util
import json
from pathlib import Path
import struct
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("build_a10", ROOT / "tools/assets/build_a10.py")
builder = importlib.util.module_from_spec(spec)
spec.loader.exec_module(builder)


def pack(path, magic, entries):
    offset = 8 + len(entries) * 12
    table, payload = [], []
    for tag, data in entries:
        table.append(struct.pack("<III", tag, offset, len(data)))
        payload.append(data)
        offset += len(data)
    path.write_bytes(magic + struct.pack("<I", len(entries)) + b"".join(table + payload))


class CampaignStagingTests(unittest.TestCase):
    def test_v2_streamed_audio_index_stages(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            audio = root / "audio"
            audio.mkdir()
            for name in ("music", "dialog", "cutscene"):
                (audio / f"{name}.bin").write_bytes(bytes(32))
            row = struct.pack("<IIIIHBBHH", 7, 0, 16, 32, 8000, 1, 1, 256, 32768)
            header = struct.pack("<4s5I", b"DCDL", 2, 1, 0, 24, 24)
            (audio / "dialogue_index.bin").write_bytes(header + row)
            report = builder.audio_dependencies(root, {7}, set(), set())
            self.assertEqual(report["streamed_sound_references"], 1)
            header = struct.pack("<4s5I", b"DCDL", 1, 1, 0, 24, 24)
            (audio / "dialogue_index.bin").write_bytes(header + row)
            with self.assertRaisesRegex(ValueError, "reserved"):
                builder.audio_dependencies(root, {7}, set(), set())

    def fixture(self, directory):
        root = Path(directory)
        (root / "campaign").mkdir()
        (root / "bsp").mkdir()
        (root / "campaign/a10.dccp").write_bytes(bytes(64))
        (root / "campaign/runtime_audit.json").write_text(json.dumps({"spawns": [{"bsp": 0, "model": 3}]}))
        names = ["weapons\\pistol\\fp\\fp", "weapons\\assault rifle\\fp\\fp",
                 "characters\\cyborg\\fp\\fp", "characters\\grunt\\grunt"]
        strings = bytearray()
        rows = []
        for name in names:
            rows.append(struct.pack("<4sII", b"edom", 8 + len(names) * 12 + len(strings), 1))
            strings.extend(name.encode() + b"\0")
        (root / "tagindex.bin").write_bytes(b"DCTI" + struct.pack("<I", len(names)) + b"".join(rows) + strings)
        pack(root / "models.pak", b"DCMP", [(i, bytes(100)) for i in range(4)])
        mapping = struct.pack("<4sIHH", b"DCAR", 50, 0, 0)
        pack(root / "anims.pak", b"DCAP", [(0, mapping), (1, mapping), (3, mapping), (0x40000000, mapping),
                                              (0x40000001, mapping), (0x80000032, bytes(500))])
        (root / "weapons.json").write_text(json.dumps({"weapons": [{"path": "weapons\pistol\pistol", "fp_model": 0},
                                                                   {"path": "weapons\assault rifle\assault rifle", "fp_model": 1},
                                                                   {"path": "weapons\shotgun\shotgun", "fp_model": None}]}), encoding="utf-8")
        (root / "bitmaps.pak").write_bytes(b"unused")
        for name in ("a10a", "a10b", "a10c", "a10d", "a10e", "a10f", "a10g", "a10_space", "x10hangar"):
            (root / f"bsp/{name}.dcb").write_bytes(bytes(1000))
            (root / f"bsp/{name}.dcc").write_bytes(bytes(200))
            (root / f"bsp/{name}.pl").write_bytes(b"DCPL" + struct.pack("<I", 2) + struct.pack("<I6fB3x", 0, 0, 0, 0, 0, 0, 0, 0) * 2)
        return root

    def test_shared_assets_count_once_and_actor_dependencies_included(self):
        with tempfile.TemporaryDirectory() as directory:
            root = self.fixture(directory)
            report = builder.campaign_dependencies(root, root)
            a, b = report["areas"]["a10a"], report["areas"]["a10b"]
            self.assertEqual(a["model_bytes"], 400)  # four models; the hands mesh is stored and counted once
            self.assertEqual(b["model_bytes"], 300)
            self.assertEqual(a["animation_graphs"], 1)
            self.assertEqual(a["animation_bytes"], 500)
            self.assertEqual(a["main_ram_asset_floor"], 2164)

    def test_missing_encounter_model_fails_staging(self):
        with tempfile.TemporaryDirectory() as directory:
            root = self.fixture(directory)
            pack(root / "models.pak", b"DCMP", [(i, bytes(100)) for i in range(3)])
            with self.assertRaisesRegex(ValueError, "model tags absent"):
                builder.campaign_dependencies(root, root)

    def test_missing_route_collision_fails_staging(self):
        with tempfile.TemporaryDirectory() as directory:
            root = self.fixture(directory)
            (root / "bsp/a10g.dcc").unlink()
            with self.assertRaisesRegex(ValueError, "a10g.dcc"):
                builder.campaign_dependencies(root, root)

    def test_corrupt_pack_range_and_placement_length(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "models.pak").write_bytes(b"DCMP" + struct.pack("<4I", 1, 7, 20, 1000))
            with self.assertRaisesRegex(ValueError, "entry"):
                builder.pak_entries(root / "models.pak", b"DCMP")
            (root / "a.pl").write_bytes(b"DCPL" + struct.pack("<I", 2) + bytes(32))
            with self.assertRaisesRegex(ValueError, "placements"):
                builder.placement_models(root / "a.pl")


if __name__ == "__main__":
    unittest.main()
