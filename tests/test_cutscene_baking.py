"""Editor bake plans, JSON progress, lazy/filtered scripted bake, model CRC in impostors.json, explicit profile-bake step."""
import contextlib
import io
import json
from pathlib import Path
import struct
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import cutscene_baking as cb  # noqa: E402
import cutscene_profiles as cp  # noqa: E402
from test_cutscene_profiles import OBJECT_MODELS, impostors, make_assets, write  # noqa: E402

B = chr(92)


from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
@unittest.skipUnless(INVADER, invader_defs.REASON)
class ProgressTests(unittest.TestCase):
    def test_json_lines_on_stdout_and_log_on_stderr(self):
        out, err = io.StringIO(), io.StringIO()
        progress = cb.Progress(True, stream=out, log_stream=err)
        progress.emit("static", model=208, done=1, total=3, status="baked", bytes=5)
        progress.log("human text")
        row = json.loads(out.getvalue())
        self.assertEqual((row["stage"], row["model"], row["clip"], row["done"], row["total"]), ("static", 208, None, 1, 3))
        self.assertEqual(err.getvalue().strip(), "human text")

    def test_disabled_progress_prints_nothing_structured(self):
        out, log = io.StringIO(), io.StringIO()
        progress = cb.Progress(False, stream=out, log_stream=log)
        progress.emit("static", model=1)
        progress.log("x")
        self.assertEqual((out.getvalue(), log.getvalue()), ("", "x\n"))


@unittest.skipUnless(INVADER, invader_defs.REASON)
class PlanTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.assets = make_assets(Path(self.tmp.name) / "a10")
        self.ctx = cp.ProfileContext.from_assets(self.assets, object_models=OBJECT_MODELS)

    def plan(self, tag, scene=None, heroes=False, **kw):
        return cb.build_bake_plan(tag, scene, heroes, assets=self.assets, ctx=self.ctx, python="py", **kw)

    def stages(self, plan):
        return [s.stage for s in plan.steps]

    def test_static_only_model_bakes_then_stages(self):
        plan = self.plan(1000)   # no atlas, no cutscene clips
        self.assertEqual(self.stages(plan), ["static", "stage"])
        static = plan.steps[0].argv
        self.assertEqual(static[:2], ["py", str(cb.HERE / "bake_impostors.py")])
        self.assertIn("--only-model", static)
        self.assertEqual(static[static.index("--only-model") + 1], "1000")
        self.assertIn("--json-progress", static)
        self.assertEqual(plan.steps[-1].argv[-1], "--stage-only")
        self.assertTrue(any("no cutscene clips" in n for n in plan.notes))

    def test_missing_clips_bake_scripted_only(self):
        write(self.assets / "campaign/scripted_impostors.json", [{"scene": 0, "model": 208, "clip": 0, "bytes": 1}])
        ctx = cp.ProfileContext.from_assets(self.assets, object_models=OBJECT_MODELS)
        plan = cb.build_bake_plan(208, "x10", assets=self.assets, ctx=ctx, python="py")
        self.assertEqual(self.stages(plan), ["scripted", "stage"])
        argv = plan.steps[0].argv
        self.assertEqual(argv[argv.index("--scene") + 1], "x10")
        self.assertEqual(argv[argv.index("--only-model") + 1], "208")
        self.assertNotIn("--include-heroes", argv)

    def test_scene_none_covers_every_scene_that_has_clips(self):
        write(self.assets / "campaign/cinematic_anims.json", [
            {"scene": 0, "model": 208, "clips": [{"index": 0}]}, {"scene": 2, "model": 208, "clips": [{"index": 0}]}])
        ctx = cp.ProfileContext.from_assets(self.assets, object_models=OBJECT_MODELS)
        plan = cb.build_bake_plan(208, None, assets=self.assets, ctx=ctx, python="py")
        argv = plan.steps[0].argv
        self.assertEqual(argv[argv.index("--scene") + 1], "x10,x30")

    def test_ready_model_needs_no_steps(self):
        plan = self.plan(169, "x10")
        self.assertEqual(plan.steps, [])
        self.assertEqual(cb.bake_card_plan(169, "x10", assets=self.assets, ctx=self.ctx), [])

    def test_heroes_need_the_flag(self):
        plan = self.plan(402, "x10")
        self.assertNotIn("scripted", self.stages(plan))
        self.assertTrue(any("include_heroes" in n for n in plan.notes))
        plan = self.plan(402, "x10", heroes=True)
        self.assertEqual(self.stages(plan), ["scripted", "stage"])
        self.assertIn("--include-heroes", plan.steps[0].argv)

    def test_excluded_and_unknown_models_raise_actionable_errors(self):
        with self.assertRaisesRegex(cb.BakeError, "cannot be baked.*excluded"):
            self.plan(390)
        with self.assertRaisesRegex(cb.BakeError, "opaque"):
            self.plan(1001)
        with self.assertRaisesRegex(cb.BakeError, "not in models.pak"):
            self.plan(31337)

    def test_model_swapping_profile_freezes_and_rebuilds_cinematics_before_scripted(self):
        profile = cp.default_profile()
        cp.set_actor_override(profile, "x10", 0, "crew_a", 208, None, "card")
        write(self.assets / "campaign/scripted_impostors.json", [])   # every clip of (x10, 208) missing
        ctx = cp.ProfileContext.from_assets(self.assets, object_models=OBJECT_MODELS)
        frozen = Path(self.tmp.name) / "frozen.json"
        plan = cb.build_bake_plan(208, "x10", assets=self.assets, ctx=ctx, python="py", working_profile=profile, freeze_path=frozen)
        self.assertEqual(self.stages(plan), ["cinematics", "scripted", "stage"])
        argv = plan.steps[0].argv
        self.assertEqual(argv[argv.index("--profile") + 1], str(frozen))
        self.assertEqual(plan.frozen_profile, frozen)
        saved = json.loads(frozen.read_text())
        self.assertEqual((saved["schema"], saved["actors"][0]["object_index"]), (3, 0))
        # a representation-only profile keeps the built graphs: no cinematics rebuild
        profile = cp.default_profile()
        cp.set_actor_override(profile, "x10", 0, "crew_a", None, None, "card")
        plan = cb.build_bake_plan(208, "x10", assets=self.assets, ctx=ctx, python="py", working_profile=profile)
        self.assertEqual(self.stages(plan), ["scripted", "stage"])
        self.assertIsNone(plan.frozen_profile)

    def test_missing_static_cards_of_a_profile(self):
        profile = cp.default_profile()
        cp.set_actor_override(profile, "x10", 5, "box_1", None, None, "card")      # box: no atlas, bakeable
        cp.set_actor_override(profile, "x10", 1, "bomber", None, None, "card")     # vehicle: already baked
        cp.set_actor_override(profile, "x10", 0, "crew_a", None, None, "card")     # crewman: already baked
        cp.set_placement_override(profile, "scenery", 1, 1001, (31, 31, 31), "card")   # excluded model: never offered
        self.assertEqual(cb.missing_static_cards(profile, self.ctx), [1000])           # only the box (1000) can be baked
        cp.clear_actor_override(profile, "x10", 5)
        self.assertEqual(cb.missing_static_cards(profile, self.ctx), [])
        cp.set_placement_override(profile, "scenery", 0, 1000, (30, 30, 30), "card")
        self.assertEqual(cb.missing_static_cards(profile, self.ctx), [1000])
        # a vehicle set to Card is offered like any model once its atlas is missing
        write(self.assets / "impostors.json", [r for r in impostors() if r["tag"] != 169])
        ctx = cp.ProfileContext.from_assets(self.assets, object_models=OBJECT_MODELS)
        self.assertEqual(cb.missing_static_cards(profile, ctx), [169, 1000])


@unittest.skipUnless(INVADER, invader_defs.REASON)
class PrerequisiteTests(unittest.TestCase):
    def test_reports_each_missing_thing_with_what_to_do(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.dict("os.environ", {"HALO_XISO": ""}):
            problems = cb.check_prerequisites(Path(tmp) / "a10", root=Path(tmp))
        text = "\n".join(problems)
        self.assertIn("models.pak", text)
        self.assertIn("anims.pak", text)
        self.assertIn("bitmaps.pak", text)
        self.assertIn("HALO_XISO", text)

    def test_missing_numpy_is_called_out(self):
        with mock.patch.object(cb, "missing_modules", return_value=["numpy"]):
            self.assertTrue(any("lacks numpy" in p and "Windows Python" in p for p in cb.check_prerequisites(Path("nowhere"))))

    def test_unreachable_map_path(self):
        with tempfile.TemporaryDirectory() as tmp:
            cfg = Path(tmp) / "config"
            cfg.mkdir()
            (cfg / "config.local").write_text("HALO_XISO=Z:/definitely/not/here.iso\n")
            with mock.patch.dict("os.environ", {}, clear=False):
                with mock.patch.dict("os.environ"):
                    import os
                    os.environ.pop("HALO_XISO", None)
                    problems = cb.check_prerequisites(Path(tmp) / "a10", scripted=False, root=Path(tmp))
        self.assertTrue(any("does not exist" in p for p in problems))


def pak(magic, blobs):
    head = 8 + 12 * len(blobs)
    index, body = b"", b""
    for key, blob in blobs.items():
        index += struct.pack("<III", key, head + len(body), len(blob))
        body += blob
    return magic + struct.pack("<I", len(blobs)) + index + body


@unittest.skipUnless(INVADER, invader_defs.REASON)
class ScriptedBakeCliTests(unittest.TestCase):
    """Cached clips need neither the retail map nor textures; selection only limits what may be baked."""

    def setUp(self):
        try:
            import bake_scripted_impostors as scripted
        except ImportError:
            self.skipTest("numpy/Pillow unavailable")
        self.scripted = scripted
        bi = sys.modules["bake_impostors"]
        self.addCleanup(setattr, bi, "SS", bi.SS)   # main() lowers the supersampling; never leak it into other tests
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        graph = lambda clips: b"DCN2" + struct.pack("<HH", 4, clips) + bytes(56)
        self.models = {208: b"DCMD" + b"a" * 20, 402: b"DCMD" + b"b" * 20, 169: b"DCMD" + b"c" * 20}
        self.graphs = {0 << 16 | 208: graph(2), 0 << 16 | 402: graph(1), 1 << 16 | 208: graph(1)}
        write(self.root / "models.pak", pak(b"DCMP", self.models))
        write(self.root / "models.json", [{"tag": 208, "name": "characters" + B + "crewman" + B + "crewman"},
                                          {"tag": 402, "name": "characters" + B + "captain" + B + "captain"},
                                          {"tag": 169, "name": "vehicles" + B + "fighterbomber" + B + "fighterbomber"}])
        write(self.root / "bitmaps.pak", b"DCBP" + bytes(12))
        write(self.root / "campaign/cinematic_anims.pak", pak(b"DCAP", self.graphs))
        self.cache = self.root / "scripted_impostor_cache"
        self.cache.mkdir()
        self.fingerprint = scripted.cache_fingerprint(self.root)

    def seed(self, scene, tag, clip, size=64):
        graph = self.graphs[scene << 16 | tag]
        digest = self.scripted.clip_digest(self.fingerprint, self.models[tag], graph, clip)
        target = self.cache / f"{scene << 24 | clip << 16 | tag:08x}-{digest}.bin"
        target.write_bytes(bytes(size))
        target.with_suffix(".json").write_text(json.dumps({"name": f"c{clip}", "frames": 10, "poses": 2, "views": 8, "bytes": size}))
        return target

    def seed_all(self):
        """Every clip a default (no heroes) run wants."""
        for scene, tag, clip in ((0, 208, 0), (0, 208, 1), (1, 208, 0)):
            self.seed(scene, tag, clip)

    def run_cli(self, *args):
        out, err = io.StringIO(), io.StringIO()
        fake_ht = mock.MagicMock()
        fake_ht.load_map.side_effect = AssertionError("the retail map was opened although every wanted clip is cached")
        with mock.patch.dict(sys.modules, {"halotags": fake_ht}), contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            self.scripted.main(["--assets", str(self.root), "--json-progress", *args])
        return [json.loads(line) for line in out.getvalue().splitlines()], fake_ht

    def pack_keys(self):
        data = (self.root / "campaign/scripted_impostors.pak").read_bytes()
        return sorted(struct.unpack_from("<I", data, 8 + 12 * i)[0] for i in range(struct.unpack_from("<I", data, 4)[0]))

    def test_all_cached_never_touches_the_map_and_reports_progress(self):
        self.seed_all()
        rows, ht = self.run_cli()
        ht.load_map.assert_not_called()
        self.assertEqual([r["status"] for r in rows if r["stage"] == "scripted"], ["cached"] * 3)
        self.assertEqual(rows[-1]["stage"], "done")
        self.assertEqual(rows[-1]["total"], 3)   # the captain's clip (hero) does not count
        self.assertEqual(self.pack_keys(), sorted([0 << 24 | 0 << 16 | 208, 0 << 24 | 1 << 16 | 208, 1 << 24 | 0 << 16 | 208]))
        report = json.loads((self.root / "campaign/scripted_impostors.json").read_text())
        self.assertEqual([(r["scene"], r["model"], r["clip"]) for r in report], [(0, 208, 0), (0, 208, 1), (1, 208, 0)])

    def test_filters_limit_baking_but_cached_clips_still_join_the_pack(self):
        self.seed_all()
        rows, _ = self.run_cli("--only-model", "208", "--scene", "x20")   # nothing selected: scene 1 only
        self.assertEqual(rows[-1]["total"], 1)
        self.assertEqual(len(self.pack_keys()), 3)

    def test_uncached_selected_clip_opens_the_map_lazily(self):
        self.seed(0, 208, 0)
        with self.assertRaisesRegex(AssertionError, "retail map was opened"):
            self.run_cli("--only-model", "208", "--scene", "x10")
        # not selected -> not baked, not an error, and absent from the pack
        rows, ht = self.run_cli("--only-model", "208", "--scene", "x30")
        ht.load_map.assert_not_called()
        self.assertEqual(self.pack_keys(), [0 << 24 | 0 << 16 | 208])

    def test_heroes_are_not_baked_without_the_flag_but_cached_ones_stay_packed(self):
        self.seed_all()
        self.seed(0, 402, 0)
        rows, ht = self.run_cli()   # no --include-heroes: the cached captain card must NOT be dropped
        ht.load_map.assert_not_called()
        self.assertIn(0 << 24 | 0 << 16 | 402, self.pack_keys())
        self.assertEqual(len(self.pack_keys()), 4)
        self.assertEqual(rows[-1]["total"], 3)   # heroes do not count as work without the flag
        self.run_cli("--include-heroes")
        self.assertEqual(len(self.pack_keys()), 4)
        self.assertEqual(self.run_cli("--include-heroes")[0][-1]["total"], 4)

    def test_uncached_hero_is_never_baked_without_the_flag(self):
        self.seed_all()
        rows, ht = self.run_cli()   # captain clip uncached: no map access, not in pack
        ht.load_map.assert_not_called()
        self.assertEqual(len(self.pack_keys()), 3)
        with self.assertRaisesRegex(AssertionError, "retail map was opened"):
            self.run_cli("--include-heroes")

    def card(self, scene, tag, clip, graph=None, model=None):
        """A packed DCIA card header with the CRCs of the given (default: current) graph and model."""
        graph = self.graphs[scene << 16 | tag] if graph is None else graph
        model = self.models[tag] if model is None else model
        return self.scripted.HEADER.pack(b"DCIA", 1, 10, 2, 8, 0, 32, 64, zlib.crc32(graph), zlib.crc32(model)) + bytes(40)

    def write_pack(self, cards):
        write(self.root / "campaign/scripted_impostors.pak", b"DCSP" + pak(b"DCSP", cards)[4:])

    def test_partial_bake_keeps_matching_cards_of_the_existing_pack(self):
        key = lambda s, c, t: s << 24 | c << 16 | t
        stale_graph = b"DCN2" + struct.pack("<HH", 4, 1) + bytes(57)
        self.write_pack({key(0, 0, 208): self.card(0, 208, 0), key(0, 1, 208): self.card(0, 208, 1),
                         key(1, 0, 208): self.card(1, 208, 0, graph=stale_graph),     # graph changed since: stale
                         key(0, 0, 402): self.card(0, 402, 0)})                       # hero from an earlier bake
        with self.assertRaisesRegex(AssertionError, "retail map was opened"):
            self.run_cli("--only-model", "402", "--scene", "x10", "--include-heroes")   # uncached hero selected
        rows, ht = self.run_cli("--only-model", "169")   # selects nothing that is planned
        ht.load_map.assert_not_called()
        self.assertEqual(self.pack_keys(), sorted([key(0, 0, 208), key(0, 1, 208), key(0, 0, 402)]))
        report = json.loads((self.root / "campaign/scripted_impostors.json").read_text())
        self.assertEqual({r["clip"] for r in report if r["model"] == 208}, {0, 1})
        self.assertTrue(all(r["bytes"] == len(self.card(0, 208, 0)) for r in report))

    def test_unreadable_retail_map_gives_an_actionable_message(self):
        self.seed(0, 208, 0)
        fake_ht = mock.MagicMock()
        fake_ht.load_map.side_effect = FileNotFoundError(2, "No such file", "Z:/nope.iso")
        with mock.patch.dict(sys.modules, {"halotags": fake_ht}), contextlib.redirect_stdout(io.StringIO()),                 contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaisesRegex(SystemExit, "HALO_XISO"):
                self.scripted.main(["--assets", str(self.root), "--only-model", "208", "--scene", "x10"])
            fake_ht.load_map.side_effect = SystemExit("HALO_XISO not set")
            with self.assertRaisesRegex(SystemExit, "HALO_XISO"):
                self.scripted.main(["--assets", str(self.root), "--only-model", "208", "--scene", "x10"])

    def test_main_restores_the_supersampling_it_lowers(self):
        bi = sys.modules["bake_impostors"]
        self.seed_all()
        before = bi.SS
        bi.SS = 7
        try:
            self.run_cli()
            self.assertEqual(bi.SS, 7)
        finally:
            bi.SS = before

    def test_prune_cache_drops_only_unusable_entries(self):
        self.seed_all()
        live = self.seed(0, 208, 0)
        orphan = self.cache / "00000000-deadbeef.bin"
        orphan.write_bytes(b"x")
        orphan.with_suffix(".json").write_text("{}")
        rows, _ = self.run_cli("--prune-cache")
        self.assertEqual(rows[-1]["pruned"], 2)
        self.assertTrue(live.exists() and live.with_suffix(".json").exists())
        self.assertFalse(orphan.exists())
        rows, _ = self.run_cli()
        self.assertEqual(rows[-1]["pruned"], 0)

    def test_option_parsing_is_outside_the_cache_fingerprint(self):
        source = Path(self.scripted.__file__).read_bytes()
        cut = self.scripted.render_source(Path(self.scripted.__file__))
        self.assertLess(len(cut), len(source))
        self.assertIn(b"def bake_clip", cut)
        self.assertNotIn(b"def parse_scenes", cut)
        self.assertEqual(self.scripted.parse_scenes("x10,2"), {0, 2})


@unittest.skipUnless(INVADER, invader_defs.REASON)
class StaticBakeCliTests(unittest.TestCase):
    """bake_impostors main with the renderer stubbed: CRC column, merging, progress."""

    def setUp(self):
        try:
            import bake_impostors as bi
        except ImportError:
            self.skipTest("numpy/Pillow unavailable")
        from PIL import Image
        self.bi, self.Image = bi, Image
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.models = {10: b"DCMD" + b"1" * 30, 11: b"DCMD" + b"2" * 30, 12: b"DCMD" + b"3" * 30}
        write(self.root / "models.pak", pak(b"DCMP", self.models))
        write(self.root / "anims.pak", pak(b"DCAP", {}))
        self.paths = {10: "scenery" + B + "box" + B + "box", 11: "effects" + B + "spark", 12: "scenery" + B + "crate" + B + "crate"}

    def run_main(self, *args):
        bi = self.bi
        tags = [SimpleNamespace(path=self.paths.get(i, ""), node={"super high detail cutoff": 0.0}) for i in range(13)]
        fake_ht = SimpleNamespace(ROOT=self.root, load_map=lambda name: SimpleNamespace(tags=tags, find=lambda cls: []))

        def fake_bake(model, textures, cutoff):
            head = bi.HEADER.pack(b"DCIM", 1, 58, 512, 8, 0, 7, 9, 0, 0.5, 1.0, cutoff, 0, 0, 0, 0, 0)
            return head + bytes(100), self.Image.new("RGBA", (4, 4))

        out = io.StringIO()
        with mock.patch.dict(sys.modules, {"halotags": fake_ht}), mock.patch.object(bi, "parse_dcmd", return_value={"radius": 1.0}), \
                mock.patch.object(bi, "pose"), mock.patch.object(bi, "load_textures", return_value={}), \
                mock.patch.object(bi, "bake", side_effect=fake_bake), mock.patch.object(bi.cbm, "tint_table", return_value={}), \
                contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
            bi.main(["--assets", str(self.root), "--json-progress", *args])
        return [json.loads(line) for line in out.getvalue().splitlines()]

    def info(self):
        return {r["tag"]: r for r in json.loads((self.root / "impostors.json").read_text())}

    def test_rows_carry_the_model_crc_and_the_pak_format_is_unchanged(self):
        rows = self.run_main()
        info = self.info()
        self.assertEqual(info[10]["model_crc"], zlib.crc32(self.models[10]))
        self.assertEqual(info[11]["skipped"], "excluded")
        self.assertEqual(info[11]["model_crc"], zlib.crc32(self.models[11]))
        self.assertEqual([r["status"] for r in rows if r["stage"] == "static"].count("baked"), 2)
        self.assertEqual(rows[-1]["stage"], "done")
        archive = (self.root / "impostors.pak").read_bytes()
        self.assertEqual(archive[:4], b"DCIP")
        self.assertEqual({tag for tag, _ in self.bi.read_pak(archive)}, {10, 12})

    def test_only_model_list_merges_into_existing_rows(self):
        self.run_main()
        before = self.info()
        self.models[10] = b"DCMD" + b"changed" * 5          # model rebuilt; bake just that one
        write(self.root / "models.pak", pak(b"DCMP", self.models))
        rows = self.run_main("--only-model", "10")
        after = self.info()
        self.assertEqual(sorted(after), [10, 11, 12])
        self.assertNotEqual(after[10]["model_crc"], before[10]["model_crc"])
        self.assertEqual(after[12]["model_crc"], before[12]["model_crc"])       # untouched row
        self.assertEqual(after[11], before[11])
        self.assertEqual(rows[-1]["total"], 1)
        self.assertEqual({tag for tag, _ in self.bi.read_pak((self.root / "impostors.pak").read_bytes())}, {10, 12})

    def test_stale_card_is_seen_by_the_profile_checker(self):
        self.run_main()
        write(self.root / "models.json", [{"tag": t, "name": n} for t, n in self.paths.items()])
        self.models[10] = b"DCMD" + b"newer" * 6
        write(self.root / "models.pak", pak(b"DCMP", self.models))
        ctx = cp.ProfileContext.from_assets(self.root)
        self.assertTrue(ctx.card_status(10).stale)
        self.assertFalse(ctx.card_status(12).stale)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class ExplicitProfileBakeTests(unittest.TestCase):
    def setUp(self):
        import importlib.util
        spec = importlib.util.spec_from_file_location("build_map_under_test", ROOT / "tools/assets/build_map.py")
        self.builder = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(self.builder)

    def test_step_flags_are_passed_as_flags(self):
        """`impostors` runs bake_impostors.py --preview: the flag must not be turned into a path under the repo."""
        seen = []
        with mock.patch.object(self.builder.subprocess, "run", side_effect=lambda command, check: seen.append(command)), \
                contextlib.redirect_stdout(io.StringIO()):
            self.builder.run_a10_step("impostors", bake_impostors=True)   # the full bake (#315: without it only the card rows)
        self.assertEqual(seen[0][-1], "--preview")
        self.assertTrue(seen[0][1].endswith("bake_impostors.py"))

    def test_profile_bake_group_has_the_explicit_order(self):
        self.assertEqual(self.builder.expand_steps(["profile-bake"]),
                         ["custom-models", "preferred-models", "skull-model", "campaign-runtime", "placements", "cinematics", "scripted-impostors", "cutscene-cards"])   # the scenes' clip and static cards (her ruling 2026-10-30)
        self.assertEqual(self.builder.expand_steps(["cinematics", "profile-bake", "sfx"]),
                         ["cinematics", "custom-models", "preferred-models", "skull-model", "campaign-runtime", "placements", "scripted-impostors", "cutscene-cards", "sfx"])
        # imported actors are appended after the converters that build the files and before everything that reads models.json
        order = list(self.builder.A10_STEPS)
        for before in ("models", "bitmaps", "anims", "tags", "impostors"):
            self.assertLess(order.index(before), order.index("custom-models"), before)
        self.assertLess(order.index("custom-models"), order.index("preferred-models"))
        for after in ("campaign-runtime", "cinematics", "scripted-impostors"):
            self.assertLess(order.index("preferred-models"), order.index(after), after)
        self.assertTrue(set(self.builder.A10_PROFILE_STEPS) <= set(self.builder.A10_STEPS))
        self.assertLess(order.index("weapons"), order.index("custom-models"))   # weapons.bin comes with the converted tags
        self.assertLess(list(self.builder.A10_STEPS).index("placements"), list(self.builder.A10_STEPS).index("cinematics"))
        self.assertLess(list(self.builder.A10_STEPS).index("cinematics"), list(self.builder.A10_STEPS).index("scripted-impostors"))

    def test_pin_is_frozen_read_only_and_passed_to_placements_and_cinematics(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            assets = make_assets(tmp / "assets_build/a10")
            project = tmp / "project"
            (project / "versions").mkdir(parents=True)
            profile = {"schema": 1, "id": "v1", "name": "pin", "source_fingerprint": cp.legacy_fingerprint(assets),
                       "actors": [{"scene": "x10", "object_index": 0, "object_name": "crew_a", "representation": "card"}]}
            write(project / "versions/v1.json", profile)
            write(project / "project.json", {"schema": 1, "versions": [{"id": "v1", "name": "pin"}], "build_version_id": "v1"})
            before = sorted((str(p), p.stat().st_mtime_ns) for p in project.rglob("*") if p.is_file())
            with mock.patch.object(self.builder, "B", tmp / "assets_build"), mock.patch.object(cp, "PROJECT", project), \
                    contextlib.redirect_stdout(io.StringIO()):
                frozen = self.builder.freeze_pin()
            self.assertEqual(frozen, tmp / "assets_build/cutscene-profile-build.json")
            saved = json.loads(frozen.read_text())
            self.assertEqual((saved["schema"], saved["name"], saved["placements"]), (3, "pin", []))
            self.assertEqual(before, sorted((str(p), p.stat().st_mtime_ns) for p in project.rglob("*") if p.is_file()))
            commands = []
            def fake_run(cmd, check=None, **kw):   # #315: the step stamp asks a tool for its version line (step_stamps._first_line, capture_output): answer it, record only the steps
                if kw:
                    return self.builder.subprocess.CompletedProcess(cmd, 0, "tool 1.0\n", "")
                commands.append(cmd)

            with mock.patch.object(self.builder.subprocess, "run", side_effect=fake_run), \
                    mock.patch.object(self.builder, "stamp_skips", return_value=False), \
                    contextlib.redirect_stdout(io.StringIO()):   # stamp_skips: the real assets_build/a10 stamps are not this test's input (a current models stamp skipped the step)
                for step in ("placements", "cinematics", "scripted-impostors", "models"):
                    self.builder.run_a10_step(step, frozen)
            carries = {Path(c[1]).stem: "--profile" in c for c in commands}
            self.assertEqual(carries, {"convert_placements": True, "build_cinematics": True, "bake_scripted_impostors": False,
                                       "convert_models": False})

    def test_stage_only_copies_pl_and_impostors_without_running_any_step(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            a10 = tmp / "assets_build/a10"
            for name, data in (("impostors.pak", b"DCIP"), ("models.pak", b"DCMP"), ("bsp/a10a.pl", b"DCPL"),
                               ("bsp/a10a.dcb", b"x"), ("placements.json", b"[]"), ("campaign/cinematics.bin", b"DCCI"),
                               ("campaign/scripted_impostors.pak", b"DCSP")):
                write(a10 / name, data)
            write(tmp / "assets_build/menu/music.dat", b"m")
            from mover_fixture import write_pair   # K2-C3: --stage-only refuses an a10 without its OpenCE mover files
            write_pair(a10 / "bsp", "a10a")
            disc = tmp / "assets_build/disc"
            ran = []
            langs = []   # stage_lang_tables imports tools/lang_strings.py from the copy's ROOT (#344): the stage only has to ask for the tables, the bake is tests/test_lang_stage_hooks.py
            fonts = []   # convert_fonts.py needs the whole tree (halotags, the font sources): the stage only has to ask for it, the real call is tests/test_fresh_deps / the launcher's
            with mock.patch.object(self.builder, "B", tmp / "assets_build"), mock.patch.object(self.builder, "DISC", disc),                     mock.patch.object(self.builder, "A10_DISC", disc / "a10"), mock.patch.object(self.builder, "ROOT", tmp),                     mock.patch.object(self.builder, "run_a10_step", side_effect=lambda *a: ran.append(a)),                     mock.patch.object(self.builder, "ensure_fonts", side_effect=lambda: fonts.append(1)),                     mock.patch.object(self.builder, "stage_lang_tables", side_effect=lambda *args: langs.append(args)),                     mock.patch.object(self.builder, "campaign_dependencies", return_value={}),                     mock.patch.object(self.builder, "freeze_pin", side_effect=AssertionError("stage-only must not read the pin")),                     contextlib.redirect_stdout(io.StringIO()):
                self.builder.main(["--map", "a10", "--stage-only"])
            self.assertEqual(ran, [])
            self.assertEqual(len(langs), 1)   # and for the language tables once (stage_a10_disc, #344)
            self.assertEqual(fonts, [1])   # stage_a10_disc asks for the fonts exactly once (Lead 2026-11-13), as before
            staged = {str(p.relative_to(disc / "a10")).replace("\\", "/") for p in (disc / "a10").rglob("*") if p.is_file()}
            self.assertTrue({"models.pak", "bsp/a10a.pl", "bsp/a10a.dcb", "campaign/cinematics.bin"} <= staged, staged)
            self.assertNotIn("impostors.pak", staged)   # DEPRECATED 2026-10-29: the full bake is never staged
            self.assertIn("campaign/scripted_impostors.pak", staged)   # the scenes' clip cards are (her ruling 2026-10-30)
            self.assertNotIn("placements.json", staged)   # host-only editor database stays off the disc
            on_disc = [p for p in disc.rglob("*") if p.is_file()]
            self.assertFalse([p for p in on_disc if p.suffix in (".json", ".png", ".obj", ".md", ".txt")])   # PC only

    def test_no_project_means_no_pin(self):
        # a folder that ships no Recommended Settings (an explicit / test folder): no project.json means no pin
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(cp, "PROJECT", Path(tmp) / "none"), mock.patch.object(cp, "RECOMMENDED_DIR", Path(tmp) / "no-recommended"):
            self.assertIsNone(self.builder.freeze_pin(Path(tmp) / "pin.json"))

    def test_default_folder_without_project_gives_the_recommended_pin(self):
        # by design (tools/mapeditor/recommended): the editor's default folder with no project.json is served the shipped Recommended Settings
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(cp, "PROJECT", Path(tmp) / "none"):
            self.assertEqual(cp.recommended_map_of(cp.PROJECT), "a10")
            self.assertFalse(cp.PROJECT.exists())   # served from memory, nothing written


@unittest.skipUnless(INVADER, invader_defs.REASON)
class BuildScriptTests(unittest.TestCase):
    def test_make_bake_target_uses_the_python_variable_not_bare_python(self):
        text = (ROOT / "Makefile").read_text()
        recipe = text[text.index("cutscene-profile-bake:"):]
        self.assertIn('"$(PYTHON)"', recipe)
        self.assertNotRegex(recipe.split("clean:")[0], r"(?m)^\s+python ")
        self.assertIn("--only profile-bake", recipe)
        self.assertIn("PROFILE_BAKED", recipe)
        self.assertIn("numpy", recipe)

    def test_disc_recipe_quotes_python_for_windows_paths_with_spaces(self):
        text = (ROOT / "Makefile").read_text()
        rule = text[text.index("\ndisc:"):text.index("cutscene-profile-bake:", text.index("\ndisc:"))]
        self.assertIn('"$(PYTHON)" tools/verify_build_inputs.py', rule)
        self.assertIn('"$(PYTHON)" tools/scrub_build_identity.py', rule)
        self.assertIn('"$(PYTHON)" tools/disc_sort.py', rule)

    def test_default_image_is_the_next_numbered_name_and_no_dev_name_is_left(self):
        ps1 = (ROOT / "tools/build-game.ps1").read_text()
        self.assertIn('build_number.py" name', ps1)   # the default name comes from the build number, not a fixed file name
        self.assertNotIn("halo-dce-dev", ps1)
        self.assertNotIn("halo-dce.cdi", ps1)
        self.assertIn("PROFILE_BAKED", ps1)
        self.assertIn("numpy", (ROOT / "tools/assets/cutscene_baking.py").read_text())

    def run_build_sh(self, **env):
        """build-game.sh with a stub environ.sh and a stub make that prints the CDI_OUT it receives."""
        import os
        import shutil
        import subprocess
        bash = shutil.which("bash")
        if not bash or not shutil.which("cygpath"):
            self.skipTest("bash/cygpath unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            kos = Path(tmp) / "kos"
            kos.mkdir()
            (kos / "environ.sh").write_text("true\n")
            bin_dir = Path(tmp) / "bin"
            bin_dir.mkdir()
            (bin_dir / "make").write_text('#!/bin/sh\necho "CDI_OUT=$CDI_OUT"\n', newline="\n")
            (bin_dir / "make").chmod(0o755)
            full = {k: v for k, v in os.environ.items() if k not in ("CDI_OUT", "DC_OUT", "PYTHON")}
            full.update(KOS_BASE=str(kos), PATH=f"{bin_dir}{os.pathsep}{full['PATH']}", **env)
            done = subprocess.run([bash, str(ROOT / "tools/build-game.sh")], env=full, capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        return done.stdout.strip().splitlines()[-1]

    def test_numbered_default_lives_in_dc_out_and_cdi_out_overrides(self):
        # the number comes from docs/BUILDS.md and src/version.h, so only the shape of the name is pinned here
        default = self.run_build_sh()
        self.assertTrue(default.startswith("CDI_OUT=out/halo-dce-v"), default)
        self.assertTrue(default.endswith(".cdi"), default)
        self.assertNotIn("dev", default)
        out = self.run_build_sh(DC_OUT="Z:/example-out")
        self.assertIn("/example-out/halo-dce-v", out)
        self.assertTrue(out.endswith(".cdi"), out)
        self.assertNotIn("\\", out)
        self.assertEqual(self.run_build_sh(DC_OUT="Z:/example-out", CDI_OUT="out/halo-dce-small.cdi"), "CDI_OUT=out/halo-dce-small.cdi")


if __name__ == "__main__":
    unittest.main()
