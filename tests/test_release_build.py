"""#316 (her order 2026-11-12): the launcher builds EXACTLY like Lead's full release (TESTER) image: tools/release_build.py holds the image arguments and
the gates (Parity's release list, the b13 batch moved into the repo), tools/audio_consistency.py the audio gate, launcher.build_steps runs them in order."""
import json
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "launcher"), str(ROOT / "tools"), str(ROOT / "tools" / "assets")]
import audio_consistency  # noqa: E402
import launcher  # noqa: E402
import release_build as rb  # noqa: E402

PS = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass"]


class FakeGit:
    def __init__(self, head="a" * 40, dirty="", diff="", diff_code=0):
        self.head, self.dirty, self.diff, self.diff_code = head, dirty, diff, diff_code

    def __call__(self, argv, **kw):
        if "diff" in argv:
            return subprocess.CompletedProcess(argv, self.diff_code, self.diff, "")
        out = self.head if "rev-parse" in argv else self.dirty if "status" in argv else ""
        return subprocess.CompletedProcess(argv, 0, out, "")


class ReleaseArguments(unittest.TestCase):
    def test_launcher_release_steps_pin_the_build_game_arguments(self):
        steps = launcher.build_steps({"PLAY_MODE": "emulator", "BUILD_CONTENT": "both", "BAKE_RESERVE_THREADS": "4"})
        labels = [label for label, _ in steps]
        self.assertEqual(labels[4:], ["Check the tree and note what the bake must not change", "Bake both halves", "Check the bake",
                                      "Compile the game and write the disc image"])
        script = str(ROOT / "tools" / "build-game.ps1")
        self.assertEqual(steps[4][1][1:], [str(rb.ROOT / "tools" / "release_build.py"), "preflight"])
        self.assertEqual(steps[5][1], PS + ["-File", script, "-Content", "both", "-BakeOnly"])
        self.assertEqual(steps[6][1][1:], [str(rb.ROOT / "tools" / "release_build.py"), "gates"])
        budget = launcher.bake_limits().budget(reserve="4")
        self.assertEqual(steps[7][1][:5], PS + ["-Command"])
        self.assertEqual(steps[7][1][5], f"& '{script}' -Content both -SkipProfileBake -Tester -MakeArgs @('disc','-j{budget}'); exit $LASTEXITCODE")
        self.assertEqual(launcher.build_steps({"PLAY_MODE": "gdemu", "BUILD_CONTENT": "both", "BAKE_RESERVE_THREADS": "4"}), steps)   # GDemu = emulator image

    def test_launcher_image_is_the_tester_path(self):
        # Lead's TESTER image (bake_b13 Build-Image 'tester', now release_build.images): build-game.ps1 -Content both -SkipProfileBake -Tester -MakeArgs disc,-jN
        self.assertEqual(rb.RELEASE_IMAGE_ARGS, rb.PARITYTEST_IMAGE_ARGS + ("-Tester",))
        self.assertEqual(rb.PARITYTEST_IMAGE_ARGS, ("-Content", "both", "-SkipProfileBake"))
        self.assertEqual(rb.make_args(28), ["disc", "-j28"])
        src = (ROOT / "tools" / "release_build.py").read_text(encoding="utf-8")
        self.assertIn('("tester", RELEASE_IMAGE_ARGS, tester)', src)   # Lead's batch and the launcher take the same tuple
        ps = (ROOT / "tools" / "build-game.ps1").read_text(encoding="utf-8")
        self.assertIn('@(if ($Tester) { "--tester" })', ps)   # -Tester = build_number.py name --tester: no -PARITYTEST, SERIAL_VERBOSE 0 from the name
        self.assertIn("[ValidateSet(0, 1, 3)][int]$BakeEffort = 0", ps)   # -BakeOnly with no -BakeEffort = every map at once
        doc = (ROOT / "docs" / "BUILD.md").read_text(encoding="utf-8")
        self.assertIn("build-game.ps1 -Content both -SkipProfileBake -Tester -MakeArgs disc,-j<cores>", doc)

    def test_tester_name_and_mp_approval(self):
        import build_number
        self.assertFalse(build_number.MP_APPROVED)
        self.assertFalse(launcher.MP_APPROVED)
        name = build_number.image_name(content="both", tester=True)
        self.assertRegex(name, launcher.IMAGE_NAMES["both"])
        self.assertNotIn("PARITYTEST", name)
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(launcher.built_image({"DC_OUT": tmp, "BUILD_CONTENT": "both"}).name, "halo-dce-v*-b*-full-mp*.cdi")
            self.assertEqual(launcher.built_image({"DC_OUT": tmp, "BUILD_CONTENT": "multiplayer"}).name, "halo-dce-v*-b*-mp*-PARITYTEST.cdi")

    def test_cli_prints_the_image_arguments(self):
        result = subprocess.run([sys.executable, "-B", str(ROOT / "tools" / "release_build.py"), "image-args"], capture_output=True, text=True)
        self.assertEqual(result.stdout.split(), list(rb.RELEASE_IMAGE_ARGS))


class KeepIdentical(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.built = self.tmp / "assets_build"
        for rel in ("a30/bsp/a30_a.dcb", "a30/bsp/a30_a.vis", "a30/collision.pak", "a30/audio/dialogue_index.bin", "a30/models.pak",
                    "disc/a30/bsp/a30_a.dcb", "a30/static_bakes_candidate/a30_a.vis"):
            (self.built / rel).parent.mkdir(parents=True, exist_ok=True)
            (self.built / rel).write_bytes(rel.encode())
        self.keep, self.last = self.tmp / "keep.txt", self.tmp / "last_bake.json"
        self.lines = []

    def save(self, run, built=None):
        rb.keep_save(self.keep, built or self.built, run, self.last)

    def compare(self, run):
        with patch.object(rb, "LOGS", self.tmp):
            return rb.keep_compare(self.keep, self.built, run, self.lines.append, self.last)

    def made_by(self, run):
        rb.record_bake(run, self.last)

    def test_selection_has_the_chunk_visibility_and_leaves_out_the_staged_disc_and_the_candidates(self):
        self.assertEqual([p.relative_to(self.built).as_posix() for p in rb.keep_files(self.built)],
                         ["a30/audio/dialogue_index.bin", "a30/bsp/a30_a.dcb", "a30/bsp/a30_a.vis", "a30/collision.pak"])   # Parity 2: bsp/*.vis

    def test_same_bytes_passes(self):
        self.made_by(FakeGit())
        self.save(FakeGit())
        self.assertEqual("", self.compare(FakeGit()))
        self.assertIn("4 file(s) compared, 0 changed", self.lines[-1])

    def test_changed_file_with_no_producer_change_stops(self):
        self.made_by(FakeGit())
        self.save(FakeGit())
        (self.built / "a30" / "bsp" / "a30_a.vis").write_bytes(b"other")
        line = self.compare(FakeGit())
        self.assertIn("1 file(s) a bake must never change did change while their producers did not", line)
        self.assertIn("a30/bsp/a30_a.vis", line)
        # a newer commit that changed no generator (docs, src/, tests) is the same rule
        self.save(FakeGit(head="b" * 40))
        (self.built / "a30" / "bsp" / "a30_a.vis").write_bytes(b"third")
        self.assertIn("while their producers did not", self.compare(FakeGit(head="b" * 40, diff="")))

    def test_a_change_passes_only_when_its_own_producer_changed(self):
        # Parity 2026-11-12 (316b): per keep file, its producer; any other change stops naming the file
        self.made_by(FakeGit())
        self.save(FakeGit(head="b" * 40))
        (self.built / "a30" / "bsp" / "a30_a.dcb").write_bytes(b"other")
        self.assertEqual("", self.compare(FakeGit(head="b" * 40, diff="tools/assets/convert_bsp.py\n")))
        self.assertIn("1 change(s), each with its producer changed since aaaaaaaa", self.lines[-1])
        self.assertEqual("a30/bsp/a30_a.dcb: tools/assets/convert_bsp.py\n", (self.tmp / "keep_changed.txt").read_text(encoding="utf-8"))
        (self.built / "a30" / "bsp" / "a30_a.vis").write_bytes(b"other")   # the .vis producer (export_chunk_vis / static_bakes) did not change
        line = self.compare(FakeGit(head="b" * 40, diff="tools/assets/convert_bsp.py\nsrc/level.c\n"))
        self.assertIn("1 file(s) a bake must never change did change while their producers did not (first: a30/bsp/a30_a.vis)", line)
        self.assertIn("a30/bsp/a30_a.vis: NO producer changed", (self.tmp / "keep_changed.txt").read_text(encoding="utf-8"))
        self.assertIn("not in this clone's history", self.compare(FakeGit(head="b" * 40, diff_code=128)))

    def test_producers_are_the_writers_and_their_module_imports(self):
        self.assertEqual(rb.producers_of("a30/bsp/a30_b.vis"), ("tools/assets/export_chunk_vis.py", "tools/assets/static_bakes.py"))
        self.assertIn("tools/assets/convert_bsp.py", rb.producer_files(rb.producers_of("a30/bsp/a30_a.dcb")))
        self.assertIn("tools/assets/convert_collision.py", rb.producer_files(rb.producers_of("a30/bsp/a30_a.dcc")))
        self.assertIn("tools/assets/build_dialogue.py", rb.producer_files(rb.producers_of("a30/audio/dialogue_index.bin")))
        self.assertIn("tools/assets/ambient_bank.py", rb.producer_files(rb.producers_of("a30/sfx/ambient.bin")))
        for rel in ("a.dcb", "a.dcc", "a.vis", "ambient.bin", "dialogue_index.bin"):
            self.assertLess(len(rb.producer_files(rb.producers_of(rel))), 30, rel)   # never the whole bake (a transitive closure is about 92)

    def test_no_silent_skip(self):
        # Parity 1: a dirty tree after the bake, a source change during the build, or no hashes from before all STOP
        self.made_by(FakeGit())
        self.save(FakeGit())
        self.assertIn("the bake changed a tracked file (src/level.c)", self.compare(FakeGit(dirty=" M src/level.c")))
        self.assertIn("changed while this build ran", self.compare(FakeGit(head="b" * 40)))
        self.keep.unlink()
        self.assertIn("run python tools/release_build.py preflight", self.compare(FakeGit()))

    def test_first_bake_has_nothing_to_protect(self):
        self.save(FakeGit(), built=self.tmp / "empty")
        self.assertEqual("", self.compare(FakeGit()))
        self.assertIn("first bake", self.lines[-1])

    def test_the_settings_hash_never_writes_the_disc_paths(self):
        self.made_by(FakeGit())
        self.save(FakeGit())
        head = json.loads(self.keep.read_text(encoding="utf-8").splitlines()[0])
        self.assertEqual(set(head), {"now", "made_by"})
        self.assertEqual(set(head["now"]), {"head", "clean", "settings"})
        self.assertRegex(head["now"]["settings"], r"^[0-9a-f]{16}$")


class Preflight(unittest.TestCase):
    def run_preflight(self, content, git, pins, said=None):
        with patch.object(rb, "keep_save", lambda run: 0), patch.object(rb, "config_value", lambda key: pins if key == "XP_OFFICIAL_PINS_FILE" else ""):
            return rb.preflight(content, git, (said if said is not None else []).append)

    def test_a_dirty_tree_stops_before_the_bake(self):
        self.assertIn("tracked tree has changes (src/level.c)", self.run_preflight("both", FakeGit(dirty=" M src/level.c"), ""))

    def test_pins_set_but_missing_or_invalid_stops_and_unset_warns(self):
        # Lead's ruling 2026-11-12 (as mk/mp.mk): a release build that names a pins file needs it valid; a player's clone has none: one warning
        said = []
        self.assertEqual("", self.run_preflight("both", FakeGit(), "", said))
        self.assertIn("warning: no official crossplay server on this disc", said[0])
        self.assertIn("broadband still lists v42 servers", said[0])
        line = self.run_preflight("both", FakeGit(), "Z:/no/such/file.cfg")
        self.assertIn("XP_OFFICIAL_PINS_FILE is set but that file is not there", line)
        self.assertNotIn("Z:/no", line)   # the value is never printed
        with tempfile.TemporaryDirectory() as tmp:
            good, bad = Path(tmp) / "good.cfg", Path(tmp) / "bad.cfg"
            good.write_bytes(b"a" * 32 + b"0" * 32 + b"\tExample 1\n")
            bad.write_bytes(b"not a pins line\n")
            self.assertEqual("", self.run_preflight("both", FakeGit(), str(good)))
            self.assertIn("crossplay pins file is not valid", self.run_preflight("both", FakeGit(), str(bad)))
        said.clear()
        self.assertEqual("", self.run_preflight("campaign", FakeGit(), "", said))
        self.assertFalse(any("crossplay" in t for t in said))


class Gates(unittest.TestCase):
    def test_order_and_first_stop(self):
        seen = []
        def gate(name, line=""):
            return lambda *a, **k: (seen.append(name), line)[1]
        with patch.object(rb, "keep_compare", gate("keep")), patch.object(rb, "stale_problem", gate("stale")), \
             patch.object(rb, "audio_problem", gate("audio", "audio consistency: 2 problem(s)")), patch.object(rb, "unit_problem", gate("unit")), \
             patch.object(rb, "record_bake", gate("record")):
            self.assertEqual("audio consistency: 2 problem(s)", rb.gates(say=lambda t: None))
        self.assertEqual(seen, ["keep", "stale", "audio"])   # no record of a bake whose gates stopped
        seen.clear()
        names = []
        with patch.object(rb, "keep_compare", gate("keep")), patch.object(rb, "stale_problem", gate("stale")), \
             patch.object(rb, "audio_problem", gate("audio")), patch.object(rb, "unit_problem", lambda n, run, say: (names.append(n), "")[1]), \
             patch.object(rb, "record_bake", gate("record")):
            self.assertEqual("", rb.gates(say=lambda t: None))
        self.assertEqual(names, list(rb.LOCK_TESTS + rb.CENSUS_TESTS + rb.OPTIONAL_CENSUS))
        self.assertEqual(seen[-1], "record")
        self.assertEqual(rb.LOCK_TESTS, ("test_a10_displays_locked.py", "test_a10_frozen_golden.py", "test_a10_bridge_isolation.py"))   # Parity step 7 order
        self.assertIn("ratrace MP census", (ROOT / "tools" / "release_build.py").read_text(encoding="utf-8"))   # Parity 5: named dropped

    def test_unit_gate_fails_on_failure_on_all_skipped_and_on_a_missing_lock(self):
        def run_with(code, text):
            return lambda argv, **kw: subprocess.CompletedProcess(argv, code, "", text)
        with tempfile.TemporaryDirectory() as tmp, patch.object(rb, "LOGS", Path(tmp)):
            name = "test_a10_displays_locked.py"
            self.assertIn("never re-pin", rb.unit_problem(name, run_with(1, "Ran 4 tests\nFAILED (failures=1)"), lambda t: None))
            self.assertIn("did not run", rb.unit_problem(name, run_with(0, "Ran 3 tests\nOK (skipped=3)"), lambda t: None))
            self.assertEqual("", rb.unit_problem(name, run_with(0, "Ran 3 tests\nOK (skipped=1)"), lambda t: None))
            self.assertIn("is missing", rb.unit_problem("test_not_in_this_repo.py", run_with(0, ""), lambda t: None))
            with patch.object(rb, "OPTIONAL_CENSUS", ("test_not_in_this_repo.py",)):
                self.assertEqual("", rb.unit_problem("test_not_in_this_repo.py", run_with(1, ""), lambda t: None))

    def test_stale_stops_on_every_step_but_the_mp_audio_record(self):
        # Parity 3: any stale step fails, except exactly `audio` on the 13 MP maps
        import build_map
        import verify_build_inputs as vbi
        with tempfile.TemporaryDirectory() as tmp:
            for name in ("a30", "ratrace"):
                (Path(tmp) / name).mkdir()
                (Path(tmp) / name / "models.pak").write_bytes(b"x")
            table = {"a30": [], "ratrace": ["audio"]}
            lines = []
            with patch.object(build_map, "B", Path(tmp)), patch.object(vbi, "stale_bake_steps", lambda b, n, r: table.get(n, [])):
                self.assertEqual("", rb.stale_problem(lines.append))
                self.assertTrue(any("known false positive" in t and "ratrace: audio" in t for t in lines))
                table["a30"] = ["sfx"]
                self.assertIn("first: a30: sfx", rb.stale_problem(lines.append))
                table["a30"], table["ratrace"] = [], ["audio", "matfx"]
                line = rb.stale_problem(lines.append)
            self.assertIn("first: ratrace: matfx", line)
            self.assertIn("--refresh-stale", line)
        self.assertFalse(rb.stale_allowed("a30", "audio"))

    def test_plan_check_names_a_step_outside_the_table(self):
        self.assertEqual(rb.plan_problems({"a10": "bitmaps,models", "a30": "bitmaps"}), [])
        self.assertEqual(rb.plan_problems({"a30": "bitmaps,not-a-step"}), ["a30: not-a-step not in its step table"])

    def test_standard_library_at_the_top(self):
        src = (ROOT / "tools" / "release_build.py").read_text(encoding="utf-8")
        top = [line for line in src.splitlines() if line.startswith(("import ", "from "))]
        self.assertEqual(top, ["from __future__ import annotations", "import argparse", "import hashlib", "import json", "import os", "import re",
                               "import subprocess", "import sys", "import time", "from pathlib import Path"])


class AudioConsistency(unittest.TestCase):
    def sfx_tree(self, pak_size):
        tmp = Path(tempfile.mkdtemp())
        sfx = tmp / "a30" / "sfx"
        sfx.mkdir(parents=True)
        name = b"main".ljust(24, b"\0")
        row = struct.pack("<IIIIHBBHH", 7, 0, 10, 0, 0, 0, 0, 0, 0)
        (sfx / "sfx_index.bin").write_bytes(struct.pack("<4s6I", b"DCSX", 1, 1, 1, 0, 0, 0) + name + row)
        (sfx / "sfx_main.bin").write_bytes(b"\0" * pak_size)
        return tmp

    def test_sfx_row_inside_its_group_passes_and_outside_fails(self):
        lines = []
        self.assertEqual(0, audio_consistency.check(ROOT, lines.append, self.sfx_tree(20)))
        self.assertIn("audio_consistency: all consistent (0 problem(s))", lines)
        lines.clear()
        self.assertEqual(1, audio_consistency.check(ROOT, lines.append, self.sfx_tree(5)))
        self.assertIn("FAIL a30: SFX tag 7 outside pak group 0", lines)

    def test_no_bake_is_a_problem(self):
        self.assertEqual(1, audio_consistency.check(ROOT, lambda t: None, Path(tempfile.mkdtemp()) / "none"))


if __name__ == "__main__":
    unittest.main()
