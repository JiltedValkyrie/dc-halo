"""BAKE_RESERVE_THREADS (tools/assets/bake_limits.py): the threads a bake leaves free."""
import importlib.util
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("bake_limits", ROOT / "tools" / "assets" / "bake_limits.py")
bl = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bl)


class Workers(unittest.TestCase):
    def setUp(self):
        patcher = mock.patch.object(bl, "configured", return_value=None)
        patcher.start()
        self.addCleanup(patcher.stop)

    def test_default_reserve(self):
        for logical, workers in ((2, 1), (4, 2), (8, 6), (12, 10), (32, 30), (64, 62)):   # two logical threads stay free (her rule, 2026-11-03)
            self.assertEqual(bl.worker_threads(logical), workers, logical)

    def test_key_wins(self):
        self.assertEqual(bl.worker_threads(32, "8"), 24)
        self.assertEqual(bl.worker_threads(32, "0"), 32)

    def test_floor_one_worker(self):
        self.assertEqual(bl.worker_threads(4, "99"), 1)

    def test_total_across_parallel_bakes_inside_budget(self):
        for logical in (8, 12, 32, 64):
            for jobs in (1, 3, 9, 100):
                width, each = bl.plan(jobs, logical)
                self.assertLessEqual(width * each, bl.budget(logical), (logical, jobs))
                self.assertLessEqual(width, jobs)
                self.assertGreaterEqual(each, 1)
        self.assertEqual(bl.plan(9, 32), (9, 3))          # nine maps at once: 27 threads, not 270
        self.assertEqual(bl.plan(100, 32), (30, 1))       # width never above the budget

    def test_share_follows_exported_width(self):
        with mock.patch.dict(os.environ, {bl.WIDTH_VAR: "9"}):
            self.assertEqual(bl.worker_threads(32), 3)
        with mock.patch.dict(os.environ, {}, clear=False):
            os.environ.pop(bl.WIDTH_VAR, None)
            self.assertEqual(bl.worker_threads(32), 30)

    def test_bad_value_fails(self):
        for text in ("-1", "many"):
            with self.assertRaises(ValueError):
                bl.worker_threads(8, text)


class Key(unittest.TestCase):
    def test_environment_beats_file_beats_unset(self):
        with tempfile.TemporaryDirectory() as t:
            cfg = Path(t) / "config.local"
            self.assertIsNone(bl.configured({}, cfg))
            cfg.write_text("OTHER=1\nBAKE_RESERVE_THREADS= 5\n", encoding="utf-8")
            self.assertEqual(bl.configured({}, cfg), "5")
            self.assertEqual(bl.configured({bl.KEY: "7"}, cfg), "7")
            cfg.write_text("BAKE_RESERVE_THREADS=\n", encoding="utf-8")
            self.assertIsNone(bl.configured({}, cfg))


class Apply(unittest.TestCase):
    def test_child_process_sets_counts_and_keeps_normal_priority(self):
        """A child process, so this test run keeps its own priority."""
        code = ("import sys, os; sys.path.insert(0, sys.argv[1]); import bake_limits as b; n = b.apply(); "
                "assert all(os.environ[v] == str(n) for v in b.THREAD_VARS); "
                "import ctypes; k = ctypes.windll.kernel32 if os.name == 'nt' else None; "
                "k and setattr(k.GetCurrentProcess, 'restype', ctypes.c_void_p); "
                "k and setattr(k.GetPriorityClass, 'argtypes', (ctypes.c_void_p,)); "
                "assert not k or k.GetPriorityClass(k.GetCurrentProcess()) != 0x00004000")
        env = {k: v for k, v in os.environ.items() if k not in bl.THREAD_VARS}
        env[bl.KEY] = "2"
        subprocess.run([sys.executable, "-c", code, str(ROOT / "tools" / "assets")], check=True, env=env, capture_output=True, timeout=60)

    def test_caller_value_may_lower_never_raise(self):
        env = {"NUMBA_NUM_THREADS": "1", "OMP_NUM_THREADS": "999"}
        with mock.patch.object(bl.os, "name", "posix"), mock.patch.object(bl, "worker_threads", return_value=4):
            bl.apply(env)
        self.assertEqual(env["NUMBA_NUM_THREADS"], "1")
        self.assertEqual(env["OMP_NUM_THREADS"], "4")
        self.assertEqual(env[bl.WIDTH_VAR], "1")

    def test_width_exported_and_never_lowered_by_a_child(self):
        env = {}
        with mock.patch.object(bl.os, "name", "posix"), mock.patch.object(bl, "configured", return_value=None):
            bl.apply(env, width=9)
            bl.apply(env)   # a child tool's own entry point
        self.assertEqual(env[bl.WIDTH_VAR], "9")


class Wiring(unittest.TestCase):
    def test_pools_use_the_budget_not_cpu_count(self):
        for rel in ("tools/assets/ambient_bank.py", "tools/assets/vehicle_audio.py", "tools/assets/convert_video.py", "tools/assets/build_map.py", "tools/assets/build_gallery.py"):
            text = (ROOT / rel).read_text(encoding="utf-8")
            self.assertIn("bake_limits.", text, rel)
            self.assertNotIn("os.cpu_count()", text, rel)

    def test_build_script_keeps_normal_priority_and_caps_make_jobs(self):
        text = (ROOT / "tools" / "build-game.ps1").read_text(encoding="utf-8")
        self.assertNotIn('BelowNormal', text.replace('NORMAL priority', ''))   # her rule 2026-11-03: never a low priority
        self.assertIn("bake_limits.py", text)
        self.assertIn("-gt $jobBudget", text)
        self.assertIn("[Math]::Max(1,", text)   # a failed budget call never gives -j0
        for rel in ("tools/assets/ambient_bank.py", "tools/assets/vehicle_audio.py", "tools/assets/convert_video.py"):
            run = (ROOT / rel).read_text(encoding="utf-8")
            self.assertIn("bake_limits.apply()", run[run.rindex('if __name__ == "__main__":'):], rel)

    def test_entry_points_apply(self):
        for rel in ("tools/assets/build_map.py", "tools/assets/convert_bsp.py", "tools/assets/xfar.py", "tools/audio/convert_audio.py"):
            text = (ROOT / rel).read_text(encoding="utf-8")
            self.assertIn("bake_limits.apply()", text[text.rindex('if __name__ == "__main__":'):], rel)


if __name__ == "__main__":
    unittest.main()
