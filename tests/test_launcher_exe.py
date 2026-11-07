"""tools/build_launcher_exe.py + launcher/exe/stub.c: the small .exe launchers build, and the stub picks Python as the .bat files did
(py -3 first, then python, each RUN: one that fails, like the Microsoft Store stub, is passed over). Fake interpreters (tiny exes built here)
stand in for Python; DCE_STUB_DRYRUN=1 makes the stub print its choice and start nothing. Skips without Windows, gcc or windres."""
import importlib.util
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("build_launcher_exe", ROOT / "tools" / "build_launcher_exe.py")
ble = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ble)
NO_WINDOW = 0x08000000 if os.name == "nt" else 0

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


@unittest.skipUnless(os.name == "nt" and ble.tool("gcc") and ble.tool("windres"), "Windows with gcc and windres only")
class Exe(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix="launcher exe ")
        base = Path(cls.tmp.name)
        cls.made = ble.build(base / "out", ble.tool("gcc"), ble.tool("windres"))
        # a fake repo beside the exe files: the stub only checks that the scripts are there
        cls.repo = base / "repo"
        (cls.repo / "launcher").mkdir(parents=True)
        (cls.repo / "launcher" / "launcher.py").write_text("", encoding="utf-8")
        (cls.repo / "tools").mkdir()
        (cls.repo / "tools" / "setup-repos.ps1").write_text("", encoding="utf-8")
        for name in ("dc-halo-cli.exe", "setup-repos.exe"):
            shutil.copy2(cls.made[name], cls.repo / name)
        src = base / "fake.c"
        src.write_text(FAKE, encoding="ascii")
        cls.dirs = {}
        for key, exe, code in (("py_bad", "py.exe", 9009), ("py_ok", "py.exe", 0), ("python_ok", "python.exe", 0), ("python_bad", "python.exe", 1), ("py_hang", "py.exe", "0 -DHANG")):
            d = base / key
            d.mkdir()
            r = subprocess.run([str(ble.tool("gcc")), "-municode", *f"-DCODE={code}".split(), str(src), "-o", str(d / exe)], capture_output=True, creationflags=NO_WINDOW)
            assert r.returncode == 0, r.stderr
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
        self.assertIn("Python 3 was not found", err)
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
