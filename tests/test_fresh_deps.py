"""A fresh clone builds with no manual git / pip step (#313, #309; tools/fresh_deps.py). One test per external dependency; no network: git is a fake."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "launcher"))
import fresh_deps as fd   # noqa: E402
import launcher   # noqa: E402

PIN = fd.opence_revision()


class FakeGit:
    """git with an answer per subcommand; records every call."""

    def __init__(self, has_pin=False, shallow=True, origin=True, fetch_ok=True, clone_ok=True):
        self.has_pin, self.shallow, self.origin, self.fetch_ok, self.clone_ok, self.calls = has_pin, shallow, origin, fetch_ok, clone_ok, []

    def __call__(self, argv, **kwargs):
        self.calls.append(argv)
        out, err, code = "", "", 0
        if "cat-file" in argv:
            code = 0 if self.has_pin else 1
        elif "--is-shallow-repository" in argv:
            out = "true" if self.shallow else "false"
        elif "get-url" in argv:
            code = 0 if self.origin else 2
        elif "fetch" in argv:
            code = 0 if self.fetch_ok else 128
            err = "" if self.fetch_ok else "remote: Repository not found.\nfatal: could not read from remote repository"
            self.has_pin = self.has_pin or self.fetch_ok
        elif "clone" in argv:
            if self.clone_ok:
                (Path(argv[-1]) / ".git").mkdir(parents=True)
            else:
                code, err = 128, "Cloning into 'x'...\nfatal: unable to access 'https://github.com/': Could not resolve host: github.com"
        return subprocess.CompletedProcess(argv, code, out, err)


class Tree(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        (self.tmp / "tools" / "net").mkdir(parents=True)
        shutil.copy(ROOT / "tools" / "net" / "opence_discovery.py", self.tmp / "tools" / "net")
        self.saved = fd.ROOT
        fd.ROOT = self.tmp
        env = patch.dict(os.environ, {"OPENCE_SOURCE": ""})
        env.start()
        self.addCleanup(env.stop)

    def tearDown(self):
        fd.ROOT = self.saved
        shutil.rmtree(self.tmp)

    def have(self, *names, sh4zam="0.10.0"):
        shutil.copy(ROOT / "tools" / "sh4zam_lib.mk", self.tmp / "tools")
        for name in names:
            folder, _, _, proof, _ = fd.REPOS[name]
            if name != "SH4ZAM":
                (self.tmp / folder / proof).mkdir(parents=True)
                continue
            root = self.tmp / folder
            (root / "include" / "sh4zam").mkdir(parents=True)
            major, minor, patch_ = sh4zam.split(".")
            (root / "include" / "sh4zam" / "shz_version.h").write_text(
                f"#define SHZ_VERSION_MAJOR   {major}\n#define SHZ_VERSION_MINOR   {minor}\n#define SHZ_VERSION_PATCH   {patch_}\n")
            (root / proof).write_text("")
            for rel in re.findall(r"\$\(SHZ_DIR\)/(source/[^\s%]+\.[cs])", (ROOT / "tools" / "sh4zam_lib.mk").read_text(encoding="utf-8")):
                (root / rel).parent.mkdir(parents=True, exist_ok=True)
                (root / rel).write_text("")


class Pins(unittest.TestCase):
    def test_one_opence_revision_everywhere(self):
        self.assertRegex(PIN, r"^[0-9a-f]{40}$")
        for rel in ("tools/net/opence_content.py", "tools/net/prepare_directory_tls.py", "tools/net/prepare_directory_crypto.py"):
            text = (ROOT / rel).read_text(encoding="utf-8")
            self.assertTrue(PIN in text or "OPENCE_REVISION" in text or "REVISION" in text, rel)
        self.assertIn(PIN[:8], (ROOT / "docs" / "MULTIPLAYER_BUILD.md").read_text(encoding="utf-8"))

    def test_setup_repos_holds_the_same_repos_and_refs(self):
        ps = (ROOT / "tools" / "setup-repos.ps1").read_text(encoding="utf-8")
        for name, (folder, url, ref, _, _) in fd.REPOS.items():
            row = next(line for line in ps.splitlines() if f"Name = '{name}'" in line)
            self.assertIn(f"'third_party/{Path(folder).name}'", row.replace("Join-Path $Root ", ""), name)
            self.assertIn(f"Url = '{url}'", row, name)
            self.assertEqual(ref, (re.search(r"Ref = '([^']+)'", row) or [None, None])[1], name)
        self.assertIn("--branch $Repo.Ref", ps)
        self.assertIn("fresh_deps.py') --ensure --content multiplayer", ps)

    def test_sh4zam_pin_is_the_version_the_build_compiles(self):
        self.assertIn(f"# {fd.REPOS['SH4ZAM'][2]} source list", (ROOT / "tools" / "sh4zam_lib.mk").read_text(encoding="utf-8"))

    def test_sh4zam_source_list_is_the_makefiles_eight_files(self):
        mk = (ROOT / "tools" / "sh4zam_lib.mk").read_text(encoding="utf-8")
        found = re.findall(r"\$\(SHZ_DIR\)/(source/[^\s%]+\.[cs])", mk)
        self.assertEqual(8, len(found))   # SHZ_CSRC 6 + SHZ_SSRC 2; never the %.c pattern rules
        self.assertFalse(any("%" in f for f in found))

    def test_standard_library_only(self):
        src = (ROOT / "tools" / "fresh_deps.py").read_text(encoding="utf-8")
        top = {line.split()[1].split(".")[0] for line in src.splitlines() if line.startswith(("import ", "from "))}
        self.assertLessEqual(top, {"argparse", "os", "re", "subprocess", "sys", "pathlib"})


class Dependencies(Tree):
    def test_sh4zam_missing_is_cloned_at_its_tag(self):
        git = FakeGit()
        fd.ensure("campaign", run=git, say=lambda t: None)
        clone = next(c for c in git.calls if "clone" in c and c[-1].endswith("sh4zam"))
        self.assertEqual(["git", "clone", "--depth", "1", "--branch", "v0.10.0", fd.REPOS["SH4ZAM"][1]], clone[:-1])

    def test_invader_missing_is_cloned(self):
        git = FakeGit()
        fd.ensure("campaign", run=git, say=lambda t: None)
        self.assertTrue(any("clone" in c and c[-1].endswith("invader") for c in git.calls))

    def test_fresh_tree_clones_opence_even_when_its_public_folder_is_exported(self):
        # Parity 2026-11-12: build-game.ps1 exported OPENCE_SOURCE = third_party/OpenCE before --ensure, and the clone was skipped
        self.have("SH4ZAM", "Invader definitions")
        with patch.dict(os.environ, {"OPENCE_SOURCE": str(self.tmp / "third_party" / "OpenCE")}):
            git = FakeGit(has_pin=False)
            self.assertEqual([], fd.ensure("both", run=git, say=lambda t: None))
        self.assertTrue(any("clone" in c and c[-1].endswith("OpenCE") for c in git.calls))
        self.assertTrue(any("fetch" in c for c in git.calls))

    def test_sh4zam_of_another_version_is_named_not_replaced(self):
        self.have("SH4ZAM", "Invader definitions", sh4zam="0.9.1")
        git = FakeGit()
        left = fd.ensure("campaign", run=git, say=lambda t: None)
        self.assertEqual([("SH4ZAM", "third_party/sh4zam is SH4ZAM v0.9.1, the build compiles v0.10.0")], [(n, w) for n, w, _ in left])
        self.assertIn("Recycle Bin", left[0][2])
        self.assertEqual([], [c for c in git.calls if "clone" in c])

    def test_sh4zam_missing_a_compiled_source_is_named(self):
        self.have("SH4ZAM", "Invader definitions")
        (self.tmp / "third_party" / "sh4zam" / "source" / "shz_version.c").unlink()
        self.assertIn("lacks source/shz_version.c", fd.problems("campaign", run=FakeGit())[0][1])

    def test_offline_clone_says_gits_own_line_and_skips_the_fetch(self):
        self.have("SH4ZAM", "Invader definitions")
        git = FakeGit(clone_ok=False)
        left = fd.ensure("both", run=git, say=lambda t: None)
        self.assertEqual(["OpenCE"], [n for n, _, _ in left])
        self.assertIn("Could not resolve host: github.com", left[0][1])
        self.assertIn("check the network", left[0][2])
        self.assertFalse(any("fetch" in c for c in git.calls))

    def test_existing_folder_is_never_touched(self):
        self.have("SH4ZAM", "Invader definitions")
        git = FakeGit()
        self.assertEqual([], fd.ensure("campaign", run=git, say=lambda t: None))
        self.assertEqual([], [c for c in git.calls if "clone" in c])

    def test_campaign_never_needs_opence(self):
        self.have("SH4ZAM", "Invader definitions")
        git = FakeGit()
        self.assertEqual([], fd.problems("campaign", run=git))
        self.assertEqual([], git.calls)

    def test_opence_missing_pin_is_fetched_without_checkout(self):
        self.have("SH4ZAM", "Invader definitions", "OpenCE")
        git = FakeGit(has_pin=False, shallow=True)
        self.assertEqual([], fd.ensure("both", run=git, say=lambda t: None))
        fetch = next(c for c in git.calls if "fetch" in c)
        self.assertEqual(["fetch", "--depth", "1", "origin", PIN], fetch[fetch.index("fetch"):])
        self.assertFalse(any(word in c for c in git.calls for word in ("checkout", "reset", "switch", "pull")))

    def test_full_checkout_fetches_without_depth_and_without_origin_uses_the_url(self):
        self.have("SH4ZAM", "Invader definitions", "OpenCE")
        git = FakeGit(shallow=False, origin=False)
        fd.ensure("multiplayer", run=git, say=lambda t: None)
        fetch = next(c for c in git.calls if "fetch" in c)
        self.assertEqual(["fetch", fd.REPOS["OpenCE"][1], PIN], fetch[fetch.index("fetch"):])

    def test_developer_opence_source_is_used_and_not_cloned(self):
        self.have("SH4ZAM", "Invader definitions")
        own = self.tmp / "own-opence"
        own.mkdir()
        with patch.dict(os.environ, {"OPENCE_SOURCE": str(own)}):
            git = FakeGit(has_pin=False)
            fd.ensure("both", run=git, say=lambda t: None)
        self.assertFalse(any("clone" in c for c in git.calls))
        self.assertIn(str(own), next(c for c in git.calls if "fetch" in c))

    def test_unfetchable_pin_is_one_actionable_line_with_gits_reason(self):
        self.have("SH4ZAM", "Invader definitions", "OpenCE")
        left = fd.ensure("both", run=FakeGit(fetch_ok=False), say=lambda t: None)
        self.assertEqual(["OpenCE"], [n for n, _, _ in left])
        self.assertIn("(git: fatal: could not read from remote repository)", left[0][1])
        self.assertIn(f"git -C third_party/OpenCE fetch origin {PIN}", left[0][2])
        self.assertNotIn("Build fetches it", left[0][2])   # Build's own fetch just failed: not circular

    def test_missing_developer_checkout_is_named(self):
        self.have("SH4ZAM", "Invader definitions")
        with patch.dict(os.environ, {"OPENCE_SOURCE": str(self.tmp / "nowhere")}):
            left = fd.problems("multiplayer", run=FakeGit())
        self.assertIn("does not exist", left[0][1])


class PinRevisionForm(unittest.TestCase):
    """#313 (Lead, 2026-11-13): make disc with no build/directory-deps said 'OpenCE checkout lacks pinned commit' with the pin held. make's PATH (MINGW64 + KOS
    environ) finds MSYS2's /usr/bin/git, a Cygwin program: its runtime brace-expands a Windows command line, so ^{commit} reached git as ^commit. ^0 has no brace."""
    FILES = ("tools/fresh_deps.py", "tools/net/prepare_directory_tls.py", "tools/net/prepare_directory_crypto.py", "tests/opence_path.py")

    def test_no_brace_revision_is_passed_to_git(self):
        for rel in self.FILES:
            text = (ROOT / rel).read_text(encoding="utf-8")
            self.assertEqual(re.findall(r"""['"]\^\{""", text), [], rel)   # a string starting ^{ (comments may name the old form)
            self.assertRegex(text, r"""['"]\^0['"]""", rel)

    @unittest.skipUnless(sys.platform == "win32" and Path(os.environ.get("MSYS2_ROOT", "C:/msys64"), "usr/bin/git.exe").is_file(), "MSYS2 git only on Windows")
    def test_msys_git_finds_a_held_commit(self):
        msys_git = str(Path(os.environ.get("MSYS2_ROOT", "C:/msys64"), "usr/bin/git.exe"))
        head = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "HEAD"], capture_output=True, text=True, creationflags=0x08000000).stdout.strip()
        run = lambda argv, **kw: subprocess.run([msys_git, *argv[1:]], creationflags=0x08000000, **kw)
        self.assertTrue(fd.has_commit(ROOT, head, run))
        self.assertFalse(fd.has_commit(ROOT, "0" * 40, run))
        braced = run(["git", "-c", f"safe.directory={ROOT.as_posix()}", "-C", str(ROOT), "cat-file", "-e", head + "^{commit}"], capture_output=True)
        self.assertNotEqual(braced.returncode, 0)   # the old form: fails though the commit is held (if this ever passes, MSYS2 stopped expanding braces)


class Wiring(unittest.TestCase):
    def test_build_game_runs_it_before_the_first_long_step(self):
        ps = (ROOT / "tools" / "build-game.ps1").read_text(encoding="utf-8")
        at = ps.index('fresh_deps.py") --ensure --content $Content')
        self.assertLess(at, ps.index("& $py $h2prep --prepare-map"))
        self.assertLess(at, ps.index('$env:OPENCE_SOURCE = Join-Path $root "third_party\\OpenCE"'))   # exported after the clone, for mk/directory.mk

    def test_launcher_ensures_before_the_python_setup_and_stops_on_a_problem(self):
        order = []
        with patch.object(launcher, "ensure_fresh_deps", side_effect=lambda *a: order.append("fresh")), patch.object(launcher, "cap_cores"), \
                patch.object(launcher, "build_env_ready", side_effect=lambda: order.append("python") or True), \
                patch.object(launcher, "missing_build_deps", return_value=[]):
            launcher.prepare_build_env({}, lambda q: "n", lambda t: None)
        self.assertEqual("fresh", order[0])
        with patch.object(launcher, "load", return_value={}), patch.object(launcher, "build_problem", return_value=None), \
                patch.object(launcher, "fresh_deps") as module, patch.object(launcher, "build_steps") as steps:
            module.return_value.ensure.return_value = [("OpenCE", "lacks pinned commit", "git fetch")]
            self.assertEqual(1, launcher.cmd_build(None))
        steps.assert_not_called()

    def test_doctor_names_a_missing_pin(self):
        with patch.object(launcher, "fresh_deps") as module:
            module.return_value.problems.return_value = [("OpenCE", "the OpenCE checkout lacks pinned commit 899219cc", "git fetch")]
            lines = launcher.run_checks({"BUILD_CONTENT": "both"})
        self.assertIn(("FAIL", "OpenCE: the OpenCE checkout lacks pinned commit 899219cc", "git fetch", "tools"), lines)


if __name__ == "__main__":
    unittest.main()
