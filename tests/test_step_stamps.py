"""#315 S1 / S2: per-step stamps (tools/assets/step_stamps.py). A step is current only when its sources, data, inputs and settings are unchanged
and every recorded output is there with the same bytes; an undeclared step is never current; the dry mode reports and still runs."""
import json
import os
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import step_stamps as ss  # noqa: E402

ROW = {"sources": ("tools/assets/step_stamps.py",), "data": ("tools/assets/step_stamps.py",), "inputs": ("models.pak",),
       "settings": ("PLAY_MODE",), "outputs": ("bitmaps.pak", "bitmaps.json")}


class Stamps(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.map = Path(self.tmp.name) / "c40"
        self.map.mkdir()
        (self.map / "models.pak").write_bytes(b"models")
        self.patch = mock.patch.dict(ss.STEPS, {"bitmaps": ROW}, clear=True)
        self.patch.start()
        self.env = mock.patch.dict(os.environ, {"PLAY_MODE": "emulator"})
        self.env.start()

    def tearDown(self):
        self.env.stop()
        self.patch.stop()
        self.tmp.cleanup()

    def bake(self):
        t = time.time()
        before = ss.stamp(self.map, "bitmaps")
        (self.map / "bitmaps.pak").write_bytes(b"pak")
        (self.map / "bitmaps.json").write_text("{}")
        return ss.record(self.map, "bitmaps", before, t, 1.0)

    def test_undeclared_is_never_current(self):
        self.assertEqual(ss.current(self.map, "models"), (False, "not declared (always runs)"))
        self.assertFalse(ss.record(self.map, "models", ss.stamp(self.map, "models")))

    def test_a_recorded_step_is_current_until_anything_moves(self):
        self.assertEqual(ss.current(self.map, "bitmaps"), (False, "no stamp yet"))
        self.assertTrue(self.bake())
        self.assertEqual(ss.current(self.map, "bitmaps"), (True, "current"))
        (self.map / "models.pak").write_bytes(b"models, edited")
        self.assertEqual(ss.current(self.map, "bitmaps"), (False, "inputs changed: models.pak"))
        self.bake()
        os.environ["PLAY_MODE"] = "gdrom"
        self.assertEqual(ss.current(self.map, "bitmaps"), (False, "settings changed: PLAY_MODE"))
        self.bake()
        with mock.patch.object(ss, "sha16", side_effect=lambda p: "edited" if Path(p).name == "step_stamps.py" else ss.hashlib.sha256(Path(p).read_bytes()).hexdigest()[:16]):
            self.assertFalse(ss.current(self.map, "bitmaps")[0])   # a source edit

    def test_an_edited_or_missing_output_is_not_current(self):
        self.bake()
        (self.map / "bitmaps.pak").write_bytes(b"hand edit")
        self.assertEqual(ss.current(self.map, "bitmaps"), (False, "output changed since its bake: bitmaps.pak"))
        self.bake()
        (self.map / "bitmaps.json").unlink()
        self.assertEqual(ss.current(self.map, "bitmaps"), (False, "output missing: bitmaps.json"))

    def test_a_step_that_wrote_nothing_claims_nothing(self):
        (self.map / "bitmaps.pak").write_bytes(b"old")
        old = time.time() - 3600
        os.utime(self.map / "bitmaps.pak", (old, old))
        self.assertFalse(ss.record(self.map, "bitmaps", ss.stamp(self.map, "bitmaps"), time.time()))

    def test_disc_identity_not_its_path(self):
        disc = Path(self.tmp.name) / "my disc.iso"
        disc.write_bytes(b"disc")
        with mock.patch.dict(ss.STEPS, {"bitmaps": {**ROW, "settings": ("HALO_XISO",)}}), mock.patch.dict(os.environ, {"HALO_XISO": str(disc)}):
            self.bake()
            self.assertNotIn("my disc", (self.map / ss.STAMPS).read_text(encoding="utf-8"))
            self.assertTrue(ss.current(self.map, "bitmaps")[0])
            disc.write_bytes(b"an updated disc")
            self.assertEqual(ss.current(self.map, "bitmaps"), (False, "settings changed: HALO_XISO"))

    def test_the_stamp_is_taken_before_the_step(self):
        # a step that rewrites its own input (fanfare_audio rewrites tagindex.bin) records the input it READ, so the next identical run is current
        with mock.patch.dict(ss.STEPS, {"bitmaps": {**ROW, "outputs": ("bitmaps.pak", "models.pak")}}):
            t = time.time()
            before = ss.stamp(self.map, "bitmaps")
            (self.map / "models.pak").write_bytes(b"models, rewritten by the step")
            (self.map / "bitmaps.pak").write_bytes(b"pak")
            ss.record(self.map, "bitmaps", before, t)
            self.assertEqual(ss.current(self.map, "bitmaps"), (False, "inputs changed: models.pak"))   # the input moved: run again
            t = time.time()
            before = ss.stamp(self.map, "bitmaps")
            ss.record(self.map, "bitmaps", before, t - 1)
            self.assertTrue(ss.current(self.map, "bitmaps")[0])

    def test_tools_and_arena_inputs(self):
        with mock.patch.dict(ss.STEPS, {"bitmaps": {**ROW, "tools": ("gcc",), "inputs": ("^h2/zanzibar/zanzibar.dcc",)}}), \
             mock.patch.object(ss, "tool_identity", return_value="gcc-13"):
            h2 = self.map.parent / "h2" / "zanzibar"
            h2.mkdir(parents=True)
            (h2 / "zanzibar.dcc").write_bytes(b"arena")
            self.bake()
            self.assertIn("^h2/zanzibar/zanzibar.dcc", ss.read(self.map)["bitmaps"]["parts"]["inputs"])
            (h2 / "zanzibar.dcc").write_bytes(b"arena, reconverted")
            self.assertEqual(ss.current(self.map, "bitmaps"), (False, "inputs changed: ^h2/zanzibar/zanzibar.dcc"))
            self.bake()
            with mock.patch.object(ss, "tool_identity", return_value="gcc-14"):
                self.assertEqual(ss.current(self.map, "bitmaps"), (False, "tools changed: gcc"))
        with mock.patch.object(ss.shutil, "which", return_value=None):
            self.assertEqual(ss.tool_identity("gcc"), ss.hashlib.sha256(b"none").hexdigest()[:16])   # no gcc is an identity too

    def test_the_closure_follows_lazy_imports_and_packages(self):
        with tempfile.TemporaryDirectory() as d:
            r = Path(d)
            (r / "tools" / "assets" / "pkg").mkdir(parents=True)
            (r / "tools" / "assets" / "step.py").write_text("import top\ndef go():\n    import lazy\n    from pkg import x\n", encoding="utf-8")
            (r / "tools" / "assets" / "top.py").write_text("", encoding="utf-8")
            (r / "tools" / "assets" / "lazy.py").write_text("def f():\n    import deep\n", encoding="utf-8")
            (r / "tools" / "assets" / "deep.py").write_text("", encoding="utf-8")
            (r / "tools" / "assets" / "pkg" / "__init__.py").write_text("", encoding="utf-8")
            (r / "tools" / "assets" / "pkg" / "a10.py").write_text("", encoding="utf-8")
            self.assertEqual(ss.source_closure(["tools/assets/step.py"], r),
                             ["tools/assets/deep.py", "tools/assets/lazy.py", "tools/assets/pkg/__init__.py", "tools/assets/pkg/a10.py",
                              "tools/assets/step.py", "tools/assets/top.py"])
            self.assertEqual(ss.source_closure(["tools/assets/step.py"], r, leaf=["tools/assets/lazy.py"]),   # a leaf is hashed, its imports are not followed (lazy.py's deep.py goes)
                             ["tools/assets/lazy.py", "tools/assets/pkg/__init__.py", "tools/assets/pkg/a10.py", "tools/assets/step.py", "tools/assets/top.py"])

    def test_the_declared_steps(self):
        self.patch.stop()
        try:
            for step in ("audio", "cinematics", "mp-nav", "mp-nav-zanzibar", "mp-nav-lockout"):
                self.assertIn(step, ss.STEPS)
            for cached in ("bitmaps", "models"):   # her yes 2026-11-12: later steps rewrite their paks in place, so these are cached
                self.assertTrue(ss.STEPS[cached]["cache"])
            for h2 in ("zanzibar", "lockout", "midship", "cyclotron"):   # Parity 2026-11-12: an arena's stamp reads only the arena's own files,
                for g in ss.STEPS[f"mp-nav-{h2}"]["inputs"]:          # never the host folder the host job is still writing
                    self.assertTrue(g.startswith("^h2/{arena}/") or g == "mpgame_{arena}.bin", g)
            self.assertIn("^h2/{arena}/{arena}.objects.dcc", ss.STEPS["mp-nav-midship"]["inputs"])   # #499: the nav is baked over the collision the level stages
            self.assertIn("^h2/{arena}/{arena}.dcc", ss.STEPS["mp-nav-lockout"]["inputs"])
            self.assertIn("sfx/sfx_quality.json", ss.STEPS["audio"]["inputs"])
            self.assertIn("src/vehicle.c", ss.STEPS["cinematics"]["data"])
            closure = ss.source_closure(ss.STEPS["mp-nav"]["sources"])
            self.assertIn("tools/assets/arena_bake.py", closure)   # mp_nav_bake imports everything inside functions
            audio = ss.source_closure(ss.STEPS["audio"]["sources"], leaf=ss.STEPS["audio"]["leaf"])   # b19: a graphics-only edit (torch_bump.py) re-ran every map's audio, three at once hit the page file
            for needed in ("tools/audio/convert_audio.py", "tools/assets/fanfare_audio.py", "tools/assets/custom_models.py"):   # the tagindex reader / writer stays an input
                self.assertIn(needed, audio)
            for graphics in ("tools/assets/convert_bitmaps.py", "tools/assets/convert_models.py", "tools/assets/convert_bsp.py", "tools/assets/torch_bump.py", "tools/assets/build_map.py"):
                self.assertNotIn(graphics, audio)
                self.assertIn(graphics, ss.source_closure(ss.STEPS["audio"]["sources"]))   # without the stop the chain is there: the stop is what removes it
        finally:
            self.patch.start()

    def test_the_s2_compare_names_a_step_that_wrote_other_bytes(self):
        report = Path(self.tmp.name) / "dry.jsonl"
        self.bake()
        expected = ss.read(self.map)["bitmaps"]["outputs"]
        ss.dry_report("c40", "bitmaps", True, "current", report, expected)
        self.bake()   # the step ran anyway: same bytes
        self.assertEqual(ss.compare(report, self.map.parent), (["c40 bitmaps"], []))
        ss.dry_report("c40", "bitmaps", True, "current", report, expected)
        t = time.time()
        before = ss.stamp(self.map, "bitmaps")
        (self.map / "bitmaps.pak").write_bytes(b"other bytes: an undeclared input")
        ss.record(self.map, "bitmaps", before, t)
        self.assertEqual(ss.compare(report, self.map.parent), ([], ["c40 bitmaps: bitmaps.pak"]))

    def test_build_map_records_and_the_dry_mode_still_runs(self):
        sys.path.insert(0, str(ROOT / "tools"))
        import contextlib
        import io
        import build_map as bm
        ran = []

        def fake_run(command, env=None):
            ran.append(command)
            (self.map / "bitmaps.pak").write_bytes(b"pak")
            (self.map / "bitmaps.json").write_text("{}")

        table = {"bitmaps": ["tools/assets/convert_bitmaps.py", "--map", "c40"]}
        with mock.patch.object(bm, "B", self.map.parent), mock.patch.object(bm, "steps", return_value=table), mock.patch.object(bm, "check_cs_patch"), \
             mock.patch.object(bm, "record_bake"), mock.patch.object(bm, "run", side_effect=fake_run), \
             mock.patch.object(ss, "DRY_REPORT", Path(self.tmp.name) / "dry.jsonl"), contextlib.redirect_stdout(io.StringIO()) as out:
            with mock.patch.dict(os.environ, {ss.MODE_VAR: "off"}):
                bm.build("c40")   # record only
            self.assertIn("bitmaps", ss.read(self.map))
            with mock.patch.dict(os.environ, {ss.MODE_VAR: "dry"}):
                bm.build("c40")
        self.assertEqual(len(ran), 2)   # dry: reported, and run anyway
        self.assertIn("c40 bitmaps: would skip (current)", out.getvalue())
        self.assertEqual(ss.compare(Path(self.tmp.name) / "dry.jsonl", self.map.parent), (["c40 bitmaps"], []))

    def test_the_record_lock_is_for_threads_of_one_process(self):
        # Parity 2026-11-12: RECORD_LOCK is a threading.Lock; it holds only while build_batches runs a map's jobs as threads (ThreadPoolExecutor)
        import threading
        self.assertIsInstance(ss.RECORD_LOCK, type(threading.Lock()))
        src = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        body = src[src.index("def build_batches"):src.index("def main")]
        self.assertIn("ThreadPoolExecutor", body)
        self.assertNotIn("ProcessPoolExecutor", body)

    def test_a_command_change_is_a_stamp_change(self):
        self.bake()
        rec = ss.read(self.map)
        rec["bitmaps"]["parts"]["command"] = ["tools/assets/convert_bitmaps.py", "--map", "c40"]
        before = ss.stamp(self.map, "bitmaps", ["tools/assets/convert_bitmaps.py", "--map", "c40"])
        rec["bitmaps"]["stamp"] = before["stamp"]
        (self.map / ss.STAMPS).write_text(json.dumps(rec), encoding="utf-8")
        self.assertTrue(ss.current(self.map, "bitmaps", before)[0])
        lod = ss.stamp(self.map, "bitmaps", [sys.executable, str(ROOT / "tools/assets/convert_bitmaps.py"), "--map", "c40", "--vehicle-lod"])
        self.assertEqual(lod["parts"]["command"], ["tools/assets/convert_bitmaps.py", "--map", "c40", "--vehicle-lod"])   # no interpreter, repo-relative
        self.assertEqual(ss.current(self.map, "bitmaps", lod), (False, "command changed: --map c40 --vehicle-lod"))

    def test_the_chunk_count_is_not_part_of_the_stamp(self):
        # #315 sharding 2: --chunks N|auto picks how many processes, never the bytes; a bake with another count (another PC's budget) keeps the skip and the cache
        self.bake()
        plain = ss.stamp(self.map, "bitmaps", ["tools/assets/convert_bitmaps.py", "--map", "c40"])
        for n in ("auto", "1", "8"):
            chunked = ss.stamp(self.map, "bitmaps", ["tools/assets/convert_bitmaps.py", "--map", "c40", "--chunks", n, "--vehicle-lod"])
            self.assertEqual(chunked["parts"]["command"], ["tools/assets/convert_bitmaps.py", "--map", "c40", "--vehicle-lod"])
        self.assertEqual(ss.stamp(self.map, "bitmaps", ["tools/assets/convert_bitmaps.py", "--map", "c40", "--chunks", "auto"])["stamp"], plain["stamp"])
        import build_map as bm
        self.assertEqual(bm.steps("c40")["bitmaps"][1:5], ["--map", "c40", "--chunks", "auto"])

    def test_a_cached_step_keeps_its_own_outputs_and_restores_them(self):
        with mock.patch.dict(ss.STEPS, {"bitmaps": {**ROW, "cache": True}}):
            self.bake()
            cache = self.map / ss.CACHE_DIR / "bitmaps"
            self.assertEqual((cache / "bitmaps.pak").read_bytes(), b"pak")
            (self.map / "bitmaps.pak").write_bytes(b"pak + preferred-models")   # a later step rewrites it in place
            self.assertEqual(ss.current(self.map, "bitmaps"), (True, "current"))   # the cache is what the step wrote
            self.assertTrue(ss.restore(self.map, "bitmaps"))
            self.assertEqual((self.map / "bitmaps.pak").read_bytes(), b"pak")   # back as the step wrote it; the later steps run again
            (cache / "bitmaps.json").unlink()
            self.assertEqual(ss.current(self.map, "bitmaps"), (False, "cache missing: bitmaps.json"))
            self.assertFalse(ss.restore(self.map, "bitmaps"))
            self.bake()   # a new bake swaps a fresh cache in
            (cache / "bitmaps.pak").write_bytes(b"hand edit")
            self.assertEqual(ss.current(self.map, "bitmaps"), (False, "output changed since its bake: bitmaps.pak"))

    def test_skip_mode_restores_a_cached_step_and_runs_the_rest(self):
        sys.path.insert(0, str(ROOT / "tools"))
        import contextlib
        import io
        import build_map as bm
        ran = []

        def fake_run(command, env=None):
            ran.append(command[0])
            if "convert_bitmaps" in command[0]:
                (self.map / "bitmaps.pak").write_bytes(b"pak")
                (self.map / "bitmaps.json").write_text("{}")
            else:   # preferred-models: rewrites bitmaps.pak in place
                (self.map / "bitmaps.pak").write_bytes((self.map / "bitmaps.pak").read_bytes() + b" + preferred")

        table = {"bitmaps": ["tools/assets/convert_bitmaps.py", "--map", "c40"], "preferred-models": ["tools/assets/apply_preferred_models.py", "--map", "c40"]}
        with mock.patch.dict(ss.STEPS, {"bitmaps": {**ROW, "cache": True}}), mock.patch.object(bm, "B", self.map.parent), \
             mock.patch.object(bm, "steps", return_value=table), mock.patch.object(bm, "check_cs_patch"), mock.patch.object(bm, "record_bake"), \
             mock.patch.object(bm, "run", side_effect=fake_run), contextlib.redirect_stdout(io.StringIO()) as out:
            bm.build("c40")
            full = (self.map / "bitmaps.pak").read_bytes()
            with mock.patch.dict(os.environ, {ss.MODE_VAR: "skip"}):
                bm.build("c40")
        self.assertEqual(ran, ["tools/assets/convert_bitmaps.py", "tools/assets/apply_preferred_models.py", "tools/assets/apply_preferred_models.py"])
        self.assertEqual((self.map / "bitmaps.pak").read_bytes(), full)   # byte-identical to the full bake: restored, then edited once
        self.assertIn("c40 bitmaps: skipped, current", out.getvalue())

    def test_the_dry_report_is_one_line_per_decision(self):
        report = Path(self.tmp.name) / "dry.jsonl"
        ss.dry_report("c40", "bitmaps", True, "current", report)
        ss.dry_report("c40", "models", False, "not declared (always runs)", report)
        rows = [json.loads(line) for line in report.read_text(encoding="utf-8").splitlines()]
        self.assertEqual([(r["step"], r["would_skip"]) for r in rows], [("bitmaps", True), ("models", False)])


class SkipDefault(unittest.TestCase):   # the real STEPS table (Stamps.setUp swaps in its own)
    def test_skip_is_the_default_and_off_runs_every_step(self):
        # Lead 2026-11-13: skip ON after the S2 proof (82 would-skip steps wrote the same bytes, 0 DIFFERENT; docs/BUILD.md "Bake step stamps")
        for value, want in (("", "skip"), ("  ", "skip"), ("skip", "skip"), ("SKIP", "skip"), ("dry", "dry"), ("off", "off")):
            with mock.patch.dict(os.environ, {ss.MODE_VAR: value}):
                self.assertEqual(ss.mode(), want, value)
        with mock.patch.dict(os.environ, {}, clear=True):
            self.assertEqual(ss.mode(), "skip")

    def test_cinematics_does_not_stamp_its_own_bin(self):
        # S2 proof: c10's bake 2 ran again ("inputs changed: campaign/cinematics.bin") though it wrote the same bytes; the bin is the step's output
        row = ss.STEPS["cinematics"]
        self.assertIn("campaign/cinematics.bin", row["outputs"])
        self.assertNotIn("campaign/cinematics.bin", row["inputs"])


if __name__ == "__main__":
    unittest.main()
