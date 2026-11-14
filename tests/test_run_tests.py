"""tools/run_tests.py: the 10-shard runner (AGENTS.md: the full suite is ALWAYS 10 shards). The plan covers every test module exactly once, keeps tools/test_serial.txt out of the
shards, is the same on every run, and balances by file size; the log readers find the failing tests and the MemoryError modules the runner reruns alone."""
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
        self.assertEqual(len(shards), 10)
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

    def test_failures_and_memory_errors(self):
        self.assertEqual([f[0] for f in rt.failures(self.LOG)], ["ERROR", "FAIL"])
        self.assertEqual(rt.memory_error_modules(self.LOG), ["test_big"])


class EndToEnd(unittest.TestCase):
    def test_runs_hidden_workers_and_logs(self):
        with tempfile.TemporaryDirectory() as tmp:
            run = subprocess.run([sys.executable, str(ROOT / "tools" / "run_tests.py"), "--modules", "test_firefight_bots", "test_lift_beam_off", "--out", tmp, "--shards", "2"],
                                 capture_output=True, text=True, timeout=300)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("0 failing test(s) in the shards", run.stdout)
            logs = sorted(p.name for p in Path(tmp).glob("shard*.log"))
            self.assertEqual(logs, ["shard0.log", "shard1.log"])


if __name__ == "__main__":
    unittest.main()
