"""Launcher updates: opt-in, daily limit, silent failure, fast-forward only, requirement diff, ask-first installs.
No test touches the real remote: the "GitHub" here is a local bare repository in a temp folder."""
import importlib.util
import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("updates_launcher", ROOT / "launcher/launcher.py")
launcher = importlib.util.module_from_spec(spec)
spec.loader.exec_module(launcher)

GIT_ENV = dict(os.environ, GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@t", GIT_COMMITTER_NAME="t", GIT_COMMITTER_EMAIL="t@t",
               GIT_TERMINAL_PROMPT="0")


def git(cwd, *args):
    done = subprocess.run(["git", "-C", str(cwd), *args], capture_output=True, text=True, env=GIT_ENV)
    assert done.returncode == 0, (args, done.stderr)
    return done.stdout.strip()


class Remote(unittest.TestCase):
    """A bare 'GitHub', a maintainer clone that pushes to it, and the player's checkout (ROOT for the launcher)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="launcher_updates_")
        base = Path(self.tmp.name)
        self.bare, self.maint, self.mine = base / "origin.git", base / "maint", base / "mine"
        subprocess.run(["git", "init", "-q", "--bare", "-b", "main", str(self.bare)], check=True, env=GIT_ENV)
        subprocess.run(["git", "clone", "-q", str(self.bare), str(self.maint)], check=True, env=GIT_ENV, capture_output=True)
        git(self.maint, "checkout", "-q", "-B", "main")
        self.publish("a.txt", "one\n")
        subprocess.run(["git", "clone", "-q", "-b", "main", str(self.bare), str(self.mine)], check=True, env=GIT_ENV, capture_output=True)
        self.url = str(self.bare)
        self.patches = [patch.object(launcher, "ROOT", self.mine), patch.object(launcher, "CFG", base / "config" / "config.local"),
                        patch.dict(os.environ, GIT_ENV)]
        for p in self.patches:
            p.start()

    def tearDown(self):
        for p in reversed(self.patches):
            p.stop()
        self.tmp.cleanup()

    def publish(self, name, text):
        (self.maint / name).write_text(text, encoding="utf-8")
        git(self.maint, "add", name)
        git(self.maint, "commit", "-q", "-m", f"change {name}")
        git(self.maint, "push", "-q", "origin", "main")

    def head(self):
        return git(self.mine, "rev-parse", "HEAD")


class OptInAndRateLimit(Remote):
    def test_default_is_off_and_nothing_is_due_until_she_says_yes(self):
        self.assertIsNone(launcher.update_choice({}))
        self.assertFalse(launcher.update_check_due({}, 1e9, boot=True))
        self.assertFalse(launcher.update_check_due({"UPDATE_CHECK": "no"}, 1e9, boot=True))
        self.assertTrue(launcher.update_check_due({"UPDATE_CHECK": "yes"}, 1e9, boot=True))

    def test_answer_is_saved_beside_the_other_settings(self):
        launcher.save({"HALO_XISO": "x.iso"})
        launcher.remember_update_values(UPDATE_CHECK="yes", UPDATE_LAST=123, HALO_XISO="ignored")
        saved = launcher.load_file()
        self.assertEqual((saved["HALO_XISO"], saved["UPDATE_CHECK"], saved["UPDATE_LAST"]), ("x.iso", "yes", "123"))
        self.assertNotIn("UPDATE_CHECK", launcher.KEYS)   # not a path: no settings row, no doctor line

    def test_once_a_day_but_a_start_always_checks(self):
        yes = {"UPDATE_CHECK": "yes", "UPDATE_LAST": "1000000"}
        self.assertFalse(launcher.update_check_due(yes, 1000000 + 3600))
        self.assertFalse(launcher.update_check_due(yes, 1000000 + launcher.UPDATE_EVERY - 1))
        self.assertTrue(launcher.update_check_due(yes, 1000000 + launcher.UPDATE_EVERY))
        self.assertTrue(launcher.update_check_due(yes, 1000000 + 60, boot=True))
        self.assertTrue(launcher.update_check_due({"UPDATE_CHECK": "yes", "UPDATE_LAST": "junk"}, 1e9))
        self.assertTrue(launcher.update_check_due({"UPDATE_CHECK": "yes", "UPDATE_LAST": "9999999999"}, 5))   # clock went back


class CheckTests(Remote):
    def test_counts_the_commits_main_has_that_the_checkout_lacks(self):
        self.assertEqual(launcher.check_for_update(self.url), 0)
        self.publish("b.txt", "two\n")
        self.publish("c.txt", "three\n")
        self.assertEqual(launcher.check_for_update(self.url), 2)
        self.assertFalse((self.mine / "b.txt").exists())   # a check only fetches: the files did not move

    def test_no_repo_no_git_or_a_timeout_is_silent(self):
        self.assertIsNone(launcher.check_for_update(str(Path(self.tmp.name) / "nowhere.git")))
        self.assertIsNone(launcher.check_for_update(self.url, run=lambda args: (_ for _ in ()).throw(OSError("no git"))))
        self.assertIsNone(launcher.check_for_update(self.url, run=lambda args: (_ for _ in ()).throw(subprocess.TimeoutExpired("git", 1))))
        with patch.object(launcher, "ROOT", Path(self.tmp.name)):   # a folder that is not a checkout (a zip)
            self.assertIsNone(launcher.check_for_update(self.url))

    def test_only_main_is_fetched(self):
        seen = []

        def spy(args):
            seen.append(args)
            return launcher.git_run(args)
        launcher.check_for_update(self.url, run=spy)
        fetches = [a for a in seen if a[0] == "fetch"]
        self.assertEqual(len(fetches), 1)
        self.assertEqual(fetches[0][-2:], [self.url, "main"])
        self.assertIn("main", launcher.UPDATE_BRANCH)
        self.assertTrue(launcher.UPDATE_URL.endswith("JiltedValkyrie/dc-halo.git"))


class ApplyTests(Remote):
    def test_a_clean_checkout_fast_forwards(self):
        self.publish("b.txt", "two\n")
        ok, message = launcher.apply_update(self.url)
        self.assertTrue(ok, message)
        self.assertIn("1 new commit", message)
        self.assertEqual((self.mine / "b.txt").read_text(encoding="utf-8"), "two\n")
        self.assertEqual(self.head(), git(self.maint, "rev-parse", "HEAD"))

    def test_up_to_date_changes_nothing(self):
        before = self.head()
        ok, message = launcher.apply_update(self.url)
        self.assertEqual((ok, message, self.head()), (True, "Already up to date.", before))

    def test_a_changed_file_refuses_and_keeps_the_change(self):
        self.publish("b.txt", "two\n")
        (self.mine / "a.txt").write_text("my edit\n", encoding="utf-8")
        before = self.head()
        ok, message = launcher.apply_update(self.url)
        self.assertFalse(ok)
        self.assertIn("never overwrites", message)
        self.assertIn("Commit them", message)
        self.assertEqual(self.head(), before)
        self.assertEqual((self.mine / "a.txt").read_text(encoding="utf-8"), "my edit\n")
        self.assertFalse((self.mine / "b.txt").exists())

    def test_a_history_that_is_not_a_fast_forward_refuses(self):
        (self.mine / "mine.txt").write_text("local\n", encoding="utf-8")
        git(self.mine, "add", "mine.txt")
        git(self.mine, "commit", "-q", "-m", "local work")
        self.publish("b.txt", "two\n")
        before = self.head()
        ok, message = launcher.apply_update(self.url)
        self.assertFalse(ok)
        self.assertIn("not a fast-forward", message)
        self.assertEqual(self.head(), before)
        self.assertFalse((self.mine / "b.txt").exists())

    def test_another_branch_is_never_touched(self):
        git(self.mine, "checkout", "-q", "-b", "feature")
        self.publish("b.txt", "two\n")
        before = self.head()
        ok, message = launcher.apply_update(self.url)
        self.assertFalse(ok)
        self.assertIn("feature", message)
        self.assertEqual(self.head(), before)

    def test_unreachable_remote_changes_nothing(self):
        before = self.head()
        ok, message = launcher.apply_update(str(Path(self.tmp.name) / "nowhere.git"))
        self.assertFalse(ok)
        self.assertIn("Nothing was changed", message)
        self.assertEqual(self.head(), before)

    def test_not_a_checkout_says_so(self):
        # git looks upward for a repo: a temp folder inside this checkout (the test runner's tmp dirs) would find it, so the search stops at the folder's parent
        with patch.object(launcher, "ROOT", Path(self.tmp.name)), patch.dict(os.environ, {"GIT_CEILING_DIRECTORIES": str(Path(self.tmp.name).parent)}):
            ok, message = launcher.apply_update(self.url)
        self.assertFalse(ok)
        self.assertIn("not a git checkout", message)


class RequirementTests(Remote):
    def test_the_doctor_lists_python_packages_from_the_single_list(self):
        with patch.object(launcher.importlib.util, "find_spec", return_value=None):
            bad = [c for c in launcher.run_checks({}) if c[0] == "FAIL" and "Python package" in c[1]]
        self.assertEqual(len(bad), len(launcher.PY_REQUIREMENTS))
        self.assertTrue(all("pip install" in c[2] for c in bad))

    def test_requirement_diff_shows_only_what_is_new(self):
        before = [{"message": "FFmpeg gone", "fix": "install it"}]
        after = [{"message": "FFmpeg gone", "fix": "install it"}, {"message": "Python package scipy available", "fix": "pip install scipy"}]

        def fake(argv, **kw):
            self.assertEqual(argv[-1], "requirements")
            self.assertEqual(Path(argv[-2]), self.mine / "launcher" / "launcher.py")   # the NEW code on disk is asked
            return subprocess.CompletedProcess(argv, 0, "noise\n" + json.dumps(after) + "\n", "")
        self.assertEqual(launcher.new_requirements(before, run=fake), [after[1]])
        self.assertIsNone(launcher.new_requirements(before, run=lambda argv, **kw: subprocess.CompletedProcess(argv, 1, "", "boom")))
        self.assertEqual(launcher.new_requirements(before, run=lambda argv, **kw: subprocess.CompletedProcess(argv, 0, "[]", "")), [])

    def test_requirements_command_prints_json_of_the_failures(self):
        with patch.object(launcher.importlib.util, "find_spec", return_value=None), patch.object(launcher, "load", return_value={}):
            import contextlib
            import io
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(launcher.cmd_requirements(None), 0)
        listed = json.loads(out.getvalue())
        self.assertTrue(any("Python package" in r["message"] and r["fix"] for r in listed))


class AutoInstallTests(unittest.TestCase):
    def test_pip_package_is_never_installed_without_a_yes(self):
        with patch.object(launcher.subprocess, "call") as call:
            self.assertFalse(launcher.install_build_dep("pip:Pillow", {}, lambda q: "n"))
            call.assert_not_called()

    def test_a_yes_runs_pip_for_that_package_only(self):
        asked = []
        with patch.object(launcher.subprocess, "call", return_value=0) as call:
            self.assertTrue(launcher.install_build_dep("pip:Pillow", {}, lambda q: asked.append(q) or "y", lambda t: None))
        self.assertEqual(call.call_args[0][0][1:], ["-m", "pip", "install", "Pillow"])
        self.assertIn("Pillow", asked[0])   # the question names it

    def test_recover_asks_then_reports_the_exact_fix_when_declined(self):
        said = []
        with patch.object(launcher, "missing_build_deps", return_value=[("pip:Pillow", "Python package Pillow")]), \
                patch.object(launcher.subprocess, "call") as call:
            recover = launcher.make_recover({}, lambda q: "n", said.append)
            self.assertFalse(recover("Extract menu graphics"))
        call.assert_not_called()
        self.assertIn("python -m pip install Pillow", "".join(said))

    def test_nothing_missing_means_no_retry(self):
        with patch.object(launcher, "missing_build_deps", return_value=[]):
            self.assertFalse(launcher.make_recover({}, lambda q: self.fail("asked"), print)("x"))

    def test_a_failed_step_is_retried_once_after_an_install(self):
        class Proc:
            def __init__(self, code):
                self.stdout, self._code = iter(["line\n"]), code

            def wait(self):
                return self._code
        plans = iter([Proc(1), Proc(0), Proc(0)])
        seen, asked = [], []
        code = launcher.run_streaming([("a", ["x"]), ("b", ["y"])], {}, seen.append, lambda *a, **k: next(plans),
                                      recover=lambda label: asked.append(label) or True)
        self.assertEqual(code, 0)
        self.assertEqual(asked, ["a"])
        self.assertIn("(second try)", "".join(seen))

    def test_the_retry_happens_once_and_a_declined_install_does_not_retry(self):
        class Proc:
            def __init__(self, code):
                self.stdout, self._code = iter([]), code

            def wait(self):
                return self._code
        runs = []
        popen = lambda *a, **k: runs.append(1) or Proc(2)
        self.assertEqual(launcher.run_streaming([("a", ["x"])], {}, lambda t: None, popen, recover=lambda label: True), 2)
        self.assertEqual(len(runs), 2)
        runs.clear()
        self.assertEqual(launcher.run_streaming([("a", ["x"])], {}, lambda t: None, popen, recover=lambda label: False), 2)
        self.assertEqual(len(runs), 1)


class FollowUpTests(Remote):
    def test_a_failing_git_status_counts_as_not_clean(self):
        self.publish("b.txt", "two\n")

        def run(args):
            if args[0] == "status":
                return subprocess.CompletedProcess(args, 128, "", "fatal: index locked")
            return launcher.git_run(args)
        before = self.head()
        ok, message = launcher.apply_update(self.url, run=run)
        self.assertFalse(ok)
        self.assertIn("could not tell", message)
        self.assertEqual(self.head(), before)

    def test_badge_only_when_update_can_do_it(self):
        self.publish("b.txt", "two\n")
        self.assertEqual(launcher.check_for_update(self.url), 1)
        git(self.mine, "checkout", "-q", "-b", "feature")
        self.assertIsNone(launcher.check_for_update(self.url))   # not on main: Update refuses
        git(self.mine, "checkout", "-q", "main")
        (self.mine / "mine.txt").write_text("local\n", encoding="utf-8")
        git(self.mine, "add", "mine.txt")
        git(self.mine, "commit", "-q", "-m", "local work")
        self.assertIsNone(launcher.check_for_update(self.url))   # not a fast-forward: Update refuses

    def test_update_runs_without_tk_and_reports_failures(self):
        import inspect
        self.assertNotIn("messagebox", inspect.getsource(launcher.run_update))
        seen = []
        out = launcher.run_update([{"message": "m", "fix": "f"}], apply=lambda: (True, "Updated: 2 new commit(s)."),
                                  ask_new=lambda before: seen.append(before) or [{"message": "n", "fix": "g"}])
        self.assertEqual(out, {"ok": True, "message": "Updated: 2 new commit(s).", "added": [{"message": "n", "fix": "g"}]})
        self.assertEqual(launcher.run_update([], apply=lambda: (True, "Already up to date."), ask_new=lambda b: self.fail("asked")),
                         {"ok": True, "message": "Already up to date."})
        out = launcher.run_update([], apply=lambda: (_ for _ in ()).throw(RuntimeError("boom")))
        self.assertFalse(out["ok"])
        self.assertIn("boom", out["message"])
        import threading
        box = {}
        worker = threading.Thread(target=lambda: box.update(launcher.run_update([], apply=lambda: (False, "no"))))
        worker.start()
        worker.join(5)
        self.assertEqual(box, {"ok": False, "message": "no"})


class WingetTests(unittest.TestCase):
    def install(self, code, answer="y", seen_after=False):
        # #317: after winget the launcher reads the new PATH from the registry (refresh_path); seen_after = FFmpeg is on it then
        said = []
        which = lambda name: "winget" if name == "winget" else ("ffmpeg" if seen_after else None)
        with patch.object(launcher.shutil, "which", side_effect=which), patch.object(launcher.subprocess, "call", return_value=code),              patch.object(launcher, "refresh_path"):
            return launcher.install_build_dep("ffmpeg", {}, lambda q: answer, said.append), "".join(said)

    def test_winget_then_the_registry_path_needs_no_relaunch(self):
        result, said = self.install(0, seen_after=True)
        self.assertIs(result, True)
        self.assertNotIn("reopen", said)

    def test_failed_winget_is_not_called_installed(self):
        result, said = self.install(1)
        self.assertIs(result, False)
        self.assertIn("not installed", said)
        self.assertNotIn("FFmpeg is installed", said)

    def test_successful_winget_asks_for_a_restart_without_a_contradiction(self):
        result, said = self.install(0)
        self.assertEqual(result, "restart")
        self.assertIn("FFmpeg is installed", said)
        said = []
        with patch.object(launcher, "missing_build_deps", return_value=[("ffmpeg", "FFmpeg")]),                 patch.object(launcher.shutil, "which", side_effect=lambda n: "winget" if n == "winget" else None),              patch.object(launcher.subprocess, "call", return_value=0), patch.object(launcher, "refresh_path"):
            fixed = launcher.make_recover({}, lambda q: "y", said.append)("Extract menu audio")
        self.assertFalse(fixed)   # PATH is stale in this process: no retry
        self.assertNotIn("Not installed", "".join(said))

    def test_declined_winget_prints_the_fix(self):
        said = []
        with patch.object(launcher, "missing_build_deps", return_value=[("ffmpeg", "FFmpeg")]),                 patch.object(launcher.shutil, "which", return_value="winget"), patch.object(launcher.subprocess, "call") as call:
            self.assertFalse(launcher.make_recover({}, lambda q: "n", said.append)("x"))
        call.assert_not_called()
        self.assertIn("Not installed: FFmpeg", "".join(said))


if __name__ == "__main__":
    unittest.main()
