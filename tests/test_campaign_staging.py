"""Synthetic dependency/staging checks. No retail assets required."""
import importlib.util
import json
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("build_map_under_test", ROOT / "tools/assets/build_map.py")   # a10 (until 2026-10-27 build_a10.py)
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
    def test_a10_converter_receives_literal_map_option(self):
        with patch.object(builder.subprocess, "run") as run:
            builder.run_a10_step("vehicle-audio")
        command = run.call_args.args[0]
        self.assertEqual(command[1], str(ROOT / "tools/assets/vehicle_audio.py"))
        self.assertEqual(command[2:], ["--map", "a10"])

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
            (root / f"bsp/{name}.pl").write_bytes(b"DCPL" + struct.pack("<I", 2) + (struct.pack("<I6fB3x", 0, 0, 0, 0, 0, 0, 0, 0) + bytes(16)) * 2)   # 48-byte rows: 32 base + 16 halo (convert_placements.py)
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
            (root / "a.pl").write_bytes(b"DCPL" + struct.pack("<I", 2) + bytes(48))
            with self.assertRaisesRegex(ValueError, "placements"):
                builder.placement_models(root / "a.pl")


# ---- K2-C3: a shipped disc cannot lack the OpenCE mover's files ----
sys_path = __import__("sys").path
sys_path.insert(0, str(ROOT / "tools/assets"))
import convert_object_collision as coc  # noqa: E402
import mover_files  # noqa: E402
sys_path.insert(0, str(ROOT / "tests"))
from mover_fixture import synthetic_dcc, synthetic_dcm  # noqa: E402


class MoverFilesTests(unittest.TestCase):
    """tools/assets/mover_files.py, called by build_map.stage_map and build_map.stage_a10_disc: the fallback mover (no .dcm, a stale one) has no step-up and no edge climb, it cannot leave
    the a30 start pod and stops on the extended torpedo bridge (docs/PERF_NOTES.md K2-C3), so a disc must not carry a map without its OpenCE mover files."""

    def bsp(self, directory, **dcm):
        bsp = Path(directory) / "bsp"
        bsp.mkdir()
        for name in ("a", "b"):
            dcc = synthetic_dcc(bsp, name)
            synthetic_dcm(dcc.with_suffix(".dcm"), **dcm)
        return bsp

    def test_complete_files_pass(self):
        with tempfile.TemporaryDirectory() as directory:
            self.assertEqual(mover_files.problems(self.bsp(directory)), [])
            mover_files.require(Path(directory) / "bsp")

    def test_a_missing_dcm_fails_the_build(self):
        with tempfile.TemporaryDirectory() as directory:
            bsp = self.bsp(directory)
            (bsp / "b.dcm").unlink()
            with self.assertRaisesRegex(ValueError, r"b\.dcm: missing"):
                mover_files.require(bsp)

    def test_a_dcm_with_no_collision_file_beside_it_is_not_enough(self):
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaisesRegex(ValueError, "no .dcc"):
                mover_files.require(Path(directory))

    def test_a_stale_dcm_fails_the_build(self):
        with tempfile.TemporaryDirectory() as directory:
            for label, kwargs, pattern in (("other node count", dict(nodes=41), "stale"),
                                           ("other plane count", dict(planes=29), "stale"),
                                           ("truncated", dict(trim=9), "truncated"),
                                           ("older phys layout", dict(phys_extra=8), "older layout"),
                                           ("no biped rows", dict(rows=0), "older layout")):
                with self.subTest(label):
                    bsp = Path(directory) / label.replace(" ", "_") / "bsp"
                    bsp.mkdir(parents=True)
                    dcc = synthetic_dcc(bsp, "a")
                    synthetic_dcm(dcc.with_suffix(".dcm"), **kwargs)
                    with self.assertRaisesRegex(ValueError, pattern):
                        mover_files.require(bsp)

    def test_scenery_collision_needs_its_objfeat_pak(self):
        part = ([[1.0, 0, 0, 0], [0, 1.0, 0, 0], [0, 0, 1.0, 0]], b"DCCB" + bytes(28), b"DCMF" + bytes(8))
        models = [(7, [part, part], [0, 0, 0], [1, 1, 1])]
        with tempfile.TemporaryDirectory() as directory:
            bsp = self.bsp(directory)
            campaign = Path(directory) / "campaign"
            campaign.mkdir()
            self.assertEqual(mover_files.problems(bsp, campaign), [])             # no objcoll.pak: no scenery collision, nothing to pair
            (campaign / "objcoll.pak").write_bytes(coc.build_pak([(m[0], [p[:2] for p in m[1]], m[2], m[3]) for m in models]))
            with self.assertRaisesRegex(ValueError, "objfeat.pak: missing"):
                mover_files.require(bsp, campaign)
            (campaign / "objfeat.pak").write_bytes(coc.build_feature_pak(models))
            self.assertEqual(mover_files.problems(bsp, campaign), [])
            (campaign / "objfeat.pak").write_bytes(coc.build_feature_pak([(7, [part], [0, 0, 0], [1, 1, 1])]))
            with self.assertRaisesRegex(ValueError, "1 parts, objcoll.pak has 2"):
                mover_files.require(bsp, campaign)

    def test_every_staging_path_requires_the_files_before_it_copies_anything(self):
        build_map_src = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        stage = build_map_src[build_map_src.index("def stage_map("):build_map_src.index("def built(")]
        self.assertIn('mover_files.require(src / "bsp", src / "campaign")', stage)
        self.assertLess(stage.index("mover_files.require("), stage.index("shutil.rmtree(dst)"))   # a refusal leaves the previous staging alone
        a10_src = build_map_src[build_map_src.index("def stage_a10_disc("):build_map_src.index("def main(")]
        self.assertIn('mover_files.require(B / "a10" / "bsp", B / "a10" / "campaign")', a10_src)
        self.assertLess(a10_src.index('mover_files.require(B / "a10"'), a10_src.index("if DISC.exists():"))

    def test_every_built_map_passes(self):
        built = [p for p in sorted((ROOT / "assets_build").glob("*/bsp")) if any(p.glob("*.dcc"))]
        if not built:
            self.skipTest("no built bsp directories")
        for bsp in built:
            with self.subTest(bsp.parent.name):
                self.assertEqual(mover_files.problems(bsp, bsp.parent / "campaign"), [])


if __name__ == "__main__":
    unittest.main()
