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

    def __init__(self, has_pin=False, shallow=True, origin=True, fetch_ok=True, clone_ok=True, held=None, recorded=None):
        self.has_pin, self.shallow, self.origin, self.fetch_ok, self.clone_ok, self.calls = has_pin, shallow, origin, fetch_ok, clone_ok, []
        self.held = {sub: commit for sub, (commit, _) in fd.SUBMODULES.items()} | (held or {})   # the commit each submodule folder is at
        self.recorded = {sub: commit for sub, (commit, _) in fd.SUBMODULES.items()} | (recorded or {})   # what SH4DER-PVR's HEAD records

    def __call__(self, argv, **kwargs):
        self.calls.append(argv)
        out, err, code = "", "", 0
        if "ls-tree" in argv:   # what SH4DER-PVR's commit records for a submodule
            out = f"160000 commit {self.recorded[argv[-1]]}\t{argv[-1]}\n"
        elif "rev-parse" in argv and "HEAD" in argv:   # the commit a submodule folder holds
            out = self.held[next(sub for sub in fd.SUBMODULES if argv[argv.index("-C") + 1].replace("\\", "/").endswith(sub))] + "\n"
        elif "cat-file" in argv:
            code = 0 if self.has_pin else 1
        elif "--is-shallow-repository" in argv:
            out = "true" if self.shallow else "false"
        elif "get-url" in argv:
            code = 0 if self.origin else 2
        elif "init" in argv:
            (Path(argv[-1]) / ".git").mkdir(parents=True, exist_ok=True)   # git init on an existing repository only reinitialises it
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

    def have(self, *names, wrong_tree=None):
        """The dependencies' proof files. SH4DER-PVR: a stand-in with its proof file, each submodule's proof file and SH4ZAM's eight compiled
        sources, no .git (a copy: checked by content only); TREES is set to the stand-in's digests for the test, but wrong_tree (a TREES key)
        gets another commit's."""
        shutil.copy(ROOT / "tools" / "sh4zam_lib.mk", self.tmp / "tools")
        for name in names:
            folder, _, _, proof, _ = fd.REPOS[name]
            if name != "SH4DER-PVR":
                (self.tmp / folder / proof).mkdir(parents=True)
                continue
            root = self.tmp / folder
            mk = (ROOT / "tools" / "sh4zam_lib.mk").read_text(encoding="utf-8")
            for rel in [proof] + [f"{sub}/{p}" for sub, (_, p) in fd.SUBMODULES.items()] + \
                    ["third_party/sh4zam/" + m for m in re.findall(r"\$\(SHZ_DIR\)/(source/[^\s%]+\.[cs])", mk)]:
                (root / rel).parent.mkdir(parents=True, exist_ok=True)
                (root / rel).write_text("")
            trees = patch.object(fd, "TREES", {sub: (parts, "0" * 64 if sub == wrong_tree else fd.tree_digest(root / sub, parts))
                                               for sub, (parts, _) in fd.TREES.items()})
            trees.start()
            self.addCleanup(trees.stop)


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
        self.assertIn("fetch --depth 1 $Repo.Url $Repo.Ref", ps)   # a commit pin (SH4DER-PVR): fetched by itself, as fresh_deps.clone does
        self.assertIn("checkout -q -f --detach FETCH_HEAD", ps)   # -f / --force: a .part a stopped run left is checked out over, as in fresh_deps.clone
        self.assertIn("submodule update --init --force --depth 1 -- @($Repo.Submodules)", ps)   # then only the submodules the game builds from
        row = next(line for line in ps.splitlines() if "Name = 'SH4DER-PVR'" in line)
        self.assertEqual(list(fd.SUBMODULES), re.findall(r"'(third_party/[a-z0-9]+)'", row.split("Submodules = @(")[1].split(")")[0]))
        self.assertIn("fresh_deps.py') --ensure --content multiplayer", ps)

    def test_sh4zam_pin_is_the_version_the_build_compiles(self):
        mk = (ROOT / "tools" / "sh4zam_lib.mk").read_text(encoding="utf-8")
        self.assertIn(f"# {fd.SUBMODULES['third_party/sh4zam'][0]} source list", mk)
        self.assertIn(f"SHZ_DIR ?= {fd.REPOS['SH4DER-PVR'][0]}/third_party/sh4zam", mk)   # the build compiles the copy fresh_deps checks

    def test_sh4zam_source_list_is_the_makefiles_eight_files(self):
        mk = (ROOT / "tools" / "sh4zam_lib.mk").read_text(encoding="utf-8")
        found = re.findall(r"\$\(SHZ_DIR\)/(source/[^\s%]+\.[cs])", mk)
        self.assertEqual(8, len(found))   # SHZ_CSRC 6 + SHZ_SSRC 2; never the %.c pattern rules
        self.assertFalse(any("%" in f for f in found))

    def test_standard_library_only(self):
        src = (ROOT / "tools" / "fresh_deps.py").read_text(encoding="utf-8")
        top = {line.split()[1].split(".")[0] for line in src.splitlines() if line.startswith(("import ", "from "))}
        self.assertLessEqual(top, {"argparse", "hashlib", "os", "re", "subprocess", "sys", "pathlib"})

    def test_sh4der_pvr_and_its_submodules_are_pinned_by_commit_and_content(self):
        """One pin to move, SH4DER-PVR's commit; its submodules are the commits it records (several SH4ZAM commits share a version string), and
        each of the three trees is checked by the digest of the parts the game compiles or its tests read."""
        self.assertRegex(fd.REPOS["SH4DER-PVR"][2], r"^[0-9a-f]{40}$")
        self.assertEqual(["third_party/kosmaths", "third_party/sh4zam"], sorted(fd.SUBMODULES))
        for sub, (commit, _) in fd.SUBMODULES.items():
            self.assertRegex(commit, r"^[0-9a-f]{40}$", sub)
        self.assertEqual(["", *sorted(fd.SUBMODULES)], sorted(fd.TREES))
        for sub, (_, digest) in fd.TREES.items():
            self.assertRegex(digest, r"^[0-9a-f]{64}$", sub)


@unittest.skipUnless((ROOT / fd.REPOS["SH4DER-PVR"][0] / fd.REPOS["SH4DER-PVR"][3]).is_file(), "third_party/SH4DER-PVR is not fetched (Build fetches it)")
class FetchedTree(unittest.TestCase):
    def test_the_fetched_tree_is_the_pinned_one(self):
        """The pins and digests in fresh_deps.py against the real fetched tree: a moved SH4DER-PVR pin with SUBMODULES / TREES left behind fails
        here, not on every Build."""
        self.assertEqual("", fd.sh4der_pvr_problem())


class Dependencies(Tree):
    def test_sh4der_pvr_missing_is_fetched_at_its_commit_with_its_two_submodules(self):
        git = FakeGit()
        fd.ensure("campaign", run=git, say=lambda t: None)
        part = str(self.tmp / "third_party" / "SH4DER-PVR.part")
        _, url, ref, _, _ = fd.REPOS["SH4DER-PVR"]
        self.assertEqual([["git", "init", "-q", part], ["git", "-C", part, "fetch", "--depth", "1", url, ref],
                          ["git", "-C", part, "checkout", "-q", "-f", "--detach", "FETCH_HEAD"],
                          ["git", "-C", part, "submodule", "update", "--init", "--force", "--depth", "1", "--", "third_party/kosmaths", "third_party/sh4zam"]],
                         [c for c in git.calls if part in c])
        self.assertTrue((self.tmp / "third_party" / "SH4DER-PVR" / ".git").is_dir())   # renamed into place once the checkout worked
        self.assertFalse((self.tmp / "third_party" / "SH4DER-PVR.part").exists())

    def test_a_failed_commit_fetch_leaves_no_folder_and_the_next_build_retries(self):
        """Offline on the first Build: the fetch fails in SH4DER-PVR.part, so third_party/SH4DER-PVR does not exist and the next Build fetches
        again (a folder that exists is never touched, so a half-made one would block every later Build)."""
        fd.ensure("campaign", run=FakeGit(fetch_ok=False), say=lambda t: None)
        self.assertFalse((self.tmp / "third_party" / "SH4DER-PVR").exists())
        git = FakeGit()
        fd.ensure("campaign", run=git, say=lambda t: None)
        self.assertTrue(any("fetch" in c and c[2].endswith("SH4DER-PVR.part") for c in git.calls))
        self.assertTrue((self.tmp / "third_party" / "SH4DER-PVR" / ".git").is_dir())

    def test_invader_missing_is_cloned(self):
        git = FakeGit()
        fd.ensure("campaign", run=git, say=lambda t: None)
        self.assertTrue(any("clone" in c and c[-1].endswith("invader") for c in git.calls))

    def test_fresh_tree_clones_opence_even_when_its_public_folder_is_exported(self):
        # Parity 2026-11-12: build-game.ps1 exported OPENCE_SOURCE = third_party/OpenCE before --ensure, and the clone was skipped
        self.have("SH4DER-PVR", "Invader definitions")
        with patch.dict(os.environ, {"OPENCE_SOURCE": str(self.tmp / "third_party" / "OpenCE")}):
            git = FakeGit(has_pin=False)
            self.assertEqual([], fd.ensure("both", run=git, say=lambda t: None))
        self.assertTrue(any("clone" in c and c[-1].endswith("OpenCE") for c in git.calls))
        self.assertTrue(any("fetch" in c for c in git.calls))

    def other_commit(self, wrong_tree, what):
        self.have("SH4DER-PVR", "Invader definitions", wrong_tree=wrong_tree)   # e.g. another SH4ZAM commit with the same version string
        git = FakeGit()
        left = fd.ensure("campaign", run=git, say=lambda t: None)
        self.assertEqual(["SH4DER-PVR"], [n for n, _, _ in left])
        self.assertIn(f"third_party/SH4DER-PVR is not SH4DER-PVR {fd.REPOS['SH4DER-PVR'][2][:7]} ({what}", left[0][1])
        self.assertIn("Recycle Bin", left[0][2])
        self.assertEqual([], [c for c in git.calls if "clone" in c or "fetch" in c])

    def test_a_library_of_another_commit_is_named_not_replaced(self):
        self.other_commit("", "the library: include, src, test")

    def test_a_sh4zam_of_another_commit_is_named_not_replaced(self):
        self.other_commit("third_party/sh4zam", "third_party/sh4zam: include, source")

    def test_sh4zam_missing_a_compiled_source_is_named(self):
        self.have("SH4DER-PVR", "Invader definitions")
        (self.tmp / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "source" / "shz_version.c").unlink()
        self.assertIn("lacks third_party/sh4zam/source/shz_version.c", fd.problems("campaign", run=FakeGit())[0][1])

    def test_a_missing_submodule_is_named(self):
        """A plain clone of SH4DER-PVR (no --recurse-submodules) leaves its submodule folders empty."""
        self.have("SH4DER-PVR", "Invader definitions")
        (self.tmp / "third_party" / "SH4DER-PVR" / "third_party" / "kosmaths" / "include" / "ksma.h").unlink()
        left = fd.problems("campaign", run=FakeGit())
        self.assertEqual(["SH4DER-PVR"], [n for n, _, _ in left])
        self.assertIn("has no third_party/kosmaths", left[0][1])

    def test_a_submodule_at_another_commit_is_named(self):
        """In a git checkout each submodule must be the commit the pinned SH4DER-PVR records (a submodule moved by hand fails here)."""
        self.have("SH4DER-PVR", "Invader definitions")
        (self.tmp / "third_party" / "SH4DER-PVR" / ".git").mkdir()
        self.assertEqual([], fd.problems("campaign", run=FakeGit()))
        left = fd.problems("campaign", run=FakeGit(held={"third_party/sh4zam": "1" * 40}))
        self.assertEqual(["SH4DER-PVR"], [n for n, _, _ in left])
        self.assertIn(f"third_party/sh4zam is at 1111111, SH4DER-PVR {fd.REPOS['SH4DER-PVR'][2][:7]} records 60eda9e", left[0][1])

    def test_a_library_recording_other_submodule_commits_is_named(self):
        """SH4DER-PVR's own checkout moved (a pull in the folder): it records another submodule commit than the game pins, even with the submodule
        folder still at the pin."""
        self.have("SH4DER-PVR", "Invader definitions")
        (self.tmp / "third_party" / "SH4DER-PVR" / ".git").mkdir()
        left = fd.problems("campaign", run=FakeGit(recorded={"third_party/kosmaths": "2" * 40}))
        self.assertEqual(["SH4DER-PVR"], [n for n, _, _ in left])
        self.assertIn(f"records 2222222 and the game pins {fd.SUBMODULES['third_party/kosmaths'][0][:7]}", left[0][1])

    def test_a_part_folder_that_keeps_failing_is_named(self):
        """A stopped fetch can leave SH4DER-PVR.part unusable (a lock file git left): when git fails again, the fix names that folder."""
        (self.tmp / "third_party" / "SH4DER-PVR.part" / ".git").mkdir(parents=True)
        left = fd.ensure("campaign", run=FakeGit(fetch_ok=False), say=lambda t: None)
        fix = next(f for n, _, f in left if n == "SH4DER-PVR")
        self.assertIn("check the network", fix)
        self.assertIn("move third_party/SH4DER-PVR.part away (Recycle Bin)", fix)

    def test_a_folder_without_its_proof_file_is_named_not_cloned_forever(self):
        """An existing folder is never touched, so "Build clones it" would repeat on every Build: an empty or half-made folder is named."""
        (self.tmp / "third_party" / "SH4DER-PVR").mkdir(parents=True)
        git = FakeGit()
        left = fd.ensure("campaign", run=git, say=lambda t: None)
        row = next(r for r in left if r[0] == "SH4DER-PVR")
        self.assertIn("is there but incomplete", row[1])
        self.assertEqual("move third_party/SH4DER-PVR away (Recycle Bin), then Build clones it", row[2])
        self.assertEqual([], [c for c in git.calls if "SH4DER-PVR" in " ".join(c)])

    def test_offline_clone_says_gits_own_line_and_skips_the_fetch(self):
        self.have("SH4DER-PVR", "Invader definitions")
        git = FakeGit(clone_ok=False)
        left = fd.ensure("both", run=git, say=lambda t: None)
        self.assertEqual(["OpenCE"], [n for n, _, _ in left])
        self.assertIn("Could not resolve host: github.com", left[0][1])
        self.assertIn("check the network", left[0][2])
        self.assertFalse(any("fetch" in c for c in git.calls))

    def test_existing_folder_is_never_touched(self):
        self.have("SH4DER-PVR", "Invader definitions")
        git = FakeGit()
        self.assertEqual([], fd.ensure("campaign", run=git, say=lambda t: None))
        self.assertEqual([], [c for c in git.calls if "clone" in c])

    def test_campaign_never_needs_opence(self):
        self.have("SH4DER-PVR", "Invader definitions")
        git = FakeGit()
        self.assertEqual([], fd.problems("campaign", run=git))
        self.assertEqual([], git.calls)

    def test_opence_missing_pin_is_fetched_without_checkout(self):
        self.have("SH4DER-PVR", "Invader definitions", "OpenCE")
        git = FakeGit(has_pin=False, shallow=True)
        self.assertEqual([], fd.ensure("both", run=git, say=lambda t: None))
        fetch = next(c for c in git.calls if "fetch" in c)
        self.assertEqual(["fetch", "--depth", "1", "origin", PIN], fetch[fetch.index("fetch"):])
        self.assertFalse(any(word in c for c in git.calls for word in ("checkout", "reset", "switch", "pull")))

    def test_full_checkout_fetches_without_depth_and_without_origin_uses_the_url(self):
        self.have("SH4DER-PVR", "Invader definitions", "OpenCE")
        git = FakeGit(shallow=False, origin=False)
        fd.ensure("multiplayer", run=git, say=lambda t: None)
        fetch = next(c for c in git.calls if "fetch" in c)
        self.assertEqual(["fetch", fd.REPOS["OpenCE"][1], PIN], fetch[fetch.index("fetch"):])

    def test_developer_opence_source_is_used_and_not_cloned(self):
        self.have("SH4DER-PVR", "Invader definitions")
        own = self.tmp / "own-opence"
        own.mkdir()
        with patch.dict(os.environ, {"OPENCE_SOURCE": str(own)}):
            git = FakeGit(has_pin=False)
            fd.ensure("both", run=git, say=lambda t: None)
        self.assertFalse(any("clone" in c for c in git.calls))
        self.assertIn(str(own), next(c for c in git.calls if "fetch" in c))

    def test_unfetchable_pin_is_one_actionable_line_with_gits_reason(self):
        self.have("SH4DER-PVR", "Invader definitions", "OpenCE")
        left = fd.ensure("both", run=FakeGit(fetch_ok=False), say=lambda t: None)
        self.assertEqual(["OpenCE"], [n for n, _, _ in left])
        self.assertIn("(git: fatal: could not read from remote repository)", left[0][1])
        self.assertIn(f"git -C third_party/OpenCE fetch origin {PIN}", left[0][2])
        self.assertNotIn("Build fetches it", left[0][2])   # Build's own fetch just failed: not circular

    def test_missing_developer_checkout_is_named(self):
        self.have("SH4DER-PVR", "Invader definitions")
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
