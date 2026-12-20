"""The launcher on a PC that has none of the tools.

A fresh copy of the launcher's files, a bare venv, and an environment cut down to Windows itself: no git, gh, ffmpeg, winget,
MSYS2, KallistiOS or build Python on PATH. The real launcher runs in it. The tests prove that it starts, says exactly what is
missing, knows an installer for every missing tool, stops with a plain reason when a tool cannot be installed, and ends its process
when its window closes.

Always run: everything that needs no network and installs nothing.
Opt-in (DCE_CLEAN_MACHINE_NET=1, needs network and some minutes): the build Python is really made in the sandbox, and one source repo
is really cloned through the launcher, with its progress lines streamed.
What no test here covers: installing MSYS2, the KallistiOS toolchain, SH4ZAM and mkdcdisc, and building a disc. Those change the PC,
take hours and need the Halo discs.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import textwrap
import unittest
from unittest import mock
import venv
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SANDBOX_FILES = ("launcher", "tools", "config", "requirements.txt", "src/version.h", "dc-halo.bat")
NET = os.environ.get("DCE_CLEAN_MACHINE_NET") == "1"
ON_WINDOWS = os.name == "nt"


def tracked(paths):
    out = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-z", "--", *paths], capture_output=True, check=True).stdout
    return [name for name in out.decode("utf-8").split("\0") if name]


def make_sandbox(base):
    """A fresh copy of the launcher's files (as they are now, uncommitted edits included) and a bare venv beside them."""
    repo = base / "dc-halo"
    for name in tracked(SANDBOX_FILES):
        source = ROOT / name
        if source.is_file():
            (repo / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, repo / name)
    venv.create(base / "venv", with_pip=False)
    return repo, base / "venv"


def clean_env(base, venv_dir, extra_path=()):
    """Windows only: the system folders, the venv, and whatever extra_path names. No tool the launcher can fetch is on it."""
    system = Path(os.environ["SystemRoot"])
    home = base / "home"
    for folder in ("tmp", "AppData", "Local"):
        (home / folder).mkdir(parents=True, exist_ok=True)
    path = [venv_dir / "Scripts", system / "System32", system / "System32" / "WindowsPowerShell" / "v1.0", *map(Path, extra_path)]
    return {"SystemRoot": str(system), "windir": str(system), "ComSpec": str(system / "System32" / "cmd.exe"),
            "SystemDrive": os.environ.get("SystemDrive", "C:"), "PATH": os.pathsep.join(str(p) for p in path),
            "PATHEXT": ".COM;.EXE;.BAT;.CMD", "TEMP": str(home / "tmp"), "TMP": str(home / "tmp"), "USERPROFILE": str(home),
            "APPDATA": str(home / "AppData"), "LOCALAPPDATA": str(home / "Local"), "MSYS2_ROOT": str(base / "no-msys64"),
            "PYTHONUTF8": "1"}


def load_launcher(repo):
    """Python source that imports the sandbox's launcher module as `L`."""
    return textwrap.dedent(f"""
        import importlib.util, json, shutil, sys
        from pathlib import Path
        sys.path.insert(0, {str(repo / "launcher")!r})
        spec = importlib.util.spec_from_file_location("launcher_sandbox", {str(repo / "launcher" / "launcher.py")!r})
        L = importlib.util.module_from_spec(spec)
        sys.modules["launcher_sandbox"] = L
        spec.loader.exec_module(L)
    """)


@unittest.skipUnless(ON_WINDOWS, "the clean environment is a Windows PATH: system folders only")
class CleanMachine(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        (ROOT / "build").mkdir(exist_ok=True)
        cls.base = Path(tempfile.mkdtemp(prefix="clean_machine_", dir=ROOT / "build"))
        cls.repo, cls.venv = make_sandbox(cls.base)
        cls.env = clean_env(cls.base, cls.venv)
        cls.python = str(cls.venv / "Scripts" / "python.exe")

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.base, ignore_errors=True)

    def run_python(self, args, timeout=120, env=None):
        return subprocess.run([self.python, *args], cwd=self.repo, env=env or self.env, capture_output=True, text=True,
                              timeout=timeout)

    def driver(self, body, timeout=120, env=None):
        """Run `body` after the launcher is loaded; its last line printed as JSON is the result."""
        done = self.run_python(["-c", load_launcher(self.repo) + textwrap.dedent(body)], timeout, env)
        self.assertNotIn("Traceback", done.stderr, done.stderr)
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        return json.loads(done.stdout.strip().splitlines()[-1])

    def test_the_sandbox_really_has_no_tools(self):
        found = self.driver("print(json.dumps({t: shutil.which(t) for t in ('git', 'gh', 'ffmpeg', 'winget', 'make', 'sh-elf-gcc')}))")
        self.assertEqual({tool: path for tool, path in found.items() if path}, {})

    def test_status_names_the_first_step_and_does_not_crash(self):
        done = self.run_python(["launcher/launcher.py", "status"])
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertNotIn("Traceback", done.stdout + done.stderr)
        self.assertIn("Halo CE disc", done.stdout)
        self.assertIn("not chosen yet", done.stdout)

    def test_doctor_gives_a_fix_for_every_failure(self):
        done = self.run_python(["launcher/launcher.py", "doctor"])
        self.assertNotIn("Traceback", done.stdout + done.stderr)
        self.assertEqual(done.returncode, 1, done.stdout)   # problems found: a nonzero exit, never a crash
        lines = done.stdout.splitlines()
        fails = [i for i, line in enumerate(lines) if line.startswith("[FAIL]")]
        self.assertTrue(fails)
        for i in fails:
            self.assertTrue(lines[i + 1].strip().startswith("->"), f"no fix under: {lines[i]}")

    def test_the_plan_lists_every_tool_and_each_has_an_installer(self):
        plan = self.driver("print(json.dumps({'plan': [n for n, _ in L.setup_plan(L.load())], 'installers': sorted(L.INSTALLERS)}))")
        names = plan["plan"]
        self.assertEqual(set(names), {"git", "msys2", "build-python", "ffmpeg", "flycast", "kos", "sh4zam", "mkdcdisc", "exe", "gh"})
        self.assertEqual(names[0], "git")   # the source repos need it before anything else
        self.assertLess(names.index("msys2"), names.index("kos"))
        self.assertLess(names.index("msys2"), names.index("mkdcdisc"))
        self.assertEqual(names[-1], "gh")
        self.assertFalse(set(names) - set(plan["installers"]))

    def test_the_build_says_what_to_do_first(self):
        discs = self.repo / "discs"
        discs.mkdir(exist_ok=True)
        (discs / "halo1.iso").write_bytes(b"x")
        (discs / "halo2.iso").write_bytes(b"x")
        texts = self.driver(f"""
            discs = Path({str(discs)!r})
            both = {{"HALO_XISO": str(discs / "halo1.iso"), "HALO2_XISO": str(discs / "halo2.iso")}}
            print(json.dumps({{"no discs": L.build_problem({{}}), "discs, no tools": L.build_problem(both)}}))
        """)
        self.assertIn("HALO2_XISO is required", texts["no discs"])
        self.assertIn("KallistiOS", texts["discs, no tools"])
        self.assertIn("install kos", texts["discs, no tools"])

    def test_the_window_builds_with_nothing_installed(self):
        result = self.driver(f"""
            import importlib.util as iu
            here = Path({str(self.repo / "launcher")!r})
            def sibling(name):
                s = iu.spec_from_file_location("launcher_" + name, here / (name + ".py"))
                m = iu.module_from_spec(s); sys.modules[s.name] = m; s.loader.exec_module(m); return m
            controller, view = sibling("controller"), sibling("gui_tk")
            class Logic:
                def __getattr__(self, name):
                    try: return L.__dict__[name]
                    except KeyError: raise AttributeError(name) from None
            holder = {{}}
            def make(ui):
                holder["c"] = controller.Controller(Logic(), ui); return holder["c"]
            tv = view.TkView(make, version_text="test", hidden=True)
            model = holder["c"].setup_model()
            tools = [a["label"] for r in model["rows"] if r["id"] == "tools" for a in r["actions"]]
            print(json.dumps({{"rows": [r["id"] for r in model["rows"]], "tools": tools, "queue": model["queue"]["label"]}}))
        """)
        self.assertIn("disc_mmp", result["rows"])
        self.assertEqual(result["tools"], ["Fetch Tools"])
        self.assertEqual(result["queue"], "Set up everything")

    def test_the_log_copies_to_the_clipboard_and_stays_short(self):
        result = self.driver(f"""
            import importlib.util as iu
            here = Path({str(self.repo / "launcher")!r})
            def sibling(name):
                s = iu.spec_from_file_location("launcher_" + name, here / (name + ".py"))
                m = iu.module_from_spec(s); sys.modules[s.name] = m; s.loader.exec_module(m); return m
            controller, view = sibling("controller"), sibling("gui_tk")
            class Logic:
                def __getattr__(self, name):
                    try: return L.__dict__[name]
                    except KeyError: raise AttributeError(name) from None
            tv = view.TkView(lambda ui: controller.Controller(Logic(), ui), version_text="test", hidden=True)
            tv.say("first line\\nsecond line\\n")
            tv.copy_log()
            copied = tv.root.clipboard_get()
            for n in range(view.LOG_LINES_MAX + 500):
                tv.say(f"line {{n}}\\n")
            lines = int(tv.log.index("end-1c").split(".")[0])
            print(json.dumps({{"copied": copied, "lines": lines, "max": view.LOG_LINES_MAX, "newest": "line %d" % (view.LOG_LINES_MAX + 499) in tv.log.get("1.0", "end")}}))
        """)
        self.assertIn("first line\nsecond line", result["copied"])   # everything in the log, its opening hint line included
        self.assertLessEqual(result["lines"], result["max"] + 1)
        self.assertTrue(result["newest"])

    def test_the_log_keeps_errors_and_results_and_drops_the_rest_of_a_childs_output(self):
        logs = self.base / "worker-logs"
        result = self.driver(f"""
            import importlib.util as iu, time
            here = Path({str(self.repo / "launcher")!r})
            def sibling(name):
                s = iu.spec_from_file_location("launcher_" + name, here / (name + ".py"))
                m = iu.module_from_spec(s); sys.modules[s.name] = m; s.loader.exec_module(m); return m
            controller, view = sibling("controller"), sibling("gui_tk")
            class Logic:
                def serial_log_dir(self, cfg): return Path({str(logs)!r})
                def __getattr__(self, name):
                    try: return L.__dict__[name]
                    except KeyError: raise AttributeError(name) from None
            holder = {{}}
            def make(ui):
                holder["c"] = controller.Controller(Logic(), ui); return holder["c"]
            tv = view.TkView(make, version_text="test", hidden=True)
            tv.yes_no = lambda *args, **kw: False   # a real dialog would wait for a click that never comes
            tv.info = lambda *args, **kw: None
            c = holder["c"]
            def child(script):
                return lambda emit, ask: L.run_command("Child", [sys.executable, "-c", script], emit)
            def run(script):
                tv.clear_log()
                c._run_worker("Test", child(script))
                deadline = time.time() + 60
                while c.worker_busy and time.time() < deadline:
                    tv.root.update(); time.sleep(0.02)
                return tv.log.get("1.0", "end")
            quiet = "for n in range(60): print('compiling file%d.o' % n)"
            failing = quiet + "; print('tar: Unexpected EOF in archive'); print('compiling last.o'); raise SystemExit(2)"
            good_log = run(quiet)
            good_raw = (Path({str(logs)!r}) / controller.RAW_LOG_NAME).read_text(encoding="utf-8")
            bad_log = run(failing)
            print(json.dumps({{"good": good_log, "good_raw": good_raw, "bad": bad_log, "busy": c.worker_busy}}))
        """, timeout=180)
        self.assertIn("== Child: done ==", result["good"])
        self.assertIn("== Test: done ==", result["good"])
        self.assertNotIn("compiling", result["good"])           # sixty lines of progress are not in the log
        self.assertIn("compiling file59.o", result["good_raw"])   # but the file of the whole run has them
        self.assertIn("compiling file0.o", result["good_raw"])
        self.assertNotIn("\x1f", result["good_raw"])
        self.assertIn("tar: Unexpected EOF in archive", result["bad"])
        self.assertIn("== Child: failed, exit code 2 ==", result["bad"])
        self.assertIn("the last output before it failed", result["bad"])
        self.assertIn("compiling last.o", result["bad"])
        self.assertIn("launcher-work-last.log", result["bad"])
        self.assertFalse(result["busy"])

    def test_fetch_tools_fetch_repos_and_install_flycast_open_no_dialog(self):
        result = self.driver(f"""
            import importlib.util as iu, time
            here = Path({str(self.repo / "launcher")!r})
            def sibling(name):
                s = iu.spec_from_file_location("launcher_" + name, here / (name + ".py"))
                m = iu.module_from_spec(s); sys.modules[s.name] = m; s.loader.exec_module(m); return m
            controller, view = sibling("controller"), sibling("gui_tk")
            calls = []
            class Logic:
                def serial_log_dir(self, cfg): return Path({str(self.base / "dialog-logs")!r})
                def install_missing(self, cfg, emit, skip=()): calls.append("tools"); emit("\\n== Tool ==\\n"); return 0
                def bba_tool(self, cfg): return "dc-tool-ip"
                def cmd_repos(self, _, ask, emit, offer_tools=True): calls.append(("repos", ask, offer_tools)); return 0
                def run_installer(self, name, cfg, ask, emit): calls.append(("installer", name, ask("Install Flycast: 1) zip [1]: "))); return 0
                def __getattr__(self, name):
                    try: return L.__dict__[name]
                    except KeyError: raise AttributeError(name) from None
            holder = {{}}
            def make(ui):
                holder["c"] = controller.Controller(Logic(), ui); return holder["c"]
            tv = view.TkView(make, version_text="test", hidden=True)
            dialogs = []
            tv.yes_no = lambda *args, **kw: dialogs.append(args) or False
            tv.info = lambda *args, **kw: dialogs.append(args)
            c = holder["c"]
            def finish():
                deadline = time.time() + 60
                while c.worker_busy and time.time() < deadline:
                    tv.root.update(); time.sleep(0.02)
            for action in (c.get_tools, c.fetch_repos, c.get_flycast):
                action(); finish()
            print(json.dumps({{"dialogs": dialogs, "calls": [list(x) if isinstance(x, tuple) else x for x in calls]}}))
        """, timeout=180)
        self.assertEqual(result["dialogs"], [])
        self.assertEqual(result["calls"][0], "tools")
        self.assertEqual(result["calls"][1][0], "repos")
        self.assertIsNone(result["calls"][1][1])
        self.assertFalse(result["calls"][1][2])   # no tool offers after the clone
        self.assertEqual(result["calls"][2], ["installer", "flycast", "1"])   # the installer's own question is answered for it

    def test_set_up_everything_stops_with_a_plain_reason_when_git_cannot_be_installed(self):
        result = self.driver("""
            lines = []
            code = L.setup_everything({}, lines.append)
            print(json.dumps({"code": code, "text": "".join(lines), "third_party": Path(L.ROOT, "third_party").exists()}))
        """)
        self.assertEqual(result["code"], 1)
        self.assertIn("winget is not on this PC", result["text"])
        self.assertIn("Set up stopped: Git is not installed", result["text"])
        self.assertFalse(result["third_party"])   # nothing was fetched or created

    def test_the_process_ends_with_its_window_even_with_a_thread_left_behind(self):
        started = self.run_python(["-c", load_launcher(self.repo) + textwrap.dedent("""
            import threading, time
            threading.Thread(target=lambda: time.sleep(120)).start()   # not a daemon: it would keep a normal exit waiting
            L._end_process(3)
        """)], timeout=30)
        self.assertEqual(started.returncode, 3, started.stdout + started.stderr)


def load_module(name, path):
    import importlib.util
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class ToolchainDownloads(unittest.TestCase):
    """What a real toolchain run did: a stopped download left a short archive that the build took for finished, and curl's meter
    rows filled the log."""

    def test_a_stopped_download_is_set_aside_so_it_downloads_again(self):
        import lzma
        import tarfile
        launcher = load_module("launcher_archives", ROOT / "launcher" / "launcher.py")
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
            folder = Path(folder)
            payload = os.urandom(300000)
            (folder / "whole.tar.xz").write_bytes(lzma.compress(payload))
            (folder / "stopped.tar.xz").write_bytes(lzma.compress(payload)[:100000])   # what a killed curl leaves
            with tarfile.open(folder / "also-whole.tar.gz", "w:gz") as archive:
                archive.add(folder / "whole.tar.xz", arcname="x")
            lines = []
            launcher.set_aside_incomplete_downloads(folder, lines.append)
            self.assertTrue((folder / "stopped.tar.xz.partial").is_file())
            self.assertFalse((folder / "stopped.tar.xz").exists())
            self.assertTrue((folder / "whole.tar.xz").is_file())
            self.assertTrue((folder / "also-whole.tar.gz").is_file())
            self.assertIn("incomplete", "".join(lines))
            lines.clear()
            launcher.set_aside_incomplete_downloads(folder, lines.append)   # a second run has nothing left to move
            self.assertEqual(lines, [])

    def test_curl_meter_rows_from_a_real_run_are_not_log_lines(self):
        controller = load_module("launcher_controller_rows", ROOT / "launcher" / "controller.py")
        rows = ["  0      0   0      0   0      0      0      0                              0\n",
                "100    166 100    166   0      0    730      0                              0\n",
                "  0      0   0      0   0      0      0      0           00:07              0\n",
                "  0 26.66M   0  32768   0      0   2299      0 3:22:42   00:14 3:22:28      0\n",
                "100 26.63M 100 26.63M   0      0 427.3k      0   01:03   01:03          1.02M\n",
                " 18 96.37M   18 18.10M    0     0  84855      0  19:50  03:43  16:07     0\n",
                "  % Total    % Received % Xferd  Average Speed   Time    Time     Time  Current\n",
                "                                 Dload  Upload   Total   Spent    Left  Speed\n",
                "warning: base-devel-2026.11-1 is up to date -- skipping\n"]
        for row in rows:
            self.assertIsNotNone(controller.progress_report(row), row)
        stalled = controller.progress_report(rows[5])
        self.assertIn("18% of 96.37M", stalled)
        self.assertIn("nothing arriving right now", stalled)
        self.assertNotIn("nothing arriving", controller.progress_report(rows[4]))

    def test_the_lines_that_explain_a_failure_stay_in_the_log(self):
        controller = load_module("launcher_controller_keep", ROOT / "launcher" / "controller.py")
        for line in ("curl: (28) Operation too slow. Less than 20480 bytes/sec transferred the last 30 seconds\n",
                     "tar: Unexpected EOF in archive\n", "xz: (stdin): Unexpected end of input\n",
                     "make: *** [scripts/download.mk:105: gcc-15.2.0/gcc_download.stamp] Error 2\n",
                     "+++ Downloading binutils-2.45.1.tar.xz...\n", "Warning: Problem : timeout. Retrying in 3 seconds. 6 retries left.\n"):
            self.assertIsNone(controller.progress_report(line), line)


class UnattendedInstalls(unittest.TestCase):
    """Fetch Tools and Fetch source repos install what is missing and ask nothing; what is already there is skipped."""

    def setUp(self):
        self.launcher = load_module("launcher_unattended", ROOT / "launcher" / "launcher.py")
        self.ran = []
        self.answers = []
        self.emitted = []

    def fake(self, name, fail=False):
        def run(cfg, ask, emit):
            self.ran.append(name)
            self.answers.append(ask("Install Flycast: 1) zip 2) source [1]: " if name == "flycast" else f"Set up {name}? [y/N] "))
            if fail:
                raise ValueError(f"{name} stopped")
        return run

    def install(self, plan, fail=(), skip=()):
        self.launcher.setup_plan = lambda cfg: plan
        self.launcher.INSTALLERS = {name: self.fake(name, name in fail) for name, _ in plan}
        return self.launcher.install_missing({}, self.emitted.append, skip=skip)

    def test_every_missing_tool_installs_and_each_question_is_answered_yes(self):
        code = self.install([("msys2", "MSYS2"), ("flycast", "no emulator found"), ("gh", "GitHub CLI")])
        self.assertEqual(code, 0)
        self.assertEqual(self.ran, ["msys2", "flycast", "gh"])
        self.assertEqual(self.answers, ["y", "1", "y"])   # Flycast takes the release zip, not the source build
        self.assertIn("Every tool the launcher can fetch is set up.", "".join(self.emitted))

    def test_what_is_already_there_is_skipped(self):
        self.assertEqual(self.install([]), 0)
        self.assertEqual(self.ran, [])
        self.assertIn("already set up", "".join(self.emitted))
        self.assertEqual(self.install([("git", "Git"), ("gh", "GitHub CLI")], skip=("git",)), 0)
        self.assertEqual(self.ran, ["gh"])

    def test_the_queue_stops_at_the_first_failure(self):
        code = self.install([("msys2", "MSYS2"), ("kos", "KallistiOS"), ("gh", "GitHub CLI")], fail=("kos",))
        self.assertEqual(code, 1)
        self.assertEqual(self.ran, ["msys2", "kos"])
        self.assertIn("Stopped at: KallistiOS", "".join(self.emitted))

    def test_fetching_the_repos_for_the_window_asks_nothing_after_them(self):
        self.launcher.run_command = lambda label, argv, emit=None: 0
        self.launcher.offer_missing = lambda *args, **kw: self.fail("a question came after the repos")
        self.assertEqual(self.launcher.cmd_repos(None, lambda prompt: "n", self.emitted.append, offer_tools=False), 0)


class BroadbandAdapterSetup(unittest.TestCase):
    """Fetch Tools builds dc-tool-ip and the dcload-ip loader disc; a real run stopped because the output folder did not exist."""

    def test_the_folder_of_the_loader_disc_is_made_before_mkdcdisc_writes_into_it(self):
        bba = load_module("bba_boot_setup", ROOT / "tools" / "bba_boot.py")
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
            out_dir = Path(folder) / "not" / "made" / "yet"
            seen = []
            bba.bash = lambda cmd, log, env: None
            bba.run = lambda argv, log, *args, **kw: seen.append((log, out_dir.is_dir()))
            bba.setup({"DC_OUT": str(out_dir)})
            self.assertIn(("loader_disc", True), seen)

    def test_the_window_gets_the_lines_of_the_setup_so_a_failed_step_is_named(self):
        launcher = load_module("launcher_bba", ROOT / "launcher" / "launcher.py")
        calls = []
        launcher.build_python = lambda: "python"
        launcher.run_command = lambda label, argv, emit=None: calls.append((label, argv[-1], emit)) or 3
        sink = []
        self.assertEqual(launcher.bba_setup(sink.append), 3)
        self.assertEqual(calls, [("dc-tool-ip and the loader disc", "--setup", sink.append)])


class BuildRecovery(unittest.TestCase):
    """After a failed build step the launcher offers what the build lacks; the packages a ready build Python has are not lacking."""

    def setUp(self):
        self.launcher = load_module("launcher_recovery", ROOT / "launcher" / "launcher.py")
        self.launcher.shutil = type("Which", (), {"which": staticmethod(lambda name: "found")})   # ffmpeg is there
        self.launcher.mkdcdisc_found = lambda: True
        self.launcher.mingw_gcc_found = lambda cfg=None: True

    def test_a_ready_build_python_means_no_package_is_missing(self):
        self.launcher.build_env_ready = lambda: True
        with mock.patch("importlib.util.find_spec", lambda module: None):   # the launcher's own Python has none of them
            self.assertEqual(self.launcher.missing_build_deps({}), [])

    def test_without_a_build_python_the_launchers_own_packages_are_asked(self):
        self.launcher.build_env_ready = lambda: False
        with mock.patch("importlib.util.find_spec", lambda module: None):
            names = [name for name, _ in self.launcher.missing_build_deps({})]
        self.assertEqual(names, ["pip:numpy", "pip:Pillow", "pip:pymeshlab"])


class ErrorLines(unittest.TestCase):
    """Which lines of a child's output the log keeps."""

    KEPT = ("tar: Unexpected EOF in archive", "xz: (stdin): Unexpected end of input",
            "make: *** [scripts/download.mk:105: gcc-15.2.0/gcc_download.stamp] Error 2",
            "curl: (28) Operation too slow. Less than 20480 bytes/sec transferred the last 30 seconds",
            "Warning: Problem : timeout. Retrying in 3 seconds. 6 retries left.", "fatal: unable to access 'https://x/y.git/'",
            "error: failed to commit transaction (conflicting files)", "src/a.c:12:5: error: expected ';' before 'int'",
            "configure: error: C compiler cannot create executables", "Traceback (most recent call last):",
            "bash: gh: command not found", "rm: cannot remove 'x': Permission denied", "ERROR: Could not find a version",
            "3 errors.", "tar: gcc-15.2.0/x.c: Cannot open: No such file or directory")
    QUIET = ("checking for strerror... yes", "checking whether the C compiler works... no",
             "gcc -O2 -Wno-error -c -o error.o error.c", "CC libiberty/strerror.o", "+++ Downloading binutils-2.45.1.tar.xz...",
             "make[2]: Entering directory '/c/x/build-binutils'", "libtool: compile: gcc -Werror -c x.c", "Configuring gcc-15.2.0",
             "compiling file12.o", "  CXX      libstdc++-v3/src/c++11/errors.lo", "")

    def test_an_error_line_is_kept_and_a_progress_line_is_not(self):
        controller = load_module("launcher_controller_errors", ROOT / "launcher" / "controller.py")
        for line in self.KEPT:
            self.assertTrue(controller.is_error_line(line), line)
        for line in self.QUIET:
            self.assertFalse(controller.is_error_line(line), line)

    def test_the_child_mark_is_the_same_in_both_files(self):
        controller = load_module("launcher_controller_mark", ROOT / "launcher" / "controller.py")
        launcher = load_module("launcher_mark", ROOT / "launcher" / "launcher.py")
        self.assertEqual(controller.CHILD_LINE, launcher.CHILD_LINE)
        lines = []

        def emit(text):
            lines.append(text)
        emit.marks_children = True
        launcher.run_command("Hello", [sys.executable, "-c", "print('one')"], emit)
        self.assertEqual(lines[0], "\n== Hello ==\n")
        self.assertEqual(lines[1], launcher.CHILD_LINE + "one\n")
        self.assertEqual(lines[2], "== Hello: done ==\n")
        plain = []
        launcher.run_command("Hello", [sys.executable, "-c", "print('one')"], plain.append)
        self.assertEqual(plain[1], "one\n")   # an emit without the mark gets the line as it is


def find_curl():
    msys = Path("C:/msys64/usr/bin/curl.exe")
    return str(msys) if msys.is_file() else shutil.which("curl")


@unittest.skipUnless(find_curl(), "no curl on this PC")
class StalledDownload(unittest.TestCase):
    """The toolchain build downloads GCC with plain curl, which waits for ever on a connection that stops moving."""

    @classmethod
    def setUpClass(cls):
        import http.server
        import threading

        class Stalls(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                self.send_response(200)
                self.send_header("Content-Length", "1000000")
                self.end_headers()
                self.wfile.write(b"x" * 10000)   # a little, then silence
                self.wfile.flush()
                threading.Event().wait(60)

            def log_message(self, *args):
                pass

        cls.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Stalls)
        cls.server.daemon_threads = True
        threading.Thread(target=cls.server.serve_forever, daemon=True).start()

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()

    def test_the_launchers_curl_settings_name_the_stall_options(self):
        import importlib.util
        spec = importlib.util.spec_from_file_location("launcher_curl_rc", ROOT / "launcher" / "launcher.py")
        launcher = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(launcher)
        for option in ("speed-limit", "speed-time", "connect-timeout", "retry", "retry-all-errors"):
            self.assertIn(option, launcher.CURL_RC)

    def test_a_download_that_stops_is_given_up_not_waited_for(self):
        import importlib.util
        import time
        spec = importlib.util.spec_from_file_location("launcher_curl_rc2", ROOT / "launcher" / "launcher.py")
        launcher = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(launcher)
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as home:
            quick = launcher.CURL_RC.replace("speed-time = 30", "speed-time = 4").replace("retry = 6", "retry = 0")
            (Path(home) / ".curlrc").write_text(quick, encoding="utf-8")
            env = {**os.environ, "CURL_HOME": Path(home).as_posix()}
            url = f"http://127.0.0.1:{self.server.server_address[1]}/gcc.tar.xz"
            started = time.time()
            done = subprocess.run([find_curl(), "--fail", "--location", "-C", "-", "-o", str(Path(home) / "gcc.part"), url],
                                  env=env, capture_output=True, text=True, timeout=40)
            self.assertEqual(done.returncode, 28, done.stderr)   # curl's "operation too slow"
            self.assertLess(time.time() - started, 20)


@unittest.skipUnless(ON_WINDOWS and NET, "network test: set DCE_CLEAN_MACHINE_NET=1")
class CleanMachineNetwork(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        (ROOT / "build").mkdir(exist_ok=True)
        cls.base = Path(tempfile.mkdtemp(prefix="clean_machine_net_", dir=ROOT / "build"))
        cls.repo, cls.venv = make_sandbox(cls.base)
        cls.python = str(cls.venv / "Scripts" / "python.exe")

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.base, ignore_errors=True)

    def test_the_build_python_is_made_from_nothing(self):
        env = clean_env(self.base, self.venv)
        made = subprocess.run([self.python, "tools/setup_build_venv.py"], cwd=self.repo, env=env, capture_output=True, text=True,
                              timeout=1800)
        self.assertEqual(made.returncode, 0, made.stdout + made.stderr)
        ready = subprocess.run([self.python, "-c", load_launcher(self.repo) + "print(L.build_env_ready())"], cwd=self.repo,
                               env=env, capture_output=True, text=True, timeout=300)
        self.assertEqual(ready.stdout.strip(), "True", ready.stdout + ready.stderr)

    def test_one_repo_is_cloned_through_the_launcher_and_its_progress_streams(self):
        git = shutil.which("git")
        if not git:
            self.skipTest("this PC has no git to give the sandbox")
        env = clean_env(self.base, self.venv, extra_path=[Path(git).parent])
        driver = load_launcher(self.repo) + textwrap.dedent("""
            lines = []
            code = L.clone_repo("mkdcdisc", lines.append)
            print(json.dumps({"code": code, "text": "".join(lines), "meson": Path(L.ROOT, "third_party", "mkdcdisc", "meson.build").is_file()}))
        """)
        done = subprocess.run([self.python, "-c", driver], cwd=self.repo, env=env, capture_output=True, text=True, timeout=900)
        self.assertNotIn("Traceback", done.stderr, done.stderr)
        result = json.loads(done.stdout.strip().splitlines()[-1])
        self.assertEqual(result["code"], 0, result["text"])
        self.assertTrue(result["meson"])
        self.assertIn("[clone] mkdcdisc", result["text"])
        self.assertRegex(result["text"], r"(Receiving|Resolving|Counting) objects")   # git's own progress, through the pipe


if __name__ == "__main__":
    unittest.main()
