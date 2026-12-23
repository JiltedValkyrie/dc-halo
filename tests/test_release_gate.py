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

    def test_a_zip_tree_without_git_passes(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(rg.tree_problem(root=tmp), "")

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

    def test_a_release_disc_of_the_set_needs_no_crossplay_switches(self):
        with tempfile.TemporaryDirectory() as tmp:
            marker = Path(tmp, "image.bin")
            for single, refused in ((0, False), (1, True)):   # 0: disc 1 or 2 of the set
                marker.write_bytes(b"DCEIMG" + bytes((1, single, 3)) + bytes(7))
                problem = rg.disc_problem(tmp, "out/halo-dce-disc1.cdi", "0", "0")
                self.assertEqual(bool(problem), refused, problem)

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
    real_stamped = staticmethod(bn.stamped)   # setUp mocks it

    def test_an_mp_only_image_reads_the_mp_stamp(self):
        root = Path(self.tmp.name)
        for sub, n, h in (("", 48, "aaaaaaa"), ("mp", 1, "bbbbbbb")):
            (root / "build" / sub).mkdir(parents=True, exist_ok=True)
            (root / "build" / sub / "version_stamp.h").write_text('#define HALO_BUILD_NUMBER %d\n#define HALO_BUILD_HASH "%s"\n' % (n, h), encoding="utf-8")
        with mock.patch.object(bn, "ROOT", root):
            self.assertEqual(self.real_stamped("halo-dce-v1.00-b1-mp0.80.cdi"), (1, "bbbbbbb"))
            self.assertEqual(self.real_stamped("halo-dce-v1.00-b1-full-mp0.80.cdi"), (48, "aaaaaaa"))
            self.assertEqual(self.real_stamped("halo-dce-v1.00-b48.cdi"), (48, "aaaaaaa"))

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

    def test_settle_pass_runs_after_a10_and_profile_bake_before_bake_only_exit(self):
        ps = self.ps
        settle = ps.index("Settling maps whose external inputs moved")
        self.assertGreater(settle, ps.index('"--only", "profile-bake"'))
        self.assertLess(settle, ps.index("if ($BakeOnly) { exit 0 }"))
        block = ps[ps.rindex("$profileAfter =", 0, settle):ps.index("if ($BakeOnly) { exit 0 }")]
        self.assertIn("$a10WasFresh -or ($profileBefore -ne $profileAfter)", block)
        self.assertIn('--effort $BakeEffort', block)
        self.assertNotIn("--rebake-all", block)
        self.assertIn("--map a10 --stage-only @discMapsArgs", block)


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


class SwitchGate(unittest.TestCase):
    """TC-1 (Parity's 4.1a audit): the Makefile reads its test switches with `?=`, so an environment variable or a make argument beat the image name. A numbered name decides
    SERIAL_VERBOSE, the dev screens and the PVR tier; a TESTER name (no PARITYTEST) keeps every test / A-B switch at its default. An unnumbered name is the free test image."""

    TESTER = "out/halo-dce-v0.55-b2.cdi"
    PARITY = "out/halo-dce-v0.55-b2-PARITYTEST.cdi"

    def defaults(self, name):
        return {**{k: f(Path(name).name) for k, f in rg.DERIVED.items()}, **rg.TESTER_DEFAULTS, **rg.NUMBERED_FIXED, **{k: "0" for k in rg.CROSSPLAY_TIED}, "MP_CHUPATHINGY": "0"}

    def test_the_defaults_of_each_name_pass(self):
        self.assertEqual(rg.switch_problem(self.TESTER, self.defaults(self.TESTER)), "")
        parity = self.defaults(self.PARITY)
        parity["GREN_STAGGER"] = "1"   # the Makefile default of a PARITYTEST name
        self.assertEqual(rg.switch_problem(self.PARITY, parity), "")

    def test_serial_verbose_follows_the_name_both_ways(self):
        line = rg.switch_problem(self.TESTER, {"SERIAL_VERBOSE": "1"})
        self.assertIn("SERIAL_VERBOSE=1 but the name says 0", line)
        self.assertIn("TESTER", line)
        self.assertIn("SERIAL_VERBOSE=0 but the name says 1", rg.switch_problem(self.PARITY, {"SERIAL_VERBOSE": "0"}))
        self.assertIn("MP_SERIAL_VERBOSE=1 but the name says 0", rg.switch_problem(self.TESTER, {"MP_SERIAL_VERBOSE": "1"}))

    def test_the_dev_tiers_follow_the_name(self):
        for name, key, wrong in ((self.TESTER, "DEV_OVERLAYS", "1"), (self.TESTER, "MP_DEV_OVERLAYS", "1"), (self.TESTER, "PVR_FX", "1"),
                                 (self.PARITY, "DEV_OVERLAYS", "0"), (self.PARITY, "PVR_FX", "2"), (self.TESTER, "OCEAN_SCENE", "1")):
            self.assertIn(f"{key}={wrong}", rg.switch_problem(name, {key: wrong}), (name, key))

    def test_the_ocean_gallery_name_carries_its_scene(self):
        name = "out/halo-dce-v0.55-b2-mp0.15-OCEAN-PARITYTEST.cdi"
        self.assertEqual(rg.switch_problem(name, {"OCEAN_SCENE": "1", "MP_SERIAL_VERBOSE": "1"}), "")
        self.assertIn("OCEAN_SCENE=0", rg.switch_problem(name, {"OCEAN_SCENE": "0"}))

    def test_a_tester_image_keeps_every_test_switch_at_its_default(self):
        for key, default in rg.TESTER_DEFAULTS.items():
            other = "9" if default != "9" else "8"
            with self.subTest(key=key):
                self.assertIn(f"{key}={other}", rg.switch_problem(self.TESTER, {key: other}))
                self.assertEqual(rg.switch_problem(self.TESTER, {key: default}), "")

    def test_a_parity_image_may_run_the_documented_ab_switches(self):
        for key in ("CINE_SHAKE_OFF", "GREN_STAGGER", "COLLISION_O3", "PERF_MARKS", "PERCEPTION_ON", "CAMPAIGN_OCEAN"):
            self.assertEqual(rg.switch_problem(self.PARITY, {key: "1" if key == "CINE_SHAKE_OFF" else "0"}), "", key)

    def test_the_six_shipped_state_switches_hold_on_every_numbered_name(self):
        """Parity / Lead 2026-12-03: MP_OPENCE, MP_OPENCE_WORLD_PROBE, XP_VEHICLES, MP_XP_MODEM_PROFILE, OCEAN_GALLERY, DISC_SORT keep the release value on a tester AND a PARITYTEST name."""
        wrong = {"MP_OPENCE": "1", "MP_OPENCE_WORLD_PROBE": "1", "XP_VEHICLES": "1", "MP_XP_MODEM_PROFILE": "1", "OCEAN_GALLERY": "0", "DISC_SORT": "0"}
        for name in (self.TESTER, self.PARITY):
            for key, value in wrong.items():
                with self.subTest(name=name, key=key):
                    self.assertIn(f"{key}={value}", rg.switch_problem(name, {key: value}))
        for key, value in wrong.items():   # and nothing is refused on the test image
            self.assertEqual(rg.switch_problem("out/x.cdi", {key: value}), "", key)

    def test_the_opence_pair_follows_the_crossplay_switch(self):
        """mk/mp.mk: `?= 1` (:32-33) runs first when MP_CHUPATHINGY is 1, else the `?= 0` (:51-52): the release value of both is MP_CHUPATHINGY."""
        for name in (self.TESTER, self.PARITY):
            for key in rg.CROSSPLAY_TIED:
                self.assertEqual(rg.switch_problem(name, {key: "1", "MP_CHUPATHINGY": "1"}), "", (name, key))
                self.assertEqual(rg.switch_problem(name, {key: "0", "MP_CHUPATHINGY": "0"}), "", (name, key))
                self.assertEqual(rg.switch_problem(name, {key: "0"}), "", (name, key))   # no crossplay switch given = 0
                self.assertIn(f"{key}=1 but MP_CHUPATHINGY is 0", rg.switch_problem(name, {key: "1"}), (name, key))
                self.assertIn(f"{key}=0 but MP_CHUPATHINGY is 1", rg.switch_problem(name, {key: "0", "MP_CHUPATHINGY": "1"}), (name, key))
        self.assertEqual(rg.switch_problem(self.TESTER, {"MP_CHUPATHINGY": "1"}), "")   # the context key is read, never judged

    def test_an_unnumbered_name_is_the_free_test_image(self):
        for name in ("out/x.cdi", "out/gallery.cdi", "out/halo-dce-flat.cdi", "out/x10perf-1.cdi"):
            self.assertEqual(rg.switch_problem(name, {"SERIAL_VERBOSE": "1", "COLLISION_O3": "0", "DEV_OVERLAYS": "0", "OPTFLAGS": "-O3"}), "", name)

    def test_an_empty_value_is_a_value_and_an_unknown_switch_is_not_ours(self):
        self.assertIn("SERIAL_VERBOSE=(empty)", rg.switch_problem(self.TESTER, {"SERIAL_VERBOSE": ""}))
        self.assertEqual(rg.switch_problem(self.TESTER, {"MP_CHUPATHINGY": "1", "DC_OUT": "out", "CDI_OUT": "x"}), "")

    def test_the_line_names_every_switch_and_the_way_out(self):
        line = rg.switch_problem(self.TESTER, {"COLLISION_O3": "0", "OPTFLAGS": "-O3"})
        for needle in ("COLLISION_O3=0", "OPTFLAGS=-O3", "unset the environment variable", "unnumbered CDI_OUT"):
            self.assertIn(needle, line)
        self.assertEqual(line.count("\n"), 0)

    def run_gate(self, *args, env=None):
        base = {k: v for k, v in os.environ.items() if k not in (*rg.DERIVED, *rg.TESTER_DEFAULTS)}
        base.update(env or {})
        return subprocess.run([sys.executable, str(ROOT / "tools" / "release_gate.py"), "switches", *args], capture_output=True, text=True, env=base, stdin=subprocess.DEVNULL)

    def test_the_command_line_reads_the_environment_and_set_wins(self):
        self.assertEqual(self.run_gate("--cdi", self.TESTER, "--env").returncode, 0)
        done = self.run_gate("--cdi", self.TESTER, "--env", env={"SERIAL_VERBOSE": "1"})
        self.assertEqual(done.returncode, 1)
        self.assertIn("release_gate: REFUSED:", done.stderr)
        self.assertIn("SERIAL_VERBOSE=1", done.stderr)
        fixed = self.run_gate("--cdi", self.TESTER, "--env", "--set", "SERIAL_VERBOSE=0", "--set", "DEV_OVERLAYS=0", "--set", "PVR_FX=2", "--set", "GREN_STAGGER=0",
                              env={"SERIAL_VERBOSE": "1", "DEV_OVERLAYS": "1", "PVR_FX": "1", "GREN_STAGGER": "1"})
        self.assertEqual(fixed.returncode, 0, fixed.stderr)
        self.assertEqual(self.run_gate("--cdi", self.TESTER, env={"SERIAL_VERBOSE": "1"}).returncode, 0)   # without --env the environment is not read (make passes its own final values)

    def test_the_half_leaves_out_the_switches_the_image_does_not_carry(self):
        self.assertEqual(self.run_gate("--cdi", self.TESTER, "--half", "campaign", "--set", "MP_SERIAL_VERBOSE=1").returncode, 0)
        self.assertEqual(self.run_gate("--cdi", self.TESTER, "--half", "both", "--set", "MP_SERIAL_VERBOSE=1").returncode, 1)
        self.assertEqual(self.run_gate("--cdi", self.TESTER, "--half", "mp", "--set", "MP_SERIAL_VERBOSE=1").returncode, 1)
        self.assertEqual(self.run_gate("--cdi", self.TESTER, "--half", "mp", "--set", "SERIAL_VERBOSE=1").returncode, 0)
        self.assertEqual(self.run_gate("--cdi", self.TESTER, "--half", "campaign", "--set", "XP_VEHICLES=1").returncode, 0)   # the MP half's shipped-state switches are not the campaign image's
        self.assertEqual(self.run_gate("--cdi", self.TESTER, "--half", "both", "--set", "XP_VEHICLES=1").returncode, 1)
        self.assertEqual(self.run_gate("--cdi", self.TESTER, "--half", "campaign", "--set", "DISC_SORT=0").returncode, 1)
        self.assertEqual(self.run_gate("--cdi", self.TESTER, "--half", "mp", "--set", "DISC_SORT=0").returncode, 0)
        self.assertEqual(self.run_gate("--cdi", self.TESTER, "--half", "mp", "--set", "MP_OPENCE=1").returncode, 1)   # the crossplay switch survives the half filter
        self.assertEqual(self.run_gate("--cdi", self.TESTER, "--half", "mp", "--set", "MP_OPENCE=1", "--set", "MP_CHUPATHINGY=1").returncode, 0)

    def makefile_values(self):
        out = {}
        for rel in ("Makefile", *sorted(p.relative_to(ROOT).as_posix() for p in (ROOT / "mk").glob("*.mk"))):
            for line in (ROOT / rel).read_text(encoding="utf-8").splitlines():
                m = re.match(r"^([A-Z0-9_]+) \?= (.*)$", line)
                if m:
                    out.setdefault(m.group(1), []).append(m.group(2).strip())
        return out

    def test_every_default_is_the_makefiles_own(self):
        values = self.makefile_values()
        for key, default in {**rg.NUMBERED_FIXED, **{k: v for k, v in rg.TESTER_DEFAULTS.items() if k not in ("GREN_STAGGER", "SERIAL_BOOT")}}.items():
            with self.subTest(key=key):
                self.assertIn(key, values, f"{key} has no `?=` line in the Makefile / mk/*.mk")
                self.assertIn(default, values[key])
        for key, default in rg.TESTER_DEFAULTS.items():
            with self.subTest(key=key):
                self.assertIn(key, values, f"{key} has no `?=` line in the Makefile / mk/*.mk")
                if key == "GREN_STAGGER":
                    self.assertEqual(values[key], ["$(SERIAL_VERBOSE)"])   # the tester value 0 is what a non-PARITYTEST SERIAL_VERBOSE gives
                elif key == "SERIAL_BOOT":   # F-SERIAL-OFF: a numbered tester name 1 (ERRORS), PARITYTEST / unnumbered 0 (OFF)
                    self.assertEqual(values[key], ["$(if $(findstring PARITYTEST,$(CDI_OUT)),0,$(if $(filter halo-dce-v%,$(notdir $(CDI_OUT))),1,0))"])
                else:
                    self.assertIn(default, values[key])
        self.assertEqual(values["SERIAL_VERBOSE"], ["$(if $(findstring PARITYTEST,$(CDI_OUT)),1,0)"])
        self.assertEqual(values["MP_SERIAL_VERBOSE"][0], "$(if $(findstring PARITYTEST,$(MP_CDI_OUT)),1,0)")
        self.assertEqual(values["PVR_FX"], ["$(if $(filter 1,$(SERIAL_VERBOSE)),1,2)"])
        self.assertEqual(values["DEV_OVERLAYS"], ["$(SERIAL_VERBOSE)"])
        self.assertEqual(values["MP_DEV_OVERLAYS"], ["$(MP_SERIAL_VERBOSE)"])
        self.assertEqual(values["OCEAN_SCENE"], ["$(if $(findstring -OCEAN-,$(MP_CDI_OUT)),1,0)"])
        mp = (ROOT / "mk" / "mp.mk").read_text(encoding="utf-8")   # the two `?=` of each OPENCE switch: 1 under MP_CHUPATHINGY=1 (first, so it wins there), 0 after it
        for key in rg.CROSSPLAY_TIED:
            self.assertEqual(values[key], ["1", "0"], key)
            self.assertLess(mp.index(f"ifeq ($(MP_CHUPATHINGY),1)\n{rg.CROSSPLAY_TIED[0]} ?= 1"), mp.index(f"\n{key} ?= 0"))
        self.assertIn("\nMP_OPENCE ?= 1\nMP_OPENCE_WORLD_PROBE ?= 1\n", mp)

    def test_the_makefile_lists_exactly_the_switches_the_gate_knows(self):
        text = (ROOT / "Makefile").read_text(encoding="utf-8")
        listed = set(re.search(r"^RELEASE_SWITCHES = (.*)$", text, re.M).group(1).split())
        self.assertEqual(listed | set(rg.MP_SWITCHES), set(rg.DERIVED) | set(rg.TESTER_DEFAULTS) | set(rg.NUMBERED_FIXED) | set(rg.CROSSPLAY_TIED))
        self.assertFalse(listed & set(rg.MP_SWITCHES))   # the Makefile alone is the campaign: the MP half's switches are mk/mp.mk's (tests/test_mp_makefile.py compares the disc command line with and without it)
        mp = (ROOT / "mk" / "mp.mk").read_text(encoding="utf-8")
        self.assertEqual(set(re.search(r"^MP_RELEASE_SWITCHES = (.*)$", mp, re.M).group(1).split()), set(rg.MP_SWITCHES))

    def test_make_disc_and_mp_disc_run_it_first(self):
        text = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("\ndisc: release-switch-gate h2-map $(TARGET) cutscene-profile-bake\n", text)
        self.assertIn('tools/release_gate.py switches --cdi "$(CDI_OUT)"', text)
        mp = (ROOT / "mk" / "mp.mk").read_text(encoding="utf-8")
        self.assertIn("\nmp-disc: mp-release-switch-gate $(MP_TARGET)\n", mp)
        self.assertIn('tools/release_gate.py switches --cdi "$(MP_CDI_OUT)"', mp)
        # the single image that carries the MP maps: the same gate on CDI_OUT, a prerequisite of disc only in that case (ahead of the MP ELF)
        block = mp[mp.index("ifneq ($(wildcard $(DISC_ASSETS)/*/mpgame.bin),)"):]
        self.assertLess(block.index("disc: disc-mp-switch-gate\n"), block.index("disc: $(MP_TARGET)\n"))
        self.assertIn('disc-mp-switch-gate:\n\t"$(PYTHON)" tools/release_gate.py switches --cdi "$(CDI_OUT)"', mp)

    def stub_make(self, tmp, which):
        """A makefile of the REAL `?=` lines and the REAL gate rule (the whole Makefile needs KOS), run by the real MSYS2 make from the checkout."""
        mk = (ROOT / "Makefile").read_text(encoding="utf-8")
        mp = (ROOT / "mk" / "mp.mk").read_text(encoding="utf-8")
        listed = re.search(r"^RELEASE_SWITCHES = (.*)$", mk, re.M).group(1).split()
        lines = []
        for text in (mk, mp):
            for ln in text.splitlines():
                m = re.match(r"^([A-Z0-9_]+) \?= ", ln)
                if m and m.group(1) in (*listed, *rg.MP_SWITCHES) and m.group(1) not in rg.CROSSPLAY_TIED:
                    lines.append(ln)
        lines.append(re.search(r"^OCEAN_GALLERY := [^\n]*$", mp, re.M).group(0))   # make's final OCEAN_GALLERY is the normalised one
        lines.append("MP_CHUPATHINGY ?= 0")
        lines.append(re.search(r"^ifeq \(\$\(MP_CHUPATHINGY\),1\)\nMP_OPENCE \?= 1\nMP_OPENCE_WORLD_PROBE \?= 1\n(?:#[^\n]*\n)?XP_VEHICLES \?= 1\n", mp, re.M).group(0) + "endif")
        lines.append("MP_OPENCE ?= 0\nMP_OPENCE_WORLD_PROBE ?= 0\nXP_VEHICLES ?= 0")
        if which == "campaign":
            rule = re.search(r"^RELEASE_SWITCHES = [^\n]*\n\.PHONY: release-switch-gate\nrelease-switch-gate:\n\t[^\n]*\n", mk, re.M).group(0)
            goal = "release-switch-gate"
        else:
            goal = {"mp": "mp-release-switch-gate", "single": "disc-mp-switch-gate"}[which]
            rule = re.search(r"^MP_RELEASE_SWITCHES = [^\n]*\n", mp, re.M).group(0) + re.search(rf"^{goal}:\n\t[^\n]*\n", mp, re.M).group(0)
        path = Path(tmp) / f"{which}.mk"
        path.write_text("CDI_OUT ?= out/x.cdi\nMP_CDI_OUT ?= out/x.cdi\nDISC_ASSETS ?= no/such/folder\n" + "\n".join(lines) + "\n" + rule, encoding="utf-8", newline="\n")
        return path, goal

    def make(self, tmp, which, *args, env=None):
        path, goal = self.stub_make(tmp, which)
        base = {k: v for k, v in os.environ.items() if k not in (*rg.DERIVED, *rg.TESTER_DEFAULTS, "MAKEFLAGS", "MAKEFILES", "MFLAGS")}
        base["PATH"] = str(MAKE.parent) + os.pathsep + base["PATH"]
        base.update(env or {})
        return subprocess.run([str(MAKE), "-f", str(path), goal, f"PYTHON={Path(sys.executable).as_posix()}", *args], cwd=ROOT, capture_output=True, text=True, env=base, stdin=subprocess.DEVNULL)

    @unittest.skipUnless(MAKE.is_file(), "needs MSYS2 make")
    def test_the_real_make_rule_refuses_and_passes(self):
        with tempfile.TemporaryDirectory() as tmp:
            for args, env, ok in (
                    (("CDI_OUT=out/halo-dce-v0.55-b2.cdi",), {}, True),
                    (("CDI_OUT=out/halo-dce-v0.55-b2.cdi", "SERIAL_VERBOSE=1"), {}, False),
                    (("CDI_OUT=out/halo-dce-v0.55-b2.cdi",), {"SERIAL_VERBOSE": "1"}, False),   # the environment, not only the make argument
                    (("CDI_OUT=out/halo-dce-v0.55-b2.cdi", "COLLISION_O3=0"), {}, False),
                    (("CDI_OUT=out/halo-dce-v0.55-b2.cdi",), {"PERF_MARKS": "0"}, False),
                    (("CDI_OUT=out/halo-dce-v0.55-b2-PARITYTEST.cdi",), {}, True),
                    (("CDI_OUT=out/halo-dce-v0.55-b2-PARITYTEST.cdi", "COLLISION_O3=0", "GREN_STAGGER=0"), {}, True),
                    (("CDI_OUT=out/halo-dce-v0.55-b2-PARITYTEST.cdi", "SERIAL_VERBOSE=0"), {}, False),
                    (("CDI_OUT=out/x.cdi", "SERIAL_VERBOSE=1", "COLLISION_O3=0"), {}, True)):
                done = self.make(tmp, "campaign", *args, env=env)
                self.assertEqual(done.returncode == 0, ok, (args, env, done.stdout[-300:], done.stderr[-600:]))
                if not ok:
                    self.assertIn("release_gate: REFUSED", done.stderr)

    @unittest.skipUnless(MAKE.is_file(), "needs MSYS2 make")
    def test_the_real_mp_rule_follows_the_mp_name(self):
        with tempfile.TemporaryDirectory() as tmp:
            name = "MP_CDI_OUT=out/halo-dce-v0.55-b2-mp0.15-PARITYTEST.cdi"
            self.assertEqual(self.make(tmp, "mp", name).returncode, 0)
            self.assertNotEqual(self.make(tmp, "mp", name, "MP_SERIAL_VERBOSE=0").returncode, 0)
            self.assertNotEqual(self.make(tmp, "mp", name, env={"MP_DEV_OVERLAYS": "0"}).returncode, 0)
            self.assertEqual(self.make(tmp, "mp", name, "COLLISION_O3=0").returncode, 0)   # the campaign's switches are not the MP image's

    @unittest.skipUnless(MAKE.is_file(), "needs MSYS2 make")
    def test_the_real_single_image_rule_follows_the_image_name(self):
        """-Content both: the MP ELF takes MP_SERIAL_VERBOSE from CDI_OUT (mk/mp.mk), so that is the name the gate reads; MP_CDI_OUT's default name says nothing here."""
        with tempfile.TemporaryDirectory() as tmp:
            tester, parity = "CDI_OUT=out/halo-dce-v0.55-b2-full-mp0.15.cdi", "CDI_OUT=out/halo-dce-v0.55-b2-full-mp0.15-PARITYTEST.cdi"
            self.assertEqual(self.make(tmp, "single", tester, "MP_SERIAL_VERBOSE=0").returncode, 0)
            self.assertNotEqual(self.make(tmp, "single", tester, "MP_SERIAL_VERBOSE=1").returncode, 0)
            self.assertNotEqual(self.make(tmp, "single", tester, env={"MP_DEV_OVERLAYS": "1"}).returncode, 0)
            self.assertNotEqual(self.make(tmp, "single", tester, "OCEAN_SCENE=1").returncode, 0)
            switches = ("MP_SERIAL_VERBOSE=1", "MP_DEV_OVERLAYS=1", "MP_NET_LOG=1",
                        "MP_BENCH_BOTS=1", "MP_SPECTATE=1")
            self.assertEqual(self.make(tmp, "single", parity, *switches).returncode, 0)
            self.assertNotEqual(self.make(tmp, "single", parity, "MP_SERIAL_VERBOSE=0").returncode, 0)

    @unittest.skipUnless(MAKE.is_file(), "needs MSYS2 make")
    def test_the_real_make_rules_refuse_each_of_the_six_by_make_argument_and_by_environment(self):
        """Parity's list: DISC_SORT is the campaign rule's, the other five the MP rules' (the single image of both halves under a tester name, the MP-only image under its PARITYTEST name)."""
        wrong = (("DISC_SORT", "0", "campaign", "CDI_OUT=out/halo-dce-v0.55-b2.cdi"),
                 ("DISC_SORT", "0", "campaign", "CDI_OUT=out/halo-dce-v0.55-b2-PARITYTEST.cdi"),
                 ("MP_OPENCE", "1", "single", "CDI_OUT=out/halo-dce-v0.55-b2-full-mp0.15.cdi"),
                 ("MP_OPENCE_WORLD_PROBE", "1", "single", "CDI_OUT=out/halo-dce-v0.55-b2-full-mp0.15.cdi"),
                 ("XP_VEHICLES", "1", "single", "CDI_OUT=out/halo-dce-v0.55-b2-full-mp0.15.cdi"),
                 ("MP_XP_MODEM_PROFILE", "1", "single", "CDI_OUT=out/halo-dce-v0.55-b2-full-mp0.15.cdi"),
                 ("OCEAN_GALLERY", "0", "single", "CDI_OUT=out/halo-dce-v0.55-b2-full-mp0.15.cdi"),
                 ("MP_OPENCE", "1", "mp", "MP_CDI_OUT=out/halo-dce-v0.55-b2-mp0.15-PARITYTEST.cdi"),
                 ("MP_OPENCE_WORLD_PROBE", "1", "mp", "MP_CDI_OUT=out/halo-dce-v0.55-b2-mp0.15-PARITYTEST.cdi"),
                 ("XP_VEHICLES", "1", "mp", "MP_CDI_OUT=out/halo-dce-v0.55-b2-mp0.15-PARITYTEST.cdi"),
                 ("MP_XP_MODEM_PROFILE", "1", "mp", "MP_CDI_OUT=out/halo-dce-v0.55-b2-mp0.15-PARITYTEST.cdi"),
                 ("OCEAN_GALLERY", "0", "mp", "MP_CDI_OUT=out/halo-dce-v0.55-b2-mp0.15-PARITYTEST.cdi"))
        with tempfile.TemporaryDirectory() as tmp:
            for key, value, which, name in wrong:
                for how, args, env in (("argument", (name, f"{key}={value}"), {}), ("environment", (name,), {key: value})):
                    done = self.make(tmp, which, *args, env=env)
                    self.assertNotEqual(done.returncode, 0, (key, which, how))
                    self.assertIn(f"{key}={value}", done.stderr, (key, which, how))
            # the release values pass, and crossplay carries the OPENCE pair with it (MP_CHUPATHINGY=1: both 1, as mk/mp.mk's first `?=` gives)
            tester = "CDI_OUT=out/halo-dce-v0.55-b2-full-mp0.15.cdi"
            self.assertEqual(self.make(tmp, "single", tester).returncode, 0)
            self.assertEqual(self.make(tmp, "single", tester, "MP_CHUPATHINGY=1").returncode, 0)
            self.assertNotEqual(self.make(tmp, "single", tester, "MP_CHUPATHINGY=1", "MP_OPENCE=0").returncode, 0)
            self.assertEqual(self.make(tmp, "campaign", "CDI_OUT=out/halo-dce-v0.55-b2.cdi", "DISC_SORT=1").returncode, 0)

    def test_build_game_asks_before_the_bake_with_the_name_this_build_will_get(self):
        ps = PS_SCRIPT.read_text(encoding="utf-8")
        door = ps.index('release_gate.py") switches --cdi "$switchImage" --env --half $switchHalf @switchSets')
        self.assertGreater(door, ps.index('build_number.py") check'))
        self.assertLess(door, ps.index("--refresh-stale"))
        block = ps[ps.index("# TC-1"):door]
        self.assertIn('$switchKey = if ($MakeArgs -contains "mp-disc") { "MP_CDI_OUT" } else { "CDI_OUT" }', block)
        self.assertIn('"--tester"', block)                        # the -Tester name, as the later call builds it
        self.assertIn('@("--content", "multiplayer")', block)     # the MP image's name
        self.assertIn('$switchHalf = if ($MakeArgs -contains "mp-disc") { "mp" } elseif ($Content -eq "both") { "both" } else { "campaign" }', block)
        self.assertIn("nothing was baked or built", ps[door:door + 400])


class WholeHalf(unittest.TestCase):
    """PF-7 (Parity's 4.1a audit): the campaign half was 'there' when a10/map.bin was. A numbered image needs every map of its half; a partly staged disc made a quiet single-0
    marker and the build went on. A test image's own name keeps the old rule."""

    NUMBERED = "out/halo-dce-v0.55-b2.cdi"
    BOTH = "out/halo-dce-v0.55-b2-full-mp0.15-PARITYTEST.cdi"

    def folder(self, tmp, skip=(), mp=False, sub=""):
        folder = Path(tmp) / sub if sub else Path(tmp)
        folder.mkdir(parents=True, exist_ok=True)
        for m in (*stage_discs.build_map.MAPS, *(stage_discs.mp_maps.MP_MAPS if mp else ())):
            if m not in skip:
                (folder / m).mkdir(parents=True, exist_ok=True)
                (folder / m / "map.bin").write_bytes(b"x")
        return folder

    def test_a_whole_campaign_passes_under_every_name(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = self.folder(tmp)
            for name in (self.NUMBERED, "out/x.cdi"):
                self.assertIsNone(stage_discs.whole_problem(folder, "campaign", name))

    def test_one_missing_map_refuses_a_numbered_name_and_names_it(self):
        with tempfile.TemporaryDirectory() as tmp:
            for gone in stage_discs.build_map.MAPS:
                with self.subTest(gone=gone):
                    folder = self.folder(tmp, skip=(gone,), sub=gone)
                    line = stage_discs.whole_problem(folder, "campaign", self.NUMBERED)
                    self.assertIn(gone, line)
                    self.assertIn("numbered image", line)

    def test_a_test_images_name_keeps_the_partial_stage(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = self.folder(tmp, skip=("c20", "d40"))
            self.assertIsNone(stage_discs.whole_problem(folder, "campaign", "out/x.cdi"))
            self.assertIsNone(stage_discs.whole_problem(folder, "campaign", ""))

    def test_both_needs_the_multiplayer_maps_too(self):
        with tempfile.TemporaryDirectory() as tmp:
            line = stage_discs.whole_problem(self.folder(tmp, mp=False, sub="camp"), "both", self.BOTH)
            self.assertIn(next(iter(stage_discs.mp_maps.MP_MAPS)), line)
            self.assertIsNone(stage_discs.whole_problem(self.folder(tmp, mp=True, sub="all"), "both", self.BOTH))

    def run_stage(self, *args):
        return subprocess.run([sys.executable, str(ROOT / "tools" / "stage_discs.py"), *args], capture_output=True, text=True, stdin=subprocess.DEVNULL)

    def test_the_command_line_refuses_and_passes(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = self.folder(tmp, skip=("c10",))
            done = self.run_stage("--require-whole", str(folder), "--content", "campaign", "--cdi", self.NUMBERED)
            self.assertEqual(done.returncode, 1)
            self.assertIn("c10", done.stderr)
            self.assertEqual(self.run_stage("--require-whole", str(folder), "--content", "campaign", "--cdi", "out/x.cdi").returncode, 0)
            self.assertEqual(self.run_stage("--require-whole", str(self.folder(tmp, sub="whole")), "--content", "campaign", "--cdi", self.NUMBERED).returncode, 0)
            self.assertEqual(self.run_stage("--require-whole", str(folder), "--content", "campaign").returncode, 1)   # usage, never a pass

    def test_the_marker_step_refuses_a_numbered_name_and_leaves_no_marker(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = self.folder(tmp, skip=("d20",))
            done = self.run_stage("--marker", str(folder), "--content", "campaign", "--cdi", self.NUMBERED)
            self.assertEqual(done.returncode, 1)
            self.assertIn("d20", done.stderr)
            self.assertFalse((folder / "image.bin").exists())
            test_image = self.run_stage("--marker", str(folder), "--content", "campaign", "--cdi", "out/x.cdi")   # the old rule: a partial stage builds, prompts on
            self.assertEqual(test_image.returncode, 0)
            self.assertEqual(rg.read_single(folder), 0)
            self.assertEqual(self.run_stage("--marker", str(folder), "--content", "campaign").returncode, 0)   # no --cdi: as before

    def test_the_direct_make_disc_gate_refuses_a_partial_marker_under_a_numbered_name(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = self.folder(tmp, skip=("d20",))
            stage_discs.write_marker(folder, False, 1)   # what --marker writes over a partly staged campaign
            line = rg.disc_problem(folder, self.NUMBERED)
            self.assertIn("NOT a whole single image", line)
            self.assertEqual(rg.disc_problem(folder, "out/x.cdi"), "")
            stage_discs.write_marker(folder, True, 1)
            self.assertEqual(rg.disc_problem(folder, self.NUMBERED), "")
            self.assertEqual(rg.read_single(Path(tmp) / "nowhere"), None)

    def test_build_game_asks_for_the_whole_half_before_the_compile(self):
        ps = PS_SCRIPT.read_text(encoding="utf-8")
        door = ps.index('stage_discs.py") --require-whole $preDisc --content $Content --cdi "$cdiTarget"')
        self.assertGreater(door, ps.index("The staged campaign half is missing"))   # nothing staged at all keeps its own message
        self.assertLess(door, ps.index('release_gate.py") disc $preDisc'))
        self.assertLess(door, ps.index("$buildStart = Get-Date"))
        self.assertIn('$Content -ne "multiplayer"', ps[door - 450:door])
        self.assertIn('$(if ($cdiTarget) { @("--cdi", "$cdiTarget") } else { @() })', ps[ps.index("$markArgs = "):ps.index("$addMp = ")])   # the marker step knows the name
        self.assertIn("nothing was compiled", ps[door:door + 400])


class ReuseGate(unittest.TestCase):
    """PF-3 (Parity's 4.1a audit, item 12): the image gate compares the step hashes and file times and never read bake_reuse.json. Each staged map's record is now checked
    against today's inputs, the verdict `build_map.py --all` acts on, so the two cannot disagree (PF-11)."""

    def disc(self, tmp, campaign=("a10", "a30", "c20"), mp=("ratrace", "bloodgulch")):
        disc = Path(tmp) / "disc"
        for m in campaign:
            (disc / m).mkdir(parents=True, exist_ok=True)
            (disc / m / "map.bin").write_bytes(b"x")
        for m in mp:
            (disc / m).mkdir(parents=True, exist_ok=True)
            (disc / m / "mpgame.bin").write_bytes(b"x")
        return disc

    def root(self, tmp):
        root = Path(tmp) / "tree"
        (root / "tools" / "assets").mkdir(parents=True)
        (root / "tools" / "assets" / "bake_reuse.py").write_text("# a tree with the reuse tool\n", encoding="utf-8")
        return root

    def test_the_maps_are_the_staged_ones_but_a10(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(vbi.reuse_maps(self.disc(tmp)), ["a30", "c20", "ratrace", "bloodgulch"])
            self.assertEqual(vbi.reuse_maps(Path(tmp) / "nowhere"), [])

    def test_current_maps_pass_and_only_the_staged_ones_are_asked(self):
        asked = []
        with tempfile.TemporaryDirectory() as tmp:
            bad, warn = vbi.reuse_problems(self.disc(tmp), Path(tmp) / "built", self.root(tmp), True, lambda n: (asked.append(n) or True, "current"))
        self.assertEqual((bad, warn), ([], []))
        self.assertEqual(asked, ["a30", "c20", "ratrace", "bloodgulch"])   # a10 has no record by design, the maps not staged are not this image's

    def test_a_map_the_reuse_would_bake_again_is_refused_on_a_numbered_image_and_named(self):
        verdict = {"c20": (False, "data changed: tools/assets/convert_models.py (+3)"), "ratrace": (False, "settings changed: disc_profile")}
        with tempfile.TemporaryDirectory() as tmp:
            args = (self.disc(tmp), Path(tmp) / "built", self.root(tmp))
            bad, warn = vbi.reuse_problems(*args, True, lambda n: verdict.get(n, (True, "current")))
        self.assertEqual(warn, [])
        self.assertEqual(len(bad), 2)
        self.assertIn("c20: bake_reuse.json says the bake is not current (data changed: tools/assets/convert_models.py (+3))", bad[0])
        self.assertIn("python tools/assets/build_map.py --all", bad[0])
        self.assertIn("ratrace: bake_reuse.json says the bake is not current (settings changed: disc_profile)", bad[1])
        self.assertIn("python tools/assets/build_map.py --mp-all", bad[1])   # a MULTIPLAYER map is baked by --mp-all

    def test_a_test_image_only_hears_about_it(self):
        with tempfile.TemporaryDirectory() as tmp:
            bad, warn = vbi.reuse_problems(self.disc(tmp), Path(tmp) / "built", self.root(tmp), False, lambda n: (False, "no reuse record yet"))
        self.assertEqual(bad, [])
        self.assertEqual(len(warn), 4)

    def test_a_tree_without_the_tool_and_a_disc_without_such_maps_check_nothing(self):
        def boom(name):
            raise AssertionError("asked")
        with tempfile.TemporaryDirectory() as tmp:
            bare = Path(tmp) / "bare"
            bare.mkdir()
            self.assertEqual(vbi.reuse_problems(self.disc(tmp), Path(tmp) / "built", bare, True, boom), ([], []))
            only_a10 = Path(tmp) / "only_a10"
            only_a10.mkdir()
            self.assertEqual(vbi.reuse_problems(self.disc(only_a10, campaign=("a10",), mp=()), Path(tmp) / "built", self.root(tmp), True, boom), ([], []))

    def test_a_python_without_numpy_refuses_a_numbered_image_and_warns_a_test_image(self):
        """Parity PF-3: a check that could not run is a hole on a release image."""
        def no_numpy(name):
            raise ImportError("No module named 'numpy'")
        with tempfile.TemporaryDirectory() as tmp:
            args = (self.disc(tmp), Path(tmp) / "built", self.root(tmp))
            bad, warn = vbi.reuse_problems(*args, True, no_numpy)
            self.assertEqual(warn, [])
            self.assertEqual(len(bad), 1)
            self.assertIn("bake reuse: cannot be checked here (No module named 'numpy')", bad[0])
            self.assertIn("Windows Python", bad[0])
            bad, warn = vbi.reuse_problems(*args, False, no_numpy)
            self.assertEqual(bad, [])
            self.assertIn("bake reuse: cannot be checked here (No module named 'numpy')", warn[0])

    def test_check_runs_it_for_an_image_but_not_for_the_gallery_only_image(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            disc, built = root / "disc", root / "built"
            disc.mkdir()
            built.mkdir()
            with mock.patch.object(vbi, "profile_problems", return_value=[]), mock.patch.object(vbi, "torch_problems", return_value=[]), \
                    mock.patch.object(vbi, "reuse_problems", return_value=(["reuse: sentinel A"], ["reuse: sentinel W"])) as reuse:
                bad, warn = vbi.check(disc, built, root, True, False, vbi.SourceTimes(root, use_git=False))
                self.assertIn("reuse: sentinel A", bad)
                self.assertIn("reuse: sentinel W", warn)
                reuse.assert_called_once_with(disc, built, root, True)
                bad_gallery, warn_gallery = vbi.check(disc, built, root, True, True, vbi.SourceTimes(root, use_git=False))
                self.assertNotIn("reuse: sentinel A", bad_gallery)

    def test_the_verdict_is_the_one_bake_reuse_check_gives_without_its_own_stale_step_pass(self):
        """PF-11: bake_reuse.check runs stale_bake_steps itself; the gate runs it as step 3, so the call passes stale_steps=[] and the two read the same inputs."""
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import bake_reuse
        import build_map
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(bake_reuse, "check", return_value=(False, "sources changed: x.py", {}, None)) as check, \
                mock.patch.object(build_map, "steps", return_value={"bsp": ["python", "x.py"]}):
            got = vbi.reuse_verdicts(["ratrace"], Path(tmp), ROOT)
        self.assertEqual(got, [("ratrace", False, "sources changed: x.py")])
        args, kwargs = check.call_args
        self.assertEqual(args[0], "ratrace")
        self.assertEqual(kwargs, {"stale_steps": []})
        self.assertEqual(args[3:5], (ROOT, Path(tmp)))

    def test_the_real_check_reads_a_real_record(self):
        """No record, an unfinished one, and a record of another fingerprint: the real bake_reuse.check refuses each through the gate (the real tree's data and scripts, a temp built folder)."""
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import bake_reuse
        with tempfile.TemporaryDirectory() as tmp:
            built = Path(tmp) / "built"
            disc = self.disc(tmp, campaign=("a10",), mp=("ratrace",))
            (built / "ratrace").mkdir(parents=True)
            bad, _ = vbi.reuse_problems(disc, built, ROOT, True)
            self.assertIn("ratrace: bake_reuse.json says the bake is not current (no reuse record yet)", bad[0])
            (built / "ratrace" / "bake_reuse.json").write_text(json.dumps({"version": 1, "complete": False}), encoding="utf-8")
            self.assertIn("record incomplete or from another version", vbi.reuse_problems(disc, built, ROOT, True)[0][0])
            (built / "ratrace" / "bake_reuse.json").write_text(json.dumps({"version": 1, "complete": True, "stamp": "0000", "parts": {"version": 1, "rules": bake_reuse.rules_part()}, "folder": {}}), encoding="utf-8")   # today's rules: the steps are the first part that moved
            self.assertIn("(steps changed:", vbi.reuse_problems(disc, built, ROOT, True)[0][0])   # another fingerprint: the first part that moved is named

    def test_the_status_switch_prints_each_verdict_and_never_refuses(self):
        import contextlib
        import io
        out = io.StringIO()
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(vbi, "reuse_verdicts", return_value=[("a30", True, "current"), ("c20", False, "no reuse record yet")]), \
                contextlib.redirect_stdout(out):
            code = vbi.main(["verify_build_inputs.py", "--reuse-status", str(self.disc(tmp)), "--built", str(Path(tmp) / "built"), "--root", str(ROOT)])
        self.assertEqual(code, 0)
        self.assertIn("a30              current", out.getvalue())
        self.assertIn("c20              NOT current: no reuse record yet", out.getvalue())
        self.assertIn("bake reuse: 1 of 2 maps current", out.getvalue())

    def test_the_docstring_lists_the_gate(self):
        self.assertIn("9. Bake reuse (PF-3, reuse_problems)", vbi.__doc__)
        self.assertIn("--reuse-status", vbi.__doc__)


class GatePython(unittest.TestCase):
    """PF-3 follow-up (b33 stopped by it): the recipes' image gate needs numpy for the bake-reuse check and make's PYTHON is MSYS2's (none), so a numbered build was refused after
    the whole bake. build-game.ps1 hands its Windows Python to make as VERIFY_PYTHON; only the verify_build_inputs.py step reads it; a bare `make disc` falls back to PYTHON
    and still refuses a numbered name (the point of the gate)."""

    def test_the_wiring(self):
        ps = PS_SCRIPT.read_text(encoding="utf-8")
        self.assertIn("$env:VERIFY_PYTHON = $py", ps)
        self.assertLess(ps.index("$env:VERIFY_PYTHON = $py"), ps.index("& $bash -lc \"bash '$script'"))   # before bash starts make
        sh = (ROOT / "tools" / "build-game.sh").read_text(encoding="utf-8")
        self.assertIn('VERIFY_PYTHON="$(cygpath -u "$VERIFY_PYTHON")" && export VERIFY_PYTHON', sh)   # a Windows path made one make's recipes can run
        mk = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("VERIFY_PYTHON ?= $(PYTHON)\n", mk)   # the fallback: no numpy there, so the numbered image is refused
        self.assertIn('"$(VERIFY_PYTHON)" tools/verify_build_inputs.py "$(DISC_ASSETS)" --cdi "$(CDI_OUT)"', mk)
        self.assertIn('"$(VERIFY_PYTHON)" tools/verify_build_inputs.py "$(MP_DISC_ASSETS)" --cdi "$(MP_CDI_OUT)"', (ROOT / "mk" / "mp.mk").read_text(encoding="utf-8"))

    def test_nothing_else_moved_to_it(self):
        for rel in ("Makefile", "mk/mp.mk"):
            text = (ROOT / rel).read_text(encoding="utf-8")
            self.assertEqual(len(re.findall(r"\$\(VERIFY_PYTHON\)", text)), 1, rel)   # the one gate step, no other recipe

    def test_make_runs_the_gate_with_the_python_it_is_given(self):
        if not MAKE.is_file():
            self.skipTest("needs MSYS2 make")
        base = dict(os.environ, HALO2_XISO="x", KOS_BASE=str(ROOT / "third_party" / "KallistiOS").replace("\\", "/"), OPENCE_SOURCE=os.environ.get("OPENCE_SOURCE", "x"))
        base["PATH"] = str(MAKE.parent) + os.pathsep + base["PATH"]
        base.pop("VERIFY_PYTHON", None)
        for target, disc in (("disc", "assets_build/disc"), ("mp-disc", "--cdi")):
            for given, want in ((None, '"python" tools/verify_build_inputs.py'), ("/winpy/python.exe", '"/winpy/python.exe" tools/verify_build_inputs.py')):
                env = dict(base)
                if given:
                    env["VERIFY_PYTHON"] = given
                run = subprocess.run([str(MAKE), "-n", target], cwd=ROOT, env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=300)
                if run.returncode:
                    self.skipTest("make -n needs the build environment (" + run.stderr.strip()[-120:] + ")")
                gate = [l for l in run.stdout.splitlines() if "verify_build_inputs.py" in l and "--cdi" in l]
                self.assertEqual(len(gate), 1, (target, given))
                self.assertIn(want, gate[0], (target, given))


if __name__ == "__main__":
    unittest.main()
