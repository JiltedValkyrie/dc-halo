"""tools/run_tests.py: the 4-shard runner (AGENTS.md: 4 shards, below-normal priority). The plan covers every test module exactly once, keeps tools/test_serial.txt out of the
shards, is the same on every run, and balances by file size; the log readers find the failing tests and the MemoryError modules the runner reruns alone."""
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import run_tests as rt  # noqa: E402


class Plan(unittest.TestCase):
    def test_every_module_once_and_serial_apart(self):
        modules = rt.discover()
        serial = rt.serial_modules()
        shards, alone = rt.plan(modules, serial)
        self.assertEqual(len(shards), 4)
        self.assertIn("CREATE_NO_WINDOW | BELOW_NORMAL", (rt.ROOT / "tools" / "run_tests.py").read_text(encoding="utf-8"))   # her 2026-12-08: workers yield to her programs
        flat = [m for s in shards for m in s]
        self.assertEqual(len(flat), len(set(flat)))
        self.assertEqual(sorted(flat + alone), sorted(modules))
        self.assertEqual(set(alone), set(serial) & set(modules))
        self.assertTrue(set(serial) <= set(modules), "tools/test_serial.txt names a module that does not exist")
        self.assertIn("test_run_tests", flat)

    def test_same_plan_every_run_and_balanced(self):
        modules = rt.discover()
        a, _ = rt.plan(modules, rt.serial_modules())
        b, _ = rt.plan(modules, rt.serial_modules())
        self.assertEqual(a, b)
        weight = [sum((rt.TESTS / (m + ".py")).stat().st_size for m in s) for s in a]
        biggest = max((rt.TESTS / (m + ".py")).stat().st_size for m in modules)
        self.assertLessEqual(max(weight) - min(weight), biggest)   # LPT: the spread is at most the largest single module

    def test_small_synthetic_plan(self):
        sizes = {"a": 9, "b": 7, "c": 5, "d": 3, "e": 1}
        shards, alone = rt.plan(list(sizes), ["e"], shards=2, weight=sizes.get)
        self.assertEqual(alone, ["e"])
        self.assertEqual(shards, [["a", "d"], ["b", "c"]])   # 9 | 7, then 5 to the 7, 3 to the 9: 12 / 12

    def test_serial_file_reader(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "serial.txt"
            path.write_text("# header\ntest_x        # reason\n\ntest_y.py\n", encoding="utf-8")
            self.assertEqual(rt.serial_modules(path), ["test_x", "test_y"])
        self.assertEqual(rt.serial_modules(Path("no-such-file.txt")), [])

    def test_unknown_module_is_refused(self):
        with self.assertRaises(SystemExit):
            rt.discover(["test_no_such_module_at_all"])


class LogReaders(unittest.TestCase):
    LOG = ("======================================================================\n"
           "ERROR: setUpClass (tests.test_big.Case)\n----------------------------------------------------------------------\nMemoryError\n\n"
           "======================================================================\n"
           "FAIL: test_x (tests.test_small.Case.test_x)\n----------------------------------------------------------------------\nAssertionError\n")

    def test_skips_are_counted(self):
        """a skip is not a pass: the summary counts the tests run and skipped (Junior #491, a corpus test without its baked data skips)"""
        log = "...s.\n----------------------------------------------------------------------\nRan 4 tests in 0.1s\n\nOK (skipped=1)\n" \
              "..ss\n----------------------------------------------------------------------\nRan 4 tests in 0.2s\n\nFAILED (failures=1, skipped=2)\n"
        self.assertEqual(rt.counts(log), (8, 3))
        self.assertEqual(rt.counts("Ran 2 tests in 0.1s\n\nOK\n"), (2, 0))

    def test_failures_and_memory_errors(self):
        self.assertEqual([f[0] for f in rt.failures(self.LOG)], ["ERROR", "FAIL"])
        self.assertEqual(rt.memory_error_modules(self.LOG), ["test_big"])

    def test_other_out_of_memory_signs_rerun_alone_too(self):
        sep = "=" * 70 + "\n"
        for sign in ("VirtualAlloc failed", "VirtualProtect failed with code 0x5af", "cc1.exe: out of memory allocating 11436096 bytes", "gcc.EXE: internal compiler error: Aborted"):
            log = sep + "FAIL: test_a (tests.test_load.Case.test_a)\n" + "-" * 70 + "\nAssertionError: 3221225477 != 0 : " + sign + "\n"
            self.assertEqual(rt.memory_error_modules(log), ["test_load"], sign)
        plain = sep + "FAIL: test_a (tests.test_plain.Case.test_a)\n" + "-" * 70 + "\nAssertionError: 1 != 2\n"
        self.assertEqual(rt.memory_error_modules(plain), [])   # a plain assertion is never rerun away

    def test_host_exe_load_failures_rerun_alone(self):
        """F-SUITE-CEXE-RERUN: a host C exe whose read / malloc came back NULL, that crashed on it or timed out is rerun alone (b29: test_door_collision "FAIL: pak read")"""
        sep = "=" * 70 + "\n"
        for sign in ("AssertionError: 1 != 0 : FAIL: pak read (doorcoll.pak DCD2, models.pak, anims.pak)", "cannot read assets_build/a10/models.pak",
                     "subprocess.TimeoutExpired: Command '['t.exe']' timed out after 60 seconds", "AssertionError: 3221225477 != 0"):
            log = sep + "ERROR: test_a (tests.test_door.Case.test_a)\n" + "-" * 70 + "\n" + sign + "\n"
            self.assertEqual(rt.memory_error_modules(log), ["test_door"], sign)
        self.assertEqual(rt.memory_error_modules(sep + "FAIL: test_a (tests.test_plain.Case.test_a)\n" + "-" * 70 + "\nAssertionError: d40 body inside the door\n"), [])


class EndToEnd(unittest.TestCase):
    def check_run(self, run, out):
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("0 failing test(s) in the shards", run.stdout)
        self.assertEqual(sorted(p.name for p in out.glob("shard*.log")), ["shard0.log", "shard1.log"])

    def test_runs_hidden_workers_and_logs(self):
        # A scratch copy of the runner with two synthetic modules: the runner's own plumbing (two shards, hidden workers, one log each,
        # exit code), independent of the suite. The copy carries tests/host_cc.py because tools/run_tests.py imports it in main() (host_cc
        # note); a copy without it fails with ImportError inside the series.
        with tempfile.TemporaryDirectory() as tmp:
            tree = Path(tmp) / "tree"
            (tree / "tools").mkdir(parents=True)
            (tree / "tests").mkdir()
            shutil.copy(ROOT / "tools" / "run_tests.py", tree / "tools" / "run_tests.py")
            shutil.copy(ROOT / "tests" / "host_cc.py", tree / "tests" / "host_cc.py")
            for name in ("test_hidden_a", "test_hidden_b"):
                (tree / "tests" / (name + ".py")).write_text(
                    "import unittest\n\n\nclass Ok(unittest.TestCase):\n    def test_ok(self):\n        self.assertTrue(True)\n", encoding="utf-8")
            out = Path(tmp) / "logs"
            run = subprocess.run([sys.executable, str(tree / "tools" / "run_tests.py"), "--modules", "test_hidden_a", "test_hidden_b", "--out", str(out), "--shards", "2"],
                                 capture_output=True, text=True, timeout=300)
            self.check_run(run, out)

    def test_runs_real_modules_hidden_and_logged(self):
        # The same two-shard run over two small real modules of this tree (pure invariants of src/, fast, unlikely to change), as the
        # first version of this test ran. Only the runner's output and its logs are checked; the modules' own results are theirs.
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "logs"
            run = subprocess.run([sys.executable, str(ROOT / "tools" / "run_tests.py"), "--modules", "test_nw_page_ids", "test_h2_modes_rule", "--out", str(out), "--shards", "2"],
                                 capture_output=True, text=True, timeout=300)
            self.check_run(run, out)


if __name__ == "__main__":
    unittest.main()
