"""tools/build_launcher_exe.py + launcher/exe/stub.c: the small .exe launchers build, and the stub picks Python as the .bat files did
(py -3 first, then python, each RUN: one that fails, like the Microsoft Store stub, is passed over). Fake interpreters (tiny exes built here)
stand in for Python; DCE_STUB_DRYRUN=1 makes the stub print its choice and start nothing. Skips without Windows, gcc or windres.
#317: the same cases run on launcher/exe/Stub.cs built by Windows' C# compiler (ExeCsc, skips without csc), and Twins checks that both stubs print the
same lines for the same PATH."""
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("build_launcher_exe", ROOT / "tools" / "build_launcher_exe.py")
ble = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ble)
NO_WINDOW = 0x08000000 if os.name == "nt" else 0

FAKE_CS = r"""
using System;
using System.Diagnostics;
using System.Text;
static class Fake {
    static int Main() {   // the C# stand-in interpreter: prints its own path (UTF-8) and exits CODE, or never answers (HANG)
        if (HANG) System.Threading.Thread.Sleep(System.Threading.Timeout.Infinite);
        if (CODE == 0) { byte[] b = Encoding.UTF8.GetBytes(Process.GetCurrentProcess().MainModule.FileName); Console.OpenStandardOutput().Write(b, 0, b.Length); }
        return CODE;
    }
}
"""
FAKES = (("py_bad", "py.exe", 9009, False), ("py_ok", "py.exe", 0, False), ("python_ok", "python.exe", 0, False), ("python_bad", "python.exe", 1, False),
         ("py_hang", "py.exe", 0, True))

FAKE = r"""
#include <windows.h>
#include <stdio.h>
int wmain(void) {   /* a stand-in interpreter: prints its own path (UTF-8), as the probe asks sys.executable, and exits CODE */
    wchar_t me[MAX_PATH]; char out[4 * MAX_PATH];
#ifdef HANG
    Sleep(INFINITE);   /* a probe that never answers and never closes its pipe */
#endif
    GetModuleFileNameW(NULL, me, MAX_PATH);
    int n = WideCharToMultiByte(CP_UTF8, 0, me, -1, out, sizeof out, NULL, NULL);
    if (CODE == 0) fwrite(out, 1, n - 1, stdout);
    return CODE;
}
"""


def pe_subsystem(path):
    data = Path(path).read_bytes()
    pe = int.from_bytes(data[0x3C:0x40], "little")
    return int.from_bytes(data[pe + 24 + 68:pe + 24 + 70], "little")   # optional header Subsystem: 2 window, 3 console


class StubCases:
    """The stub cases; a subclass gives make() (the four exe files) and fake() (one stand-in interpreter)."""
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix="launcher exe ")
        base = Path(cls.tmp.name)
        cls.made = cls.make(base / "out")
        # a fake repo beside the exe files: the stub only checks that the scripts are there
        cls.repo = base / "repo"
        (cls.repo / "launcher").mkdir(parents=True)
        (cls.repo / "launcher" / "launcher.py").write_text("", encoding="utf-8")
        (cls.repo / "tools").mkdir()
        (cls.repo / "tools" / "setup-repos.ps1").write_text("", encoding="utf-8")
        for name in ("dc-halo-cli.exe", "setup-repos.exe", "dc-halo.exe"):
            shutil.copy2(cls.made[name], cls.repo / name)
        cls.dirs = {}
        for key, exe, code, hang in FAKES:
            d = base / key
            d.mkdir()
            cls.fake(base, d / exe, code, hang)
            cls.dirs[key] = d

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_stub(self, *path_keys, exe="dc-halo-cli.exe", args=(), repo=None, extra=None):
        env = {k: v for k, v in os.environ.items() if k.upper() != "PATH"}
        env.update(extra or {})
        env["PATH"] = ";".join(str(self.dirs[k]) for k in path_keys)
        env["DCE_STUB_DRYRUN"] = "1"
        r = subprocess.run([str((repo or self.repo) / exe), *args], env=env, capture_output=True, text=True, creationflags=NO_WINDOW, stdin=subprocess.DEVNULL, timeout=60)
        return r.returncode, r.stdout, r.stderr

    def test_four_exe_files_small_with_the_right_subsystem(self):
        self.assertEqual(sorted(self.made), ["dc-halo-cli.exe", "dc-halo.exe", "dce-map-editor.exe", "setup-repos.exe"])
        for name, path in self.made.items():
            self.assertLess(path.stat().st_size, 48 * 1024, name)
            self.assertEqual(pe_subsystem(path), 3 if name in ("dc-halo-cli.exe", "setup-repos.exe") else 2, name)
            self.assertIn("Halo: Dreamcast Evolved".encode("utf-16-le"), path.read_bytes(), name)   # the version resource

    def test_a_failing_py_is_passed_over_for_python(self):
        code, out, err = self.run_stub("py_bad", "python_ok", args=("status",))
        self.assertEqual(code, 0, err)
        self.assertIn(f"python: {self.dirs['python_ok'] / 'python.exe'}", out)
        self.assertIn(f'run: "{self.dirs["python_ok"] / "python.exe"}" "{self.repo / "launcher" / "launcher.py"}" status', out)

    def test_py_comes_first_whatever_the_path_order(self):
        for order in (("py_ok", "python_ok"), ("python_ok", "py_ok")):
            code, out, err = self.run_stub(*order)
            self.assertEqual(code, 0, err)
            self.assertIn(f"python: {self.dirs['py_ok'] / 'py.exe'}", out, order)

    def test_a_hanging_probe_is_cut_off_with_its_tree_and_the_next_one_answers(self):
        # Parity 2026-11-06: the pipe was read to its end before the time limit, so a probe that never closes it hung the stub
        import time
        t0 = time.monotonic()
        code, out, err = self.run_stub("py_hang", "python_ok", extra={"DCE_STUB_PROBE_MS": "1500"})
        self.assertEqual(code, 0, err)
        self.assertIn(f"python: {self.dirs['python_ok'] / 'python.exe'}", out)
        self.assertLess(time.monotonic() - t0, 15)
        hung = str(self.dirs["py_hang"] / "py.exe").lower()
        left = subprocess.run(["powershell", "-NoProfile", "-Command", "Get-CimInstance Win32_Process -Filter \"Name='py.exe'\" | ForEach-Object { $_.ExecutablePath }"],
                              capture_output=True, text=True, creationflags=NO_WINDOW).stdout.lower()
        self.assertNotIn(hung, left)   # the job took the hung child with it

    def test_no_working_python_says_so(self):
        code, out, err = self.run_stub("py_bad", "python_bad")
        self.assertEqual(code, 9)
        self.assertIn("Python 3.12 or newer was not found", err)
        self.assertIn("https://www.python.org/downloads/", err)
        self.assertNotIn("run:", out)

    def test_arguments_pass_through_as_typed(self):
        code, out, err = self.run_stub("python_ok", args=("run", "--emu", "demul", "my game.cdi"))
        self.assertTrue(out.rstrip().endswith('run --emu demul "my game.cdi"'), out)

    def test_the_scripts_must_be_beside_the_exe(self):
        lonely = Path(self.tmp.name) / "lonely"
        lonely.mkdir(exist_ok=True)
        shutil.copy2(self.made["dc-halo-cli.exe"], lonely / "dc-halo-cli.exe")
        code, out, err = self.run_stub("python_ok", repo=lonely)
        self.assertEqual(code, 1)
        self.assertIn("launcher\\launcher.py is not beside this exe", err)

    def test_setup_repos_runs_the_powershell_script_without_python(self):
        code, out, err = self.run_stub("py_bad", exe="setup-repos.exe")
        self.assertEqual(code, 0, err)
        self.assertIn(f'powershell -NoProfile -ExecutionPolicy Bypass -File "{self.repo / "tools" / "setup-repos.ps1"}"', out)

    def test_wingets_python_is_found_off_the_path(self):
        # Parity 2026-11-12 (#317): a later double-click, in a window whose PATH lacks winget's Python, still finds it where dc-halo.bat looks
        local = Path(self.tmp.name) / "localappdata"
        target = local / "Programs" / "Python" / "Python312"
        target.mkdir(parents=True, exist_ok=True)
        shutil.copy2(self.dirs["python_ok"] / "python.exe", target / "python.exe")
        code, out, err = self.run_stub("py_bad", extra={"LOCALAPPDATA": str(local)})
        self.assertEqual(code, 0, err)
        self.assertIn(f"python: {target / 'python.exe'}", out)
        code, out, err = self.run_stub("py_bad", "python_bad", extra={"LOCALAPPDATA": str(Path(self.tmp.name) / "none")})
        self.assertEqual(code, 9)

    def test_the_window_stub_starts_pythonw(self):
        code, out, err = self.run_stub("python_ok", exe="dc-halo.exe", args=("x",))
        self.assertEqual(code, 0, err)
        self.assertIn(f"python: {self.dirs['python_ok'] / 'python.exe'}", out)   # the fake dir has no pythonw.exe: python.exe, with no window
        self.assertIn(f'run: "{self.dirs["python_ok"] / "python.exe"}" "{self.repo / "launcher" / "launcher.py"}" x', out)

    def test_place_copies_new_and_keeps_a_different_one(self):
        dest = Path(self.tmp.name) / "dest"
        dest.mkdir(exist_ok=True)
        said = []
        one = {"dc-halo.exe": self.made["dc-halo.exe"]}
        ble.place(one, dest, say=said.append)
        self.assertTrue((dest / "dc-halo.exe").is_file())
        ble.place(one, dest, say=said.append)
        self.assertIn("dc-halo.exe: unchanged", said)
        (dest / "dc-halo.exe").write_bytes(b"someone else's")
        ble.place(one, dest, say=said.append)   # never overwritten without --replace
        self.assertEqual((dest / "dc-halo.exe").read_bytes(), b"someone else's")
        self.assertIn("left as it is", said[-1])


@unittest.skipUnless(os.name == "nt" and ble.tool("gcc") and ble.tool("windres"), "Windows with gcc and windres only")
class Exe(StubCases, unittest.TestCase):
    @classmethod
    def make(cls, out):
        return ble.build(out, ble.tool("gcc"), ble.tool("windres"))

    @classmethod
    def fake(cls, base, exe, code, hang):
        src = base / "fake.c"
        src.write_text(FAKE, encoding="ascii")
        r = subprocess.run([str(ble.tool("gcc")), "-municode", f"-DCODE={code}", *(["-DHANG"] if hang else []), str(src), "-o", str(exe)],
                           capture_output=True, creationflags=NO_WINDOW)
        assert r.returncode == 0, r.stderr


@unittest.skipUnless(os.name == "nt" and ble.csc_tool(), "Windows with the .NET Framework 4 C# compiler only")
class ExeCsc(StubCases, unittest.TestCase):
    """#317: dc-halo.exe on a PC with no MinGW yet (a fresh clone, before SETUP): launcher/exe/Stub.cs, Windows' own csc.exe."""
    @classmethod
    def make(cls, out):
        return ble.build_csc(out, ble.csc_tool())

    @classmethod
    def fake(cls, base, exe, code, hang):
        src = base / f"fake_{exe.parent.name}.cs"
        src.write_text(FAKE_CS.replace("CODE", str(code)).replace("HANG", "true" if hang else "false"), encoding="ascii")
        r = subprocess.run([str(ble.csc_tool()), "/nologo", f"/out:{exe}", str(src)], capture_output=True, text=True, creationflags=NO_WINDOW)
        assert r.returncode == 0, r.stdout


@unittest.skipUnless(os.name == "nt" and ble.tool("gcc") and ble.tool("windres") and ble.csc_tool(), "Windows with gcc, windres and csc only")
class Twins(unittest.TestCase):
    def test_both_stubs_print_the_same_lines(self):
        with tempfile.TemporaryDirectory(prefix="twins ") as tmp:
            base = Path(tmp)
            c, cs = ble.build(base / "c", ble.tool("gcc"), ble.tool("windres")), ble.build_csc(base / "cs", ble.csc_tool())
            for kind, made in (("c", c), ("cs", cs)):
                (base / kind / "launcher").mkdir()
                (base / kind / "launcher" / "launcher.py").write_text("", encoding="utf-8")
                (base / kind / "tools").mkdir()
                (base / kind / "tools" / "setup-repos.ps1").write_text("", encoding="utf-8")
            py = Path(shutil.which("python") or sys.executable).parent
            env = {**{k: v for k, v in os.environ.items() if k.upper() != "PATH"}, "PATH": str(py), "DCE_STUB_DRYRUN": "1"}
            # console targets only: a window stub whose package check fails shows a message box (the window targets run on the fakes in StubCases)
            for exe, args in (("dc-halo-cli.exe", ["status", "my game.cdi"]), ("setup-repos.exe", [])):
                said = []
                for kind in ("c", "cs"):
                    r = subprocess.run([str(base / kind / exe), *args], env=env, capture_output=True, text=True, creationflags=NO_WINDOW,
                                       stdin=subprocess.DEVNULL, timeout=60)
                    said.append((r.returncode, r.stdout.replace(str(base / kind), "<repo>").rstrip(), r.stderr.replace(str(base / kind), "<repo>").strip()))
                self.assertEqual(said[0], said[1], exe)
            for name in c:
                self.assertEqual(pe_subsystem(c[name]), pe_subsystem(cs[name]), name)


class Recycle(unittest.TestCase):
    def test_the_path_goes_through_the_environment_not_the_script(self):
        # Parity 2026-11-06: a path inside a single-quoted PowerShell string broke on an apostrophe in a folder name
        seen = {}

        def fake(cmd, **kw):
            seen.update(cmd=cmd, env=kw["env"])
            return subprocess.CompletedProcess(cmd, 1)
        path = Path("C:/Users/O'Neill/dc-halo/dc-halo.exe")
        self.assertFalse(ble.recycle(path, run=fake))
        self.assertNotIn("O'Neill", " ".join(seen["cmd"]))
        self.assertEqual(seen["env"][ble.RECYCLE_VAR], str(path))
        self.assertIn("$env:" + ble.RECYCLE_VAR, ble.RECYCLE_SCRIPT)

    @unittest.skipUnless(os.name == "nt", "Windows PowerShell")
    def test_powershell_reads_an_apostrophe_path_whole(self):
        with tempfile.TemporaryDirectory(prefix="it's ") as d:
            path = str(Path(d) / "dc-halo.exe")
            env = {**os.environ, ble.RECYCLE_VAR: path}
            r = subprocess.run(["powershell", "-NoProfile", "-Command", f"[Console]::Out.Write($env:{ble.RECYCLE_VAR})"], env=env, capture_output=True, text=True, creationflags=NO_WINDOW)
            self.assertEqual(r.stdout, path)


class Source(unittest.TestCase):
    def test_the_exe_files_are_git_ignored_and_the_bat_files_stay(self):
        ignore = (ROOT / ".gitignore").read_text(encoding="utf-8").splitlines()
        for name in ("/dc-halo.exe", "/dc-halo-cli.exe", "/dce-map-editor.exe", "/setup-repos.exe"):
            self.assertIn(name, ignore)
        for bat in ("dc-halo.bat", "dce-map-editor.bat", "setup-repos.bat"):
            self.assertTrue((ROOT / bat).is_file(), bat)

    def test_the_probe_order_and_the_store_stub_rule(self):
        text = (ROOT / "launcher" / "exe" / "stub.c").read_text(encoding="utf-8")
        self.assertIn('{L"py.exe", L"python.exe"}', text)
        self.assertIn('{L"-3 ", L""}', text)
        self.assertIn("run_quiet(cmd, out, sizeof out) != 0) continue;", text)   # each candidate is run; one that fails is passed over
        self.assertIn("asInvoker", (ROOT / "launcher" / "exe" / "stub.manifest").read_text(encoding="utf-8"))   # setup-repos.exe never asks for admin

    def test_the_icon_ships_with_all_sizes(self):
        ico = (ROOT / "launcher" / "assets" / "halo_h.ico").read_bytes()
        self.assertEqual(ico[:4], b"\x00\x00\x01\x00")
        count = int.from_bytes(ico[4:6], "little")
        sizes = {ico[6 + 16 * i] or 256 for i in range(count)}
        self.assertTrue({16, 24, 32, 48, 256} <= sizes, sizes)


if __name__ == "__main__":
    unittest.main()
