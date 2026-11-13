"""Cutscene patches (tools/assets/cs_patch/<map>.json, docs/archive/reference/ASSETS.md "Cutscene patches") and the one builder for all ten maps (build_map.py --map a10,
2026-10-27; tools/assets/build_a10.py forwards to it for one release). No retail assets needed."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_maps  # noqa: E402
import build_map  # noqa: E402


def module(name, rows):
    return type("M", (), {"NAME": name, "CINEMATIC_SCENES": rows})


ROWS = (("x10", "x10", {"bsp": 7, "skippable": True}), ("x20", "x20", {"bsp": 1, "skippable": True}),
        ("x20_handover", "cinematic_x20", {"bsp": 1, "tail": "cinematic_skip_stop", "player_camera": "chief_basea10"}))


class A10PatchTests(unittest.TestCase):
    def test_the_stitch_lives_in_the_patch_and_the_rows_are_unchanged(self):
        a10 = campaign_maps.load("a10")
        self.assertNotIn("merge", dict((r[0], r[2]) for r in a10.CINEMATIC_SCENES)["x20"])   # the OpenCE rows carry no Dreamcast stitch
        rows = campaign_maps.cinematic_scenes(a10)
        self.assertEqual(rows, (("x10", "x10", {"bsp": 7, "skippable": True}), ("x20", "x20", {"bsp": 1, "skippable": True, "merge": "x20_handover"}),
                                ("x30", "x30", {"bsp": 6, "skippable": True}),
                                ("x20_handover", "cinematic_x20", {"bsp": 1, "tail": "cinematic_skip_stop", "player_camera": "chief_basea10"})))
        self.assertEqual(list(rows[1][2]), ["bsp", "skippable", "merge"])   # the key order of the old row: nothing downstream sees a difference

    def test_every_patch_file_fits_its_map(self):
        files = sorted(campaign_maps.PATCH_DIR.glob("*"))
        self.assertIn(campaign_maps.PATCH_DIR / "a10.json", files)
        for f in files:
            with self.subTest(f.name):
                self.assertEqual(f.suffix, ".json")
                self.assertIn(f.stem, campaign_maps.AVAILABLE)
                patch = campaign_maps.cs_patch(f.stem)
                self.assertTrue(patch)
                build_map.check_cs_patch(f.stem)
        for m in build_map.MAPS:
            build_map.check_cs_patch(m)


class ValidationTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        patcher = mock.patch.object(campaign_maps, "PATCH_DIR", Path(self.tmp.name))
        patcher.start()
        self.addCleanup(patcher.stop)

    def write(self, data, name="zz"):
        (Path(self.tmp.name) / f"{name}.json").write_text(data if isinstance(data, str) else json.dumps(data), encoding="utf-8")

    def scenes(self, scenes, rows=ROWS):
        self.write({"map": "zz", "scenes": scenes})
        return campaign_maps.cinematic_scenes(module("zz", rows))

    def refused(self, pattern, scenes, rows=ROWS):
        with self.assertRaisesRegex(campaign_maps.PatchError, pattern):
            self.scenes(scenes, rows)

    def test_no_file_no_change(self):
        self.assertEqual(campaign_maps.cinematic_scenes(module("zz", ROWS)), ROWS)

    def test_options_are_laid_over_the_rows(self):
        rows = self.scenes({"x10": {"why": "lock", "skippable": False, "difficulty": [3]}, "x20": {"why": "stitch", "merge": "x20_handover", "bsp": None}})
        self.assertEqual(rows[0][2], {"bsp": 7, "skippable": False, "difficulty": (3,)})
        self.assertEqual(rows[1][2], {"skippable": True, "merge": "x20_handover"})
        self.assertEqual(ROWS[1][2], {"bsp": 1, "skippable": True})   # the module's rows are not touched

    def test_a_missing_scene_fails_with_the_file_and_the_scenes(self):
        self.refused(r"cs_patch/zz.json: scene 'x21' is not a cutscene of zz \(its scenes: x10, x20, x20_handover\)", {"x21": {"why": "x", "skippable": False}})

    def test_bad_merges_fail(self):
        self.refused(r"merges 'nope', which is not a cutscene", {"x20": {"why": "x", "merge": "nope"}})
        self.refused(r"merges itself", {"x20": {"why": "x", "merge": "x20"}})
        self.refused(r"which is no tail scene", {"x20": {"why": "x", "merge": "x10"}})
        self.refused(r"which merges in turn", {"x20": {"why": "x", "merge": "x20_handover"}, "x20_handover": {"why": "x", "merge": "x10"}})

    def test_bad_options_fail(self):
        self.refused(r"unknown option 'lock_tick'", {"x20": {"why": "x", "lock_tick": 4186}})
        self.refused(r"option 'skippable' must be bool", {"x20": {"why": "x", "skippable": 1}})
        self.refused(r"option 'bsp' must be int 0..255", {"x20": {"why": "x", "bsp": 300}})
        self.refused(r"option 'difficulty' must be a list of 0..3", {"x20": {"why": "x", "difficulty": [4]}})
        self.refused(r'needs an object with a "why"', {"x20": {"merge": "x20_handover"}})
        self.refused(r"patches no option", {"x20": {"why": "x"}})

    def test_bad_files_fail(self):
        self.write("{")
        with self.assertRaisesRegex(campaign_maps.PatchError, "not valid JSON"):
            campaign_maps.cinematic_scenes(module("zz", ROWS))
        self.write({"map": "a10", "scenes": {}})
        with self.assertRaisesRegex(campaign_maps.PatchError, 'expected {"map": "zz"'):
            campaign_maps.cinematic_scenes(module("zz", ROWS))

    def test_the_build_stops_before_its_first_step(self):
        self.write({"map": "a30", "scenes": {"x99": {"why": "x", "skippable": False}}}, "a30")
        with mock.patch.object(build_map, "run") as run, self.assertRaisesRegex(SystemExit, r"cutscene patch: .*cs_patch/a30.json: scene 'x99'"):
            build_map.build("a30", {"tags"})
        run.assert_not_called()
        self.write({"map": "a10", "scenes": {"x99": {"why": "x", "skippable": False}}}, "a10")
        with mock.patch.object(build_map, "run_a10_step") as run, self.assertRaisesRegex(SystemExit, r"cs_patch/a10.json: scene 'x99'"):
            build_map.build_a10_map(["cinematics"])
        run.assert_not_called()


class OneBuilderTests(unittest.TestCase):
    def test_map_a10_runs_the_a10_build(self):
        with mock.patch.object(build_map, "build_a10_map") as a10, mock.patch.object(build_map, "build") as other:
            build_map.main(["--map", "a10", "--only", "cinematics,profile-bake", "--stage-only", "--bake-missing-cards", "--skip-audio", "--skip-video", "--force-audio"])
        a10.assert_called_once_with(["cinematics", "profile-bake"], True, True, True, True, True, False)   # #315a: bake_impostors, False without --bake-impostors
        other.assert_not_called()
        with mock.patch.object(build_map, "build_a10_map") as a10:
            build_map.main(["--map", "a10"])
        a10.assert_called_once_with(None, False, False, False, False, False, False)

    def test_all_stays_the_nine_maps(self):
        self.assertEqual(build_map.BUILDABLE, [m for m in build_map.MAPS if m != "a10"])
        with mock.patch.object(build_map, "build_a10_map") as a10, mock.patch.object(build_map, "build") as other:
            build_map.main(["--all"])
        a10.assert_not_called()
        # build_batches builds the nine maps phase by phase (docs/archive/build/BUILD_PHASES.md): one call per map and phase, args = (name, only, skip_audio, rebake_impostors, phase)
        calls = [(c.args[0], c.args[4]) for c in other.call_args_list]
        self.assertEqual(sorted(n for n, ph in calls if ph == "P0"), sorted(build_map.BUILDABLE))   # P0 is the old per-map build: every map once
        self.assertEqual({ph for _, ph in calls}, set(build_map.PHASES))
        for phase in build_map.PHASES:
            self.assertEqual(sorted(n for n, ph in calls if ph == phase), sorted(build_map.BUILDABLE), phase)

    def test_a10_flags_are_refused_for_another_map(self):
        with mock.patch("sys.stderr"), self.assertRaises(SystemExit):
            build_map.main(["--map", "a30", "--stage-only"])

    def test_the_shim_forwards_its_arguments(self):
        import build_a10
        with mock.patch.object(build_map, "main") as main:
            build_a10.main(["--only", "profile-bake", "--stage-only"])
        main.assert_called_once_with(["--map", "a10", "--only", "profile-bake", "--stage-only"])
        self.assertIs(build_a10.STEPS, build_map.A10_STEPS)
        self.assertIs(build_a10.audio_dependencies, build_map.audio_dependencies)
        self.assertLess(len((ROOT / "tools/assets/build_a10.py").read_text(encoding="utf-8").splitlines()), 30)


if __name__ == "__main__":
    unittest.main()
