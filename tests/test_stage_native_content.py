"""#424: the native (crossplay) content stage. A console refuses a join with GAME DATA CHECK FAILED (MPDATA native error=1, NET_DATA_IO) when <map>/pvp_manifest.bin,
opence_source.bin or opence_content.bin are not on the disc; tools/net/stage_native_content.py writes them for every stock map. Run: python -m unittest tests.test_stage_native_content"""
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from tools.net import opence_stage, stage_native_content  # noqa: E402


class StageNativeContent(unittest.TestCase):
    def test_stage_rewrites_the_outputs_and_keeps_the_source_off_the_stage(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            stage, bake, scratch = tmp / "stage", tmp / "bake", tmp / "scratch"
            for d in (stage / "mapa", stage / "mapb", bake / "mapa", scratch):
                d.mkdir(parents=True)
            for f in ("tagindex.bin", "weapons.bin"):
                (stage / "mapa" / f).write_bytes(b"x")
                (stage / "mapb" / f).write_bytes(b"x")
            (bake / "mapa" / "weapons.json").write_text("{}")
            (stage / "mapa" / opence_stage.CONTENT_NAME).write_bytes(b"stale")   # an earlier stage's output
            calls = []

            def fake_build(stage_dir, name, source_map, weapons_json):
                calls.append((name, Path(source_map).read_bytes(), Path(weapons_json).name, (stage_dir / name / opence_stage.CONTENT_NAME).exists()))
                self.assertFalse(Path(source_map).resolve().is_relative_to(stage_dir.resolve()))   # the retail map never goes on the stage
                return {"content_bytes": 1, "tags": 2}
            real = opence_stage.build
            opence_stage.build = fake_build
            try:
                done = stage_native_content.stage_maps(stage, [bake], ("mapa", "mapb", "mapc"), lambda n: b"MAP:" + n.encode(), scratch)
            finally:
                opence_stage.build = real
            self.assertEqual(calls, [("mapa", b"MAP:mapa", "weapons.json", False)])   # the stale output was removed first
            self.assertEqual(sorted(done["_skipped"]), ["mapb: no weapons.json in the bakes", "mapc: not staged"])
            self.assertEqual(list(scratch.iterdir()), [])   # the scratch copy of the map is gone

    def test_exporter_takes_the_current_weapons_bin(self):
        src = (ROOT / "tools/net/opence_content.py").read_text(encoding="utf-8")
        self.assertIn("not 14 <= struct.unpack_from(\"<H\", weapons, 4)[0] <= 17", src)
        weapons = (ROOT / "tools/assets/export_weapons.py").read_text(encoding="utf-8")
        self.assertIn("VERSION = 17", weapons)   # a bump past 17 must be re-read against the exporter's blocks, then this pin moves


    def test_a_disc_without_the_three_files_fails(self):
        import subprocess
        with tempfile.TemporaryDirectory() as tmp:
            stage = Path(tmp)
            (stage / "hangemhigh").mkdir()
            (stage / "hangemhigh" / "tagindex.bin").write_bytes(b"x")
            (stage / "a10").mkdir()   # a campaign map is not asked
            self.assertEqual(stage_native_content.missing(stage), ["hangemhigh/" + f for f in stage_native_content.REQUIRED])
            run = subprocess.run([sys.executable, str(ROOT / "tools/net/stage_native_content.py"), "--check", str(stage)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 1, run.stdout + run.stderr)
            self.assertIn("hangemhigh/pvp_manifest.bin", run.stderr)
            for f in stage_native_content.REQUIRED:
                (stage / "hangemhigh" / f).write_bytes(b"x")
            self.assertEqual(stage_native_content.missing(stage), [])
            run = subprocess.run([sys.executable, str(ROOT / "tools/net/stage_native_content.py"), "--check", str(stage)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_the_build_runs_it_for_both_images_and_the_recipe_checks_it(self):
        stage = (ROOT / "tools/stage_discs.py").read_text(encoding="utf-8")
        self.assertIn("native_content(argv[1])", stage)   # --add-mp: the image of both halves
        self.assertIn("native_content(dest)", stage)       # --mp-stage: the MP-only image and release disc 3
        self.assertIn("stage_native_content.stage_all(Path(folder))", stage)
        mk = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
        self.assertIn('tools/net/stage_native_content.py --check "$(MP_DISC_ASSETS)"', mk)
        self.assertLess(mk.index("stage_native_content.py --check"), mk.index("tools/net/net_version.py"))


if __name__ == "__main__":
    unittest.main()
