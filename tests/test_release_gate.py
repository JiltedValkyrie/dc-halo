"""Parity's audit of the tester release path (queue row 4.1a, Lead 2026-12-03): the gates tools/build-game.ps1, the Makefile `disc` target, tools/release_gate.py,
tools/build_number.py and tools/verify_build_inputs.py now enforce. One class per audit item; the PowerShell and make checks run the REAL script in a
temporary tree (a dry run for the script), nothing reads or writes the real assets_build, docs/BUILDS.md or an image.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tests"))
import build_number as bn  # noqa: E402
import release_gate as rg  # noqa: E402
import stage_discs  # noqa: E402
import verify_build_inputs as vbi  # noqa: E402

PS_SCRIPT = ROOT / "tools" / "build-game.ps1"
MAKE = Path(os.environ.get("MSYS2_ROOT", r"C:\msys64")) / "usr" / "bin" / "make.exe"


def git(cwd, *args):
    return subprocess.run(["git", "-C", str(cwd), *args], capture_output=True, text=True, check=True)


def repo(tmp):
    """A one-commit git repo with a source, a tool and the BUILDS table."""
    tmp = Path(tmp)
    git(tmp, "init", "-q")
    for rel in ("src/a.c", "tools/t.py", "docs/BUILDS.md", "docs/x.md", "Makefile"):
        (tmp / rel).parent.mkdir(parents=True, exist_ok=True)
        (tmp / rel).write_bytes(b"x\n")   # LF bytes: the MSYS2 git make runs and the Windows git of the test would otherwise disagree about CRLF
    git(tmp, "add", "-A")
    git(tmp, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "-m", "one")
    return tmp


class TreeGate(unittest.TestCase):
    """Item 3: untracked source files and a dirty tree refuse an image (the Makefile stamp names them -dirty, see MakefileDirtyStamp)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = repo(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)

    def problem(self):
        return rg.tree_problem(root=self.root)

    def test_a_clean_tree_passes(self):
        self.assertEqual(self.problem(), "")

    def test_a_changed_tracked_file_refuses(self):
        (self.root / "src/a.c").write_text("changed\n", encoding="utf-8")
        self.assertIn("1 changed tracked file(s) (first: src/a.c)", self.problem())

    def test_an_untracked_source_refuses_where_git_diff_sees_nothing(self):
        (self.root / "src/new.c").write_text("x\n", encoding="utf-8")
        self.assertEqual(subprocess.run(["git", "-C", str(self.root), "diff", "--quiet", "HEAD"]).returncode, 0)   # what the Makefile's old stamp saw: nothing
        self.assertIn("1 untracked file(s) under the build inputs (first: src/new.c)", self.problem())

    def test_untracked_tools_mk_makefile_and_import_refuse(self):
        for rel in ("tools/new.py", "mk/new.mk", "import/prefer/x.dcactor"):
            (self.root / rel).parent.mkdir(parents=True, exist_ok=True)
            (self.root / rel).write_text("x\n", encoding="utf-8")
            self.assertIn(rel, self.problem(), rel)
            (self.root / rel).unlink()
        self.assertEqual(self.problem(), "")

    def test_notes_tests_and_the_builds_table_do_not_count(self):
        (self.root / "docs/new_note.md").write_text("x\n", encoding="utf-8")
        (self.root / "tests").mkdir()
        (self.root / "tests/test_new.py").write_text("x\n", encoding="utf-8")
        (self.root / "docs/BUILDS.md").write_text("a row\n", encoding="utf-8")   # the previous image's row, uncommitted until Lead commits it
        self.assertEqual(self.problem(), "")

    def test_a_tree_git_cannot_read_refuses(self):
        self.assertIn("git status failed", rg.tree_problem(run=lambda *a, **k: subprocess.CompletedProcess(a, 128, "", "fatal"), root=self.root))

    def test_the_command_line_exits_1_with_the_line(self):
        (self.root / "src/new.c").write_text("x\n", encoding="utf-8")
        gate = [sys.executable, str(ROOT / "tools/release_gate.py"), "tree", "--root", str(self.root)]
        done = subprocess.run(gate, capture_output=True, text=True)
        self.assertEqual(done.returncode, 1)
        self.assertIn("release_gate: REFUSED: the tree is not clean", done.stderr)
        (self.root / "src/new.c").unlink()
        self.assertEqual(subprocess.run(gate, capture_output=True, text=True).returncode, 0)

    def test_the_build_inputs_list_is_the_makefiles(self):
        mk = (ROOT / "Makefile").read_text(encoding="utf-8")
        line = next(l for l in mk.splitlines() if l.startswith("BUILD_HASH :="))
        for prefix in rg.INPUT_PREFIXES:
            self.assertIn(prefix.rstrip("/"), line)
        for name in rg.INPUT_FILES:
            self.assertIn(name, line)
        self.assertIn("docs/BUILDS.md", line)
        self.assertEqual(rg.EXEMPT, ("docs/BUILDS.md",))


@unittest.skipUnless(MAKE.is_file(), "needs MSYS2 make")
class MakefileDirtyStamp(unittest.TestCase):
    """The REAL BUILD_HASH line of the Makefile in a temporary repo: an untracked source stamps -dirty (git diff never saw it), the BUILDS table does not."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = repo(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)
        line = next(l for l in (ROOT / "Makefile").read_text(encoding="utf-8").splitlines() if l.startswith("BUILD_HASH :="))
        (self.root / "hash.mk").write_text(line + "\nall:\n\t@echo HASH=$(BUILD_HASH)\n", encoding="utf-8")
        self.env = dict(os.environ, PATH=str(MAKE.parent) + os.pathsep + os.environ["PATH"])

    def stamp(self):
        out = subprocess.run([str(MAKE), "-f", "hash.mk"], cwd=self.root, capture_output=True, text=True, env=self.env)
        match = re.search(r"HASH=(\S+)", out.stdout)
        self.assertTrue(match, out.stdout + out.stderr)
        return match.group(1)

    def test_clean_is_the_plain_hash(self):
        self.assertRegex(self.stamp(), r"^[0-9a-f]{7}$")

    def test_an_untracked_source_is_dirty(self):
        (self.root / "src/new.c").write_text("x\n", encoding="utf-8")
        self.assertTrue(self.stamp().endswith("-dirty"))

    def test_an_edited_tracked_file_is_dirty(self):
        (self.root / "tools/t.py").write_text("y\n", encoding="utf-8")
        self.assertTrue(self.stamp().endswith("-dirty"))

    def test_the_builds_table_and_a_note_are_not(self):
        (self.root / "docs/BUILDS.md").write_text("row\n", encoding="utf-8")
        (self.root / "docs/new.md").write_text("n\n", encoding="utf-8")
        self.assertRegex(self.stamp(), r"^[0-9a-f]{7}$")


class DiscGate(unittest.TestCase):
    """Item 5: a direct `make disc` of a staged single image whose name or switches are not what was staged refuses (the Makefile runs it before devmode)."""

    def staged(self, content, tmp):
        folder = Path(tmp)
        stage_discs.write_marker(folder, True, content)
        return folder

    def test_a_campaign_stage_under_a_full_mp_name_refuses(self):
        with tempfile.TemporaryDirectory() as tmp:
            line = rg.disc_problem(self.staged(1, tmp), "out/halo-dce-v1.00-b5-full-mp0.76.cdi")
        self.assertIn("staged for a campaign image", line)
        self.assertIn("named for a both one", line)

    def test_a_both_stage_under_a_campaign_name_refuses(self):
        with tempfile.TemporaryDirectory() as tmp:
            line = rg.disc_problem(self.staged(3, tmp), "out/halo-dce-v1.00-b5.cdi", "1", "1")
        self.assertIn("staged for a both image", line)

    def test_a_both_stage_without_the_crossplay_switches_refuses_and_names_them(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = self.staged(3, tmp)
            name = "out/halo-dce-v1.00-b5-full-mp0.76-PARITYTEST.cdi"
            self.assertIn("MP_CHUPATHINGY=1 and DIRECTORY_CONSOLE_SETUP=1", rg.disc_problem(folder, name))
            self.assertIn("DIRECTORY_CONSOLE_SETUP=1", rg.disc_problem(folder, name, "1", "0"))
            self.assertNotIn("MP_CHUPATHINGY", rg.disc_problem(folder, name, "1", "0"))
            self.assertEqual(rg.disc_problem(folder, name, "1", "1"), "")   # what build-game.ps1 -Content both passes

    def test_the_matching_campaign_image_passes(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(rg.disc_problem(self.staged(1, tmp), "out/halo-dce-v1.00-b5.cdi"), "")

    def test_a_test_images_own_name_promises_no_content(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(rg.disc_problem(self.staged(3, tmp), "out/x10perf-1.cdi", "1", "1"), "")   # CDI_OUT=out/x10perf-1.cdi style names stay free

    def test_the_multiplayer_only_stage_is_not_a_make_disc_image(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertIn("make mp-disc", rg.disc_problem(self.staged(2, tmp), "out/x.cdi"))

    def test_no_marker_checks_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(rg.disc_problem(tmp, "out/halo-dce-v1.00-b5-full-mp0.76.cdi"), "")
            Path(tmp, "image.bin").write_bytes(b"junk")
            self.assertEqual(rg.disc_problem(tmp, "out/halo-dce-v1.00-b5-full-mp0.76.cdi"), "")

    def test_the_marker_reader_is_the_stagers_writer(self):
        for content in (1, 2, 3):
            with tempfile.TemporaryDirectory() as tmp:
                self.assertEqual(rg.read_content(self.staged(content, tmp)), content)

    def test_make_disc_runs_the_gate_before_anything_else_touches_the_stage(self):
        text = (ROOT / "Makefile").read_text(encoding="utf-8")
        rule = text[text.index("\ndisc:"):text.index("\ngallery:")]
        gate = rule.index('tools/release_gate.py disc "$(DISC_ASSETS)" --cdi "$(CDI_OUT)" --crossplay "$(if $(filter 1,$(MP_CHUPATHINGY)),1,0)" --directory "$(if $(filter 1,$(DIRECTORY_CONSOLE_SETUP)),1,0)"')
        self.assertLess(rule.index("is never overwritten"), gate)
        self.assertLess(gate, rule.index("tools/devmode.py"))
        self.assertLess(gate, rule.index("tools/verify_build_inputs.py"))


class BuildNumberRows(unittest.TestCase):
    """Items 3 and 4: no row for a dirty tree; a number already recorded for other code is an error at the command line, never a silent skip."""

    ROW = "| 0.55 | 3 | abc1234 | halo-dce-v0.55-b3.cdi | h | 2026-12-01 |\n"

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.builds = Path(self.tmp.name) / "BUILDS.md"
        self.builds.write_text(bn.HEADER + self.ROW, encoding="utf-8")
        self.cdi = Path(self.tmp.name) / "halo-dce-v0.55-b3-new.cdi"
        self.cdi.write_bytes(b"image")
        patches = [mock.patch.object(bn, "BUILDS", self.builds), mock.patch.object(bn, "stamped", return_value=(None, None))]
        for p in patches:
            p.start()
            self.addCleanup(p.stop)

    def test_a_dirty_stamp_gets_no_row(self):
        before = self.builds.read_text(encoding="utf-8")
        self.assertIsNone(bn.record(self.cdi, "def5678-dirty", "0.55", "2026-12-03", number=4))
        self.assertEqual(self.builds.read_text(encoding="utf-8"), before)

    def test_a_dirty_stamp_gets_no_row_when_strict_either(self):
        before = self.builds.read_text(encoding="utf-8")
        self.assertIsNone(bn.record(self.cdi, "def5678-dirty", "0.55", "2026-12-03", number=4, strict=True))   # a message, not an error: the image is fine, it has no commit
        self.assertEqual(self.builds.read_text(encoding="utf-8"), before)

    def test_a_taken_number_is_an_error_when_strict(self):
        with self.assertRaises(SystemExit) as stop:
            bn.record(self.cdi, "def5678", "0.55", "2026-12-03", number=3, strict=True)
        self.assertEqual(stop.exception.code, 3)
        self.assertEqual(self.builds.read_text(encoding="utf-8"), bn.HEADER + self.ROW)   # and no row was written

    def test_a_taken_number_is_still_no_error_as_a_function(self):
        self.assertIsNone(bn.record(self.cdi, "def5678", "0.55", "2026-12-03", number=3))   # the old contract the unit tests and a clone's own image rely on

    def test_the_same_commit_shares_its_number(self):
        self.assertEqual(bn.record(self.cdi, "abc1234", "0.55", "2026-12-03", number=3, strict=True), 3)   # the PARITYTEST and TESTER images of one tree

    def test_the_command_line_record_is_strict(self):
        src = (ROOT / "tools/build_number.py").read_text(encoding="utf-8")
        self.assertIn("record(a.cdi, a.hash, strict=True)", src)

    def test_check_names_the_number_taken_by_other_code(self):
        self.assertEqual(bn.taken("0.55", 3, "def5678", self.builds.read_text(encoding="utf-8")), [("abc1234", "halo-dce-v0.55-b3.cdi")])


class BuildGameScript(unittest.TestCase):
    """Items 1, 2 and the order of the rest: the REAL tools/build-game.ps1 in a temporary tree (a dry run: no Python, no bake), plus the order pins."""

    @classmethod
    def setUpClass(cls):
        if shutil.which("powershell") is None:
            raise unittest.SkipTest("needs Windows PowerShell")
        cls.ps = PS_SCRIPT.read_text(encoding="utf-8")

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        (self.root / "tools").mkdir()
        shutil.copy2(PS_SCRIPT, self.root / "tools" / "build-game.ps1")
        (self.root / "config").mkdir()

    def run_script(self, args="", config="", extra_env=None):
        (self.root / "config" / "config.local").write_text(config, encoding="utf-8")
        env = {k: v for k, v in os.environ.items() if k not in ("CDI_OUT", "MP_CDI_OUT", "DC_OUT", "BUILD_TMP")}
        env["HALO2_XISO"] = "unused"
        env.update(extra_env or {})
        script = str(self.root / "tools" / "build-game.ps1")
        return subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", f"& '{script}' -DryRun {args}; exit $LASTEXITCODE"],
                              capture_output=True, text=True, env=env, timeout=120)

    def test_temp_is_forced_off_the_callers_value_into_the_checkout(self):
        system_temp = os.environ.get("SystemRoot", r"C:\Windows") + r"\Temp"
        done = self.run_script(extra_env={"TEMP": system_temp, "TMP": system_temp})
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        line = next(l for l in done.stdout.splitlines() if l.startswith("Temp: "))
        self.assertEqual(Path(line[6:].strip()), (self.root / "build" / "tmp").resolve())
        self.assertTrue((self.root / "build" / "tmp").is_dir())

    def test_build_tmp_in_config_wins_and_a_relative_one_is_under_the_checkout(self):
        done = self.run_script(config="BUILD_TMP=scratch_tmp\n")
        line = next(l for l in done.stdout.splitlines() if l.startswith("Temp: "))
        self.assertEqual(Path(line[6:].strip()), (self.root / "scratch_tmp").resolve())

    def test_a_temp_folder_on_the_system_drive_is_refused(self):
        drive = os.environ.get("SystemDrive", "C:")
        done = self.run_script(config=f"BUILD_TMP={drive}\\halo_build_tmp_must_not_exist\n")
        self.assertNotEqual(done.returncode, 0)
        self.assertIn("system drive", done.stdout + done.stderr)
        self.assertFalse(Path(drive + "\\halo_build_tmp_must_not_exist").exists())

    def test_an_image_the_caller_names_that_exists_is_refused_before_anything_else(self):
        image = self.root / "out" / "x.cdi"
        image.parent.mkdir()
        image.write_bytes(b"old")
        for args in ("-MakeArgs @('disc','CDI_OUT=out/x.cdi')", "-MakeArgs @('mp-disc','MP_CDI_OUT=" + str(image).replace("'", "''") + "')"):
            done = self.run_script(args)
            self.assertNotEqual(done.returncode, 0, args)
            self.assertIn("already exists: an image is never overwritten", done.stdout + done.stderr)
        self.assertEqual(image.read_bytes(), b"old")

    def test_the_environment_override_is_checked_too(self):
        image = self.root / "x.cdi"
        image.write_bytes(b"old")
        done = self.run_script("-MakeArgs @('disc')", extra_env={"CDI_OUT": str(image)})
        self.assertNotEqual(done.returncode, 0)
        done = self.run_script("-MakeArgs @('disc')", extra_env={"CDI_OUT": str(self.root / "free.cdi")})
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)

    def test_a_bake_only_run_makes_no_image_so_names_nothing(self):
        image = self.root / "x.cdi"
        image.write_bytes(b"old")
        self.assertEqual(self.run_script("-BakeOnly", extra_env={"CDI_OUT": str(image)}).returncode, 0)

    def test_the_gates_run_in_order_before_the_bake(self):
        ps = self.ps
        first_bake = ps.index("--refresh-stale")
        for needle in ('release_gate.py") tree', 'build_number.py") check'):
            self.assertLess(ps.index(needle), first_bake, needle)
        self.assertLess(ps.index('release_gate.py") tree'), ps.index('build_number.py") check'))
        self.assertLess(ps.index('"TEMP", "TMP", "TMPDIR"'), ps.index("function Find-WindowsPython"))   # before the first child process of any kind

    def test_the_tree_is_checked_again_at_the_compile_door(self):
        ps = self.ps
        door = ps.rindex('release_gate.py") tree')
        self.assertGreater(door, ps.index("DREAMCAST MAGIC gallery.pak"))
        self.assertLess(door, ps.index("$buildStart = Get-Date"))

    def test_the_preflight_covers_both_halves_and_the_content_gate(self):
        ps = self.ps
        door = ps.index('release_gate.py") disc $preDisc')
        self.assertLess(ps.index("The staged campaign half is missing"), door)   # -Content campaign / both without a10\map.bin throws; it no longer skips the check
        self.assertIn('$Content -ne "multiplayer" -and -not (Test-Path (Join-Path $preDisc "a10\\map.bin"))', ps)
        mp = ps.index('if ($MakeArgs -contains "mp-disc") {\n    # the MULTIPLAYER image\'s own preflight')
        self.assertGreater(mp, door)
        self.assertIn('verify_build_inputs.py"), $mpDest', ps[mp:ps.index("$buildStart")])
        self.assertLess(mp, ps.index("$buildStart = Get-Date"))

    def test_a_row_failure_stays_loud(self):
        self.assertIn("a build number already recorded for other code is exit 3", self.ps)
        self.assertIn("exit 1 }", self.ps[self.ps.index("a build number already recorded"):][:400])


class VerifyWiring(unittest.TestCase):
    """Item 6: profile_problems and the torch check are called by check(); torch_bump.py is an input of the models and bitmaps stale gate."""

    def test_torch_bump_is_a_stale_gate_input_of_the_two_baking_steps(self):
        for step in ("models", "bitmaps"):
            self.assertIn("tools/assets/torch_bump.py", vbi.STEP_SOURCES[step])
        for step in ("audio", "anims", "matfx"):
            self.assertNotIn("tools/assets/torch_bump.py", vbi.STEP_SOURCES[step])   # a graphics edit does not rerun the audio (step_stamps.py b19 note)

    def test_check_calls_the_profile_gate_and_the_torch_check(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            disc, built = root / "disc", root / "built"
            disc.mkdir()
            built.mkdir()
            with mock.patch.object(vbi, "profile_problems", return_value=["disc profile: sentinel A"]) as prof, \
                    mock.patch.object(vbi, "torch_problems", return_value=["torch: sentinel B"]) as torch:
                bad, _warn = vbi.check(disc, built, root, False, False, vbi.SourceTimes(root, use_git=False))
                self.assertIn("disc profile: sentinel A", bad)
                self.assertIn("torch: sentinel B", bad)
                prof.assert_called_once()
                torch.assert_called_once()
                bad_gallery, _ = vbi.check(disc, built, root, False, True, vbi.SourceTimes(root, use_git=False))
                self.assertNotIn("torch: sentinel B", bad_gallery)   # the gallery-only image holds no map

    def test_a_real_profile_mismatch_now_stops_the_image(self):
        """The gate itself: audio baked under the gdrom cuts, built as full (the PLAY_MODE switch after the bake)."""
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "tools" / "assets").mkdir(parents=True)
            disc, built = root / "disc", root / "built"
            disc.mkdir()
            (built / "a10" / "audio").mkdir(parents=True)
            (built / "a10" / "audio" / "audio_manifest.json").write_text(json.dumps({"encoding": {"profile": "gdrom"}}), encoding="utf-8")
            with mock.patch.dict(os.environ, {"PLAY_MODE": "emulator"}):
                bad = vbi.profile_problems(disc, built, root)
            self.assertTrue(any("a10: audio was baked with the disc profile 'gdrom'" in line for line in bad), bad)

    def write_torch(self, root, maps):
        path = root / "tools" / "assets" / "torch_bump.py"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(f"MAPS = {maps!r}\n", encoding="utf-8")

    def write_bitmaps(self, built, name, rows):
        (built / name).mkdir(parents=True, exist_ok=True)
        (built / name / "bitmaps.json").write_text(json.dumps([{"name": n, "data": [{"w": 256, "h": 256, "side": s}]} for n, s in rows]), encoding="utf-8")

    def test_the_torch_check_reads_the_baked_side_against_the_list(self):
        bump = "levels\\b30\\bitmaps\\metal flat generic bump"
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            built = root / "assets_build"
            self.write_torch(root, {"b40": {bump: 128}})
            self.write_bitmaps(built, "b40", [(bump.upper(), 128), ("other", 64)])
            self.assertEqual(vbi.torch_problems(built, root), [])                                  # baked as listed (names compare lower-case)
            self.write_bitmaps(built, "b40", [(bump, 64)])
            line = vbi.torch_problems(built, root)[0]
            self.assertIn("b40: bitmaps.pak does not match the normal map list", line)
            self.assertIn("metal flat generic bump is 64, torch_bump.py says 128", line)
            self.assertIn("Fix: ", line)
            self.write_bitmaps(built, "b40", [("other", 64)])                                      # none of the listed maps in the pak: baked before the list
            self.assertIn("none of its 1 listed bump maps", vbi.torch_problems(built, root)[0])
            self.write_bitmaps(built, "b40", [(bump, None)])                                       # a row with no side at all
            self.assertTrue(vbi.torch_problems(built, root))

    def test_a_map_that_is_not_built_or_a_tree_without_the_list_checks_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.assertEqual(vbi.torch_problems(root / "assets_build", root), [])                  # no torch_bump.py (a fixture tree)
            self.write_torch(root, {"b40": {"x": 128}})
            self.assertEqual(vbi.torch_problems(root / "assets_build", root), [])                  # b40 not built

    def test_an_unreadable_list_does_not_pass_for_a_clean_bake(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "tools" / "assets").mkdir(parents=True)
            (root / "tools" / "assets" / "torch_bump.py").write_text("raise RuntimeError('broken')\n", encoding="utf-8")
            self.assertIn("could not be read", vbi.torch_problems(root / "assets_build", root)[0])

    def test_the_real_list_and_the_real_checkout_agree_when_a_bake_is_there(self):
        built = ROOT / "assets_build"
        if not (built / "b40" / "bitmaps.json").is_file():
            self.skipTest("no baked b40 here")
        self.assertEqual(vbi.torch_problems(built, ROOT), [])


if __name__ == "__main__":
    unittest.main()
